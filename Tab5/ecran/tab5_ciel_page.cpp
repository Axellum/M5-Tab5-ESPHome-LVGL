/**
 * [AI-CONTEXT]
 * @file tab5_ciel_page.cpp
 * @role Style « Ciel dessiné » (ADR-0091), partie LVGL : voir tab5_ciel_page.h.
 * @architecture_constraint Push-only : tout vient de cal_heures_data et de cal_soleil. Le ciel est
 *       peint UNE fois par prévision, par tranches de colonnes d'environ kTrancheMs dans un
 *       lv_timer, dans un bloc à part : l'écran garde le ciel d'avant, textes compris, jusqu'à
 *       l'échange. Ensuite, redessiner la page ne coûte que des copies et des textes.
 * @memory_constraint Un bloc `Ciel` (image RGB565 de la zone : ~0,9 Mo sur le Tab5, 0,6 Mo sur la
 *       7B), PSRAM seulement, rendu dès qu'on quitte ce style ; un second le temps de peindre.
 * @ai_warning Les couleurs du ciel (kCielPalette) sont celles d'une image : les mêmes sous un
 *       thème clair ou sombre, comme les textes posés dessus et leur liseré. Seul le contour de
 *       l'heure choisie suit le thème.
 *       L'objet arrête le geste gauche / droite (LV_OBJ_FLAG_GESTURE_BUBBLE retiré) : ici, le
 *       doigt choisit une heure ; les pages se changent par leurs noms ou depuis la carte du haut.
 */
#include "tab5_ciel_page.h"
#include "tab5_ciel.h"
#include "tab5_custom.h"
#include "tab5_internal.h"
#include "tab5_parse.h"
#include "tab5_geometrie.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>
#include <esp_heap_caps.h>
#include "esphome/core/log.h"
#include "lvgl_private.h"  // lv_image_cache_drop(), lv_area_intersect(), hors de lvgl.h

namespace {

constexpr int32_t kL = kGraphiqueL;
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
constexpr uint32_t kTrancheMs = 6;
constexpr int kTrancheCol = 2;                   // le temps est relu entre deux
constexpr uint32_t kAttenteMs = 400;             // les trois envois de Home Assistant
static_assert(kHorizon <= kCielHauteurMax, "Ciel : zone plus haute que la colonne de travail");

static_assert(kCielHeures <= 16, "Ciel : heures copiées");

// Une heure telle que le ciel la montre : copiée, pour que les textes restent ceux de l'image
// pendant que la prévision suivante arrive.
struct Heure {
    char nom[8];
    float temp, pluvio, vent, direction;
    float y;                       // ordonnée de la courbe au milieu de l'heure
};

// Un ciel complet : ce qu'il montre, puis son image. Un seul bloc de PSRAM, sans destructeur.
struct Ciel {
    CielScene scene;
    CielGeometrie geo;
    CielCourbe trait;
    Heure heures[kCielHeures];
    CielColonne travail;           // la colonne du peintre : 5 Ko, trop pour la pile de la boucle
    float courbe[kL];
    lv_image_dsc_t image;
    uint16_t px[static_cast<size_t>(kL) * kCielH];
};
static_assert(std::is_trivially_destructible_v<Ciel> && alignof(Ciel) <= 8, "Ciel : pris et rendu en octets");

struct Page {
    lv_obj_t* obj = nullptr;
    Ciel* vu = nullptr;            // montré, jamais modifié
    Ciel* neuf = nullptr;          // en cours de peinture ; prend la place de `vu` une fois fini
    lv_timer_t* timer = nullptr;
    uint32_t demande = 0, attente = 0;  // composer à partir de demande + attente
    bool a_composer = false;
    int peint = 0;                 // colonnes de pixels de `neuf` déjà peintes
    uint32_t cumul_ms = 0, pire_ms = 0;
    char en_cours[8] = {};         // nom de l'heure en cours, "" : aucune
    char choisie[8] = {};          // nom de l'heure choisie, "" : aucune
    int choisie_rang = 0;          // son rang dans le ciel montré
    bool glisse = false;           // le doigt a changé d'heure depuis l'appui
    bool deja = false;             // l'heure touchée était déjà choisie à l'appui
};
Page s;

int heures_montrees() {
    constexpr int kMax = kL / 72 < kCielHeures ? static_cast<int>(kL / 72) : kCielHeures;  // kHeuresMontrees
    return std::min(previsions_heures_lisibles(), kMax);
}

int32_t gauche(int k, int n) { return n > 0 ? static_cast<int32_t>(k * kL / n) : 0; }

const lv_font_t* police() { return g_meteo_ui.police != nullptr ? g_meteo_ui.police->get_lv_font() : nullptr; }

void ciel_rendre(Ciel*& c) {
    if (c == nullptr) return;
    lv_image_cache_drop(&c->image);
    heap_caps_free(c);
    c = nullptr;
}

bool ciel_prendre() {
    if (s.neuf != nullptr) return true;
    void* p = heap_caps_calloc(1, sizeof(Ciel), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p == nullptr) {
        ESP_LOGW("tab5.ciel", "Ciel non peint : %u octets de PSRAM refusés", static_cast<unsigned>(sizeof(Ciel)));
        return false;
    }
    s.neuf = static_cast<Ciel*>(p);  // que des nombres : le bloc à zéro est un Ciel valable
    lv_image_dsc_t& d = s.neuf->image;
    d.header.magic = LV_IMAGE_HEADER_MAGIC;
    d.header.cf = LV_COLOR_FORMAT_RGB565;
    d.header.w = kL;
    d.header.h = kCielH;
    d.header.stride = kL * sizeof(uint16_t);
    d.data_size = sizeof(s.neuf->px);
    d.data = reinterpret_cast<const uint8_t*>(s.neuf->px);
    return true;
}

void timer_arreter() {
    if (s.timer != nullptr) lv_timer_delete(s.timer);
    s.timer = nullptr;
    s.a_composer = false;
}

// Rang, parmi `n` heures, de celle qui porte ce nom ; -1 : partie. La fenêtre ne fait qu'avancer :
// jamais après son rang d'avant (au pas de 3 h, le même nom revient le lendemain).
template <typename Nom>
int rang_choisie(int n, Nom nom) {
    if (s.choisie[0] == '\0') return -1;
    for (int k = std::min(n - 1, s.choisie_rang); k >= 0; k--)
        if (std::strcmp(nom(k), s.choisie) == 0) return k;
    return -1;
}
int choisie_vue() {
    return s.vu == nullptr ? -1 : rang_choisie(s.vu->scene.n, [](int k) { return s.vu->heures[k].nom; });
}

// L'heure en cours, cherchée dans le ciel montré : il peut dater d'avant le changement d'heure.
int en_cours_vue() {
    if (s.vu == nullptr || s.en_cours[0] == '\0') return -1;
    for (int k = 0; k < std::min(s.vu->scene.n, 2); k++)
        if (std::strcmp(s.vu->heures[k].nom, s.en_cours) == 0) return k;
    return -1;
}

// Copie des heures, et ordonnées de la courbe des températures, colonne par colonne, entre les
// milieux des heures.
void heures_copier(Ciel& c) {
    const int n = c.scene.n;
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
        Heure& d = c.heures[k];
        snprintf(d.nom, sizeof(d.nom), "%s", h.heure_texte.c_str());
        d.temp = h.temp;
        d.pluvio = h.pluvio;
        d.vent = h.vent;
        d.direction = h.direction;
        d.y = ys[k] / kFin;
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

// Faux : rien à peindre.
bool composer(Ciel& c) {
    if (!ciel_composer(cal_heures_data, heures_montrees(), cal_soleil, c.scene)) return false;
    CielGeometrie& g = c.geo;
    g.largeur = kL;
    g.hauteur = kCielH;
    g.horizon = kHorizon;
    g.echelle = std::fmax(kEchelle, 0.8f);
    constexpr int kCentre[3] = {27, 58, 94}, kEpais[3] = {26, 34, 44};
    for (int e = 0; e < 3; e++) {
        g.centre[e] = static_cast<int>(kCentre[e] * kEchelle);
        g.epaisseur[e] = static_cast<int>(kEpais[e] * kEchelle);
    }
    g.soleil_h = static_cast<int>(84 * kEchelle);
    g.pluie_h = static_cast<int>(60 * kEchelle);
    g.gouttes_y = static_cast<int>(122 * kEchelle);
    g.gouttes_h = static_cast<int>(18 * kEchelle);
    heures_copier(c);
    return true;
}

// Home Assistant renvoie souvent la même prévision : octet par octet la même, rien à repeindre.
// (Une différence de remplissage entre deux champs ne coûterait qu'une peinture de trop.)
bool meme_ciel(const Ciel& a, const Ciel& b) {
    return std::memcmp(&a.scene, &b.scene, sizeof(a.scene)) == 0 && std::memcmp(a.heures, b.heures, sizeof(a.heures)) == 0;
}

void tic(lv_timer_t*) {
    if (s.a_composer) {
        if (lv_tick_elaps(s.demande) < s.attente) return;
        s.a_composer = false;
        s.peint = 0;
        s.cumul_ms = s.pire_ms = 0;
        if (!ciel_prendre() && s.vu != nullptr) {
            // Pas de place pour deux : plutôt un ciel uni le temps de peindre qu'un ciel périmé.
            ciel_rendre(s.vu);
            if (s.obj != nullptr) lv_obj_invalidate(s.obj);
            ciel_prendre();
        }
        if (s.neuf == nullptr) {  // « Nuages » ; nouvel essai à la prochaine prévision
            timer_arreter();
            meteo_donnees_changees();
            return;
        }
        if (!composer(*s.neuf) || (s.vu != nullptr && meme_ciel(*s.vu, *s.neuf))) {
            ciel_rendre(s.neuf);
            timer_arreter();
            if (s.vu == nullptr) meteo_donnees_changees();  // heures illisibles : « Nuages »
            return;
        }
        return;  // la peinture commence au tour suivant
    }
    const uint32_t debut = lv_tick_get();
    while (s.peint < kL && lv_tick_elaps(debut) < kTrancheMs) {
        const int fin = std::min<int>(s.peint + kTrancheCol, kL);
        ciel_peindre(s.neuf->scene, s.neuf->geo, s.neuf->trait, s.neuf->travail, s.neuf->px, kL, s.peint, fin);
        s.peint = fin;
    }
    const uint32_t duree = lv_tick_elaps(debut);
    s.cumul_ms += duree;
    s.pire_ms = std::max(s.pire_ms, duree);
    if (s.peint < kL) return;
    timer_arreter();
    ESP_LOGI("tab5.ciel", "Ciel peint en %u ms, tranche la plus longue %u ms", static_cast<unsigned>(s.cumul_ms),
             static_cast<unsigned>(s.pire_ms));
    std::swap(s.vu, s.neuf);
    ciel_rendre(s.neuf);
    const int r = choisie_vue();
    if (r >= 0) s.choisie_rang = r;
    else s.choisie[0] = '\0';
    if (s.obj == nullptr || lv_obj_is_hidden(s.obj)) return;
    lv_obj_invalidate(s.obj);
    meteo_heure_choisie();
}

// ─── Dessin ──────────────────────────────────────────────────────────────────────────────

void ecrire(lv_layer_t* layer, const char* txt, uint32_t couleur, int32_t cx, int32_t y, int32_t l) {
    const lv_font_t* f = police();
    if (f == nullptr || ciel_hors_decoupe(layer, cx - l / 2 - 2, y - 2, l + 4, f->line_height + 4)) return;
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

int32_t largeur(const char* txt) {
    const lv_font_t* f = police();
    if (f == nullptr) return 0;
    lv_point_t p;
    lv_text_get_size(&p, txt, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return p.x;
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

void dessiner_heure(lv_layer_t* layer, const Ciel& c, int k, int32_t ox, int32_t oy) {
    const Heure& h = c.heures[k];
    const int n = c.scene.n;
    const int32_t x0 = ox + gauche(k, n) + kEcart / 2, x1 = ox + gauche(k + 1, n) - kEcart / 2 - 1;
    const int32_t cx = (x0 + x1) / 2;
    char buf[24];

    // Le nom de l'heure, sur la lumière de cette heure.
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_color = lv_color_hex(ciel_couleur_heure(c.scene, k));
    r.radius = 9;
    const lv_area_t titre = {x0, oy, x1, oy + kHeureH - 1};
    lv_draw_rect(layer, &r, &titre);
    const bool demain = k > 0 && c.scene.debut[k - 1] / 1440 == 0 && c.scene.debut[k] / 1440 == 1;
    const char* nom = demain && largeur(tr("Demain")) <= x1 - x0 ? tr("Demain") : h.nom;
    ecrire(layer, nom, kCielPalette.texte, cx, oy + 2, x1 - x0 + 1);

    // La température, une heure sur deux ; la quantité au plus fort de la pluie.
    const int32_t y0 = oy + kCielY;
    if (k % 2 == 0) {
        char t[8];
        prevision_degres(t, sizeof(t), h.temp);
        snprintf(buf, sizeof(buf), "%s\xC2\xB0", t);
        ecrire(layer, buf, std::isfinite(h.temp) ? c.trait.couleur[k] : kCielPalette.texte, cx,
               y0 + static_cast<int32_t>(h.y) - kValeurDy, x1 - x0 + 1);
    }
    if (sommet_pluie(c.scene, k)) {
        snprintf(buf, sizeof(buf), h.pluvio < 9.95f ? "%.1fmm" : "%.0fmm", h.pluvio);
        if (largeur(buf) > x1 - x0) snprintf(buf, sizeof(buf), h.pluvio < 9.95f ? "%.1f" : "%.0f", h.pluvio);
        ecrire(layer, buf, kCielPalette.texte, cx, y0 + kHorizon - 29, x1 - x0 + 1);
    }

    // Le vent : une flèche par heure, sa vitesse une heure sur deux ; la bande porte sa force.
    if (!std::isfinite(h.vent)) return;
    const bool fleche = std::isfinite(h.direction), chiffre = k % 2 == 0 || !fleche;
    const int32_t yv = y0 + kHorizon + kVentH / 2;
    int32_t xf = cx;
    if (chiffre) {
        snprintf(buf, sizeof(buf), "%ld", lroundf(h.vent));
        const int32_t lt = largeur(buf);
        const int32_t total = lt + (fleche ? 24 : 0);
        xf = cx - total / 2 + 9;
        const lv_font_t* f = police();
        ecrire(layer, buf, kCielPalette.texte, cx + total / 2 - lt / 2, yv - (f != nullptr ? f->line_height / 2 : 12), lt + 2);
    }
    if (fleche) fleche_vent_dessiner(layer, xf, yv, h.direction, kCielPalette.texte);
}

void dessiner(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t c;
    lv_obj_get_coords(lv_event_get_target_obj(e), &c);
    const int32_t ox = c.x1, oy = c.y1;
    const lv_area_t decoupe = layer->_clip_area;
    const int n = s.vu != nullptr ? s.vu->scene.n : heures_montrees();
    const int choisie = choisie_vue(), cadre = choisie >= 0 ? choisie : en_cours_vue();
    for (int k = 0; k < n; k++) {
        const int32_t x0 = gauche(k, n) + kEcart / 2, x1 = gauche(k + 1, n) - kEcart / 2 - 1;
        if (ciel_hors_decoupe(layer, ox + x0 - 3, oy, x1 - x0 + 7, kH)) continue;
        // Une seule image, posée une fois par colonne sous une découpe arrondie.
        const lv_area_t colonne = {ox + x0, oy + kCielY, ox + x1, oy + kCielY + kCielH - 1};
        lv_area_t vue;
        if (lv_area_intersect(&vue, &decoupe, &colonne)) {
            if (s.vu != nullptr) {
                lv_draw_image_dsc_t d;
                lv_draw_image_dsc_init(&d);
                d.src = &s.vu->image;
                d.clip_radius = kArrondi;
                d.image_area = colonne;
                const lv_area_t tout = {ox, oy + kCielY, ox + kL - 1, oy + kCielY + kCielH - 1};
                layer->_clip_area = vue;
                lv_draw_image(layer, &d, &tout);
                layer->_clip_area = decoupe;
            } else {
                // Pas encore peint (style choisi à l'instant) : un ciel uni.
                lv_draw_rect_dsc_t d;
                lv_draw_rect_dsc_init(&d);
                d.bg_color = lv_color_hex(kCielPalette.jour_gris);
                d.radius = kArrondi;
                lv_draw_rect(layer, &d, &colonne);
            }
        }
        if (s.vu == nullptr) continue;
        dessiner_heure(layer, *s.vu, k, ox, oy);
        // Le contour de l'heure choisie, sinon de l'heure en cours.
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

// ─── Le doigt sur les heures ─────────────────────────────────────────────────────────────

void invalider_heure(int k) {
    if (s.vu == nullptr || k < 0 || k >= s.vu->scene.n) return;
    const int n = s.vu->scene.n;
    lv_area_t c;
    lv_obj_get_coords(s.obj, &c);
    const lv_area_t a = {c.x1 + gauche(k, n) - 1, c.y1, c.x1 + gauche(k + 1, n) + 1, c.y2};
    lv_obj_invalidate_area(s.obj, &a);
}

void choisir(int k) {  // -1 : retour à « Maintenant »
    const int avant = choisie_vue();
    if (k == avant) return;
    invalider_heure(avant >= 0 ? avant : en_cours_vue());
    if (k >= 0) snprintf(s.choisie, sizeof(s.choisie), "%s", s.vu->heures[k].nom);
    else s.choisie[0] = '\0';
    s.choisie_rang = k;
    invalider_heure(k >= 0 ? k : en_cours_vue());
    meteo_heure_choisie();
}

void doigt(lv_event_t* e) {
    lv_indev_t* indev = lv_indev_active();
    if (indev == nullptr || s.vu == nullptr) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    lv_area_t c;
    lv_obj_get_coords(s.obj, &c);
    const int n = s.vu->scene.n;
    const int k = std::clamp<int>(static_cast<int>((p.x - c.x1) * n / kL), 0, n - 1);
    const bool change = k != choisie_vue();
    switch (lv_event_get_code(e)) {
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
            if (s.deja && !s.glisse) choisir(-1);  // retoucher l'heure choisie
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
    for (const lv_event_code_t code : {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED})
        lv_obj_add_event_cb(s.obj, doigt, code, nullptr);
    ui_poser(s.obj, 0, 0, kL, kH);
    return true;
}

}  // namespace

void ciel_page_actualiser() {
    if (style_meteo() != StyleMeteo::CIEL) {
        timer_arreter();
        ciel_page_cacher();
        ciel_rendre(s.neuf);
        ciel_rendre(s.vu);
        return;
    }
    if (heures_montrees() <= 0) return;
    // Les heures arrivent en trois envois : peindre après le dernier. Une peinture en cours
    // recommence, sur les nouvelles heures ; l'écran garde le ciel d'avant jusqu'au bout.
    s.demande = lv_tick_get();
    s.attente = s.vu != nullptr ? kAttenteMs : kAttenteMs / 4;
    s.a_composer = true;
    if (s.timer == nullptr) s.timer = lv_timer_create(tic, 10, nullptr);
}

bool ciel_page_montrer(int n, int en_cours) {
    if (style_meteo() != StyleMeteo::CIEL || n <= 0) return false;
    // Ni ciel ni peinture en cours : la mémoire a été refusée. « Nuages », et un nouvel essai à
    // la prochaine prévision.
    if ((s.vu == nullptr && s.timer == nullptr) || !construire()) return false;
    snprintf(s.en_cours, sizeof(s.en_cours), "%s", en_cours >= 0 ? cal_heures_data[en_cours].heure_texte.c_str() : "");
    ui_hidden(s.obj, false);
    lv_obj_invalidate(s.obj);
    return true;
}

void ciel_page_cacher() {
    ciel_page_oublier_heure();
    ui_hidden(s.obj, true);
}

int ciel_page_heure() {
    if (s.obj == nullptr || lv_obj_is_hidden(s.obj)) return -1;
    return rang_choisie(heures_montrees(), [](int k) { return cal_heures_data[k].heure_texte.c_str(); });
}

void ciel_page_oublier_heure() { s.choisie[0] = '\0'; }
