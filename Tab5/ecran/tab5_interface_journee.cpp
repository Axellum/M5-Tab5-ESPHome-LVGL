/**
 * [AI-CONTEXT]
 * @file tab5_interface_journee.cpp
 * @role Interface « Journée » de l'accueil (ADR-0090) : la première carte en grand à gauche, les
 *       quatre autres en grille à droite. Ce sont les cartes de l'accueil classique, déplacées
 *       et agrandies : prévisions des jours et des heures (g_day_slots, g_hour_slots), appareils
 *       d'une pièce (g_tuiles_ui.carte) et leurs cases (tab5_tuiles_cases.cpp, ADR-0066).
 *         - grande carte des prévisions : le premier jour ou la première heure de la page, et
 *           dessous la courbe des heures (zone_graphique), un trait sur l'heure qu'il est ;
 *         - grande carte d'une pièce : son premier appareil. Au-delà de cinq, la même coupe
 *           qu'ailleurs (disposition::disposer), la grande carte en dernier ;
 *         - le nom de la pièce, en haut de la grande carte ou au-dessus d'elle si elle est coupée.
 * @architecture_constraint Rien n'est dupliqué : ce fichier ne crée que la barre de gauche et le
 *       nom de la pièce. Toute autre propriété passe par changer_num() / changer_police(), donc
 *       est rendue en quittant ; le x des cartes d'appareils est reposé par peindre_cartes()
 *       (tab5_tuiles.cpp).
 * @ai_instruction Cotes du Tab5, dans le calque des cartes (y 240 de l'écran). Le rang des enfants
 *       lus par lv_obj_get_child() est celui des gabarits (forecast_*.yaml, switch_card.yaml) :
 *       tests/test_interface.py le vérifie.
 * @tests tests/test_interface.py ; captures accueil-journee-* (tools/rendu/ecrans.py)
 */
#include "tab5_interface_priv.h"
#include "tab5_internal.h"
#include "tab5_forecast.h"
#include "tab5_tuiles.h"
#include "lvgl.h"
#include <cstddef>
#include <cstring>

namespace interface_accueil {
namespace {

struct Rect {
    int16_t x, y, l, h;
};
constexpr int16_t kCalqueY = 240, kCalqueH = 480;
constexpr Rect kCartes[kPlacesTuiles] = {
    {152, 0, 408, 470}, {576, 72, 335, 192}, {925, 72, 335, 192}, {576, 278, 335, 192}, {925, 278, 335, 192}};
constexpr Rect kGrandeCoupee = {152, 72, 408, 398};  // le nom de la pièce au-dessus
constexpr int16_t kTexteGrande = 388, kTextePetite = 211;

// Ce qui bouge dans une carte ; une carte n'a pas tout.
enum Qui : uint8_t {
    ICONE_1,
    ICONE_2,
    BOUTON,
    TITRE,
    BAS,
    TEXTE_1,
    TEXTE_2,
    APPUI,
    GOUTTE,
    NB_QUI,
};
struct Cote {
    uint8_t qui;
    int16_t x, y, l, h;
};
// Relatives à l'alignement du YAML. [0] : la grande carte, [1] : une petite.
constexpr Cote kJourGrand[] = {
    {ICONE_1, -92, -85, kG, kG},
    {ICONE_2, -92, -85, kG, kG},
    {BOUTON, -92, -85, kG, kG},
    {TITRE, kG, 14, 300, 56},
    {BAS, 92, -265, 200, 130},
    {TEXTE_1, 0, -62, kG, kG},
    {TEXTE_2, 0, -4, kG, kG},
    {APPUI, kG, kG, 200, 130},
};
constexpr Cote kJourPetit[] = {
    {ICONE_1, -80, 15, kG, kG},
    {ICONE_2, -80, 15, kG, kG},
    {BOUTON, -80, 15, kG, kG},
    {TITRE, 72, 50, 190, 56},
    {BAS, 72, -29, 190, kG},
};
constexpr Cote kHeureGrand[] = {
    {ICONE_1, -92, -85, kG, kG},
    {ICONE_2, -92, -85, kG, kG},
    {BOUTON, -92, -85, kG, kG},
    {TITRE, kG, 14, 300, 56},
    {BAS, 92, -265, 200, 130},
    {TEXTE_1, -52, -62, kG, kG},
    {TEXTE_2, 72, kG, kG, kG},
    {GOUTTE, 40, kG, kG, kG},
};
constexpr Cote kHeurePetit[] = {
    {ICONE_1, -80, -6, kG, kG},
    {ICONE_2, -80, -6, kG, kG},
    {BOUTON, -80, -6, kG, kG},
    {TITRE, 62, 40, 190, 56},
    {BAS, 58, -14, kG, kG},
};
// Cartes d'appareils : ICONE_1 la pastille, qui est aussi le bouton (ronde : hauteur seule), TITRE
// le cadre du nom, TEXTE_1 l'état.
constexpr Cote kAppareilGrand[] = {
    {ICONE_1, kG, 100, kG, 176}, {TITRE, kG, 318, 388, 56}, {TEXTE_1, kG, 382, kG, kG}};
constexpr Cote kAppareilPetit[] = {
    {ICONE_1, -110, 50, kG, 92}, {TITRE, 54, 54, 211, kG}, {TEXTE_1, 116, 100, kG, kG}};

template <size_t N>
constexpr int nb(const Cote (&t)[N]) {
    int n = 0;
    for (const Cote& c : t) n += (c.x != kG) + (c.y != kG) + (c.l != kG) + (c.h != kG);
    return n;
}
constexpr int kPetites = kPlacesTuiles - 1;
// Les calques, puis chaque carte : ses cotes, sa cellule, ses polices, ses onglets et l'appui de la grande.
constexpr int kEcrituresJours = nb(kJourGrand) + 6 + 3 + 2 + kPetites * (nb(kJourPetit) + 6 + 1);
constexpr int kEcrituresHeures = nb(kHeureGrand) + 7 + 2 + 6 + 2 + kPetites * (nb(kHeurePetit) + 7 + 1 + 6);
constexpr int kEcrituresAppareils = nb(kAppareilGrand) + 3 + 2 + 2 + kPetites * (nb(kAppareilPetit) + 3 + 2 + 2);
constexpr int kEcritures = 3 * 2 + kEcrituresJours + kEcrituresHeures + kEcrituresAppareils;

lv_obj_t* s_barre = nullptr;  // fond de la barre de gauche
lv_obj_t* s_piece = nullptr;  // nom de la pièce, sur le calque des appareils
bool s_piece_page = false;    // sur la page nue, au-dessus de la grande carte coupée

lv_obj_t* parent(lv_obj_t* o) { return o != nullptr ? lv_obj_get_parent(o) : nullptr; }
lv_obj_t* enfant(lv_obj_t* o, int32_t i) { return o != nullptr ? lv_obj_get_child(o, i) : nullptr; }

template <size_t N>
void poser(const Cote (&t)[N], lv_obj_t* const (&o)[NB_QUI]) {
    for (const Cote& c : t) {
        if (c.x != kG) changer_num(o[c.qui], LV_STYLE_X, cote_x(c.x));
        if (c.y != kG) changer_num(o[c.qui], LV_STYLE_Y, cote_y(c.y));
        if (c.l != kG) changer_num(o[c.qui], LV_STYLE_WIDTH, cote_x(c.l));
        if (c.h != kG) changer_num(o[c.qui], LV_STYLE_HEIGHT, cote_y(c.h));
    }
}

// La grande carte fonce sous le doigt sans rétrécir : la courbe, posée sur sa cellule, en dépasserait.
void sans_retrait(lv_obj_t* corps) {
    for (lv_style_prop_t prop : {LV_STYLE_TRANSFORM_SCALE_X, LV_STYLE_TRANSFORM_SCALE_Y}) changer_appui(corps, prop, LV_SCALE_NONE);
}

// La cellule d'une prévision, et le fond de carte qui la remplit.
void cellule(lv_obj_t* corps, int p) {
    const Rect& r = kCartes[p];
    lv_obj_t* const c = parent(corps);
    changer_num(c, LV_STYLE_X, cote_x(r.x));
    changer_num(c, LV_STYLE_Y, cote_y(r.y));
    for (lv_obj_t* o : {c, corps}) {
        changer_num(o, LV_STYLE_WIDTH, cote_x(r.l));
        changer_num(o, LV_STYLE_HEIGHT, cote_y(r.h));
    }
}

void jour(int p) {
    const InterfaceUI& u = g_interface_ui;
    const WeatherDaySlot& s = g_day_slots[p];
    lv_obj_t* const bas = parent(s.max_lbl);
    lv_obj_t* const o[NB_QUI] = {s.icon_l1, s.icon_l2, g_tuiles_ui.jour_bouton[p], parent(s.day_lbl), bas,
                                 s.max_lbl, s.min_lbl, enfant(bas, 2), nullptr};
    cellule(parent(s.icon_l1), p);
    changer_police(s.day_lbl, police(u.texte_45));
    if (p > 0) {
        poser(kJourPetit, o);
        return;
    }
    poser(kJourGrand, o);
    sans_retrait(parent(s.icon_l1));
    changer_police(s.max_lbl, police(u.chiffres_55));
    changer_police(s.min_lbl, police(u.texte_45));
}

void heure(int p) {
    const InterfaceUI& u = g_interface_ui;
    const WeatherHourSlot& s = g_hour_slots[p];
    lv_obj_t* const bas = parent(s.temp_lbl);
    lv_obj_t* const corps = parent(s.icon_l1);
    lv_obj_t* const o[NB_QUI] = {s.icon_l1, s.icon_l2, g_tuiles_ui.heure_bouton[p], parent(s.time_lbl), bas,
                                 s.temp_lbl, s.prob_lbl, nullptr, enfant(bas, 0)};
    cellule(corps, p);
    changer_num(corps, LV_STYLE_Y, 0);
    changer_police(s.time_lbl, police(u.texte_45));
    // L'heure et le bas de la carte sont des onglets à cheval sur elle : ici, posés dessus.
    for (lv_obj_t* onglet : {parent(s.time_lbl), bas})
        for (lv_style_prop_t prop : {LV_STYLE_BG_OPA, LV_STYLE_BORDER_OPA, LV_STYLE_SHADOW_OPA})
            changer_num(onglet, prop, LV_OPA_TRANSP);
    if (p > 0) {
        poser(kHeurePetit, o);
        return;
    }
    poser(kHeureGrand, o);
    sans_retrait(corps);
    changer_police(s.temp_lbl, police(u.chiffres_55));
}

void appareil(int p) {
    const TuilesUI& t = g_tuiles_ui;
    const Rect& r = kCartes[p];
    lv_obj_t* const carte = t.carte[p];
    lv_obj_t* const o[NB_QUI] = {t.carte_pastille[p], nullptr, nullptr, parent(t.carte_nom[p]), nullptr,
                                 t.carte_etat[p], nullptr, nullptr, nullptr};
    changer_num(carte, LV_STYLE_Y, cote_y(r.y));  // son x : peindre_cartes()
    changer_num(carte, LV_STYLE_WIDTH, cote_x(r.l));
    changer_num(carte, LV_STYLE_HEIGHT, cote_y(r.h));
    if (p == 0) poser(kAppareilGrand, o);
    else poser(kAppareilPetit, o);
    const int32_t rond = cote_y(p == 0 ? 176 : 92);
    changer_num(o[ICONE_1], LV_STYLE_WIDTH, rond);
    changer_num(o[ICONE_1], LV_STYLE_RADIUS, rond / 2);
    if (p == 0) {
        for (lv_obj_t* l : {t.carte_nom[p], t.carte_etat[p]}) changer_police(l, police(g_interface_ui.texte_45));
        return;
    }
    changer_num(t.carte_nom[p], LV_STYLE_ALIGN, LV_ALIGN_LEFT_MID);
    changer_num(t.carte_etat[p], LV_STYLE_ALIGN, LV_ALIGN_TOP_LEFT);
}

void sur_piece(lv_event_t* e) {
    if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED) roue_navigation_ouvrir();
    else if (maison_titre_appui_valide() && g_interface_ui.maison != nullptr) g_interface_ui.maison();
}

// Les calques des cartes passent devant la barre et la bande sans rien leur prendre : seules
// les cartes reçoivent le doigt. La tuile − / + de même, à côté d'Ok Nabu et des plantes, et la
// courbe : l'appui est celui de la carte qui la porte.
void traverser(bool traverse) {
    const TuilesUI& t = g_tuiles_ui;
    for (lv_obj_t* o : {t.calque_jours, t.calque_heures, t.calque_ha, g_interface_ui.widget[IW_CLIMAT],
                        g_interface_ui.widget[IW_COURBE]})
        if (o != nullptr) lv_obj_set_clickable(o, !traverse);
}

// Le premier jour au-dessus de sa courbe, ou au milieu de la carte quand la page n'en a pas
// (jours 5 à 14 : la courbe est celle des heures à venir).
void hauteur_jour(bool courbe) {
    const WeatherDaySlot& s = g_day_slots[0];
    const int32_t plus = courbe ? 0 : cote_y(75);
    for (lv_obj_t* o : {s.icon_l1, s.icon_l2, g_tuiles_ui.jour_bouton[0]})
        if (o != nullptr) ui_style_num(o, LV_STYLE_Y, cote_y(-85) + plus);
    if (s.max_lbl != nullptr) ui_style_num(parent(s.max_lbl), LV_STYLE_Y, cote_y(-265) + plus);
}

// Avant les premières prévisions, le texte du YAML : sans sa barre, que la police des grands
// chiffres n'a pas.
void sans_prevision(const char* de, const char* vers) {
    lv_obj_t* const l = g_day_slots[0].max_lbl;
    if (l != nullptr && std::strcmp(lv_label_get_text(l), de) == 0) lv_label_set_text(l, vers);
}

}  // namespace

int journee_ecritures() { return kEcritures; }

void journee_entrer() {
    const TuilesUI& t = g_tuiles_ui;
    lv_obj_t* const page = parent(g_interface_ui.panneau);
    // Avant traverser() : au démarrage, le repérage des boutons verre (2 s plus tard) ne verrait
    // plus la courbe ni la carte du climat, qui garderaient l'accueil classique sans effet d'appui.
    boutons_verre_marquer(page);
    s_barre = ui_rectangle(page, LV_OPA_COVER, 0);
    lv_obj_move_to_index(s_barre, 0);
    ui_poser(s_barre, 0, 0, cote_x(132), kEcranH);
    for (lv_obj_t* c : {t.calque_jours, t.calque_heures, t.calque_ha}) {
        changer_num(c, LV_STYLE_Y, cote_y(kCalqueY));
        changer_num(c, LV_STYLE_HEIGHT, cote_y(kCalqueH));
    }
    for (int p = 0; p < kPlacesTuiles; p++) {
        if (g_day_slots[p].day_lbl != nullptr) jour(p);
        if (g_hour_slots[p].time_lbl != nullptr) heure(p);
        if (t.carte[p] != nullptr) appareil(p);
    }
    sans_prevision("-- / ", "--");
    traverser(true);
    s_piece = lv_label_create(t.calque_ha);
    lv_label_set_text(s_piece, "");
    lv_label_set_long_mode(s_piece, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(s_piece, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_clickable(s_piece, true);
    lv_obj_add_event_cb(s_piece, sur_piece, LV_EVENT_SHORT_CLICKED, nullptr);
    lv_obj_add_event_cb(s_piece, sur_piece, LV_EVENT_LONG_PRESSED, nullptr);
}

void journee_quitter() {
    lv_obj_t* const courbe = g_interface_ui.widget[IW_COURBE];
    lv_obj_t* const page = parent(g_interface_ui.panneau);
    if (parent(courbe) != page) lv_obj_set_parent(courbe, page);  // son rang : quitter()
    sans_prevision("--", "-- / ");
    traverser(false);
    for (lv_obj_t** o : {&s_barre, &s_piece}) {
        if (*o != nullptr) lv_obj_delete(*o);
        *o = nullptr;
    }
}

void couleur_piece() {
    ui_text_color(s_piece, s_piece_page ? couleur_lisible_page(UIColor.INFO, kContrasteGros) : UIColor.INFO);
}

void journee_theme() {
    // Le fond du thème, un peu plus sombre : une couleur pleine, sans mélange à chaque dessin.
    const lv_opa_t noir = theme_est_clair() ? LV_OPA_10 : LV_OPA_20;
    ui_style_couleur(s_barre, LV_STYLE_BG_COLOR, lv_color_mix(lv_color_black(), lv_color_hex(UIColor.BG), noir));
    couleur_piece();
}

void journee_cartes() {
    tuiles_replacer();
    tuiles_peindre_meteo();
    // Le premier jour s'écrit autrement sur la grande carte (refresh_daily_forecast).
    forecast_rejouer_theme(g_tuiles_ui.police_meteo, g_tuiles_ui.police_meteo_petite);
}

void journee_peindre(const char* piece) {
    const InterfaceUI& u = g_interface_ui;
    if (piece[0] != '\0') {
        const lv_font_t* f = police(u.texte_45);
        lv_point_t t{0, 0};
        for (const lv_font_t* essai : {police(u.style_date), police(u.style_titre)}) {
            if (essai == nullptr) continue;
            f = essai;
            lv_text_get_size(&t, piece, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (t.x <= cote_x(kTexteGrande)) break;
        }
        if (lv_obj_get_style_text_font(s_piece, LV_PART_MAIN) != f) lv_obj_set_style_text_font(s_piece, f, LV_PART_MAIN);
        ui_text(s_piece, piece);
        const int32_t h = lv_font_get_line_height(f);
        ui_poser(s_piece, cote_x(162), cote_y(37) - h / 2, cote_x(kTexteGrande), h);
        return;
    }
    const int page = g_central_ctx.forecast_page;
    lv_obj_t* const carte = page < 2 ? parent(parent(g_hour_slots[0].icon_l1)) : parent(parent(g_day_slots[0].icon_l1));
    lv_obj_t* const courbe = u.widget[IW_COURBE];
    if (page <= 2 && carte != nullptr && parent(courbe) != carte) lv_obj_set_parent(courbe, carte);
    if (page >= 2) hauteur_jour(page == 2);
}

}  // namespace interface_accueil

void interface_carte(int p, bool coupee, CartePlace& q) {
    using namespace interface_accueil;
    if (!interface_journee() || p < 0 || p >= kPlacesTuiles) return;
    const Rect& r = p == 0 && coupee ? kGrandeCoupee : kCartes[p];
    q = CartePlace{cote_x(r.x), cote_y(r.y), cote_x(r.l), cote_y(r.h)};
    if (p != 0 || coupee == s_piece_page) return;
    s_piece_page = coupee;
    couleur_piece();
}

int32_t interface_carte_texte(int p, int32_t classique) {
    using namespace interface_accueil;
    if (!interface_journee()) return classique;
    return cote_x(p == 0 ? kTexteGrande : kTextePetite);
}
