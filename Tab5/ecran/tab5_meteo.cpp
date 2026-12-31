/**
 * [AI-CONTEXT]
 * @file tab5_meteo.cpp
 * @role Popup « Météo » (ADR-0043, 09/10/2026, demande d'Axel : « une météo graphique
 *       beaucoup plus visuelle, belle, claire et pratique, en plusieurs parties »). Trois
 *       pages, changées comme celles des Réglages (noms en bas, geste gauche / droite,
 *       instantané) :
 *         - « Aujourd'hui » : carte « Maintenant » (icône, température, condition, minimum
 *           et maximum du jour, pluie prévue sur les heures montrées), puis les heures qui
 *           viennent (cal_heures_data, 15 au plus) : heures, icônes, courbe lissée des
 *           températures (points et valeurs à la couleur de la température), barres de
 *           pluie en mm ; l'heure en cours sur une colonne teintée, « Demain » au passage
 *           de minuit ;
 *         - « N jours » : la même carte et les mêmes frises, une colonne par jour à partir
 *           d'aujourd'hui (cal_jours_data) : nom, icône, courbe unique des températures heure
 *           par heure (tab5_frise_jours.h, comme les cartes des jours de l'accueil), la plus
 *           haute et la plus basse à leur heure, pluie du jour ; la carte du haut montre
 *           aujourd'hui. Au-delà de sept jours, la zone défile de côté (zone_defiler). Mêmes objets que les heures (meteo_page_jour) : une seule des deux
 *           pages est peinte à la fois ;
 *         - « Détails » : la pluie dans l'heure (les 9 barres de la carte centrale, à
 *           l'échelle du temps : 5 min puis 10 min, et sa phrase) ; humidité, indice UV,
 *           probabilités de gel et de neige ;
 *         - « Normale » (ADR-0087) : aujourd'hui face aux normales du mois, dessinée par
 *           tab5_meteo_normale.cpp ; seulement avec des normales reçues (tab5_maj_normale) :
 *           sans elles, ni page ni onglet, et le geste tourne sur les trois autres.
 *       Style « Nuages » (ADR-0088) : la page « Aujourd'hui » pose en plus le tracé commun de
 *       tab5_style_meteo.cpp (bandes des nuages, voile de pluie, lumière, vent).
 *       Style « Ciel dessiné » (ADR-0091) : tab5_ciel_page.cpp couvre la zone des heures ; le
 *       doigt y choisit une heure, la carte du haut la détaille (peindre_heure_choisie).
 *       Ouvert par « Aller à l'écran → Météo », un geste de l'accueil (code « meteo »,
 *       ADR-0039) ou un appui long sur une tuile de prévision, hors de son appareil
 *       (forecast_hour_card.yaml, forecast_day_body.yaml).
 * @architecture_constraint Push-only (ADR-0001) et contrat inchangé : rien n'est demandé à
 *       HA, le popup lit ce que les tuiles et la carte centrale ont reçu (cal_heures_data,
 *       cal_jours_data, pluie_barre_niveau(), pluie_phrase_lue()) et garde la météo
 *       actuelle et les probabilités (paramètres de tab5_maj_meteo_actuelle et
 *       tab5_maj_probabilites, réservés jusque-là). Repeint à l'ouverture, au changement
 *       de page, à chaque poussée tant qu'il est affiché (meteo_donnees_changees) et au
 *       changement de thème. Widgets des tracés créés UNE fois, à la première ouverture ;
 *       écritures comparées d'abord (ui_text, ui_hidden, ui_poser…). Aucune couleur en
 *       dur : UIColor (ADR-0029).
 * @ai_warning lv_line_set_points() ne COPIE PAS le tableau de points : il vit ici, au
 *       niveau du fichier (s_courbe_pts, s_niveaux_pts), jamais dans une variable locale.
 *       LVGL 9.5 ne trace de pointillés que sur les lignes horizontales ou verticales
 *       (lv_draw_sw_line.c) : les niveaux de pluie, horizontaux, en ont ; la courbe non.
 * @ai_instruction Un texte affiché passe par tr() (Tab5/lang/*.yaml, gen_i18n.py). Une
 *       page de plus : sa valeur dans MeteoPage (avant METEO_NB_PAGES), son conteneur et son
 *       nom (pages_onglet.yaml) dans meteo_popup.yaml,
 *       leurs lignes dans tab5_meteo_ouvrir (tab5-meteo.yaml) et son cas dans peindre().
 *       Une page qui n'existe que si HA a poussé sa donnée (la Normale) : la dernière, et
 *       nombre_pages() / meteo_afficher_page() la sautent sans elle.
 */
#include "tab5_internal.h"
#include "tab5_parse.h"
#include "tab5_ciel_page.h"
#include "tab5_frise_jours.h"
#include "tab5_geometrie.h"
#include "lvgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <esp_attr.h>

MeteoUI g_meteo_ui;

namespace {

// ─── Données gardées : météo actuelle et probabilités (le reste est lu où il est) ──────

struct Actuelle {
    char condition[24] = {};
    float temperature = NAN;
    float humidite = NAN;
};
Actuelle s_actuelle;

struct Probabilites {
    float uv = NAN, gel = NAN, neige = NAN;
};
Probabilites s_probas;

// Page affichée (MeteoPage) : posée par meteo_afficher_page(), jamais ailleurs.
int s_page = METEO_PAGE_JOUR;

// État météo de HA → texte affiché (traduit à l'affichage). Un état absent : rien.
struct NomCondition {
    const char* cond;
    const char* texte;
};
constexpr NomCondition kConditions[] = {
    {"clear-night", tr_noop("Nuit claire")},
    {"cloudy", tr_noop("Nuageux")},
    {"exceptional", tr_noop("Temps exceptionnel")},
    {"fog", tr_noop("Brouillard")},
    {"hail", tr_noop("Grêle")},
    {"lightning", tr_noop("Orage")},
    {"thunder", tr_noop("Orage")},
    {"lightning-rainy", tr_noop("Orage et pluie")},
    {"partlycloudy", tr_noop("Éclaircies")},
    {"partlycloudy-night", tr_noop("Éclaircies")},
    {"partlycloudy_night", tr_noop("Éclaircies")},
    {"pouring", tr_noop("Fortes pluies")},
    {"rainy", tr_noop("Pluie")},
    {"snowy", tr_noop("Neige")},
    {"snowy-rainy", tr_noop("Pluie et neige")},
    {"sunny", tr_noop("Ensoleillé")},
    {"Clear", tr_noop("Ensoleillé")},
    {"windy", tr_noop("Venteux")},
    {"windy-variant", tr_noop("Venteux")},
};

const char* texte_condition(const char* cond) {
    for (const NomCondition& c : kConditions)
        if (std::strcmp(cond, c.cond) == 0) return tr(c.texte);
    return "";
}

// Hauteur d'une ligne de la police d'un libellé : « … » (LV_LABEL_LONG_MODE_DOTS) ne
// se pose qu'à hauteur fixe ; sans elle, le libellé passe à la ligne.
int32_t hauteur_ligne(lv_obj_t* o) {
    const lv_font_t* f = lv_obj_get_style_text_font(o, LV_PART_MAIN);
    return f != nullptr ? lv_font_get_line_height(f) : LV_SIZE_CONTENT;
}

// Les libellés du YAML coupés par « … » (long_mode: DOT) : une ligne de haut.
void une_ligne(lv_obj_t* o) {
    if (o == nullptr) return;
    lv_obj_set_height(o, hauteur_ligne(o));
    lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_DOTS);
}

bool visible() {
    const MeteoUI& u = g_meteo_ui;
    return u.popup != nullptr && !lv_obj_is_hidden(u.popup);
}

// « 18° », « -3° » (arrondi : jamais « -0° ») ; « --° » sans valeur.
void degres(char* out, size_t n, float t) {
    if (!std::isfinite(t)) snprintf(out, n, "--\xC2\xB0");
    else snprintf(out, n, "%ld\xC2\xB0", lroundf(t));
}

// Pluie en mm comme les tuiles horaires (refresh_hourly_forecast) : une décimale sous
// 10 mm, aucune au-delà.
void millimetres(char* out, size_t n, float mm) {
    snprintf(out, n, mm < 9.95f ? "%.1fmm" : "%.0fmm", mm);
}

// Le texte tient-il dans `largeur` avec la police de `l` ? Les colonnes des heures sont plus
// étroites sur une carte plus petite (61 px sur la 7B, 77 sur le Tab5 : lot 4 du portage) et
// roboto_22 ne rétrécit pas : « 4.6mm » (70 px) perd son unité, « Demain » (75 px) laisse
// l'heure. Sur le Tab5, tout tient : rien ne change.
bool tient(lv_obj_t* l, const char* t, int32_t largeur) {
    lv_point_t sz;
    lv_text_get_size(&sz, t, lv_obj_get_style_text_font(l, LV_PART_MAIN), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return sz.x <= largeur;
}

}  // namespace

// Couleur d'une pluie horaire (mm) : les rôles de la pluie dans l'heure. Partagée avec la
// zone à gauche de l'horloge (ADR-0051, tab5_internal.h).
uint32_t couleur_pluie_mm(float mm, const Palette& p) {
    if (mm < 1.0f) return p.RAIN_LIGHT;
    if (mm < 4.0f) return p.RAIN_MODERATE;
    if (mm < 8.0f) return p.RAIN_HEAVY;
    return p.RAIN_EXTREME;
}

namespace {

// Couleur d'un niveau de pluie dans l'heure (1 faible à 4 très forte).
uint32_t couleur_niveau(int niveau) {
    switch (niveau) {
        case 1: return UIColor.RAIN_LIGHT;
        case 2: return UIColor.RAIN_MODERATE;
        case 3: return UIColor.RAIN_HEAVY;
        case 4: return UIColor.RAIN_EXTREME;
        default: return UIColor.TEXT_PRIMARY;
    }
}

// Heure locale (tab5_time_source) ; faux tant que l'horloge n'est pas réglée.
bool heure_locale(struct tm& out) {
    const time_t now = tab5_time_source(nullptr);
    if (!tab5_heure_valide(now)) return false;
    localtime_r(&now, &out);
    return true;
}

// ─── Construction : briques ──────────────────────────────────────────────────────────────

// Un texte non cliquable, masqué : police, largeur fixe (texte coupé, jamais sur deux
// lignes) et alignement.
lv_obj_t* texte(lv_obj_t* parent, esphome::font::Font* police, int32_t largeur, lv_text_align_t align) {
    lv_obj_t* l = lv_label_create(parent);
    if (police != nullptr) esphome::lvgl::lv_obj_set_style_text_font(l, police, LV_PART_MAIN);
    lv_label_set_text(l, "");
    lv_obj_set_width(l, largeur);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_align(l, align, LV_PART_MAIN);
    lv_obj_set_clickable(l, false);
    lv_obj_set_hidden(l, true);
    return l;
}

// Icône à deux calques (update_meteo_icon) dans sa boîte : le calque 1 passe devant le 2
// (lv_obj_move_to_index), d'où une boîte par icône.
struct Icone {
    lv_obj_t* boite = nullptr;
    lv_obj_t* l1 = nullptr;
    lv_obj_t* l2 = nullptr;
    char cond[24] = {};   // condition peinte ("" : à repeindre)
};

void icone_creer(Icone& i, lv_obj_t* parent, int32_t w, int32_t h) {
    i.boite = lv_obj_create(parent);
    lv_obj_remove_style_all(i.boite);
    lv_obj_set_size(i.boite, w, h);
    lv_obj_set_clickable(i.boite, false);
    lv_obj_set_scrollable(i.boite, false);
    lv_obj_set_hidden(i.boite, true);
    for (lv_obj_t** l : {&i.l2, &i.l1}) {
        *l = lv_label_create(i.boite);
        lv_label_set_text(*l, "");
        lv_obj_align(*l, LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_hidden(*l, true);
    }
}

// Pose l'icône d'une condition, seulement si elle change (update_meteo_icon écrit tout,
// sans comparer) ; polices de 48 et 32 px (40 % de celles des tuiles).
void icone_peindre(Icone& i, const std::string& cond) {
    if (i.l1 == nullptr) return;
    if (std::strncmp(i.cond, cond.c_str(), sizeof(i.cond) - 1) == 0 && i.cond[0] != '\0') return;
    snprintf(i.cond, sizeof(i.cond), "%s", cond.c_str());
    update_meteo_icon(i.l1, i.l2, cond, g_meteo_ui.icone_m, g_meteo_ui.icone_m_petite, 40);
}

// ─── Page « Aujourd'hui » : les heures (meteo_zone_heures, kGraphiqueL × kZoneHeuresH) ──
// Sur le Tab5 : 360 px de haut. Sur une autre carte (lot 4 du portage, 1024×600), la carte
// « Maintenant » et le haut de la zone sont ramenés à la page (hauteur_page), la carte sans
// descendre sous son icône (kMeteoHautH) ; la zone prend le reste, comme son YAML
// (tests/test_meteo_popup.py). Les icônes ont une police
// fixe (48 px) : l'heure, l'icône et le sommet de la courbe restent en place, le bas
// (pluie, puis le bas de la courbe) suit le bas de la zone.

constexpr int kHeuresMax = 15;                  // cal_heures_data
// Heures montrées : autant que la zone en tient à 72 px la colonne au moins (« 08:00 » fait
// 57 px en roboto_22, qui ne rétrécit pas) : 15 sur le Tab5 (77 px), 12 sur la 7B (75 px ;
// à 15, 61 px, les heures se touchaient, rendu du 18/10/2026).
constexpr int32_t kHeureColonneMin = 72;
constexpr int kHeuresMontrees =
    kGraphiqueL / kHeureColonneMin < kHeuresMax ? static_cast<int>(kGraphiqueL / kHeureColonneMin) : kHeuresMax;
constexpr int kLisse = 8;                       // points de courbe par heure
constexpr int32_t kHeureY = 0;                  // heures (roboto_22)
constexpr int32_t kIconeY = 30;                 // icônes, boîtes de 72 × 56
constexpr int32_t kIconeL = 72;
constexpr int32_t kIconeH = 56;
constexpr int32_t kCourbeHaut = 132;            // y des points : du plus chaud…
constexpr int32_t kZoneHeuresH = kPageH - kMeteoHautH - 16 - hauteur_page(14) - 14;
// Sous le pied des barres : la quantité (22 px), puis du vide, que la zone basse de la 7B (279 px)
// rend à la courbe.
constexpr int32_t kPluieMarge = kZoneHeuresH < 300 ? 44 : 54;
constexpr int32_t kPluieBase = kZoneHeuresH - kPluieMarge;  // pied des barres de pluie (306)
constexpr int32_t kPluieH = hauteur_page(70);      // barre de la plus forte pluie
constexpr int32_t kPluieTexteY = kPluieBase + 6;    // 312
constexpr int32_t kCourbeBas = kPluieBase - kPluieH - hauteur_page(20);  // … au plus froid (227)
static_assert(kCourbeBas - kCourbeHaut >= 36, "Classique : la courbe des heures est trop plate");
constexpr int32_t kValeurDy = 36;               // valeur au-dessus de son point
constexpr int32_t kPoint = 12;
constexpr float kPluieEchelleMin = 2.0f;        // mm : une bruine reste une petite barre
// Style « Nuages » (ADR-0088) : trois bandes sous les icônes, le vent sous la pluie. La
// place vient de la courbe ; sur la 7B (zone de 279 px), bandes serrées et pas de rafale.
constexpr bool kNuagesRafale = kZoneHeuresH >= 350;
constexpr int32_t kNuagesBandeY = 91;
constexpr int32_t kNuagesBandeH = kNuagesRafale ? 8 : 5;
constexpr int32_t kNuagesBandePas = kNuagesRafale ? 13 : 8;
constexpr int32_t kNuagesCourbeHaut = kNuagesBandeY + 3 * kNuagesBandePas + kValeurDy;
constexpr int32_t kNuagesLigne = 24;            // une ligne de vent (roboto_22)
constexpr int32_t kNuagesPluieH = hauteur_page(kNuagesRafale ? 50 : 42);
// Bas de la zone de pluie, puis de la courbe, en « Nuages ».
constexpr int32_t nuages_base(bool vents) {
    return kPluieBase - (vents ? (kNuagesRafale ? 2 : 1) * kNuagesLigne - 14 : 0);
}
constexpr int32_t nuages_bas(bool vents) { return nuages_base(vents) - kNuagesPluieH - hauteur_page(20); }
static_assert(nuages_bas(true) - kNuagesCourbeHaut >= 30, "Nuages : la courbe n'a plus de place");

// Ordonnées du style, communes aux heures et aux jours : « Classique » garde les cotes d'avant ;
// « Nuages » prend la place des bandes et du vent seulement si Home Assistant les a envoyés.
struct Cotes {
    int32_t haut, bas;     // courbe
    int32_t base;          // pied de la pluie
    int32_t texte_y;       // sa quantité, dessous
};
constexpr Cotes cotes(bool nuages, bool bandes, bool vents) {
    return {bandes ? kNuagesCourbeHaut : kCourbeHaut, nuages ? nuages_bas(vents) : kCourbeBas, nuages_base(vents),
            vents ? nuages_base(vents) + 2 : kPluieTexteY};
}

struct Heures {
    lv_obj_t* colonne = nullptr;                // l'heure en cours, teintée
    lv_obj_t* minuit = nullptr;                 // trait au passage de minuit
    lv_obj_t* base = nullptr;                   // pied des barres de pluie
    lv_obj_t* courbe = nullptr;
    lv_obj_t* vide = nullptr;
    lv_obj_t* heure[kHeuresMax] = {};
    Icone icone[kHeuresMax];
    lv_obj_t* barre[kHeuresMax] = {};
    lv_obj_t* pluie[kHeuresMax] = {};
    lv_obj_t* point[kHeuresMax] = {};
    lv_obj_t* valeur[kHeuresMax] = {};
    lv_obj_t* vent[kHeuresMax] = {};            // « Nuages » seulement
    lv_obj_t* rafale[kHeuresMax] = {};
};
Heures s_h;
EXT_RAM_BSS_ATTR TraceHeures s_trace;           // « Nuages » : bandes, pluie, lumière, flèches
lv_point_precise_t s_courbe_pts[(kHeuresMax - 1) * kLisse + 1];

}  // namespace

// Créneaux lisibles, dans l'ordre depuis le premier : heure « HH:MM » et condition connue
// (HA pousse « 00:00 » / « unknown » pour un créneau qu'il n'a pas). Partagé avec la zone à
// gauche de l'horloge (ADR-0051, tab5_internal.h).
int previsions_heures_lisibles() {
    int n = 0;
    while (n < kHeuresMax && hhmm_minutes(cal_heures_data[n].heure_texte) >= 0 &&
           !cal_heures_data[n].condition.empty() && cal_heures_data[n].condition != "unknown")
        n++;
    return n;
}

namespace {

// Seulement vers ce qui reste à voir : une zone qui a de quoi défiler prend le doigt même au bout
// (lv_indev_scroll.c, find_scroll_obj), et le geste n'y changerait plus de page.
void zone_sens(lv_obj_t* z) {
    const bool avant = lv_obj_get_scroll_left(z) > 0, apres = lv_obj_get_scroll_right(z) > 0;
    lv_obj_set_scroll_dir(z, avant && apres ? LV_DIR_HOR : (avant ? LV_DIR_LEFT : LV_DIR_RIGHT));
}

void construire_heures() {
    lv_obj_t* z = g_meteo_ui.zone_heures;
    if (z == nullptr || s_h.courbe != nullptr) return;
    // La page des jours défile (zone_defiler), sans rebond.
    lv_obj_add_event_cb(z, [](lv_event_t* e) { zone_sens(lv_event_get_target_obj(e)); }, LV_EVENT_SCROLL, nullptr);
    lv_obj_set_scrollbar_mode(z, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_elastic(z, false);
    esphome::font::Font* p = g_meteo_ui.police;
    // Ordre de création = ordre de dessin.
    s_h.colonne = ui_rectangle(z, LV_OPA_10, 14);
    s_h.minuit = ui_rectangle(z, LV_OPA_40, 0);
    s_h.base = ui_rectangle(z, LV_OPA_40, 0);
    for (int k = 0; k < kHeuresMax; k++) s_h.barre[k] = ui_rectangle(z, LV_OPA_COVER, 4);
    s_h.courbe = ui_ligne(z, 4);
    for (int k = 0; k < kHeuresMax; k++) {
        s_h.point[k] = ui_rectangle(z, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        s_h.heure[k] = texte(z, p, 80, LV_TEXT_ALIGN_CENTER);
        icone_creer(s_h.icone[k], z, kIconeL, kIconeH);
        s_h.valeur[k] = texte(z, p, 80, LV_TEXT_ALIGN_CENTER);
        s_h.pluie[k] = texte(z, p, 80, LV_TEXT_ALIGN_CENTER);
    }
    s_h.vide = texte(z, g_meteo_ui.police_grasse, kGraphiqueL, LV_TEXT_ALIGN_CENTER);
    lv_obj_align(s_h.vide, LV_ALIGN_CENTER, 0, 0);
}

// Au premier « Nuages » seulement : le tracé, glissé sous la courbe, et les textes du vent.
void construire_nuages() {
    if (s_trace.obj != nullptr) return;
    lv_obj_t* z = g_meteo_ui.zone_heures;
    trace_creer(s_trace, z, 0, 0, kGraphiqueL, kZoneHeuresH);
    if (s_trace.obj == nullptr) return;
    lv_obj_move_to_index(s_trace.obj, lv_obj_get_index(s_h.courbe));
    for (int k = 0; k < kHeuresMax; k++) {
        s_h.vent[k] = texte(z, g_meteo_ui.police, 80, LV_TEXT_ALIGN_LEFT);
        s_h.rafale[k] = texte(z, g_meteo_ui.police, 80, LV_TEXT_ALIGN_CENTER);
    }
}

void cacher_heures(int depuis) {
    for (int k = depuis; k < kHeuresMax; k++) {
        ui_hidden(s_h.heure[k], true);
        ui_hidden(s_h.icone[k].boite, true);
        ui_hidden(s_h.barre[k], true);
        ui_hidden(s_h.pluie[k], true);
        ui_hidden(s_h.point[k], true);
        ui_hidden(s_h.valeur[k], true);
        ui_hidden(s_h.vent[k], true);
        ui_hidden(s_h.rafale[k], true);
    }
}

// Tout ce qui est aux heures ou aux jours dans la zone.
void cacher_traces() {
    for (lv_obj_t* o : {s_h.colonne, s_h.minuit, s_h.base, s_h.courbe, s_trace.obj}) ui_hidden(o, true);
    cacher_heures(0);
}

void peindre_attente(bool vide) {
    ui_hidden(s_h.vide, !vide);
    if (!vide) return;
    ui_text(s_h.vide, tr("En attente de Home Assistant"));
    ui_text_color(s_h.vide, UIColor.TEXT_DIM);
}

struct Vent {
    float vitesse, rafale, direction;
};

// Vent et rafale d'une colonne (« Nuages ») : flèche et valeur, puis « raf. 41 » dessous.
// `fleche_x` : abscisse de la flèche, dessinée par le tracé ; 0 sans direction.
void peindre_vent(int k, const Vent& d, int32_t& fleche_x, int32_t cx, int32_t lib, int32_t y,
                  const char* format = "%ld") {
    fleche_x = 0;
    ui_hidden(s_h.vent[k], !std::isfinite(d.vitesse));
    ui_hidden(s_h.rafale[k], !kNuagesRafale || !std::isfinite(d.vitesse) || !std::isfinite(d.rafale));
    if (!std::isfinite(d.vitesse)) return;
    const uint32_t couleur = couleur_vent(d.vitesse);
    char buf[24];
    snprintf(buf, sizeof(buf), format, lroundf(d.vitesse));
    ui_text(s_h.vent[k], buf);
    ui_text_color(s_h.vent[k], couleur);
    const int32_t l = ui_largeur_texte(s_h.vent[k], buf);
    const bool fleche = std::isfinite(d.direction);
    const int32_t gauche = cx - (l + (fleche ? 22 : 0)) / 2;
    if (fleche) fleche_x = gauche + 9;
    ui_poser(s_h.vent[k], gauche + (fleche ? 22 : 0), y, l + 2, LV_SIZE_CONTENT);
    if (!kNuagesRafale || !std::isfinite(d.rafale)) return;
    const int rafale = static_cast<int>(lroundf(d.rafale));
    snprintf(buf, sizeof(buf), tr("raf. %d"), rafale);
    if (!tient(s_h.rafale[k], buf, lib)) snprintf(buf, sizeof(buf), "%d", rafale);
    ui_text(s_h.rafale[k], buf);
    ui_text_color(s_h.rafale[k], couleur);
    ui_poser(s_h.rafale[k], cx - lib / 2, y + kNuagesLigne, lib, LV_SIZE_CONTENT);
}

// Colonne de l'heure en cours : celle dont l'heure est celle de l'horloge, -1 sinon.
int colonne_en_cours(int n) {
    struct tm t{};
    if (!heure_locale(t)) return -1;
    for (int k = 0; k < std::min(n, 2); k++)
        if (hhmm_minutes(cal_heures_data[k].heure_texte) / 60 == t.tm_hour) return k;
    return -1;
}

// « Ciel dessiné » : vrai s'il couvre la zone.
bool peindre_ciel(CielVue vue, int n, int en_cours) {
    if (ciel_page_montrer(vue, n, en_cours)) return true;
    ciel_page_cacher();
    return false;
}

void cacher_jours();

void peindre_heures(int n) {
    if (s_h.courbe == nullptr) return;
    cacher_jours();
    const bool ciel = peindre_ciel(CielVue::HEURES, n, colonne_en_cours(n));
    peindre_attente(n == 0);
    if (ciel || n == 0) {
        cacher_traces();
        return;
    }
    // « Ciel dessiné » sans PSRAM pour son image : « Nuages ».
    const bool nuages = style_meteo() != StyleMeteo::CLASSIQUE;
    const bool bandes = nuages && heures_ont_nuages(0, n);
    const bool vents = nuages && heures_ont_vent(0, n);
    const auto [haut, bas, base, texte_y] = cotes(nuages, bandes, vents);
    if (nuages) construire_nuages();
    ui_hidden(s_trace.obj, !nuages);
    const float largeur = static_cast<float>(kGraphiqueL) / n;
    const int32_t lib = largeur < 80.0f ? static_cast<int32_t>(largeur) : 80;
    // Échelle des températures (4 degrés au moins) et de la pluie.
    float ts[kHeuresMax];
    const int connues = temperatures_courbe(cal_heures_data, n, ts);
    float lo = ts[0], hi = lo, mm_max = kPluieEchelleMin;
    for (int k = 0; k < n; k++) {
        const HourForecastData& d = cal_heures_data[k];
        lo = std::fmin(lo, ts[k]);
        hi = std::fmax(hi, ts[k]);
        mm_max = std::fmax(mm_max, d.pluvio);
    }
    if (hi - lo < 4.0f) {
        const float c = (lo + hi) / 2.0f;
        lo = c - 2.0f;
        hi = c + 2.0f;
    }
    const int colonne = colonne_en_cours(n);
    int minuit = -1;
    float xs[kHeuresMax], ys[kHeuresMax];
    float moyenne = 0.0f;
    char buf[24];
    for (int k = 0; k < n; k++) {
        const HourForecastData& d = cal_heures_data[k];
        const int h = hhmm_minutes(d.heure_texte) / 60;
        if (minuit < 0 && k > 0 && h < hhmm_minutes(cal_heures_data[k - 1].heure_texte) / 60) minuit = k;
        const int32_t cx = static_cast<int32_t>(lroundf((k + 0.5f) * largeur));
        xs[k] = static_cast<float>(cx);
        ys[k] = bas - (ts[k] - lo) / (hi - lo) * (bas - haut);
        moyenne += ts[k] / n;
        const uint32_t ct = get_temperature_color(d.temp);
        // Heure : « Demain » à minuit, l'heure en cours en couleur d'accent.
        lv_obj_t* lh = s_h.heure[k];
        const bool demain = k == minuit && tient(lh, tr("Demain"), lib);
        ui_text(lh, demain ? tr("Demain") : d.heure_texte.c_str());
        ui_text_color(lh, k == colonne ? UIColor.ACCENT : (k == minuit ? UIColor.TEXT_PRIMARY : UIColor.TEXT_SOFT));
        ui_poser(lh, cx - lib / 2, kHeureY, lib, LV_SIZE_CONTENT);
        icone_peindre(s_h.icone[k], d.condition);
        ui_poser(s_h.icone[k].boite, cx - kIconeL / 2, kIconeY, kIconeL, kIconeH);
        const int32_t py = static_cast<int32_t>(lroundf(ys[k]));
        ui_style_couleur(s_h.point[k], LV_STYLE_BG_COLOR, ct);
        ui_poser(s_h.point[k], cx - kPoint / 2, py - kPoint / 2, kPoint, kPoint);
        if (!std::isfinite(d.temp)) ui_hidden(s_h.point[k], true);  // « --° » : pas de point
        degres(buf, sizeof(buf), d.temp);
        ui_text(s_h.valeur[k], buf);
        ui_text_color(s_h.valeur[k], ct);
        ui_poser(s_h.valeur[k], cx - lib / 2, py - kValeurDy, lib, LV_SIZE_CONTENT);
        // Pluie : une barre et sa hauteur d'eau, rien sous 0,05 mm.
        // En « Nuages », le voile du tracé remplace la barre.
        const bool pleut = d.pluvio >= 0.05f;
        if (nuages) {
            s_trace.cx[k] = cx;
            peindre_vent(k, {d.vent, d.rafale, d.direction}, s_trace.fleche_x[k], cx, lib, texte_y + kNuagesLigne);
        } else {
            ui_hidden(s_h.vent[k], true);
            ui_hidden(s_h.rafale[k], true);
        }
        ui_hidden(s_h.barre[k], nuages || !pleut);
        if (pleut) {
            int32_t hb = static_cast<int32_t>(lroundf(d.pluvio / mm_max * kPluieH));
            if (hb < 4) hb = 4;
            const int32_t lb = static_cast<int32_t>(largeur * 0.46f);
            ui_style_couleur(s_h.barre[k], LV_STYLE_BG_COLOR, couleur_pluie_mm(d.pluvio));
            if (!nuages) ui_poser(s_h.barre[k], cx - lb / 2, kPluieBase - hb, lb, hb);
            millimetres(buf, sizeof(buf), d.pluvio);
            if (!tient(s_h.pluie[k], buf, lib)) snprintf(buf, sizeof(buf), d.pluvio < 9.95f ? "%.1f" : "%.0f", d.pluvio);
            ui_text(s_h.pluie[k], buf);
            ui_poser(s_h.pluie[k], cx - lib / 2, texte_y, lib, LV_SIZE_CONTENT);
        } else {
            ui_hidden(s_h.pluie[k], true);
        }
    }
    cacher_heures(n);
    if (nuages) {
        s_trace.n = n;
        s_trace.largeur = static_cast<int32_t>(largeur) + 1;  // arrondi au-dessus : jointif
        s_trace.bande_l = bandes ? static_cast<int32_t>(largeur) - 14 : 0;
        s_trace.bande_dx = -s_trace.bande_l / 2;
        s_trace.bande_y = kNuagesBandeY;
        s_trace.bande_h = kNuagesBandeH;
        s_trace.bande_pas = kNuagesBandePas;
        s_trace.base = base;
        s_trace.pluie_h = kNuagesPluieH;
        s_trace.lumiere_h = hauteur_page(70);
        s_trace.fleche_y = texte_y + kNuagesLigne + 13;
        trace_remplir(s_trace, 0);
    }
    // Colonne de l'heure en cours, trait de minuit, pied des barres.
    if (colonne >= 0) {
        ui_poser(s_h.colonne, static_cast<int32_t>(colonne * largeur) + 3, 0, static_cast<int32_t>(largeur) - 6,
                 kZoneHeuresH);
    } else {
        ui_hidden(s_h.colonne, true);
    }
    if (minuit > 0) ui_poser(s_h.minuit, static_cast<int32_t>(lroundf(minuit * largeur)) - 1, 0, 2, kZoneHeuresH);
    else ui_hidden(s_h.minuit, true);
    ui_poser(s_h.base, 0, base, kGraphiqueL, 1);
    // Courbe : couleur de la température moyenne des heures montrées.
    const int np = connues > 0 ? ui_courbe_lisse(xs, ys, n, kLisse, s_courbe_pts) : 0;
    ui_hidden(s_h.courbe, np < 2);
    if (np >= 2) {
        lv_obj_set_style_line_color(s_h.courbe, lv_color_hex(get_temperature_color(moyenne)), LV_PART_MAIN);
        lv_line_set_points(s_h.courbe, s_courbe_pts, static_cast<uint32_t>(np));
    }
}

// Couleurs fixes de ce qui est créé ici (le reste suit les valeurs à chaque peinture).
void couleurs_heures() {
    if (s_h.courbe == nullptr) return;
    ui_style_couleur(s_h.colonne, LV_STYLE_BG_COLOR, UIColor.ACCENT);
    ui_style_couleur(s_h.minuit, LV_STYLE_BG_COLOR, UIColor.TEXT_DIM);
    ui_style_couleur(s_h.base, LV_STYLE_BG_COLOR, UIColor.GLASS_RIM);
    for (lv_obj_t* o : s_h.pluie) ui_text_color(o, UIColor.RAIN_VALUE);
    for (lv_obj_t* o : s_h.point) {
        ui_style_num(o, LV_STYLE_BORDER_WIDTH, 2);
        ui_style_couleur(o, LV_STYLE_BORDER_COLOR, UIColor.PAGE);
        ui_style_num(o, LV_STYLE_BORDER_OPA, LV_OPA_COVER);
    }
}

// L'icône de la carte « Maintenant » est écrite sans comparer : seulement si elle change.
char s_icone_maintenant[24] = {};

// L'icône et le texte d'une condition ("" : cachée), écrits seulement s'ils changent.
void peindre_condition(const char* cond) {
    const MeteoUI& u = g_meteo_ui;
    if (cond[0] != '\0' && std::strncmp(s_icone_maintenant, cond, sizeof(s_icone_maintenant) - 1) != 0) {
        snprintf(s_icone_maintenant, sizeof(s_icone_maintenant), "%s", cond);
        update_meteo_icon(u.icone_l1, u.icone_l2, cond, u.icone, u.icone_petite);
    }
    ui_hidden(u.icone_l1, cond[0] == '\0');
    if (cond[0] == '\0') {
        // Icône cachée : la même condition, plus tard, la réécrit (et remontre son 2e calque).
        ui_hidden(u.icone_l2, true);
        s_icone_maintenant[0] = '\0';
    }
    ui_text(u.condition, cond[0] != '\0' ? texte_condition(cond) : tr("En attente de Home Assistant"));
}

// `forte` : la plus forte heure (mm), pour la couleur.
void peindre_pluie_total(const char* titre, float mm, float forte) {
    const MeteoUI& u = g_meteo_ui;
    char buf[16];
    ui_text(u.pluie_titre, titre);
    if (mm >= 0.05f) {
        snprintf(buf, sizeof(buf), "%.1f mm", mm);
        ui_text(u.pluie_total, buf);
        ui_text_color(u.pluie_total, couleur_lisible_carte(couleur_pluie_mm(forte)));
    } else {
        ui_text(u.pluie_total, tr("Aucune"));
        ui_text_color(u.pluie_total, UIColor.TEXT_PRIMARY);
    }
}

// « Ciel dessiné » : l'heure sous le doigt, à la place de « Maintenant ».
void peindre_heure_choisie(int k) {
    const MeteoUI& u = g_meteo_ui;
    const HourForecastData& h = cal_heures_data[k];
    char buf[64];
    ui_text(u.titre, h.heure_texte.c_str());
    peindre_condition(h.condition.c_str());
    degres(buf, sizeof(buf), h.temp);
    ui_text(u.temperature, buf);
    ui_text_color(u.temperature, get_temperature_color(h.temp));
    if (std::isfinite(h.vent) && std::isfinite(h.rafale))
        snprintf(buf, sizeof(buf), tr("Vent %d km/h, rafales %d"), static_cast<int>(lroundf(h.vent)),
                 static_cast<int>(lroundf(h.rafale)));
    else if (std::isfinite(h.vent))
        snprintf(buf, sizeof(buf), tr("Vent %d km/h"), static_cast<int>(lroundf(h.vent)));
    else
        buf[0] = '\0';
    ui_text(u.min_max, buf);
    peindre_pluie_total(tr("Pluie"), h.pluvio, h.pluvio);
}

// Carte « Maintenant » : la météo actuelle poussée, sinon la première heure.
void peindre_maintenant(int n) {
    const MeteoUI& u = g_meteo_ui;
    const char* cond = s_actuelle.condition;
    // Sans condition poussée (source indisponible), la température gardée ne vaut rien
    // non plus : HA envoie alors 0 (tab5_push.yaml), soit « 0° ». La première heure, sinon.
    float temp = cond[0] != '\0' ? s_actuelle.temperature : NAN;
    if (cond[0] == '\0' && n > 0) cond = cal_heures_data[0].condition.c_str();
    if (!std::isfinite(temp) && n > 0) temp = cal_heures_data[0].temp;
    ui_text(u.titre, tr("Maintenant"));
    peindre_condition(cond);
    char buf[48];
    degres(buf, sizeof(buf), temp);
    ui_text(u.temperature, buf);
    ui_text_color(u.temperature, std::isfinite(temp) ? get_temperature_color(temp) : UIColor.TEXT_DIM);
    // Minimum et maximum d'aujourd'hui (prévision du jour).
    const int j = cal_index_for_offset(0);
    if (j >= 0 && !cal_jours_data[j].condition.empty()) {
        char mn[16], mx[16];
        const bool absent = cal_jours_data[j].est_passe;  // pas de prévision reçue pour ce jour
        degres(mn, sizeof(mn), absent ? NAN : cal_jours_data[j].tmin);
        degres(mx, sizeof(mx), absent ? NAN : cal_jours_data[j].tmax);
        snprintf(buf, sizeof(buf), tr("Minimum %s · Maximum %s"), mn, mx);
        ui_text(u.min_max, buf);
    } else {
        ui_text(u.min_max, "");
    }
    // Pluie prévue sur les heures montrées.
    if (n == 0) {
        ui_text(u.pluie_titre, "");
        ui_text(u.pluie_total, "");
        return;
    }
    float somme = 0.0f;
    for (int k = 0; k < n; k++) somme += cal_heures_data[k].pluvio;
    snprintf(buf, sizeof(buf), tr("Pluie sur %d h"), n);
    peindre_pluie_total(buf, somme, somme);
}

// La carte du haut : l'heure choisie sur le ciel, sinon le moment présent.
void peindre_carte_haut(int n) {
    const int k = ciel_page_choisie();
    if (k >= 0 && k < n) peindre_heure_choisie(k);
    else peindre_maintenant(n);
}

// ─── Page « N jours » : les mêmes frises, un jour par colonne ───────────────────────────
// Les objets des heures (nom, icône, barre, quantité, valeur, vent) servent aux jours ; la
// courbe, les bandes et le voile de pluie sont dessinés d'un trait par s_j.obj.

constexpr int kJours = kCielJours;
constexpr int kPluieSousPoints = 3;             // points du voile par tranche de 3 h
constexpr float kPluieJourMin = 5.0f;           // mm : la barre d'un jour de bruine reste petite
constexpr float kPluieTrancheMin = 3.0f;        // mm en 3 h : le voile d'une bruine reste bas
constexpr int32_t kSousDy = 6;                  // la plus basse, sous son point
static_assert(kJours <= kHeuresMax, "un objet des heures par jour");

struct FriseUI {
    lv_obj_t* obj;                              // sous les textes des heures
    lv_obj_t* basse[kJours];                    // la plus basse ; la plus haute : s_h.valeur
    bool nuages;
    int32_t base;
    int32_t fleche_x[kJours], fleche_y;
    uint32_t fleche_couleur[kJours];
    int n_pluie;
    lv_point_precise_t pluie[kCielCreneaux * kPluieSousPoints + 1];
};
EXT_RAM_BSS_ATTR FriseUI s_j;
EXT_RAM_BSS_ATTR FriseJours s_frise;

void dessiner_frise(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t c;
    lv_obj_get_coords(lv_event_get_target_obj(e), &c);
    const FriseJours& f = s_frise;
    lv_draw_rect_dsc_t trait;
    lv_draw_rect_dsc_init(&trait);
    trait.bg_color = lv_color_hex(UIColor.GLASS_RIM);
    trait.bg_opa = fondu(layer, LV_OPA_40);
    int i = 0;
    for (int j = 0; j < f.n; j++) {
        const int32_t x0 = f.tranche_x(j, 0), x1 = f.tranche_x(j + 1, 0);
        if (j > 0) rectangle(layer, trait, c.x1 + x0, c.y1 + kIconeY, 1, s_j.base - kIconeY);  // minuit
        if (!s_j.nuages) continue;
        voile_pluie(layer, s_j.pluie, s_j.n_pluie, i, x0, x1, s_j.base, c.x1, c.y1);
        const DayForecastData& q = cal_jours_data[f.premier + j];
        if (frise_jour_vide(q) || hors_decoupe(layer, c.x1 + x0, c.y1, x1 - x0, kZoneHeuresH)) continue;
        if (f.bande_h > 0) frise_dessiner_nuages(f, layer, j, c.x1, c.y1, frise_derniere_tranche(q));
        if (s_j.fleche_x[j] > 0) fleche_vent(layer, c.x1 + s_j.fleche_x[j], c.y1 + s_j.fleche_y, q.direction, s_j.fleche_couleur[j]);
    }
    frise_dessiner_courbe(f, layer, c.x1, c.y1, UIColor.PAGE);
}

void construire_jours() {
    if (s_j.obj != nullptr) return;
    lv_obj_t* z = g_meteo_ui.zone_heures;
    s_j.obj = ui_rectangle(z, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(s_j.obj, dessiner_frise, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_set_scrollable(s_j.obj, false);
    lv_obj_move_to_index(s_j.obj, lv_obj_get_index(s_h.courbe));
    for (lv_obj_t*& o : s_j.basse) o = texte(z, g_meteo_ui.police, 80, LV_TEXT_ALIGN_CENTER);
}

// La zone, commune aux heures et aux jours : seuls les jours plus larges qu'elle défilent.
void zone_defiler(int32_t largeur) {
    lv_obj_t* z = g_meteo_ui.zone_heures;
    const bool large = largeur > kGraphiqueL;
    if (z == nullptr || lv_obj_is_scrollable(z) == large) return;
    lv_obj_set_scrollable(z, large);
    if (!large) lv_obj_scroll_to_x(z, 0, LV_ANIM_OFF);
}

void cacher_jours() {
    if (s_j.obj == nullptr) return;
    ui_hidden(s_j.obj, true);
    for (lv_obj_t* o : s_j.basse) ui_hidden(o, true);
}

// « Aujourd'hui », « Demain », « Mercredi 17 », ou « Mer 17 » (`court`) ; l'horloge pas encore
// réglée : le nom poussé par HA. `l` nul : toujours la place.
constexpr int32_t kNomMarge = 8;                // entre deux noms voisins
std::string nom_du_jour(int j, int premier, bool date, bool court, lv_obj_t* l, int32_t largeur) {
    if (!date) return ha_day_name(cal_jours_data[premier + j].nom_jour);
    const char* mot = j == 0 ? tr("Aujourd'hui") : (j == 1 ? tr("Demain") : nullptr);
    if (mot != nullptr && (l == nullptr || tient(l, mot, largeur - kNomMarge))) return mot;
    return court ? format_short_day_label(j) : format_full_day_label(j);
}

// Un seul nom trop long, et toute la ligne passe au nom court.
bool noms_courts(int n, lv_obj_t* l, int32_t largeur) {
    for (int j = 0; j < std::min(n, 7); j++)
        if (!tient(l, format_full_day_label(j).c_str(), largeur - kNomMarge)) return true;
    return false;
}

// Un extrême du jour, près de la courbe, sans sortir de sa colonne.
void peindre_extreme(lv_obj_t* l, const FriseJours::Extreme& p, int32_t gauche, int32_t droite, int32_t dy) {
    if (!std::isfinite(p.t)) {
        ui_hidden(l, true);
        return;
    }
    char buf[16];
    degres(buf, sizeof(buf), p.t);
    ui_text(l, buf);
    ui_text_color(l, get_temperature_color(p.t));
    const int32_t w = ui_largeur_texte(l, buf) + 2;
    ui_poser(l, std::clamp<int32_t>(p.x - w / 2, gauche, std::max(gauche, droite - w)), p.y + dy, w, LV_SIZE_CONTENT);
}

// Le voile de pluie, tranche par tranche, adouci entre deux milieux ; vrai s'il pleut.
bool voile_des_jours(const FriseJours& f, int32_t base) {
    constexpr int kT = FriseJours::kTranches;
    float mm[kCielCreneaux];
    float maxi = 0.0f;
    const int n = f.n * kT;
    for (int j = 0; j < f.n; j++) {
        float jour[kT];
        jour_pluie_tranches(cal_jours_data[f.premier + j], jour);
        const bool vide = frise_jour_vide(cal_jours_data[f.premier + j]);
        for (int b = 0; b < kT; b++) {
            mm[j * kT + b] = vide ? 0.0f : jour[b];
            maxi = std::fmax(maxi, mm[j * kT + b]);
        }
    }
    s_j.n_pluie = 0;
    if (maxi < 0.05f) return false;
    const float echelle = kNuagesPluieH / std::fmax(maxi, kPluieTrancheMin);
    const float pas = f.pas / kT;
    for (int i = 0; i <= (n - 1) * kPluieSousPoints; i++) {
        const int k = i / kPluieSousPoints, r = i % kPluieSousPoints;
        const float t = static_cast<float>(r) / kPluieSousPoints, u = t * t * (3.0f - 2.0f * t);
        const float v = r == 0 ? mm[k] : mm[k] + (mm[k + 1] - mm[k]) * u;
        s_j.pluie[i].x = static_cast<lv_value_precise_t>(lroundf((k + 0.5f + t) * pas));
        s_j.pluie[i].y = static_cast<lv_value_precise_t>(lroundf(base - v * echelle));
        s_j.n_pluie = i + 1;
    }
    return true;
}

// La pluie de la tranche la plus arrosée, en mm par heure : la couleur d'un jour.
float pluie_forte(const DayForecastData& q) {
    float mm[FriseJours::kTranches];
    jour_pluie_tranches(q, mm);
    return *std::max_element(mm, mm + FriseJours::kTranches) * FriseJours::kTranches / 24.0f;
}

void peindre_jours(int n, int premier, bool date) {
    if (s_h.courbe == nullptr) return;
    construire_jours();
    const bool ciel = peindre_ciel(CielVue::JOURS, n, date ? 0 : -1);
    peindre_attente(n == 0);
    cacher_traces();
    if (ciel || n == 0) {
        cacher_jours();
        meteo_zone_recaler();
        return;
    }
    const bool nuages = style_meteo() != StyleMeteo::CLASSIQUE;
    bool bandes = false, vents = false;
    float mm_max = kPluieJourMin, moyenne = 0.0f;
    int connues = 0;
    for (int j = 0; j < n; j++) {
        const DayForecastData& q = cal_jours_data[premier + j];
        if (frise_jour_vide(q)) continue;
        bandes |= nuages && frise_derniere_tranche(q) >= 0;
        vents |= nuages && std::isfinite(q.vent);
        mm_max = std::fmax(mm_max, q.pluie);  // une quantité inconnue (NAN) ne compte pas
        for (float t : {q.tmin, q.tmax}) {
            if (!std::isfinite(t)) continue;
            moyenne += t;
            connues++;
        }
    }
    const auto [haut, bas, base, texte_y] = cotes(nuages, bandes, vents);
    FriseJours& f = s_frise;
    f.premier = premier;
    f.n = n;
    f.x0 = 0.0f;
    const int32_t total = frise_jours_largeur(n);
    f.pas = f.journee = static_cast<float>(total) / static_cast<float>(n);
    f.y_haut = haut;
    f.y_bas = bas;
    f.bande_y = kNuagesBandeY;
    f.bande_pas = kNuagesBandePas;
    f.bande_h = bandes ? kNuagesBandeH : 0;
    f.bande_marge = 5;
    f.seule_y = kNuagesBandeY + kNuagesBandePas - 2;
    f.seule_h = kNuagesBandeH + 4;
    f.couleur_unie = connues > 0 ? get_temperature_color(moyenne / static_cast<float>(connues)) : UIColor.TEXT_DIM;
    frise_calculer(f);
    s_j.nuages = nuages;
    s_j.base = base;
    s_j.fleche_y = texte_y + kNuagesLigne + 13;
    s_j.n_pluie = 0;
    if (nuages) {
        construire_nuages();  // les textes du vent
        voile_des_jours(f, base);
    }
    char buf[16];
    const bool courts = noms_courts(n, s_h.heure[0], total / n);
    for (int j = 0; j < n; j++) {
        const DayForecastData& q = cal_jours_data[premier + j];
        const bool vide = frise_jour_vide(q);
        const int32_t x0 = f.tranche_x(j, 0), x1 = f.tranche_x(j + 1, 0), lib = x1 - x0, cx = (x0 + x1) / 2;
        lv_obj_t* l = s_h.heure[j];
        ui_text(l, nom_du_jour(j, premier, date, courts, l, lib).c_str());
        ui_text_color(l, j == 0 && date ? UIColor.ACCENT : UIColor.TEXT_SOFT);
        ui_poser(l, x0, kHeureY, lib, LV_SIZE_CONTENT);
        icone_peindre(s_h.icone[j], q.condition);
        if (vide) ui_hidden(s_h.icone[j].boite, true);
        else ui_poser(s_h.icone[j].boite, cx - kIconeL / 2, kIconeY, kIconeL, kIconeH);
        peindre_extreme(s_h.valeur[j], f.hautes[j], x0, x1, -kValeurDy);
        peindre_extreme(s_j.basse[j], f.basses[j], x0, x1, kSousDy);
        // Pluie du jour : une barre (« Nuages » : le voile), et sa quantité, comme l'accueil.
        const bool pleut = !vide && q.pluie >= 0.5f;
        if (pleut && !nuages) {
            const int32_t lb = std::min<int32_t>(lib * 46 / 100, 48), hb = std::max<int32_t>(4, lroundf(q.pluie / mm_max * kPluieH));
            ui_style_couleur(s_h.barre[j], LV_STYLE_BG_COLOR, couleur_pluie_mm(pluie_forte(q)));
            ui_poser(s_h.barre[j], cx - lb / 2, base - hb, lb, hb);
        }
        if (pleut) {
            snprintf(buf, sizeof(buf), "%ld mm", lroundf(q.pluie));
            ui_text(s_h.pluie[j], buf);
            ui_poser(s_h.pluie[j], x0, texte_y, lib, LV_SIZE_CONTENT);
        }
        s_j.fleche_x[j] = 0;
        if (nuages && !vide) {
            peindre_vent(j, {q.vent, NAN, q.direction}, s_j.fleche_x[j], cx, lib, texte_y + kNuagesLigne, "%ld km/h");
            if (std::isfinite(q.vent)) s_j.fleche_couleur[j] = couleur_vent(q.vent);
        }
    }
    for (int j = n; j < kJours; j++) ui_hidden(s_j.basse[j], true);
    if (date) ui_poser(s_h.colonne, 3, 0, f.tranche_x(1, 0) - 6, kZoneHeuresH);
    ui_poser(s_h.base, 0, base, total, 1);
    ui_poser(s_j.obj, 0, 0, total, kZoneHeuresH);
    ui_hidden(s_j.obj, false);
    lv_obj_invalidate(s_j.obj);
    meteo_zone_recaler();
}

// La carte du haut, page des jours : le jour choisi sur le ciel, sinon le premier.
void peindre_jour_haut(int n, int premier, bool date) {
    const MeteoUI& u = g_meteo_ui;
    const int j = std::max(ciel_page_choisie(), 0);
    const bool absent = j >= n || frise_jour_vide(cal_jours_data[premier + j]);
    const DayForecastData& q = cal_jours_data[premier + j];
    ui_text(u.titre, n > 0 ? nom_du_jour(j, premier, date, false, nullptr, 0).c_str() : "");
    peindre_condition(absent ? "" : q.condition.c_str());
    if (absent && n > 0) ui_text(u.condition, "");  // un jour sans prévision : rien n'est attendu
    char mn[16], mx[16], buf[48];
    degres(mn, sizeof(mn), absent ? NAN : q.tmin);
    degres(mx, sizeof(mx), absent ? NAN : q.tmax);
    ui_text(u.temperature, mx);
    ui_text_color(u.temperature, !absent && std::isfinite(q.tmax) ? get_temperature_color(q.tmax) : UIColor.TEXT_DIM);
    snprintf(buf, sizeof(buf), tr("Minimum %s · Maximum %s"), mn, mx);
    std::string ligne = absent ? "" : buf;
    if (!absent && std::isfinite(q.vent)) {
        snprintf(buf, sizeof(buf), tr("Vent %d km/h"), static_cast<int>(lroundf(q.vent)));
        ligne += std::string(" \xC2\xB7 ") + buf;
    }
    ui_text(u.min_max, ligne.c_str());
    if (!absent && std::isfinite(q.pluie)) {
        peindre_pluie_total(tr("Pluie"), q.pluie, pluie_forte(q));
    } else {
        ui_text(u.pluie_titre, "");
        ui_text(u.pluie_total, "");
    }
}

// ─── Page « Détails » : pluie dans l'heure (meteo_zone_pluie, kGraphiqueL × kZonePluieH) ─
// 290 px de haut sur le Tab5 ; sur une autre carte, la carte et le haut de la zone ramenés
// au corps (lot 4 du portage) : le pied des barres et l'axe suivent le bas de la zone, le
// niveau 4 reste à y 34, la fin du temps à 16 px du bord droit.

constexpr int kBarres = 9;
// Bornes des barres en minutes : 5 min jusqu'à 30, puis 10 min (Météo-France ; les
// adaptateurs des autres fournisseurs suivent le même découpage).
constexpr int kBornes[kBarres + 1] = {0, 5, 10, 15, 20, 25, 30, 40, 50, 60};
constexpr int32_t kNiveauxL = 140;              // libellés des niveaux, à gauche
constexpr int32_t kZonePluieH = hauteur_page(372) - hauteur_page(70) - 12;
constexpr int32_t kTempsX0 = 160, kTempsX1 = kGraphiqueL - 16;   // 1150 sur le Tab5
constexpr int32_t kPiedY = kZonePluieH - 64;                     // 226
constexpr int32_t kNiveauH = (kPiedY - 34) / 4;  // niveau 4 en haut, à y 34 (48)
constexpr int32_t kAxeY = kZonePluieH - 46;      // 244
constexpr int32_t kAxeL = 140;
constexpr int kAxeMinutes[] = {0, 15, 30, 45, 60};
constexpr int kAxe = 5;
constexpr const char* kNiveaux[4] = {tr_noop("Faible"), tr_noop("Modérée"), tr_noop("Forte"),
                                     tr_noop("Très forte")};

struct Pluie {
    lv_obj_t* vide = nullptr;
    lv_obj_t* niveau[4] = {};                   // lignes pointillées
    lv_obj_t* niveau_nom[4] = {};
    lv_obj_t* barre[kBarres] = {};
    lv_obj_t* axe[kAxe] = {};
};
Pluie s_p;
lv_point_precise_t s_niveaux_pts[4][2];

int32_t x_minute(int m) { return kTempsX0 + (kTempsX1 - kTempsX0) * m / 60; }
int32_t y_niveau(int n) { return kPiedY - n * kNiveauH; }

void construire_pluie() {
    lv_obj_t* z = g_meteo_ui.zone_pluie;
    if (z == nullptr || s_p.vide != nullptr) return;
    esphome::font::Font* p = g_meteo_ui.police;
    for (int n = 0; n < 4; n++) {
        lv_obj_t* l = ui_ligne(z, 1);
        lv_obj_set_style_line_rounded(l, false, LV_PART_MAIN);
        lv_obj_set_style_line_dash_width(l, 6, LV_PART_MAIN);
        lv_obj_set_style_line_dash_gap(l, 6, LV_PART_MAIN);
        lv_obj_set_style_line_opa(l, LV_OPA_50, LV_PART_MAIN);
        s_niveaux_pts[n][0].x = static_cast<lv_value_precise_t>(kTempsX0);
        s_niveaux_pts[n][1].x = static_cast<lv_value_precise_t>(kTempsX1);
        s_niveaux_pts[n][0].y = s_niveaux_pts[n][1].y = static_cast<lv_value_precise_t>(y_niveau(n + 1));
        lv_line_set_points(l, s_niveaux_pts[n], 2);
        lv_obj_set_hidden(l, false);
        s_p.niveau[n] = l;
        lv_obj_t* t = texte(z, p, kNiveauxL, LV_TEXT_ALIGN_RIGHT);
        lv_label_set_text(t, tr(kNiveaux[n]));
        lv_obj_set_pos(t, 0, y_niveau(n + 1) - 13);
        lv_obj_set_hidden(t, false);
        s_p.niveau_nom[n] = t;
    }
    for (int i = 0; i < kBarres; i++) s_p.barre[i] = ui_rectangle(z, LV_OPA_COVER, 6);
    char buf[24];
    for (int a = 0; a < kAxe; a++) {
        const int m = kAxeMinutes[a];
        const bool premier = a == 0, dernier = a == kAxe - 1;
        lv_obj_t* t = texte(z, p, kAxeL, premier ? LV_TEXT_ALIGN_LEFT : (dernier ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_CENTER));
        if (premier) {
            lv_label_set_text(t, tr("Maintenant"));
        } else {
            snprintf(buf, sizeof(buf), tr("%d min"), m);
            lv_label_set_text(t, buf);
        }
        const int32_t x = x_minute(m);
        lv_obj_set_pos(t, premier ? x : (dernier ? x - kAxeL : x - kAxeL / 2), kAxeY);
        lv_obj_set_hidden(t, false);
        s_p.axe[a] = t;
    }
    s_p.vide = texte(z, g_meteo_ui.police_grasse, kGraphiqueL, LV_TEXT_ALIGN_CENTER);
    lv_obj_align(s_p.vide, LV_ALIGN_CENTER, 0, -20);
}

void peindre_pluie() {
    if (s_p.vide == nullptr) return;
    const bool recue = pluie_barre_niveau(0) >= 0;
    ui_hidden(s_p.vide, recue);
    if (!recue) {
        ui_text(s_p.vide, tr("En attente de Home Assistant"));
        ui_text_color(s_p.vide, UIColor.TEXT_DIM);
    }
    for (int i = 0; i < kBarres; i++) {
        const int niveau = pluie_barre_niveau(i);
        const int32_t x0 = x_minute(kBornes[i]) + 4, x1 = x_minute(kBornes[i + 1]) - 4;
        if (niveau <= 0) {
            // Sec : un trait au pied, la place de la barre reste lisible.
            ui_style_couleur(s_p.barre[i], LV_STYLE_BG_COLOR, UIColor.BAR_INACTIVE);
            if (recue) ui_poser(s_p.barre[i], x0, kPiedY - 4, x1 - x0, 4);
            else ui_hidden(s_p.barre[i], true);
            continue;
        }
        const int n = niveau > 4 ? 4 : niveau;
        ui_style_couleur(s_p.barre[i], LV_STYLE_BG_COLOR, couleur_niveau(n));
        ui_poser(s_p.barre[i], x0, y_niveau(n), x1 - x0, n * kNiveauH);
    }
    // La phrase de la carte centrale (« Pluie faible dans 12 mn »), à la couleur de son
    // niveau.
    int niveau = -2;
    const char* phrase = pluie_phrase_lue(niveau);
    const MeteoUI& u = g_meteo_ui;
    ui_text(u.pluie_phrase, phrase);
    ui_text_color(u.pluie_phrase, niveau >= 1 && niveau <= 4 ? couleur_lisible_carte(couleur_niveau(niveau))
                                                             : UIColor.TEXT_PRIMARY);
}

void couleurs_pluie() {
    if (s_p.vide == nullptr) return;
    for (lv_obj_t* o : s_p.niveau) lv_obj_set_style_line_color(o, lv_color_hex(UIColor.TEXT_DIM), LV_PART_MAIN);
    for (lv_obj_t* o : s_p.niveau_nom) ui_text_color(o, UIColor.TEXT_DIM);
    for (lv_obj_t* o : s_p.axe) ui_text_color(o, UIColor.TEXT_DIM);
}

// ─── Page « Détails » : humidité, UV, gel, neige (meteo_carte.yaml) ──────────────────────

// Indice UV → niveau de l'OMS et sa couleur (contexte « uv » : « Faible » d'un indice
// n'est pas celui d'une pluie, « Low » / « Light »).
const char* uv_niveau(float uv, uint32_t& couleur) {
    if (uv < 3.0f) {
        couleur = UIColor.SUCCESS;
        return tr_ctx("uv", "Faible");
    }
    if (uv < 6.0f) {
        couleur = UIColor.ALERT_YELLOW;
        return tr_ctx("uv", "Modéré");
    }
    if (uv < 8.0f) {
        couleur = UIColor.ALERT_ORANGE;
        return tr_ctx("uv", "Élevé");
    }
    if (uv < 11.0f) {
        couleur = UIColor.ALERT_RED;
        return tr_ctx("uv", "Très élevé");
    }
    couleur = UIColor.ALERT_RED;
    return tr_ctx("uv", "Extrême");
}

void peindre_carte(int c, const char* valeur, uint32_t couleur, const char* detail) {
    const MeteoUI& u = g_meteo_ui;
    ui_text(u.carte_valeur[c], valeur);
    ui_text_color(u.carte_valeur[c], couleur);
    ui_text(u.carte_detail[c], detail);
}

void peindre_cartes() {
    char buf[16];
    const float h = s_actuelle.humidite;
    if (std::isfinite(h)) {
        snprintf(buf, sizeof(buf), "%ld %%", lroundf(h));
        const char* d = h < 30.0f ? tr("Air sec") : (h <= 60.0f ? tr("Confortable") : tr("Air humide"));
        peindre_carte(METEO_CARTE_HUMIDITE, buf, get_humidity_color(h), d);
    } else {
        peindre_carte(METEO_CARTE_HUMIDITE, "--", UIColor.TEXT_DIM, "");
    }
    const float uv = s_probas.uv;
    if (std::isfinite(uv)) {
        uint32_t c = 0;
        const char* d = uv_niveau(uv, c);
        snprintf(buf, sizeof(buf), "%ld", lroundf(uv));
        peindre_carte(METEO_CARTE_UV, buf, c, d);
    } else {
        peindre_carte(METEO_CARTE_UV, "--", UIColor.TEXT_DIM, "");
    }
    const float probas[2] = {s_probas.gel, s_probas.neige};
    const uint32_t teintes[2] = {UIColor.TEMP_MIN, UIColor.METEO_PRECIP};
    for (int k = 0; k < 2; k++) {
        const float v = probas[k];
        if (std::isfinite(v)) {
            snprintf(buf, sizeof(buf), "%ld %%", lroundf(v));
            peindre_carte(METEO_CARTE_GEL + k, buf, v >= 5.0f ? teintes[k] : UIColor.TEXT_PRIMARY, tr("Probabilité"));
        } else {
            peindre_carte(METEO_CARTE_GEL + k, "--", UIColor.TEXT_DIM, "");
        }
    }
}

// ─── Ensemble ────────────────────────────────────────────────────────────────────────────

void construire() {
    const MeteoUI& u = g_meteo_ui;
    for (lv_obj_t* o : {u.condition, u.min_max, u.pluie_phrase}) une_ligne(o);
    for (lv_obj_t* o : u.carte_detail) une_ligne(o);
    construire_heures();
    construire_pluie();
    normale_construire();
    couleurs_heures();
    couleurs_pluie();
    normale_couleurs();
}

void peindre() {
    switch (s_page) {
        case METEO_PAGE_JOUR: {
            const int n = std::min(previsions_heures_lisibles(), kHeuresMontrees);
            zone_defiler(0);
            peindre_heures(n);
            peindre_carte_haut(n);
            break;
        }
        case METEO_PAGE_JOURS: {
            int premier;
            bool date;
            const int n = frise_jours_montres(premier, date);
            zone_defiler(frise_jours_largeur(n));
            peindre_jours(n, premier, date);
            peindre_jour_haut(n, premier, date);
            break;
        }
        case METEO_PAGE_DETAILS:
            peindre_pluie();
            peindre_cartes();
            break;
        case METEO_PAGE_NORMALE:
            normale_peindre();
            break;
        default:
            break;
    }
}

// Pages du popup pour la brique commune (pages_brancher, tab5_pages.cpp, ADR-0046) :
// gauche = page suivante, droite = précédente, en boucle. Leurs noms sont en bas
// (pages_onglets). La Normale, la dernière, n'existe qu'avec des normales reçues (ADR-0087).
int nombre_pages() { return normale_recue() ? METEO_NB_PAGES : METEO_PAGE_NORMALE; }
int page_courante() { return s_page; }
PagesPopup s_pages{nullptr, nombre_pages, page_courante, meteo_afficher_page};

// Le nom de la page des jours dit combien la source météo en donne ; « Jours » sans prévision.
void nommer_jours() {
    lv_obj_t* o = g_meteo_ui.onglet[METEO_PAGE_JOURS];
    lv_obj_t* l = o != nullptr ? lv_obj_get_child(o, 0) : nullptr;
    if (l == nullptr) return;
    int premier;
    bool date;
    const int n = frise_jours_montres(premier, date);
    char buf[32];
    snprintf(buf, sizeof(buf), tr("%d jours"), n);
    ui_text(l, n > 1 ? buf : tr("Jours"));
}

// Le nom d'abord : la largeur des onglets en découle.
void onglets_peindre() {
    nommer_jours();
    pages_onglets(g_meteo_ui.onglet, METEO_NB_PAGES, nullptr, nombre_pages(), s_page);
}

}  // namespace

void meteo_zone_recaler() {
    lv_obj_t* z = g_meteo_ui.zone_heures;
    if (z == nullptr) return;
    lv_obj_update_layout(z);
    lv_obj_readjust_scroll(z, LV_ANIM_OFF);
    zone_sens(z);
}

void meteo_ouvrir(int page) {
    MeteoUI& u = g_meteo_ui;
    if (u.popup == nullptr) return;
    if (s_h.courbe == nullptr) {
        construire();
        s_pages.popup = u.popup;
        pages_brancher(&s_pages);
    }
    ciel_page_oublier_choix();
    lv_obj_scroll_to_x(u.zone_heures, 0, LV_ANIM_OFF);
    meteo_afficher_page(page);
}

void meteo_afficher_page(int page) {
    const MeteoUI& u = g_meteo_ui;
    if (u.popup == nullptr) return;
    if (page < 0 || page >= nombre_pages()) page = METEO_PAGE_JOUR;
    if (page != s_page) {  // chaque page s'ouvre sur le moment présent
        ciel_page_oublier_choix();
        lv_obj_scroll_to_x(u.zone_heures, 0, LV_ANIM_OFF);
    }
    s_page = page;
    for (int i = 0; i < METEO_NB_PAGES; i++) ui_hidden(u.page[i], u.page[i] != u.page[page]);
    onglets_peindre();
    peindre();
}

void meteo_normale_changee() {
    const MeteoUI& u = g_meteo_ui;
    if (u.popup == nullptr) return;
    if (!visible()) return;   // l'ouverture pose les onglets
    if (s_page != METEO_PAGE_NORMALE) {
        onglets_peindre();
        return;
    }
    // Les normales ont disparu sous les yeux (lieu changé, intégration retirée) : retour à la
    // première page plutôt qu'une page vide.
    if (normale_recue()) normale_peindre();
    else meteo_afficher_page(METEO_PAGE_JOUR);
}

void meteo_actuelle_recue(const std::string& condition, float temperature, float humidite) {
    snprintf(s_actuelle.condition, sizeof(s_actuelle.condition), "%s",
             condition == "unknown" || condition == "unavailable" ? "" : condition.c_str());
    s_actuelle.temperature = temperature;
    s_actuelle.humidite = humidite;
    meteo_donnees_changees();
}

void meteo_probabilites_recues(float uv, float gel, float neige) {
    s_probas.uv = uv;
    s_probas.gel = gel;
    s_probas.neige = neige;
    meteo_donnees_changees();
}

void meteo_colonne_choisie() {
    if (!visible()) return;
    if (s_page == METEO_PAGE_JOUR) {
        peindre_carte_haut(std::min(previsions_heures_lisibles(), kHeuresMontrees));
    } else if (s_page == METEO_PAGE_JOURS) {
        int premier;
        bool date;
        const int n = frise_jours_montres(premier, date);
        peindre_jour_haut(n, premier, date);
    }
}

bool meteo_tuile_libre(lv_obj_t* bouton_appareil) {
    return bouton_appareil == nullptr || lv_obj_is_hidden(bouton_appareil);
}

void meteo_donnees_changees() {
    if (!visible()) return;
    onglets_peindre();
    peindre();
}

// Changement de thème (theme_rejouer_ui, tab5_theme.cpp) : couleurs fixes, icônes
// (caches vidés : update_meteo_icon reprend la palette) ; la page seulement si le popup
// est affiché (sinon, son ouverture la repeint).
void meteo_rejouer_theme() {
    if (g_meteo_ui.popup == nullptr || s_h.courbe == nullptr) return;
    couleurs_heures();
    couleurs_pluie();
    normale_couleurs();
    for (Icone& i : s_h.icone) i.cond[0] = '\0';
    s_icone_maintenant[0] = '\0';
    if (!visible()) return;
    pages_onglets(g_meteo_ui.onglet, METEO_NB_PAGES, nullptr, nombre_pages(), s_page);
    peindre();
}
