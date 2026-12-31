/**
 * [AI-CONTEXT]
 * @file tab5_ciel_page.cpp
 * @role Style « Ciel dessiné » (ADR-0091), partie LVGL : voir tab5_ciel_page.h. Les heures et
 *       les jours passent par le même code : seuls composer() et le contenu des colonnes changent.
 * @architecture_constraint Push-only : tout vient de cal_heures_data, cal_jours_data et cal_soleil.
 *       Un ciel est peint UNE fois par prévision, par tranches de colonnes d'environ kTrancheMs
 *       dans un lv_timer, dans un bloc à part : l'écran garde le ciel d'avant, textes compris,
 *       jusqu'à l'échange. Ensuite, redessiner la page ne coûte que des copies et des textes.
 * @memory_constraint Un bloc `Ciel` (image RGB565 : ~0,9 Mo sur le Tab5, 0,6 Mo sur la 7B
 *       pour les heures, presque le double pour quatorze jours), PSRAM seulement, rendu dès qu'on quitte ce style ; un pour les heures, un pour les
 *       jours (changer de page est instantané), et un de plus le temps de peindre.
 * @ai_warning Les couleurs du ciel (kCielPalette) sont celles d'une image : les mêmes sous un
 *       thème clair ou sombre, comme les textes posés dessus et leur liseré. Seul le contour de
 *       l'heure choisie suit le thème.
 *       L'objet arrête le geste gauche / droite (LV_OBJ_FLAG_GESTURE_BUBBLE retiré) : ici, le
 *       doigt choisit une heure ; les pages se changent par leurs noms ou depuis la carte du haut.
 *       Plus de sept jours : glisser fait défiler la zone (tab5_meteo.cpp), toucher choisit le jour
 *       (defile()), et au bout du défilement le geste change de page.
 */
#include "tab5_ciel_page.h"
#include "tab5_ciel.h"
#include "tab5_custom.h"
#include "tab5_frise_jours.h"
#include "tab5_internal.h"
#include "tab5_parse.h"
#include "tab5_geometrie.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include "esphome/core/log.h"
#include "lvgl_private.h"  // lv_image_cache_drop(), lv_area_intersect(), hors de lvgl.h

namespace {

constexpr int32_t kL = kGraphiqueL;               // les heures ; les jours : frise_jours_largeur()
constexpr int32_t kLMax = kFriseJoursL;
constexpr int32_t kH = kCorpsH - hauteur_carte(150) - 16 - hauteur_carte(14) - 14;  // meteo_zone_heures
constexpr int32_t kHeureH = 30;                  // le nom de l'heure (roboto_22, police fixe)
constexpr int32_t kCielY = kHeureH + 5;
constexpr int32_t kCielH = kH - kCielY;
constexpr int32_t kVentH = 36;
constexpr int32_t kHorizon = kCielH - kVentH;
constexpr int32_t kEcart = 4;                    // entre deux colonnes
constexpr int32_t kArrondi = 12;
constexpr float kEchelle = static_cast<float>(kHorizon) / 333.0f;  // 1 sur le Tab5
constexpr int32_t kTempHaut = static_cast<int32_t>(172 * kEchelle);
constexpr int32_t kTempBas = static_cast<int32_t>(236 * kEchelle);
constexpr int32_t kValeurDy = 38;                // température au-dessus de la courbe
constexpr int32_t kSousDy = 8;                   // au-dessous (la plus basse d'un jour)
constexpr uint32_t kTrancheMs = 6;
constexpr int kTrancheCol = 2;                   // le temps est relu entre deux
constexpr uint32_t kAttenteMs = 400;             // les trois envois de Home Assistant
static_assert(kHorizon <= kCielHauteurMax, "Ciel : zone plus haute que la colonne de travail");

// Une température écrite près de la courbe ; `t` NAN sans valeur, `y` de la courbe, `x` -1 :
// au milieu de la colonne.
struct Repere {
    float t;
    int16_t x, y;
    bool ecrit;
};
// Une colonne (heure ou jour) telle que le ciel la montre : copiée, pour que les textes restent
// ceux de l'image pendant que la prévision suivante arrive.
struct Colonne {
    char nom[16];                  // « 14:00 », « Mer 17 »
    float pluvio, vent, direction;
    Repere haut, bas;              // au-dessus et au-dessous de la courbe
    bool vide;                     // un jour sans prévision : pas de ciel
};
static_assert(kCielJours <= kCielHeures, "Ciel : une colonne par jour");

// Un ciel complet : ce qu'il montre, puis son image. Un seul bloc de PSRAM, sans destructeur.
struct Ciel {
    CielScene scene;
    CielGeometrie geo;
    CielCourbe trait;
    int n;                         // colonnes montrées
    int32_t l;                     // largeur de l'image
    size_t place;                  // pixels réservés dans px
    Colonne colonnes[kCielHeures];
    CielColonne travail;           // la colonne du peintre : 5 Ko, trop pour la pile de la boucle
    float courbe[kLMax], opacite[kLMax];
    lv_image_dsc_t image;
    uint16_t px[static_cast<size_t>(kLMax) * kCielH];  // en dernier : seul `place` est réservé
};
static_assert(std::is_trivially_destructible_v<Ciel> && alignof(Ciel) <= 8, "Ciel : pris et rendu en octets");

constexpr int kVues = 2;
struct Vue {
    Ciel* vu = nullptr;            // montré, jamais modifié
    uint32_t demande = 0, attente = 0;  // composer à partir de demande + attente
    bool a_composer = false;
    char en_cours[16] = {};        // nom de la colonne du moment, "" : aucune
    char choisie[16] = {};         // nom de la colonne choisie, "" : aucune
    int choisie_rang = 0;          // son rang dans le ciel montré
};
struct Page {
    lv_obj_t* obj = nullptr;
    Vue vues[kVues];               // dans l'ordre de CielVue
    int montree = 0;               // vue de l'objet
    Ciel* neuf = nullptr;          // en cours de peinture ; prend la place de `vu` une fois fini
    int neuve = -1;                // sa vue, -1 : pas encore composé
    lv_timer_t* timer = nullptr;
    int peint = 0;                 // colonnes de pixels de `neuf` déjà peintes
    uint32_t cumul_ms = 0, pire_ms = 0;
    bool glisse = false;           // le doigt a changé de colonne depuis l'appui
    lv_point_t appui = {0, 0};     // où le doigt s'est posé
    bool deja = false;             // la colonne touchée était déjà choisie à l'appui
};
Page s;
EXT_RAM_BSS_ATTR FriseJours s_frise;  // la courbe des jours, le temps de composer

constexpr int kHeures = kL / 72 < kCielHeures ? static_cast<int>(kL / 72) : kCielHeures;  // kHeuresMontrees
int heures_montrees() { return std::min(previsions_heures_lisibles(), kHeures); }

int colonnes_prevues(CielVue vue) {
    if (vue == CielVue::HEURES) return heures_montrees();
    int premier;
    bool date;
    return frise_jours_montres(premier, date);
}

int32_t largeur_vue(CielVue vue, int n) { return vue == CielVue::JOURS ? frise_jours_largeur(n) : kL; }
int32_t gauche(int k, int n, int32_t l) { return n > 0 ? static_cast<int32_t>(k * l / n) : 0; }

const lv_font_t* police() { return g_meteo_ui.police != nullptr ? g_meteo_ui.police->get_lv_font() : nullptr; }

int32_t largeur(const char* txt) {
    const lv_font_t* f = police();
    if (f == nullptr) return 0;
    lv_point_t p;
    lv_text_get_size(&p, txt, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return p.x;
}

// « Mercredi 17 » si les colonnes (`n` jours) le permettent à toute la semaine, sinon « Mer 17 ».
void nom_du_jour(char* out, size_t l, int j, int n, int premier, bool date) {
    if (!date) {
        snprintf(out, l, "%s", ha_day_name(cal_jours_data[premier + j].nom_jour));
        return;
    }
    bool entier = true;
    for (int k = 0; k < std::min(n, 7) && entier; k++) entier = largeur(format_full_day_label(k).c_str()) <= frise_jours_largeur(n) / n - kEcart - 2;
    snprintf(out, l, "%s", (entier ? format_full_day_label(j) : format_short_day_label(j)).c_str());
}

void ciel_rendre(Ciel*& c) {
    if (c == nullptr) return;
    lv_image_cache_drop(&c->image);
    heap_caps_free(c);
    c = nullptr;
}

// Un bloc pour une image de `l` pixels de large ; celui qui a servi à l'autre vue ne va pas toujours.
bool ciel_prendre(int32_t l) {
    const size_t place = static_cast<size_t>(l) * kCielH, octets = offsetof(Ciel, px) + place * sizeof(uint16_t);
    if (s.neuf != nullptr && s.neuf->place != place) ciel_rendre(s.neuf);
    if (s.neuf != nullptr) return true;
    void* p = heap_caps_calloc(1, octets, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p == nullptr) {
        ESP_LOGW("tab5.ciel", "Ciel non peint : %u octets de PSRAM refusés", static_cast<unsigned>(octets));
        return false;
    }
    s.neuf = static_cast<Ciel*>(p);  // que des nombres : le bloc à zéro est un Ciel valable
    s.neuf->l = l;
    s.neuf->place = place;
    lv_image_dsc_t& d = s.neuf->image;
    d.header.magic = LV_IMAGE_HEADER_MAGIC;
    d.header.cf = LV_COLOR_FORMAT_RGB565;
    d.header.w = l;
    d.header.h = kCielH;
    d.header.stride = l * sizeof(uint16_t);
    d.data_size = place * sizeof(uint16_t);
    d.data = reinterpret_cast<const uint8_t*>(s.neuf->px);
    return true;
}

void timer_arreter() {
    if (s.timer != nullptr) lv_timer_delete(s.timer);
    s.timer = nullptr;
    s.neuve = -1;
    for (Vue& v : s.vues) v.a_composer = false;
}

// Rang, parmi les `n` colonnes de `c`, de celle qui porte ce nom ; -1 : partie. La fenêtre ne fait
// qu'avancer : jamais après `max` (au pas de 3 h, le même nom revient le lendemain).
int rang_du_nom(const Ciel* c, const char* nom, int max) {
    if (c == nullptr || nom[0] == '\0') return -1;
    for (int k = std::min(c->n - 1, max); k >= 0; k--)
        if (std::strcmp(c->colonnes[k].nom, nom) == 0) return k;
    return -1;
}
int choisie_vue(const Vue& v) { return rang_du_nom(v.vu, v.choisie, v.choisie_rang); }
// La colonne du moment, cherchée dans le ciel montré : il peut dater d'avant le changement d'heure.
int en_cours_vue(const Vue& v) { return rang_du_nom(v.vu, v.en_cours, 1); }

// Copie des heures, et ordonnées de la courbe des températures, colonne par colonne, entre les
// milieux des heures.
void heures_copier(Ciel& c) {
    const int n = c.n;
    float ts[kCielHeures];
    const int connues = temperatures_courbe(cal_heures_data, n, ts);
    float lo = ts[0], hi = lo;
    for (int k = 0; k < n; k++) {
        lo = std::fmin(lo, ts[k]);
        hi = std::fmax(hi, ts[k]);
    }
    if (hi - lo < 4.0f) {  // 4 degrés au moins, comme les autres styles
        const float m = (lo + hi) / 2.0f;
        lo = m - 2.0f;
        hi = m + 2.0f;
    }
    constexpr float kFin = 16.0f;
    float xs[kCielHeures], ys[kCielHeures];
    for (int k = 0; k < n; k++) {
        const HourForecastData& h = cal_heures_data[k];
        // Seizièmes de pixel : ui_courbe_lisse() rend des entiers, la courbe ferait des marches.
        xs[k] = (static_cast<float>(k) + 0.5f) * kL * kFin / static_cast<float>(n);
        ys[k] = (kTempBas - (ts[k] - lo) / (hi - lo) * (kTempBas - kTempHaut)) * kFin;
        c.trait.couleur[k] = ciel_couleur_temperature(ts[k]);
        Colonne& d = c.colonnes[k];
        snprintf(d.nom, sizeof(d.nom), "%s", h.heure_texte.c_str());
        d.pluvio = h.pluvio;
        d.vent = h.vent;
        d.direction = h.direction;
        // Une température sur deux : le reste se lit en glissant le doigt.
        d.haut = {h.temp, -1, static_cast<int16_t>(ys[k] / kFin), k % 2 == 0};
    }
    static constexpr int kLisse = 8;
    lv_point_precise_t pts[(kCielHeures - 1) * kLisse + 1];
    const int np = connues > 0 ? ui_courbe_lisse(xs, ys, n, kLisse, pts) : 0;
    int i = 0;
    for (int x = 0; x < kL; x++) {
        const float xf = (static_cast<float>(x) + 0.5f) * kFin;
        if (np < 2 || xf < static_cast<float>(pts[0].x) || xf > static_cast<float>(pts[np - 1].x)) {
            c.courbe[x] = kCielSansCourbe;
            continue;
        }
        while (i < np - 2 && static_cast<float>(pts[i + 1].x) < xf) i++;
        const float x0 = pts[i].x, x1 = pts[i + 1].x, y0 = pts[i].y, y1 = pts[i + 1].y;
        c.courbe[x] = (x1 > x0 ? y0 + (y1 - y0) * (xf - x0) / (x1 - x0) : y1) / kFin;
    }
    c.trait.y = c.courbe;
}

// Les jours : la même courbe que l'accueil (tab5_frise_jours.h), la plus haute et la plus basse à
// leur heure.
void jours_copier(Ciel& c, int premier, bool date) {
    FriseJours& f = s_frise;
    f.premier = premier;
    f.n = c.n;
    f.x0 = 0.0f;
    f.pas = f.journee = static_cast<float>(c.l) / static_cast<float>(c.n);
    f.y_haut = kTempHaut;
    f.y_bas = kTempBas;
    frise_calculer(f, c.courbe, c.opacite, c.l);
    // Les heures arrivent au demi-degré près, à moins de 5 px l'une de l'autre : la courbe ferait
    // des marches. Moyenne sur 7 px ; `avant` garde les valeurs déjà remplacées.
    constexpr int kR = 3;
    float avant[kR] = {kCielSansCourbe, kCielSansCourbe, kCielSansCourbe};
    for (int x = 0; x < c.l; x++) {
        const float ici = c.courbe[x];
        if (ici >= 0.0f) {
            float somme = 0.0f;
            int nb = 0;
            for (int d = -kR; d <= kR; d++) {
                const float v = d < 0 ? avant[d + kR] : (x + d < c.l ? c.courbe[x + d] : kCielSansCourbe);
                if (v < 0.0f) continue;
                somme += v;
                nb++;
            }
            c.courbe[x] = somme / static_cast<float>(nb);
        }
        avant[0] = avant[1];
        avant[1] = avant[2];
        avant[2] = ici;
    }
    c.trait.y = c.courbe;
    c.trait.opacite = c.opacite;
    for (int k = 0; k < c.scene.n; k++) {
        const int x = static_cast<int>((static_cast<float>(k) + 0.5f) * c.l / static_cast<float>(c.scene.n));
        if (c.courbe[x] >= 0.0f) c.trait.couleur[k] = ciel_couleur_temperature(frise_temperature(f, c.courbe[x]));
        else c.trait.couleur[k] = k > 0 ? c.trait.couleur[k - 1] : kCielPalette.texte;
    }
    for (int j = 0; j < c.n; j++) {
        const DayForecastData& q = cal_jours_data[premier + j];
        Colonne& d = c.colonnes[j];
        nom_du_jour(d.nom, sizeof(d.nom), j, c.n, premier, date);
        d.vide = frise_jour_vide(q);
        d.pluvio = q.pluie;
        d.vent = q.vent;
        d.direction = q.direction;
        const auto repere = [](const FriseJours::Extreme& e) {
            return Repere{e.t, static_cast<int16_t>(e.x), static_cast<int16_t>(e.y), std::isfinite(e.t)};
        };
        d.haut = repere(f.hautes[j]);
        d.bas = repere(f.basses[j]);
    }
}

// Faux : rien à peindre.
bool composer(Ciel& c, CielVue vue) {
    int premier = 0;
    bool date = false;
    if (vue == CielVue::HEURES) {
        if (!ciel_composer(cal_heures_data, heures_montrees(), cal_soleil, c.scene)) return false;
        c.n = c.scene.n;
    } else {
        c.n = frise_jours_montres(premier, date);
        if (!ciel_composer_jours(&cal_jours_data[premier], c.n, cal_soleil, c.scene)) return false;
    }
    std::memset(c.colonnes, 0, sizeof(c.colonnes));  // comparées octet par octet (meme_ciel)
    // Le bloc a pu servir à l'autre vue : les heures n'ont pas d'opacité, celle des jours resterait.
    c.trait = {};
    std::memset(c.courbe, 0, sizeof(c.courbe));
    std::memset(c.opacite, 0, sizeof(c.opacite));
    CielGeometrie& g = c.geo;
    g.largeur = c.l;
    g.hauteur = kCielH;
    g.horizon = kHorizon;
    g.echelle = std::fmax(kEchelle, 0.8f);
    g.unite = vue == CielVue::HEURES ? 1.0f : static_cast<float>(c.scene.n) * kL / static_cast<float>(kHeures * c.l);
    constexpr int kCentre[3] = {27, 58, 94}, kEpais[3] = {26, 34, 44};
    for (int e = 0; e < 3; e++) {
        g.centre[e] = static_cast<int>(kCentre[e] * kEchelle);
        g.epaisseur[e] = static_cast<int>(kEpais[e] * kEchelle);
    }
    g.soleil_h = static_cast<int>(84 * kEchelle);
    g.pluie_h = static_cast<int>(60 * kEchelle);
    g.gouttes_y = static_cast<int>(122 * kEchelle);
    g.gouttes_h = static_cast<int>(18 * kEchelle);
    if (vue == CielVue::HEURES) heures_copier(c);
    else jours_copier(c, premier, date);
    return true;
}

// Home Assistant renvoie souvent la même prévision : octet par octet la même, rien à repeindre.
// (Une différence de remplissage entre deux champs ne coûterait qu'une peinture de trop.)
bool meme_ciel(const Ciel& a, const Ciel& b) {
    return a.n == b.n && a.l == b.l && std::memcmp(&a.scene, &b.scene, sizeof(a.scene)) == 0 &&
           std::memcmp(a.colonnes, b.colonnes, sizeof(a.colonnes)) == 0 && std::memcmp(a.courbe, b.courbe, sizeof(a.courbe)) == 0 &&
           std::memcmp(a.opacite, b.opacite, sizeof(a.opacite)) == 0;
}

// La vue à composer maintenant, la montrée d'abord ; -1 : aucune (`attend` : une demande est trop fraîche).
int vue_a_composer(bool& attend) {
    attend = false;
    for (const int i : {s.montree, 1 - s.montree}) {
        const Vue& v = s.vues[i];
        if (!v.a_composer) continue;
        if (lv_tick_elaps(v.demande) >= v.attente) return i;
        attend = true;
    }
    return -1;
}

void tic(lv_timer_t*) {
    // Une nouvelle prévision pendant la peinture de sa vue : elle recommence.
    if (s.neuve >= 0 && s.vues[s.neuve].a_composer) s.neuve = -1;
    if (s.neuve < 0) {
        bool attend;
        const int i = vue_a_composer(attend);
        if (i < 0) {
            if (attend) return;
            ciel_rendre(s.neuf);
            timer_arreter();
            return;
        }
        Vue& v = s.vues[i];
        v.a_composer = false;
        s.peint = 0;
        s.cumul_ms = s.pire_ms = 0;
        const int32_t l = largeur_vue(static_cast<CielVue>(i), colonnes_prevues(static_cast<CielVue>(i)));
        if (!ciel_prendre(l) && v.vu != nullptr) {
            // Pas de place pour deux : plutôt un ciel uni le temps de peindre qu'un ciel périmé.
            ciel_rendre(v.vu);
            if (s.obj != nullptr) lv_obj_invalidate(s.obj);
            ciel_prendre(l);
        }
        // Mémoire refusée (nouvel essai à la prochaine prévision) ou prévision illisible : « Nuages ».
        if (s.neuf == nullptr || !composer(*s.neuf, static_cast<CielVue>(i))) {
            if (v.vu == nullptr) meteo_donnees_changees();
            return;
        }
        if (v.vu != nullptr && meme_ciel(*v.vu, *s.neuf)) return;
        s.neuve = i;
        return;  // la peinture commence au tour suivant
    }
    const uint32_t debut = lv_tick_get();
    const int l = s.neuf->l;
    while (s.peint < l && lv_tick_elaps(debut) < kTrancheMs) {
        const int fin = std::min<int>(s.peint + kTrancheCol, l);
        ciel_peindre(s.neuf->scene, s.neuf->geo, s.neuf->trait, s.neuf->travail, s.neuf->px, l, s.peint, fin);
        s.peint = fin;
    }
    const uint32_t duree = lv_tick_elaps(debut);
    s.cumul_ms += duree;
    s.pire_ms = std::max(s.pire_ms, duree);
    if (s.peint < l) return;
    const bool jours = s.neuve == static_cast<int>(CielVue::JOURS);
    ESP_LOGI("tab5.ciel", "Ciel %s peint en %u ms, tranche la plus longue %u ms", jours ? "des jours" : "des heures",
             static_cast<unsigned>(s.cumul_ms), static_cast<unsigned>(s.pire_ms));
    Vue& v = s.vues[s.neuve];
    const bool montree = s.neuve == s.montree;
    s.neuve = -1;
    std::swap(v.vu, s.neuf);
    ciel_rendre(s.neuf);
    const int r = choisie_vue(v);
    if (r >= 0) v.choisie_rang = r;
    else v.choisie[0] = '\0';
    if (!montree || s.obj == nullptr || lv_obj_is_hidden(s.obj)) return;
    ui_poser(s.obj, 0, 0, v.vu->l, kH);  // le nombre de jours a pu changer
    meteo_zone_recaler();
    lv_obj_invalidate(s.obj);
    meteo_colonne_choisie();
}

// ─── Dessin ──────────────────────────────────────────────────────────────────────────────

void ecrire(lv_layer_t* layer, const char* txt, uint32_t couleur, int32_t cx, int32_t y, int32_t l) {
    const lv_font_t* f = police();
    if (f == nullptr || hors_decoupe(layer, cx - l / 2 - 2, y - 2, l + 4, f->line_height + 4)) return;
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.font = f;
    d.text = txt;
    d.text_local = 1;
    d.align = LV_TEXT_ALIGN_CENTER;
    d.flag = LV_TEXT_FLAG_EXPAND;
    const auto poser = [&](int32_t dx, int32_t dy) {
        const lv_area_t a = {cx - l / 2 + dx, y + dy, cx - l / 2 + dx + l - 1, y + dy + f->line_height - 1};
        lv_draw_label(layer, &d, &a);
    };
    // Le liseré : LVGL n'en trace pas autour d'une police en image.
    d.color = lv_color_hex(kCielPalette.encre);
    for (const auto& o : {lv_point_t{-2, 0}, lv_point_t{2, 0}, lv_point_t{0, -2}, lv_point_t{0, 2}, lv_point_t{-1, -1},
                          lv_point_t{1, -1}, lv_point_t{-1, 1}, lv_point_t{1, 1}})
        poser(o.x, o.y);
    d.color = lv_color_hex(couleur);
    poser(0, 0);
}

// Sommet d'un épisode de pluie : la seule heure dont la quantité est écrite (peu de chiffres,
// le reste se lit en glissant le doigt).
bool sommet_pluie(const CielScene& c, int k) {
    const float v = c.pluie[k];
    if (v < 0.5f) return false;
    for (int i = k - 1; i >= 0 && c.pluie[i] > 0.0f; i--)
        if (c.pluie[i] >= v) return false;
    for (int i = k + 1; i < c.n && c.pluie[i] > 0.0f; i++)
        if (c.pluie[i] > v) return false;
    return true;
}

// Une température au-dessus (dy négatif) ou au-dessous de la courbe, sans sortir de sa colonne.
void ecrire_repere(lv_layer_t* layer, const Repere& r, uint32_t couleur, int32_t ox, int32_t x0, int32_t x1, int32_t y) {
    if (!r.ecrit) return;
    char t[8], buf[16];
    prevision_degres(t, sizeof(t), r.t);
    snprintf(buf, sizeof(buf), "%s\xC2\xB0", t);
    if (r.x < 0) {
        ecrire(layer, buf, couleur, (x0 + x1) / 2, y, x1 - x0 + 1);
        return;
    }
    const int32_t l = largeur(buf) + 2, demi = l / 2;
    ecrire(layer, buf, couleur, std::clamp<int32_t>(ox + r.x, x0 + demi, std::max(x0 + demi, x1 - demi)), y, l);
}

void dessiner_colonne(lv_layer_t* layer, const Ciel& c, CielVue vue, int k, int32_t ox, int32_t oy) {
    const Colonne& h = c.colonnes[k];
    const bool jours = vue == CielVue::JOURS;
    const int n = c.n;
    const int32_t x0 = ox + gauche(k, n, c.l) + kEcart / 2, x1 = ox + gauche(k + 1, n, c.l) - kEcart / 2 - 1;
    const int32_t cx = (x0 + x1) / 2;
    char buf[24];

    // Le nom, sur la lumière de l'heure ; un jour, sur celle de son milieu de journée.
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_color = lv_color_hex(ciel_couleur_heure(c.scene, jours ? k * DayForecastData::kTranches + 4 : k));
    r.radius = 9;
    const lv_area_t titre = {x0, oy, x1, oy + kHeureH - 1};
    lv_draw_rect(layer, &r, &titre);
    const bool demain = jours ? k > 0 && k == en_cours_vue(s.vues[1]) + 1
                              : k > 0 && c.scene.debut[k - 1] / 1440 == 0 && c.scene.debut[k] / 1440 == 1;
    const char* nom = demain && largeur(tr("Demain")) <= x1 - x0 ? tr("Demain") : h.nom;
    ecrire(layer, nom, kCielPalette.texte, cx, oy + 2, x1 - x0 + 1);
    if (h.vide) return;

    // Les températures, puis la quantité au plus fort de la pluie (par jour : son total).
    const int32_t y0 = oy + kCielY;
    const auto couleur = [&](float t, int creneau) {
        if (!std::isfinite(t)) return kCielPalette.texte;
        return jours ? ciel_couleur_temperature(t) : c.trait.couleur[creneau];
    };
    ecrire_repere(layer, h.haut, couleur(h.haut.t, k), ox, x0, x1, y0 + h.haut.y - kValeurDy);
    ecrire_repere(layer, h.bas, couleur(h.bas.t, k), ox, x0, x1, y0 + h.bas.y + kSousDy);
    buf[0] = '\0';
    if (jours && h.pluvio >= 0.5f) {
        snprintf(buf, sizeof(buf), "%ld mm", lroundf(h.pluvio));
    } else if (!jours && sommet_pluie(c.scene, k)) {
        snprintf(buf, sizeof(buf), h.pluvio < 9.95f ? "%.1fmm" : "%.0fmm", h.pluvio);
        if (largeur(buf) > x1 - x0) snprintf(buf, sizeof(buf), h.pluvio < 9.95f ? "%.1f" : "%.0f", h.pluvio);
    }
    if (buf[0] != '\0') ecrire(layer, buf, kCielPalette.texte, cx, y0 + kHorizon - 29, x1 - x0 + 1);

    // Le vent : une flèche par colonne, sa vitesse une heure sur deux ; la bande porte sa force.
    if (!std::isfinite(h.vent)) return;
    const bool fleche = std::isfinite(h.direction), chiffre = jours || k % 2 == 0 || !fleche;
    const int32_t yv = y0 + kHorizon + kVentH / 2;
    int32_t xf = cx;
    if (chiffre) {
        snprintf(buf, sizeof(buf), jours ? "%ld km/h" : "%ld", lroundf(h.vent));
        const int32_t lt = largeur(buf);
        const int32_t total = lt + (fleche ? 24 : 0);
        xf = cx - total / 2 + 9;
        const lv_font_t* f = police();
        ecrire(layer, buf, kCielPalette.texte, cx + total / 2 - lt / 2, yv - (f != nullptr ? f->line_height / 2 : 12), lt + 2);
    }
    if (fleche) fleche_vent(layer, xf, yv, h.direction, kCielPalette.texte);
}

void dessiner(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t c;
    lv_obj_get_coords(lv_event_get_target_obj(e), &c);
    const int32_t ox = c.x1, oy = c.y1;
    const lv_area_t decoupe = layer->_clip_area;
    const CielVue vue = static_cast<CielVue>(s.montree);
    const Vue& v = s.vues[s.montree];
    const int n = v.vu != nullptr ? v.vu->n : colonnes_prevues(vue);
    const int32_t l = v.vu != nullptr ? v.vu->l : largeur_vue(vue, n);
    const int choisie = choisie_vue(v), cadre = choisie >= 0 ? choisie : en_cours_vue(v);
    for (int k = 0; k < n; k++) {
        const int32_t x0 = gauche(k, n, l) + kEcart / 2, x1 = gauche(k + 1, n, l) - kEcart / 2 - 1;
        if (hors_decoupe(layer, ox + x0 - 3, oy, x1 - x0 + 7, kH)) continue;
        // Une seule image, posée une fois par colonne sous une découpe arrondie.
        const lv_area_t colonne = {ox + x0, oy + kCielY, ox + x1, oy + kCielY + kCielH - 1};
        lv_area_t coupe;
        if (lv_area_intersect(&coupe, &decoupe, &colonne)) {
            if (v.vu != nullptr && !v.vu->colonnes[k].vide) {
                lv_draw_image_dsc_t d;
                lv_draw_image_dsc_init(&d);
                d.src = &v.vu->image;
                d.clip_radius = kArrondi;
                d.image_area = colonne;
                const lv_area_t tout = {ox, oy + kCielY, ox + l - 1, oy + kCielY + kCielH - 1};
                layer->_clip_area = coupe;
                lv_draw_image(layer, &d, &tout);
                layer->_clip_area = decoupe;
            } else {
                // Pas encore peint (style choisi à l'instant), ou un jour sans prévision : un ciel uni.
                lv_draw_rect_dsc_t d;
                lv_draw_rect_dsc_init(&d);
                d.bg_color = lv_color_hex(kCielPalette.jour_gris);
                d.radius = kArrondi;
                lv_draw_rect(layer, &d, &colonne);
            }
        }
        if (v.vu == nullptr) continue;
        dessiner_colonne(layer, *v.vu, vue, k, ox, oy);
        // Le contour de la colonne choisie, sinon de celle du moment.
        if (k == cadre) {
            lv_draw_rect_dsc_t d;
            lv_draw_rect_dsc_init(&d);
            d.bg_opa = LV_OPA_TRANSP;
            d.border_width = 3;
            d.border_color = lv_color_hex(UIColor.ACCENT);
            d.radius = kArrondi;
            const lv_area_t a = {ox + x0 - 2, oy, ox + x1 + 2, oy + kH - 1};
            lv_draw_rect(layer, &d, &a);
        }
    }
}

// ─── Le doigt sur les colonnes ───────────────────────────────────────────────────────────

void invalider_colonne(int k) {
    const Ciel* vu = s.vues[s.montree].vu;
    if (vu == nullptr || k < 0 || k >= vu->n) return;
    lv_area_t c;
    lv_obj_get_coords(s.obj, &c);
    const lv_area_t a = {c.x1 + gauche(k, vu->n, vu->l) - 1, c.y1, c.x1 + gauche(k + 1, vu->n, vu->l) + 1, c.y2};
    lv_obj_invalidate_area(s.obj, &a);
}

void choisir(int k) {  // -1 : retour au moment présent
    Vue& v = s.vues[s.montree];
    const int avant = choisie_vue(v);
    if (k == avant) return;
    invalider_colonne(avant >= 0 ? avant : en_cours_vue(v));
    if (k >= 0) snprintf(v.choisie, sizeof(v.choisie), "%s", v.vu->colonnes[k].nom);
    else v.choisie[0] = '\0';
    v.choisie_rang = k;
    invalider_colonne(k >= 0 ? k : en_cours_vue(v));
    meteo_colonne_choisie();
}

// La page défile sous le doigt : seul un toucher choisit (LVGL n'émet pas CLICKED après un défilement).
bool defile() { return s.montree == static_cast<int>(CielVue::JOURS) && lv_obj_is_scrollable(g_meteo_ui.zone_heures); }

void doigt(lv_event_t* e) {
    lv_indev_t* indev = lv_indev_active();
    const Vue& v = s.vues[s.montree];
    if (indev == nullptr || v.vu == nullptr) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    lv_area_t c;
    lv_obj_get_coords(s.obj, &c);
    const int n = v.vu->n;
    const int k = std::clamp<int>(static_cast<int>((p.x - c.x1) * n / v.vu->l), 0, n - 1);
    const bool change = k != choisie_vue(v);
    const lv_event_code_t code = lv_event_get_code(e);
    if (defile() || code == LV_EVENT_CLICKED) {
        if (code == LV_EVENT_PRESSED) s.appui = p;
        // Un glissé vers le haut ou le bas ne défile pas, mais n'est pas un toucher non plus.
        if (defile() && code == LV_EVENT_CLICKED && !appui_deplace(p.x - s.appui.x, p.y - s.appui.y)) choisir(change ? k : -1);
        return;
    }
    switch (code) {
        case LV_EVENT_PRESSED:
            s.deja = !change;
            s.glisse = false;
            choisir(k);
            break;
        case LV_EVENT_PRESSING:
            s.glisse |= change;
            choisir(k);
            break;
        case LV_EVENT_RELEASED:
            if (s.deja && !s.glisse) choisir(-1);  // retoucher la colonne choisie
            break;
        default:
            break;
    }
}

bool construire() {
    if (s.obj != nullptr) return true;
    if (g_meteo_ui.zone_heures == nullptr) return false;
    s.obj = ui_rectangle(g_meteo_ui.zone_heures, LV_OPA_TRANSP, 0);
    lv_obj_set_scrollable(s.obj, false);
    lv_obj_set_clickable(s.obj, true);
    lv_obj_set_gesture_bubble(s.obj, false);
    lv_obj_add_event_cb(s.obj, dessiner, LV_EVENT_DRAW_MAIN, nullptr);
    for (const lv_event_code_t code : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_CLICKED})
        lv_obj_add_event_cb(s.obj, doigt, code, nullptr);
    return true;
}

}  // namespace

void ciel_page_actualiser(CielVue vue) {
    if (style_meteo() != StyleMeteo::CIEL) {
        timer_arreter();
        ciel_page_cacher();
        ciel_rendre(s.neuf);
        for (Vue& v : s.vues) ciel_rendre(v.vu);
        return;
    }
    if (colonnes_prevues(vue) <= 0) return;
    // Les heures arrivent en trois envois : peindre après le dernier. Une peinture en cours
    // recommence, sur la nouvelle prévision ; l'écran garde le ciel d'avant jusqu'au bout.
    Vue& v = s.vues[static_cast<int>(vue)];
    v.demande = lv_tick_get();
    v.attente = v.vu != nullptr ? kAttenteMs : kAttenteMs / 4;
    v.a_composer = true;
    if (s.timer == nullptr) s.timer = lv_timer_create(tic, 10, nullptr);
}

bool ciel_page_montrer(CielVue vue, int n, int en_cours) {
    if (style_meteo() != StyleMeteo::CIEL || n <= 0) return false;
    const int i = static_cast<int>(vue);
    Vue& v = s.vues[i];
    if (vue == CielVue::JOURS) {
        int premier;
        bool date;
        frise_jours_montres(premier, date);
        char nom[sizeof(v.en_cours)];
        nom_du_jour(nom, sizeof(nom), 0, n, premier, date);
        // Minuit passé sans nouvelle prévision : le premier jour n'est plus le même.
        if (v.vu != nullptr && !v.a_composer && s.neuve != i && std::strcmp(v.vu->colonnes[0].nom, nom) != 0) ciel_page_actualiser(vue);
        snprintf(v.en_cours, sizeof(v.en_cours), "%s", en_cours == 0 ? nom : "");
    } else {
        snprintf(v.en_cours, sizeof(v.en_cours), "%s", en_cours >= 0 ? cal_heures_data[en_cours].heure_texte.c_str() : "");
    }
    // Ni ciel ni peinture prévue : la mémoire a été refusée. « Nuages », et un nouvel essai à
    // la prochaine prévision.
    if ((v.vu == nullptr && !v.a_composer && s.neuve != i) || !construire()) return false;
    s.montree = i;
    ui_poser(s.obj, 0, 0, v.vu != nullptr ? v.vu->l : largeur_vue(vue, n), kH);
    lv_obj_set_gesture_bubble(s.obj, defile());  // défiler jusqu'au bout, puis changer de page
    ui_hidden(s.obj, false);
    lv_obj_invalidate(s.obj);
    return true;
}

void ciel_page_cacher() {
    ciel_page_oublier_choix();
    ui_hidden(s.obj, true);
}

int ciel_page_choisie() {
    if (s.obj == nullptr || lv_obj_is_hidden(s.obj)) return -1;
    const Vue& v = s.vues[s.montree];
    if (v.choisie[0] == '\0') return -1;
    // Dans la prévision du moment, pas dans le ciel montré : il peut être en retard d'une peinture.
    if (static_cast<CielVue>(s.montree) == CielVue::HEURES) {
        for (int k = std::min(heures_montrees() - 1, v.choisie_rang); k >= 0; k--)
            if (cal_heures_data[k].heure_texte == v.choisie) return k;
        return -1;
    }
    int premier;
    bool date;
    char nom[sizeof(v.choisie)];
    const int n = frise_jours_montres(premier, date);
    for (int k = std::min(n - 1, v.choisie_rang); k >= 0; k--) {
        nom_du_jour(nom, sizeof(nom), k, n, premier, date);
        if (std::strcmp(nom, v.choisie) == 0) return k;
    }
    return -1;
}

void ciel_page_oublier_choix() {
    for (Vue& v : s.vues) v.choisie[0] = '\0';
}
