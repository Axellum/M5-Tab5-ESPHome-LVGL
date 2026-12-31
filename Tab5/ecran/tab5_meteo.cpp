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
 *         - « 10 jours » : une ligne par jour à partir d'aujourd'hui (cal_jours_data, par
 *           cal_index_for_offset) : nom, icône, minimum, barre du minimum au maximum sur
 *           l'échelle commune des dix jours (dégradé des couleurs de la température),
 *           maximum ; la température du moment en point sur la ligne d'aujourd'hui ;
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
// « Maintenant » et le haut de la zone sont ramenés au corps (hauteur_carte) et la zone
// prend le reste, comme son YAML (tests/test_meteo_popup.py). Les icônes ont une police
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
constexpr int32_t kZoneHeuresH = kPageH - hauteur_page(150) - 16 - hauteur_page(14) - 14;
constexpr int32_t kPluieBase = kZoneHeuresH - 54;   // pied des barres de pluie (306)
constexpr int32_t kPluieH = hauteur_page(70);      // barre de la plus forte pluie
constexpr int32_t kPluieTexteY = kZoneHeuresH - 48; // 312
constexpr int32_t kCourbeBas = kPluieBase - kPluieH - hauteur_page(20);  // … au plus froid (227)
static_assert(kCourbeBas - kCourbeHaut >= 36, "Classique : la courbe des heures est trop plate");
constexpr int32_t kValeurDy = 36;               // valeur au-dessus de son point
constexpr int32_t kPoint = 12;
constexpr float kPluieEchelleMin = 2.0f;        // mm : une bruine reste une petite barre
// Style « Nuages » (ADR-0088) : trois bandes sous les icônes, le vent sous la pluie. La
// place vient de la courbe ; sur la 7B (zone de 316 px), bandes serrées et pas de rafale.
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

void construire_heures() {
    lv_obj_t* z = g_meteo_ui.zone_heures;
    if (z == nullptr || s_h.courbe != nullptr) return;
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

// Vent et rafale d'une heure (« Nuages ») : flèche et valeur, puis « raf. 41 » dessous.
void peindre_vent(int k, const HourForecastData& d, int32_t cx, int32_t lib, int32_t y) {
    s_trace.fleche_x[k] = 0;
    ui_hidden(s_h.vent[k], !std::isfinite(d.vent));
    ui_hidden(s_h.rafale[k], !kNuagesRafale || !std::isfinite(d.vent) || !std::isfinite(d.rafale));
    if (!std::isfinite(d.vent)) return;
    const uint32_t couleur = couleur_vent(d.vent);
    char buf[24];
    snprintf(buf, sizeof(buf), "%ld", lroundf(d.vent));
    ui_text(s_h.vent[k], buf);
    ui_text_color(s_h.vent[k], couleur);
    const int32_t l = ui_largeur_texte(s_h.vent[k], buf);
    const bool fleche = std::isfinite(d.direction);
    const int32_t gauche = cx - (l + (fleche ? 22 : 0)) / 2;
    if (fleche) s_trace.fleche_x[k] = gauche + 9;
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

// « Ciel dessiné » : vrai s'il couvre la zone des heures.
bool peindre_ciel(int n) {
    if (ciel_page_montrer(n, colonne_en_cours(n))) return true;
    ciel_page_cacher();
    return false;
}

void peindre_heures(int n) {
    if (s_h.courbe == nullptr) return;
    // Géométrie du style : « Classique » garde les cotes d'avant ; « Nuages » prend la place
    // des bandes et du vent seulement si Home Assistant les a envoyés.
    const bool ciel = peindre_ciel(n);
    // « Ciel dessiné » sans PSRAM pour son image : « Nuages ».
    const bool nuages = !ciel && n > 0 && style_meteo() != StyleMeteo::CLASSIQUE;
    const bool bandes = nuages && heures_ont_nuages(0, n);
    const bool vents = nuages && heures_ont_vent(0, n);
    const int32_t haut = bandes ? kNuagesCourbeHaut : kCourbeHaut;
    const int32_t base = nuages_base(vents);
    const int32_t texte_y = vents ? base + 2 : kPluieTexteY;
    const int32_t bas = nuages ? nuages_bas(vents) : kCourbeBas;
    if (nuages) construire_nuages();
    ui_hidden(s_trace.obj, !nuages);
    ui_hidden(s_h.vide, n > 0);
    if (ciel) {
        for (lv_obj_t* o : {s_h.colonne, s_h.minuit, s_h.base, s_h.courbe}) ui_hidden(o, true);
        cacher_heures(0);
        return;
    }
    if (n == 0) {
        ui_text(s_h.vide, tr("En attente de Home Assistant"));
        ui_text_color(s_h.vide, UIColor.TEXT_DIM);
        for (lv_obj_t* o : {s_h.colonne, s_h.minuit, s_h.base, s_h.courbe, s_trace.obj}) ui_hidden(o, true);
        cacher_heures(0);
        return;
    }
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
            peindre_vent(k, d, cx, lib, texte_y + kNuagesLigne);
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

void peindre_pluie_total(const char* titre, float mm) {
    const MeteoUI& u = g_meteo_ui;
    char buf[16];
    ui_text(u.pluie_titre, titre);
    if (mm >= 0.05f) {
        snprintf(buf, sizeof(buf), "%.1f mm", mm);
        ui_text(u.pluie_total, buf);
        ui_text_color(u.pluie_total, couleur_lisible_carte(couleur_pluie_mm(mm)));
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
    peindre_pluie_total(tr("Pluie"), h.pluvio);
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
    peindre_pluie_total(buf, somme);
}

// La carte du haut : l'heure choisie sur le ciel, sinon le moment présent.
void peindre_carte_haut(int n) {
    const int k = ciel_page_heure();
    if (k >= 0 && k < n) peindre_heure_choisie(k);
    else peindre_maintenant(n);
}

// ─── Page « 10 jours » (meteo_zone_jours, kGraphiqueL × kZoneJoursH) ─────────────────────
// Sur le Tab5 : dix lignes de 58 px (580). Sur une autre carte (lot 4 du portage), des
// lignes ramenées (hauteur_page(58)), mais la boîte de l'icône garde 58 px (police fixe de
// 48 px, décalée de 5 px pour la pluie) : elle déborde de sa ligne de moitié de l'écart
// en haut et en bas, la zone a cet écart de plus et les lignes commencent à kLignesY0.
// Colonnes ramenées au corps (largeur_carte), la température maximale contre le bord.

constexpr int kJours = 10;
constexpr int32_t kLigneH = hauteur_page(58);
constexpr int32_t kJourIconeH = 58;
constexpr int32_t kLignesY0 = (kJourIconeH - kLigneH) / 2;
constexpr int32_t kZoneJoursH = (kJours - 1) * kLigneH + kJourIconeH;
constexpr int32_t kNomX = 12, kNomL = largeur_carte(230);
constexpr int32_t kJourIconeX = largeur_carte(252), kJourIconeL = largeur_carte(80);
constexpr int32_t kMinX = largeur_carte(340), kTempL = largeur_carte(100);
constexpr int32_t kMaxX = kGraphiqueL - 6 - kTempL;   // 1060 sur le Tab5
constexpr int32_t kPisteX = largeur_carte(460), kPisteL = kMaxX - 20 - kPisteX, kPisteH = 10;
constexpr int32_t kPointJour = 18;
constexpr int32_t kTexteDy = hauteur_page(10);  // texte de 38 px dans une ligne de 58

struct Jours {
    lv_obj_t* vide = nullptr;
    lv_obj_t* nom[kJours] = {};
    Icone icone[kJours];
    lv_obj_t* tmin[kJours] = {};
    lv_obj_t* piste[kJours] = {};
    lv_obj_t* barre[kJours] = {};
    lv_obj_t* tmax[kJours] = {};
    lv_obj_t* sep[kJours] = {};
    lv_obj_t* point = nullptr;                  // la température du moment, ligne 0
};
Jours s_j;

void construire_jours() {
    lv_obj_t* z = g_meteo_ui.zone_jours;
    if (z == nullptr || s_j.vide != nullptr) return;
    esphome::font::Font* p = g_meteo_ui.police_grasse;
    for (int r = 0; r < kJours; r++) {
        s_j.sep[r] = ui_rectangle(z, LV_OPA_40, 0);
        s_j.nom[r] = texte(z, p, kNomL, LV_TEXT_ALIGN_LEFT);
        lv_label_set_long_mode(s_j.nom[r], LV_LABEL_LONG_MODE_DOTS);
        icone_creer(s_j.icone[r], z, kJourIconeL, kJourIconeH);
        s_j.tmin[r] = texte(z, p, kTempL, LV_TEXT_ALIGN_RIGHT);
        s_j.piste[r] = ui_rectangle(z, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        s_j.barre[r] = ui_rectangle(z, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        lv_obj_set_style_bg_grad_dir(s_j.barre[r], LV_GRAD_DIR_HOR, LV_PART_MAIN);
        s_j.tmax[r] = texte(z, p, kTempL, LV_TEXT_ALIGN_LEFT);
    }
    s_j.point = ui_rectangle(z, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    lv_obj_set_style_border_width(s_j.point, 3, LV_PART_MAIN);
    lv_obj_set_style_border_opa(s_j.point, LV_OPA_COVER, LV_PART_MAIN);
    s_j.vide = texte(z, p, kGraphiqueL, LV_TEXT_ALIGN_CENTER);
    lv_obj_align(s_j.vide, LV_ALIGN_CENTER, 0, 0);
}

// Case de cal_jours_data du jour J+o : cal_index_for_offset() ; l'horloge pas encore
// réglée, la case o (les tuiles font de même).
int case_du_jour(int o) {
    const int j = cal_index_for_offset(o);
    if (j >= 0) return j;
    return local_day_number_today() < 0 ? o : -1;
}

void peindre_jours() {
    if (s_j.vide == nullptr) return;
    int cases[kJours], decalage[kJours];
    int n = 0;
    float lo = NAN, hi = NAN;
    for (int o = 0; o < 15 && n < kJours; o++) {
        const int j = case_du_jour(o);
        // est_passe : HA n'a pas de prévision pour ce jour, il n'a pas de ligne.
        if (j < 0 || cal_jours_data[j].condition.empty() || cal_jours_data[j].est_passe) continue;
        decalage[n] = o;
        cases[n++] = j;
        for (float t : {cal_jours_data[j].tmin, cal_jours_data[j].tmax}) {
            lo = std::fmin(lo, t);  // une température inconnue (NAN) ne compte pas
            hi = std::fmax(hi, t);
        }
    }
    const float actuelle = s_actuelle.temperature;
    if (n > 0 && std::isfinite(actuelle)) {
        lo = std::fmin(lo, actuelle);
        hi = std::fmax(hi, actuelle);
    }
    ui_hidden(s_j.vide, n > 0);
    if (n == 0) {
        ui_text(s_j.vide, tr("En attente de Home Assistant"));
        ui_text_color(s_j.vide, UIColor.TEXT_DIM);
    }
    if (std::isnan(lo)) lo = hi = 0.0f;  // aucune température connue : aucune barre
    if (hi - lo < 1.0f) hi = lo + 1.0f;
    const auto x_de = [lo, hi](float t) {
        return kPisteX + static_cast<int32_t>(lroundf((t - lo) / (hi - lo) * kPisteL));
    };
    const bool jour_connu = cal_index_for_offset(0) >= 0;
    char buf[32];
    for (int r = 0; r < kJours; r++) {
        const bool montre = r < n;
        for (lv_obj_t* o : {s_j.nom[r], s_j.tmin[r], s_j.piste[r], s_j.barre[r], s_j.tmax[r], s_j.icone[r].boite})
            if (!montre) ui_hidden(o, true);
        if (!montre || r == n - 1) ui_hidden(s_j.sep[r], true);
        if (!montre) continue;
        const DayForecastData& d = cal_jours_data[cases[r]];
        const int32_t y = kLignesY0 + r * kLigneH;
        // Nom : « Aujourd'hui », « Demain », puis « Mer 17 » (l'horloge pas encore réglée :
        // le nom poussé par HA).
        const int o = decalage[r];
        if (o == 0 && jour_connu) {
            ui_text(s_j.nom[r], tr("Aujourd'hui"));
        } else if (o == 1 && jour_connu) {
            ui_text(s_j.nom[r], tr("Demain"));
        } else if (jour_connu) {
            const std::string lib = format_short_day_label(o);
            ui_text(s_j.nom[r], lib.c_str());
        } else {
            ui_text(s_j.nom[r], ha_day_name(d.nom_jour));
        }
        ui_text_color(s_j.nom[r], o == 0 && jour_connu ? UIColor.INFO : UIColor.TEXT_PRIMARY);
        ui_poser(s_j.nom[r], kNomX, y + kTexteDy, kNomL, hauteur_ligne(s_j.nom[r]));
        icone_peindre(s_j.icone[r], d.condition);
        ui_poser(s_j.icone[r].boite, kJourIconeX, y - kLignesY0, kJourIconeL, kJourIconeH);
        degres(buf, sizeof(buf), d.tmin);
        ui_text(s_j.tmin[r], buf);
        ui_text_color(s_j.tmin[r], get_temperature_color(d.tmin));
        ui_poser(s_j.tmin[r], kMinX, y + kTexteDy, kTempL, LV_SIZE_CONTENT);
        degres(buf, sizeof(buf), d.tmax);
        ui_text(s_j.tmax[r], buf);
        ui_text_color(s_j.tmax[r], get_temperature_color(d.tmax));
        ui_poser(s_j.tmax[r], kMaxX, y + kTexteDy, kTempL, LV_SIZE_CONTENT);
        const int32_t yb = y + (kLigneH - kPisteH) / 2;
        ui_poser(s_j.piste[r], kPisteX, yb, kPisteL, kPisteH);
        if (r < n - 1) ui_poser(s_j.sep[r], kNomX, y + kLigneH - 1, kGraphiqueL - 2 * kNomX, 1);
        // Une barre va d'une température à l'autre : s'il en manque une, la piste seule.
        if (!std::isfinite(d.tmin) || !std::isfinite(d.tmax)) {
            ui_hidden(s_j.barre[r], true);
            continue;
        }
        int32_t x0 = x_de(d.tmin), x1 = x_de(d.tmax);
        if (x1 - x0 < kPisteH) {
            const int32_t c = (x0 + x1) / 2;
            x0 = c - kPisteH / 2;
            x1 = c + kPisteH / 2;
        }
        ui_style_couleur(s_j.barre[r], LV_STYLE_BG_COLOR, get_temperature_color(d.tmin));
        ui_style_couleur(s_j.barre[r], LV_STYLE_BG_GRAD_COLOR, get_temperature_color(d.tmax));
        ui_poser(s_j.barre[r], x0, yb, x1 - x0, kPisteH);
    }
    // La température du moment sur la ligne d'aujourd'hui.
    if (n > 0 && jour_connu && decalage[0] == 0 && std::isfinite(actuelle)) {
        ui_style_couleur(s_j.point, LV_STYLE_BG_COLOR, get_temperature_color(actuelle));
        ui_poser(s_j.point, x_de(actuelle) - kPointJour / 2, kLignesY0 + (kLigneH - kPointJour) / 2, kPointJour,
                 kPointJour);
    } else {
        ui_hidden(s_j.point, true);
    }
}

void couleurs_jours() {
    if (s_j.vide == nullptr) return;
    for (lv_obj_t* o : s_j.sep) ui_style_couleur(o, LV_STYLE_BG_COLOR, UIColor.GLASS_RIM);
    for (lv_obj_t* o : s_j.piste) ui_style_couleur(o, LV_STYLE_BG_COLOR, UIColor.ARC_TRACK);
    ui_style_couleur(s_j.point, LV_STYLE_BORDER_COLOR, UIColor.TEXT_PRIMARY);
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
    construire_jours();
    construire_pluie();
    normale_construire();
    couleurs_heures();
    couleurs_jours();
    couleurs_pluie();
    normale_couleurs();
}

void peindre() {
    switch (s_page) {
        case METEO_PAGE_JOUR: {
            const int n = std::min(previsions_heures_lisibles(), kHeuresMontrees);
            peindre_heures(n);
            peindre_carte_haut(n);
            break;
        }
        case METEO_PAGE_JOURS:
            peindre_jours();
            break;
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

}  // namespace

void meteo_ouvrir(int page) {
    MeteoUI& u = g_meteo_ui;
    if (u.popup == nullptr) return;
    if (s_h.courbe == nullptr) {
        construire();
        s_pages.popup = u.popup;
        pages_brancher(&s_pages);
    }
    ciel_page_oublier_heure();
    meteo_afficher_page(page);
}

void meteo_afficher_page(int page) {
    const MeteoUI& u = g_meteo_ui;
    if (u.popup == nullptr) return;
    if (page < 0 || page >= nombre_pages()) page = METEO_PAGE_JOUR;
    s_page = page;
    for (int i = 0; i < METEO_NB_PAGES; i++) ui_hidden(u.page[i], i != page);
    pages_onglets(u.onglet, METEO_NB_PAGES, nullptr, nombre_pages(), page);
    peindre();
}

void meteo_normale_changee() {
    const MeteoUI& u = g_meteo_ui;
    if (u.popup == nullptr) return;
    if (!visible()) return;   // l'ouverture pose les onglets
    if (s_page != METEO_PAGE_NORMALE) {
        pages_onglets(u.onglet, METEO_NB_PAGES, nullptr, nombre_pages(), s_page);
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

void meteo_heure_choisie() {
    if (visible() && s_page == METEO_PAGE_JOUR) peindre_carte_haut(std::min(previsions_heures_lisibles(), kHeuresMontrees));
}

bool meteo_tuile_libre(lv_obj_t* bouton_appareil) {
    return bouton_appareil == nullptr || lv_obj_is_hidden(bouton_appareil);
}

void meteo_donnees_changees() {
    if (visible()) peindre();
}

// Changement de thème (theme_rejouer_ui, tab5_theme.cpp) : couleurs fixes, icônes
// (caches vidés : update_meteo_icon reprend la palette) ; la page seulement si le popup
// est affiché (sinon, son ouverture la repeint).
void meteo_rejouer_theme() {
    if (g_meteo_ui.popup == nullptr || s_h.courbe == nullptr) return;
    couleurs_heures();
    couleurs_jours();
    couleurs_pluie();
    normale_couleurs();
    for (Icone& i : s_h.icone) i.cond[0] = '\0';
    for (Icone& i : s_j.icone) i.cond[0] = '\0';
    s_icone_maintenant[0] = '\0';
    if (!visible()) return;
    pages_onglets(g_meteo_ui.onglet, METEO_NB_PAGES, nullptr, nombre_pages(), s_page);
    peindre();
}
