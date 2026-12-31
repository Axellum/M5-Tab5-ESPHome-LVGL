/**
 * [AI-CONTEXT]
 * @file tab5_interface.cpp
 * @role Interfaces de l'accueil au choix (ADR-0090). « Alertes » : la grande carte
 *       (interface_panneau) à la place de l'horloge et de la carte centrale.
 *         - une ou deux alertes à lire : des bandes de couleur, les plus graves d'abord ; le
 *           rond de droite les marque lues, un appui ailleurs ouvre le popup Alertes ; au-delà
 *           de deux, elles se relaient au tour de la carte centrale (tab5_central_rotator_auto) ;
 *         - aucune : la courbe des heures (zone_graphique, tab5_zone_gauche.cpp) ;
 *         - dessous, une ou deux lignes : la pluie, puis le planning, l'info, le nom de la
 *           pièce ou le titre de page ; une réponse vocale prend toute la place.
 *       « Journée » : la même carte en une bande (kForme), une alerte ou deux côte à côte, sinon
 *       une ligne ; ses cartes sont dans tab5_interface_journee.cpp.
 * @architecture_constraint Rien n'est dupliqué : la carte centrale est masquée mais continue
 *       de vivre (tab5_central.cpp garde les drapeaux, les textes et leurs minuteurs) ; la
 *       grande carte RELIT ces textes. Chaque propriété changée sur un widget de l'accueil
 *       passe par changer(), qui la note ; quitter() rend tout dans l'ordre inverse.
 * @memory_constraint L'interface classique ne coûte rien : ni objet, ni minuteur, ni mémoire.
 *       Les autres, une à la fois : un bloc (Etat), la liste de ce qui a changé et 24 à 26 petits
 *       objets en PSRAM (lv_malloc), créés en entrant, détruits en sortant.
 * @performance_constraint peindre() relit l'état quatre fois par seconde, en calcule
 *       l'empreinte et ne touche à LVGL que si elle a changé : au repos, rien n'est redessiné.
 * @ai_instruction Cotes : celles du Tab5 (1280 × 720), ramenées à l'écran de la carte par
 *       cote_x() / cote_y(). Icônes : MDI_CODE_TARGETS (tools/check_tab5_code_rules.py).
 * @tests tests/test_interface.py ; captures accueil-interface-* et accueil-journee-*
 *        (tools/rendu/ecrans.py)
 */
#include "tab5_interface_priv.h"
#include "tab5_internal.h"
#include "tab5_geometrie.h"
#include "tab5_registry.h"
#include "tab5_style_meteo.h"
#include "tab5_roue.h"
#include "lvgl.h"
#include <algorithm>
#include <cstring>
#include <utility>

InterfaceUI g_interface_ui;

using namespace interface_accueil;

namespace {

InterfaceAccueil s_choix = InterfaceAccueil::CLASSIQUE;
InterfaceAccueil s_montree = InterfaceAccueil::CLASSIQUE;

// ─── Place des widgets dans chaque interface ───────────────────────────────────────────
// Cotes du Tab5, relatives à l'alignement que chaque widget a dans le YAML. kG : inchangé.
struct Place {
    InterfaceWidget w;
    int16_t x, y, l, h;
};
constexpr Place kPlacesAlertes[] = {
    {IW_HORLOGE, -418, 4, kG, kG},  // TOP_MID : x 22 à 423, la colonne de gauche
    {IW_HEURES, 22, 4, kG, 128},
    {IW_MINUTES, 222, 4, kG, 128},
    {IW_DATE, 22, 132, kG, 54},
    {IW_FROID, 388, 4, kG, kG},
    {IW_CLIMAT, 20, 186, kG, 142},
    {IW_RANGEE_SALON, kG, -39, kG, kG},
    {IW_RANGEE_SERRE, kG, -39, kG, kG},
    {IW_TEMP_GAUCHE, kG, 0, kG, kG},
    {IW_TEMP_DROITE, kG, 0, kG, kG},
    {IW_MOINS, kG, kG, 64, kG},
    {IW_PLUS, kG, kG, 64, kG},
    {IW_BOUTON_MAISON, 1135, 20, kG, kG},
    {IW_BOUTON_REGLAGES, 1135, 129, kG, kG},
    {IW_BOUTON_MANETTE, 1135, 238, kG, kG},
    {IW_VOCAL, 0, 338, 345, 78},
    {IW_MICRO, 145, 4, kG, kG},
    {IW_MICRO_APPUI, 125, 0, 110, 78},
    {IW_DOMO, 20, 3, 100, 72},
    {IW_DISCU, 240, 3, 100, 72},
    {IW_NABU, 354, 341, 300, kG},
    {IW_NABU_ECOUTE, kG, kG, 296, kG},
    {IW_NABU_A, kG, kG, 296, kG},
    {IW_NABU_B, kG, kG, 296, kG},
    {IW_NABU_PASTILLES, 354, 417, 300, kG},
    {IW_LECTEUR_MINI, 354, 341, 300, kG},
    {IW_RANGEE, 216, 342, kG, kG},  // TOP_MID : x 656 à 1056
    {IW_RANGEE_APPUI, 216, 342, kG, kG},
    {IW_RANGEE_PASTILLES, 216, 417, kG, kG},
    {IW_COURBE, 440, 20, 680, 156},
    {IW_REGLABLES, 440, 110, kG, kG},  // la liste de la tuile − / +, à sa droite
};
constexpr Place kPlacesJournee[] = {
    // La barre de gauche, de haut en bas.
    {IW_BOUTON_MAISON, 10, 10, 112, 100},
    {IW_BOUTON_REGLAGES, 10, 123, 112, 100},
    {IW_BOUTON_MANETTE, 10, 236, 112, 100},
    {IW_VOCAL, 0, 360, 132, 360},
    {IW_DOMO, 10, 9, 112, 100},
    {IW_MICRO, 31, 139, kG, kG},
    {IW_MICRO_APPUI, 10, 117, 112, 114},
    {IW_DISCU, 10, 239, 112, 100},
    // L'horloge, au-dessus de la grande carte.
    {IW_HORLOGE, -284, 33, kG, kG},  // TOP_MID : x 156 à 557
    {IW_HEURES, 156, 33, kG, 128},
    {IW_MINUTES, 356, 33, kG, 128},
    {IW_DATE, 156, 161, kG, 54},
    {IW_FROID, 522, 33, kG, kG},
    // À droite : les températures et les plantes, puis Ok Nabu et la tuile − / +.
    {IW_CLIMAT, 576, 8, 684, 170},
    {IW_RANGEE_SALON, 2, -41, kG, kG},
    {IW_RANGEE_SERRE, -318, -41, kG, kG},
    {IW_TEMP_GAUCHE, 0, 12, 182, kG},
    {IW_TEMP_DROITE, -316, 12, 182, kG},
    {IW_CLIM_TUILE, 158, kG, 368, kG},
    {IW_MOINS, kG, kG, 68, kG},
    {IW_PLUS, kG, kG, 68, kG},
    {IW_RANGEE, 461, 13, 318, kG},  // TOP_MID : x 942 à 1260
    {IW_RANGEE_APPUI, 461, 13, 318, kG},
    {IW_RANGEE_PASTILLES, 461, 88, kG, kG},
    {IW_NABU, 576, 106, 300, kG},
    {IW_NABU_ECOUTE, kG, kG, 296, kG},
    {IW_NABU_A, kG, kG, 296, kG},
    {IW_NABU_B, kG, kG, 296, kG},
    {IW_NABU_PASTILLES, 576, 183, 300, kG},
    {IW_LECTEUR_MINI, 576, 106, 300, kG},
    // Sous la bande.
    {IW_PAGINATION, 763, 281, kG, kG},
    {IW_PERIMEES, kG, 281, kG, kG},  // 26 px de haut sur chaque carte : à 283, il mordait sur les cartes de la 7B
    {IW_COURBE, 0, 256, 408, 206},  // dans la grande carte des prévisions (journee_peindre)
};

// La carte qui remplace la carte centrale.
struct Forme {
    int32_t x, y, l, h;
    int32_t bande1, bande2;    // hauteur d'une alerte : seule, ou chacune des deux
    int32_t courbe;            // la courbe des heures, sans alerte (0 : elle est ailleurs)
    int32_t icone_x, texte_x;  // milieu des icônes, début des textes
    int32_t rond;              // le bouton « vu »
    int32_t ecart;             // 0 : les deux alertes l'une sous l'autre ; sinon côte à côte
};
constexpr Forme kFormes[] = {
    {acc_x(440), acc_y(20), acc_x(680), acc_y(308), acc_y(136), acc_y(112), acc_y(158), acc_x(62), acc_x(116), acc_y(72), 0},
    {acc_x(576), acc_y(196), acc_x(684), acc_y(84), acc_y(84), acc_y(84), 0, acc_x(48), acc_x(92), acc_y(60), acc_x(14)},
};
const Forme& forme() { return kFormes[interface_journee() ? 1 : 0]; }
constexpr int32_t kBord = acc_x(24);
constexpr int32_t kRayonMax = 36;           // cadre très arrondi (Capsule) : le joint reste droit
constexpr int kBandes = 2;
constexpr int kLignes = 2;

constexpr uint32_t kRelectureMs = 250;

// ─── État, en PSRAM, seulement quand la grande carte est là ────────────────────────────

// Ce que la grande carte montre : mis à zéro d'un bloc avant d'être rempli, son empreinte est
// celle de ses octets.
struct Bande {
    int32_t cle;
    int32_t niveau;            // 1 jaune, 2 orange, 3 rouge
    const lv_font_t* police;
    char glyphe[8];
    char texte[160];
    char compte[16];           // « 3/6 », vide jusqu'à deux alertes
    int32_t sans_rond;         // vigilance sans identifiant : HA ne sait pas la marquer lue
};
struct Ligne {
    const lv_font_t* police_icone;
    const lv_font_t* police;   // nulle : la police moyenne
    uint32_t couleur_icone;
    int32_t plusieurs;         // réponse vocale (Vue::vocal) : à la ligne, dans toute la place
    char glyphe[8];
    char texte[192];
    char droite[96];
};
struct Vue {
    int32_t nb;
    int32_t nl;
    int32_t page;              // « Journée » : la page de la météo, -1 une pièce
    char piece[96];            // et le nom de la pièce
    Bande bande[kBandes];
    Ligne ligne[kLignes];
    char vocal[512];           // réponse vocale : plus longue que ce que la place peut montrer
};
constexpr int kAlertesMax = kHaAlertSlotCount + 1;  // les bandeaux de HA et la vigilance

// Une propriété locale changée sur un widget de l'accueil, et ce qu'elle valait.
struct Ecriture {
    lv_obj_t* o;
    lv_style_value_t avant;
    lv_style_prop_t prop;
    bool avait;
    bool appui;  // celle de l'état pressé
};
struct BandeUI {
    lv_obj_t *fond, *bas, *icone, *titre, *texte, *compte, *rond, *coche;
};
struct LigneUI {
    lv_obj_t *icone, *texte, *droite;
};
// Autant d'écritures que de cotes données dans la table, plus celles d'entrer() et, pour
// « Journée », de journee_entrer().
template <size_t N>
constexpr int nb_cotes(const Place (&t)[N]) {
    int n = 0;
    for (const Place& p : t) n += (p.x != kG) + (p.y != kG) + (p.l != kG) + (p.h != kG);
    return n;
}
constexpr int kAutresEcritures = 20;
struct Etat {
    int nb_ecritures, ecritures_max;
    Ecriture* ecritures;
    lv_timer_t* minuteur;
    BandeUI bande[kBandes];
    LigneUI ligne[kLignes];
    lv_obj_t* trait[2];        // sous la courbe ou entre deux bandes ; entre deux lignes
    int8_t cle[kBandes];       // l'alerte de chaque bande (InterfaceUI::lue)
    int8_t appuyee;            // celle de la bande touchée, au moment où le doigt se pose
    int32_t bas_bandes;        // sous lui, les lignes
    uint32_t empreinte;        // de ce qui est peint ; 0 : tout repeindre
    uint32_t liste;            // de la liste des alertes : une autre liste repart de la tête
    int premiere;              // alerte de la première bande
    int suite;                 // ligne qui tourne
    uint32_t nom_ms;           // accueil « Appareils » : le nom de la pièce vient d'être remis en tête
    Bande alertes[kAlertesMax];  // calcul en cours : jamais sur la pile, jamais réalloué
    Vue vue;
};
Etat* s_e = nullptr;

}  // namespace

namespace interface_accueil {
namespace {
constexpr lv_style_selector_t etat(bool appui) { return static_cast<lv_style_selector_t>(appui ? LV_STATE_PRESSED : LV_STATE_DEFAULT); }
void changer(lv_obj_t* o, lv_style_prop_t prop, lv_style_value_t v, bool appui = false) {
    if (o == nullptr || s_e == nullptr) return;
    if (s_e->nb_ecritures >= s_e->ecritures_max) {
        ESP_LOGE("tab5.interface", "Trop de propriétés changées");
        return;
    }
    Ecriture& e = s_e->ecritures[s_e->nb_ecritures++];
    e.o = o;
    e.prop = prop;
    e.appui = appui;
    e.avait = lv_obj_get_local_style_prop(o, prop, &e.avant, etat(appui)) == LV_STYLE_RES_FOUND;
    lv_obj_set_local_style_prop(o, prop, v, etat(appui));
}
}  // namespace

void changer_num(lv_obj_t* o, lv_style_prop_t prop, int32_t n) {
    lv_style_value_t v;
    v.num = n;
    changer(o, prop, v);
}
// Seulement sous le doigt : ce que l'appui des boutons verre change (tab5_anim.cpp).
void changer_appui(lv_obj_t* o, lv_style_prop_t prop, int32_t n) {
    lv_style_value_t v;
    v.num = n;
    changer(o, prop, v, true);
}
void changer_police(lv_obj_t* o, const lv_font_t* f) {
    if (f == nullptr) return;
    lv_style_value_t v;
    v.ptr = f;
    changer(o, LV_STYLE_TEXT_FONT, v);
}

const lv_font_t* police(esphome::font::Font* f) { return f != nullptr ? f->get_lv_font() : nullptr; }

// La police du thème, lue dans son style : elle suit un changement de thème.
const lv_font_t* police(const lv_style_t* s) {
    lv_style_value_t v;
    if (s == nullptr || lv_style_get_prop(s, LV_STYLE_TEXT_FONT, &v) != LV_STYLE_RES_FOUND) return nullptr;
    return static_cast<const lv_font_t*>(v.ptr);
}

bool piece_affichee() { return g_central_ctx.ha_mode || g_central_ctx.forecast_page >= kPagesMeteo; }

}  // namespace interface_accueil

namespace {

void poser_police(lv_obj_t* o, const lv_font_t* f) {
    if (o == nullptr || f == nullptr || lv_obj_get_style_text_font(o, LV_PART_MAIN) == f) return;
    lv_obj_set_style_text_font(o, f, LV_PART_MAIN);
}
int32_t ligne_h(const lv_font_t* f) { return f != nullptr ? lv_font_get_line_height(f) : 0; }

lv_point_t taille(const char* txt, const lv_font_t* f, int32_t largeur = LV_COORD_MAX) {
    lv_point_t p{0, 0};
    if (f == nullptr) return p;
    lv_text_get_size(&p, txt, f, 0, 0, largeur, has_lvgl_recolor_markup(txt) ? LV_TEXT_FLAG_RECOLOR : LV_TEXT_FLAG_NONE);
    return p;
}

uint32_t empreinte(const void* d, size_t n) {
    uint32_t h = 2166136261u;
    const uint8_t* p = static_cast<const uint8_t*>(d);
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h != 0 ? h : 1;
}

// ─── Ce que la grande carte doit montrer ───────────────────────────────────────────────

void copier(char* dst, size_t cap, const char* src) { texte_ha_copier(dst, cap, src, std::strlen(src)); }
void glyphe(char (&dst)[8], const char* g) { snprintf(dst, sizeof(dst), "%s", g != nullptr ? g : ""); }

// Les alertes à lire, les plus graves d'abord (à gravité égale, la vigilance en tête).
int alertes(Bande out[kAlertesMax]) {
    const InterfaceUI& u = g_interface_ui;
    int n = 0;
    const int vigilance = central_vigilance_a_lire();
    if (vigilance > 0) {
        Bande& b = out[n++];
        b.cle = -1;
        b.niveau = vigilance;
        VigilanceResume r;
        const bool detail = vigilance_resume(r);
        const char* titre = vigilance == 3 ? tr("Vigilance Rouge") : (vigilance == 2 ? tr("Vigilance Orange") : tr("Vigilance Jaune"));
        if (detail) snprintf(b.texte, sizeof(b.texte), tr("%s : %s"), titre, r.noms);
        else snprintf(b.texte, sizeof(b.texte), "%s", titre);
        b.police = police(detail ? u.icone_alerte : u.icone_70);
        glyphe(b.glyphe, detail ? r.glyphe : "\U000F0E81");  // bell-alert-outline
        b.sans_rond = u.vigilance_id != nullptr && u.vigilance_id->empty();
    }
    CentraleAlerte a[kHaAlertSlotCount];
    const int m = central_alertes(a);
    for (int i = 0; i < m; i++) {
        Bande& b = out[n++];
        b.cle = a[i].slot;
        b.niveau = a[i].niveau;
        copier(b.texte, sizeof(b.texte), a[i].texte);
        b.police = police(u.icone_70);
        glyphe(b.glyphe, a[i].froid ? "\U000F0290" : "\U000F0E81");  // fridge, bell-alert-outline
    }
    // Tri par insertion, stable : cinq alertes au plus.
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && out[j].niveau > out[j - 1].niveau; j--) std::swap(out[j], out[j - 1]);
    return n;
}

const char* texte_de(lv_obj_t* lbl) {
    const char* t = lbl != nullptr ? lv_label_get_text(lbl) : nullptr;
    return t != nullptr ? t : "";
}

void icone(Ligne& l, const char* g, const lv_font_t* f, uint32_t couleur) {
    glyphe(l.glyphe, g);
    l.police_icone = f;
    l.couleur_icone = couleur;
}

bool ligne_pluie(Ligne& l) {
    const InterfaceUI& u = g_interface_ui;
    int niveau = -2;
    const char* t = pluie_phrase_lue(niveau);
    if (niveau == 0) t = tr("Pas de pluie dans l'heure");
    if (t[0] == '\0') return false;
    // La goutte ou le flocon de la carte centrale, et sa couleur.
    const lv_color_t c = lv_obj_get_style_text_color(u.icone_pluie, LV_PART_MAIN);
    icone(l, texte_de(u.icone_pluie), police(u.icone_alerte),
          (static_cast<uint32_t>(c.red) << 16) | (static_cast<uint32_t>(c.green) << 8) | c.blue);
    snprintf(l.texte, sizeof(l.texte), "%s", t);
    return true;
}

// « Auj. : 09:00-17:30   |   Dem. : … » : une moitié à gauche, l'autre à droite, et le
// deux-points en moins. Les balises de couleur (#RRGGBB …#) restent.
void moitie(char* dst, size_t cap, const char* src, size_t n) {
    size_t k = 0;
    for (size_t i = 0; i < n && k + 1 < cap; i++) {
        if (i + 2 < n && src[i] == ' ' && src[i + 1] == ':' && src[i + 2] == ' ') i += 2;
        dst[k++] = src[i];
    }
    // Trop long : jamais un accent coupé en deux.
    if (k + 1 >= cap) {
        while (k > 0 && (static_cast<uint8_t>(dst[k - 1]) & 0xC0) == 0x80) k--;
        if (k > 0 && static_cast<uint8_t>(dst[k - 1]) >= 0xC0) k--;
    }
    dst[k] = '\0';
}

bool ligne_planning(Ligne& l) {
    const InterfaceUI& u = g_interface_ui;
    const char* t = texte_de(u.planning);
    if (t[0] == '\0') return false;
    icone(l, "\U000F0E17", police(u.icone_70), UIBandeau.TEXT_DIM);  // calendar-month
    static constexpr char kSeparateur[] = "   |   ";
    const char* s = std::strstr(t, kSeparateur);
    moitie(l.texte, sizeof(l.texte), t, s != nullptr ? static_cast<size_t>(s - t) : std::strlen(t));
    if (s != nullptr) {
        s += sizeof(kSeparateur) - 1;
        moitie(l.droite, sizeof(l.droite), s, std::strlen(s));
    }
    return true;
}

bool ligne_info(Ligne& l) {
    const char* t = central_info_reste();
    if (t[0] == '\0') return false;
    icone(l, "\U000F07D0", police(g_interface_ui.icone_70), UIBandeau.TEXT_DIM);  // home-assistant
    copier(l.texte, sizeof(l.texte), t);
    return true;
}

// Vigilance déjà lue (elle court toujours), ou source muette.
bool ligne_vigilance(Ligne& l) {
    const InterfaceUI& u = g_interface_ui;
    if (!g_central_ctx.has_mf_alerts || central_vigilance_a_lire() > 0) return false;
    if (g_central_ctx.vigilance_inconnue) {
        icone(l, "\U000F0A39", police(u.icone_alerte), UIBandeau.TEXT_DIM);  // cloud-question
        snprintf(l.texte, sizeof(l.texte), "%s", tr("Vigilances inconnues"));
        return true;
    }
    VigilanceResume r;
    if (!vigilance_resume(r)) return false;
    icone(l, r.glyphe, police(u.icone_alerte),
          r.niveau == 3 ? UIBandeau.ERROR : (r.niveau == 2 ? UIBandeau.WARNING : UIBandeau.GOLD));
    snprintf(l.texte, sizeof(l.texte), "%s", r.noms);
    return true;
}

// Accueil « Appareils » (ADR-0089) : le nom de la pièce est une ligne du tour, en tête. Il ne
// dépend pas du rotateur de la carte centrale, masquée mais vivante : il en suivait le rythme,
// absent au démarrage et au réveil. « Journée » l'a déjà sur sa grande carte.
bool nom_dans_le_tour() { return g_central_ctx.ha_mode && g_central_ctx.accueil_appareils && !interface_journee(); }

bool ligne_piece(Ligne& l) {
    const InterfaceUI& u = g_interface_ui;
    const char* t = texte_de(u.titre);
    if (t[0] == '\0') return false;
    icone(l, "\U000F04B9", police(u.icone_70), UIBandeau.TEXT_DIM);  // sofa
    l.police = police(u.style_date);
    snprintf(l.texte, sizeof(l.texte), "%s", t);
    return true;
}

// La ligne qui s'impose en bas : le planning du jour touché, sinon le titre de page ou le
// nom de la pièce.
bool ligne_imposee(Ligne& l) {
    const InterfaceUI& u = g_interface_ui;
    if (temp_planning_active()) return ligne_planning(l);
    if (nom_dans_le_tour()) return false;
    if (u.titre_cadre == nullptr || lv_obj_is_hidden(u.titre_cadre)) return false;
    const char* t = texte_de(u.titre);
    if (t[0] == '\0') return false;
    if (piece_affichee()) return !interface_journee() && ligne_piece(l);  // « Journée » : déjà sur la grande carte
    icone(l, "\U000F0E17", police(u.icone_70), UIBandeau.TEXT_DIM);  // calendar-month
    snprintf(l.texte, sizeof(l.texte), "%s", t);
    return true;
}

int lignes(Ligne out[kLignes], int place) {
    const InterfaceUI& u = g_interface_ui;
    if (g_central_ctx.vocal_shown) {
        icone(out[0], "\U000F06A9", police(u.icone_70), UIBandeau.INFO);  // robot
        out[0].plusieurs = 1;
        copier(s_e->vue.vocal, sizeof(s_e->vue.vocal), texte_de(u.vocal));
        return 1;
    }
    int n = 0;
    if (place == 2 && ligne_pluie(out[n])) n++;
    if (ligne_imposee(out[n])) return n + 1;
    // Le reste se relaie sur la dernière ligne ; la pluie aussi quand il n'y en a qu'une.
    bool (*const tour[])(Ligne&) = {ligne_piece, ligne_pluie, ligne_planning, ligne_info, ligne_vigilance};
    constexpr int kTour = sizeof(tour) / sizeof(tour[0]);
    for (int essai = 0; essai < kTour; essai++) {
        const int k = (s_e->suite + essai) % kTour;
        if ((k == 0 && !nom_dans_le_tour()) || (k == 1 && place == 2) || (k == 2 && g_central_ctx.planning_off)) continue;
        if (!tour[k](out[n])) continue;
        s_e->suite = k;
        return n + 1;
    }
    return n;
}

// ─── Dessin ────────────────────────────────────────────────────────────────────────────

lv_obj_t* libelle() {
    lv_obj_t* l = lv_label_create(g_interface_ui.panneau);
    lv_label_set_text(l, "");
    lv_obj_set_clickable(l, false);
    lv_obj_set_hidden(l, true);
    return l;
}

void ecrire(lv_obj_t* l, const char* txt, const lv_font_t* f, uint32_t couleur) {
    poser_police(l, f);
    set_label_text_utf8(l, txt);
    ui_text_color(l, couleur);
}

// Une icône, son milieu en (cx, cy).
void ecrire_icone(lv_obj_t* l, const char* g, const lv_font_t* f, uint32_t couleur, int32_t cx, int32_t cy) {
    ecrire(l, g, f, couleur);
    const lv_point_t t = taille(g, f);
    ui_poser(l, cx - t.x / 2, cy - t.y / 2, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
}

// Un texte dans (l × h), « … » s'il n'y tient pas.
void poser_borne(lv_obj_t* l, int32_t x, int32_t y, int32_t largeur, int32_t hauteur) {
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    ui_poser(l, x, y, largeur, hauteur);
}

// Un texte à la ligne dans (l × h), centré sur cy : la police `f`, `repli` s'il n'y tient pas,
// puis « … ».
void ecrire_dans(lv_obj_t* o, const char* t, const lv_font_t* f, const lv_font_t* repli, uint32_t couleur, int32_t x,
                 int32_t cy, int32_t l, int32_t h) {
    int32_t voulue = 0, max = 0;
    for (const lv_font_t* essai : {f, repli}) {
        f = essai;
        const int32_t hl = ligne_h(f);
        max = hl > 0 ? h / hl * hl : h;
        voulue = taille(t, f, l).y;
        if (voulue <= max) break;
    }
    const int32_t hauteur = std::min(voulue, max);
    ecrire(o, t, f, couleur);
    poser_borne(o, x, cy - hauteur / 2, l, hauteur);
}

uint32_t couleur_niveau(int32_t niveau) {
    if (niveau >= 3) return UIColor.ERROR;
    if (niveau == 2) return UIColor.ALERT_ORANGE;
    // Le jaune officiel est criard en grande surface : à mi-chemin de l'orange du thème.
    return lv_color_to_u32(lv_color_mix(lv_color_hex(UIColor.ALERT_YELLOW), lv_color_hex(UIColor.ALERT_ORANGE), LV_OPA_50)) &
           0xFFFFFFu;
}

// Sur une bande : du fond de page ou du texte du thème, celui qui s'y lit le mieux.
// Si aucun des deux ne s'y lit (l'alerte rouge de quatre thèmes de fête, en clair, dont la page
// est aussi foncée que le texte), le ton clair des cartes.
uint32_t encre_sur(uint32_t fond) {
    const uint32_t c = couleur_contraste(UIColor.BG, fond) >= couleur_contraste(UIColor.TEXT_PRIMARY, fond)
                           ? UIColor.BG
                           : UIColor.TEXT_PRIMARY;
    const float lu = couleur_contraste(c, fond);
    return lu < kContrasteGros && couleur_contraste(UIColor.GLASS_HI_PAGE, fond) > lu ? UIColor.GLASS_HI_PAGE : c;
}

void cacher(const BandeUI& b) {
    for (lv_obj_t* o : {b.fond, b.bas, b.icone, b.titre, b.texte, b.compte, b.rond, b.coche}) ui_hidden(o, true);
}
void cacher(const LigneUI& l) {
    for (lv_obj_t* o : {l.icone, l.texte, l.droite}) ui_hidden(o, true);
}

// « Frigo cuisine : porte mal fermée, 9.1 °C » : le titre finit en `fin`, la suite commence
// en `suite` (0 : pas de séparation).
void separer(const char* t, size_t& fin, size_t& suite) {
    fin = suite = 0;
    for (const char* s : {" : ", ": ", " \xC2\xB7 "}) {
        const char* p = std::strstr(t, s);
        if (p == nullptr || p == t) continue;
        const size_t d = static_cast<size_t>(p - t);
        if (fin != 0 && d >= fin) continue;
        fin = d;
        suite = d + std::strlen(s);
    }
}

// Première lettre en majuscule (a-z, et les lettres latines accentuées de deux octets).
void majuscule(char* t) {
    const uint8_t a = static_cast<uint8_t>(t[0]), b = static_cast<uint8_t>(t[1]);
    if (a >= 'a' && a <= 'z') t[0] = static_cast<char>(a - 32);
    else if (a == 0xC3 && b >= 0xA0 && b <= 0xBE && b != 0xB7) t[1] = static_cast<char>(b - 0x20);
}

void peindre_bande(int i, const Bande& v, int nb, int32_t h, lv_point_t bord, int32_t rayon) {
    const InterfaceUI& u = g_interface_ui;
    const Forme& f = forme();
    const BandeUI& b = s_e->bande[i];
    const bool cote_a_cote = f.ecart > 0;
    const int32_t larg = cote_a_cote ? (f.l - (nb - 1) * f.ecart) / nb : f.l;
    const int32_t x = (cote_a_cote ? i * (larg + f.ecart) : 0) - bord.x;
    const int32_t y = (cote_a_cote ? 0 : i * h) - bord.y, cy = y + h / 2;
    const uint32_t fond = couleur_niveau(v.niveau), encre = encre_sur(fond);
    // En haut, les coins de la carte ; le bas toujours droit (pas de rayon par coin en LVGL 9 :
    // un rectangle droit couvre la moitié basse).
    ui_style_couleur(b.fond, LV_STYLE_BG_COLOR, fond);
    ui_style_couleur(b.bas, LV_STYLE_BG_COLOR, fond);
    ui_style_num(b.fond, LV_STYLE_RADIUS, rayon);
    if (cote_a_cote) {
        // Chaque alerte est sa propre carte, arrondie partout.
        ui_poser(b.fond, x, y, larg, h);
        ui_hidden(b.bas, true);
    } else {
        if (i == 0) ui_poser(b.fond, x, y, larg, h);
        else ui_hidden(b.fond, true);
        const int32_t haut = i == 0 ? h / 2 : 0;
        ui_poser(b.bas, x, y + haut, larg, h - haut);
    }
    // Le rond « vu » ; sans lui, le texte va jusqu'au bord. À deux côte à côte, la place est aux
    // textes : l'appui ouvre le popup Alertes, où elles se marquent lues.
    const bool serree = cote_a_cote && nb > 1;
    const bool rond = v.sans_rond == 0 && !serree;
    const int32_t kRond = f.rond, kTexteX = serree ? acc_x(86) : f.texte_x;
    ecrire_icone(b.icone, v.glyphe, v.police, encre, x + (serree ? acc_x(42) : f.icone_x), cy);
    const int32_t rx = x + larg - kBord + (rond ? -kRond : acc_x(serree ? 24 : 14));
    ui_hidden(b.rond, !rond);
    ui_hidden(b.coche, !rond);
    if (rond) {
        ui_style_couleur(b.rond, LV_STYLE_BG_COLOR, encre);
        ui_poser(b.rond, rx, cy - kRond / 2, kRond, kRond);
        ecrire_icone(b.coche, "\U000F012C", police(u.icone_56), encre, rx + kRond / 2, cy);  // check
    }
    int32_t place = rx - acc_x(14) - (x + kTexteX);
    ui_hidden(b.compte, v.compte[0] == '\0');
    if (v.compte[0] != '\0') {
        const lv_font_t* fc = police(u.petite);
        const int32_t l = taille(v.compte, fc).x;
        ecrire(b.compte, v.compte, fc, encre);
        ui_poser(b.compte, rx - acc_x(14) - l, y + acc_y(8), LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        place -= l + acc_x(10);
    }
    // Un titre et une ligne dessous quand ils tiennent, sinon tout le texte à la ligne. Une bande
    // basse (« Journée ») a d'autres tailles à essayer avant.
    const lv_font_t* grande = police(u.style_date);
    const lv_font_t* moyenne = police(u.style_titre);
    const lv_font_t* petite = police(u.petite);
    char titre[sizeof(v.texte)], suite[sizeof(v.texte)];
    size_t fin = 0, debut = 0;
    separer(v.texte, fin, debut);
    snprintf(titre, sizeof(titre), "%s", v.texte);
    if (fin > 0) titre[fin] = '\0';
    snprintf(suite, sizeof(suite), "%s", fin > 0 ? v.texte + debut : "");
    if (suite[0] != '\0') majuscule(suite);
    const lv_font_t* const essais[][2] = {{grande, moyenne}, {grande, petite}, {moyenne, petite}};
    const int nb_essais = cote_a_cote ? 3 : 1;
    for (int k = 0; k < nb_essais; k++) {
        const lv_font_t *ft = essais[k][0], *fs = essais[k][1];
        const int32_t ht = ligne_h(ft), hs = suite[0] != '\0' ? ligne_h(fs) : 0;
        if ((cote_a_cote && ht + hs > h) || taille(titre, ft).x > place || taille(suite, fs).x > place) continue;
        const int32_t y0 = cy - (ht + hs) / 2;
        ecrire(b.titre, titre, ft, encre);
        poser_borne(b.titre, x + kTexteX, y0, place, ht);
        ui_hidden(b.texte, hs == 0);
        if (hs == 0) return;
        ecrire(b.texte, suite, fs, encre);
        poser_borne(b.texte, x + kTexteX, y0 + ht, place, hs);
        return;
    }
    ui_hidden(b.titre, true);
    ecrire_dans(b.texte, v.texte, moyenne, cote_a_cote ? petite : moyenne, encre, x + kTexteX, cy, place,
                h - acc_y(cote_a_cote ? 4 : 8));
}

void peindre_ligne(const LigneUI& l, const Ligne& v, int32_t cy, int32_t h, int32_t x0) {
    const InterfaceUI& u = g_interface_ui;
    const Forme& g = forme();
    ecrire_icone(l.icone, v.glyphe, v.police_icone, v.couleur_icone, x0 + g.icone_x, cy);
    const int32_t x = x0 + g.texte_x, place = g.l - kBord - g.texte_x;
    const lv_font_t* f = v.police != nullptr ? v.police : police(u.style_titre);
    int32_t droite = v.droite[0] != '\0' ? taille(v.droite, f).x : 0;
    const int32_t ecart = droite > 0 ? acc_x(16) : 0;
    if (v.plusieurs != 0) {
        // Trop longue pour la police moyenne : la petite, puis « … ».
        ecrire_dans(l.texte, s_e->vue.vocal, f, police(u.petite), UIBandeau.TEXT_PRIMARY, x, cy, place,
                    h - acc_y(g.ecart > 0 ? 4 : 12));
        ui_hidden(l.droite, true);
        return;
    }
    // Trop large : la police moyenne, puis la petite ; au pire, « … ».
    for (const lv_font_t* essai : {police(u.style_titre), police(u.petite)}) {
        if (taille(v.texte, f).x + ecart + droite <= place) break;
        f = essai;
        droite = v.droite[0] != '\0' ? taille(v.droite, f).x : 0;
    }
    const int32_t y = cy - ligne_h(f) / 2;
    ecrire(l.texte, v.texte, f, UIBandeau.TEXT_SOFT);
    poser_borne(l.texte, x, y, place - ecart - droite, ligne_h(f));
    ui_hidden(l.droite, droite == 0);
    if (droite == 0) return;
    ecrire(l.droite, v.droite, f, UIBandeau.TEXT_SOFT);
    ui_poser(l.droite, x + place - droite, y, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
}

void peindre_trait(lv_obj_t* t, bool montre, int32_t y, int32_t x0, uint32_t couleur, lv_opa_t opa) {
    ui_hidden(t, !montre);
    if (!montre) return;
    ui_style_couleur(t, LV_STYLE_BG_COLOR, couleur);
    ui_style_num(t, LV_STYLE_BG_OPA, opa);
    ui_poser(t, x0 + kBord, y - 1, forme().l - 2 * kBord, 2);
}

// Entre deux alertes côte à côte, la page : pas le fond de la carte qui les porte.
void fond_carte(bool montre) {
    lv_obj_t* const p = g_interface_ui.panneau;
    for (lv_style_prop_t prop : {LV_STYLE_BG_OPA, LV_STYLE_BORDER_OPA, LV_STYLE_SHADOW_OPA, LV_STYLE_OUTLINE_OPA}) {
        if (montre) lv_obj_remove_local_style_prop(p, prop, LV_PART_MAIN);
        else ui_style_num(p, prop, LV_OPA_TRANSP);
    }
}

void peindre(bool tour) {
    if (s_e == nullptr) return;
    const Forme& f = forme();
    const bool journee = interface_journee();
    // Toutes les alertes à lire, puis les deux de ce tour.
    Bande* const a = s_e->alertes;
    Vue& v = s_e->vue;
    std::memset(static_cast<void*>(a), 0, sizeof(s_e->alertes));
    std::memset(static_cast<void*>(&v), 0, sizeof(v));
    const int n = alertes(a);
    const uint32_t liste = empreinte(a, sizeof(s_e->alertes));
    if (liste != s_e->liste) {
        s_e->liste = liste;
        s_e->premiere = 0;
    } else if (tour && n > kBandes) {
        s_e->premiere = (s_e->premiere + kBandes) % n;
    }
    if (tour) s_e->suite++;
    v.nb = std::min(n, kBandes);
    // Une seule bande : la réponse vocale et le planning du jour touché passent devant l'alerte.
    if (journee && (g_central_ctx.vocal_shown || temp_planning_active())) v.nb = 0;
    const int total = n + central_alertes_en_attente();
    for (int i = 0; i < v.nb; i++) {
        const int k = (s_e->premiere + i) % n;
        v.bande[i] = a[k];
        if (total > kBandes) snprintf(v.bande[i].compte, sizeof(v.bande[i].compte), "%d/%d", k + 1, total);
        s_e->cle[i] = static_cast<int8_t>(a[k].cle);
    }
    if (journee) {
        v.nl = v.nb > 0 ? 0 : lignes(v.ligne, 1);
        v.page = piece_affichee() ? -1 : g_central_ctx.forecast_page;
        if (v.page < 0) snprintf(v.piece, sizeof(v.piece), "%s", texte_de(g_interface_ui.titre));
    } else {
        v.nl = lignes(v.ligne, v.nb == kBandes ? 1 : 2);
    }

    const uint32_t e = empreinte(&v, sizeof(v));
    if (e == s_e->empreinte) return;
    s_e->empreinte = e;
    lv_obj_t* const p = g_interface_ui.panneau;
    // Où commence l'intérieur de la carte : un thème peut n'avoir de bordure qu'en bas (Capsule).
    const lv_point_t bord{lv_obj_get_style_space_left(p, LV_PART_MAIN), lv_obj_get_style_space_top(p, LV_PART_MAIN)};
    const int32_t rayon = lv_obj_get_style_radius(p, LV_PART_MAIN);
    const int32_t h = v.nb == 1 ? f.bande1 : f.bande2;
    const int32_t bas = v.nb == 0 ? f.courbe : (journee ? f.h : v.nb * h);
    s_e->bas_bandes = v.nb > 0 ? bas : 0;
    for (int i = 0; i < kBandes; i++) {
        if (i < v.nb) peindre_bande(i, v.bande[i], v.nb, h, bord, rayon);
        else cacher(s_e->bande[i]);
    }
    const int32_t part = v.nl > 0 ? (f.h - bas) / v.nl : 0;
    for (int i = 0; i < kLignes; i++) {
        if (i < v.nl) peindre_ligne(s_e->ligne[i], v.ligne[i], bas + part * i + part / 2 - bord.y, part, -bord.x);
        else cacher(s_e->ligne[i]);
    }
    if (journee) {
        fond_carte(v.nb < kBandes);
        journee_peindre(v.piece);
        zone_gauche_appliquer();
        return;
    }
    // Un trait entre deux bandes de la même couleur, ou sous la courbe ; un entre deux lignes.
    if (v.nb == kBandes) {
        peindre_trait(s_e->trait[0], v.bande[0].niveau == v.bande[1].niveau, h - bord.y, -bord.x,
                      encre_sur(couleur_niveau(v.bande[0].niveau)), LV_OPA_30);
    } else {
        peindre_trait(s_e->trait[0], v.nb == 0 && v.nl > 0, bas - bord.y, -bord.x, UIBandeau.TEXT_DIM, LV_OPA_40);
    }
    peindre_trait(s_e->trait[1], v.nl == kLignes, bas + part - bord.y, -bord.x, UIBandeau.TEXT_DIM, LV_OPA_40);
    zone_gauche_appliquer();  // la courbe : seulement sans alerte
}

// ─── Gestes ────────────────────────────────────────────────────────────────────────────

// Le rond marque lue l'alerte qu'il montrait quand le doigt s'est posé : un tour ou une
// alerte plus grave peut changer la bande avant qu'il se lève.
void sur_rond(lv_event_t* e) {
    if (s_e == nullptr) return;
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        s_e->appuyee = s_e->cle[reinterpret_cast<intptr_t>(lv_event_get_user_data(e))];
        return;
    }
    if (appui_parti()) return;
    if (g_interface_ui.lue != nullptr) g_interface_ui.lue(s_e->appuyee);
    peindre(false);
}

// La courbe a déjà son appui (le popup Météo, tab5-lvgl.yaml) ; ici son appui long, comme le
// reste de la grande carte.
void sur_courbe(lv_event_t* /*e*/) { roue_navigation_ouvrir(); }

// Le nom de la pièce est-il sur la dernière ligne, et l'appui dessus ? (y dans la carte)
bool appui_sur_la_piece(int32_t y) {
    if (interface_journee()) return false;  // sur la grande carte (tab5_interface_journee.cpp)
    if (g_central_ctx.vocal_shown || temp_planning_active() || !maison_titre_appui_valide()) return false;
    const Forme& f = forme();
    const int32_t bas = s_e->bas_bandes > 0 ? s_e->bas_bandes : f.courbe;
    const int nl = s_e->vue.nl;
    // Accueil « Appareils » (ADR-0089) : le nom n'est qu'un tour de la dernière ligne ; lui seul y pose sa police.
    return nl > 0 && s_e->vue.ligne[nl - 1].police != nullptr && y >= f.h - (f.h - bas) / nl;
}

// Une bande : le popup Alertes. Les lignes : le nom de la pièce ouvre le popup Maison, le
// reste passe à la suite. Appui long, partout : la roue de navigation.
void sur_panneau(lv_event_t* e) {
    if (s_e == nullptr) return;
    if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED) {
        roue_navigation_ouvrir();
        return;
    }
    if (appui_parti()) return;
    const InterfaceUI& u = g_interface_ui;
    lv_point_t p{0, 0};
    lv_area_t z;
    lv_indev_t* indev = lv_indev_active();
    if (indev != nullptr) lv_indev_get_point(indev, &p);
    lv_obj_get_coords(u.panneau, &z);
    if (p.y - z.y1 < s_e->bas_bandes) {
        if (u.alertes != nullptr) u.alertes();
    } else if (appui_sur_la_piece(p.y - z.y1)) {
        if (u.maison != nullptr) u.maison();
    } else {
        s_e->suite++;
        if (u.relancer != nullptr) u.relancer();
        peindre(false);
    }
}

// Sous un popup, rien ne bouge : la grande carte se remet à jour à sa fermeture.
void sur_minuteur(lv_timer_t* /*t*/) {
    if (s_e != nullptr && !ModalRegistry::any_popup_visible()) peindre(false);
}

// ─── Entrer, quitter ───────────────────────────────────────────────────────────────────

// Ce qui dépend du thème sans suivre un style : le rayon de la carte, borné, et la police de
// la ligne d'écoute dans son cadre plus étroit.
void theme() {
    const InterfaceUI& u = g_interface_ui;
    lv_obj_remove_local_style_prop(u.panneau, LV_STYLE_RADIUS, LV_PART_MAIN);
    if (lv_obj_get_style_radius(u.panneau, LV_PART_MAIN) > kRayonMax) lv_obj_set_style_radius(u.panneau, kRayonMax, LV_PART_MAIN);
    poser_police(u.lbl_nabu, police(u.style_titre));
    if (interface_journee()) journee_theme();
}

template <size_t N>
void placer(const Place (&t)[N]) {
    for (const Place& p : t) {
        lv_obj_t* o = g_interface_ui.widget[p.w];
        if (p.x != kG) changer_num(o, LV_STYLE_X, cote_x(p.x));
        if (p.y != kG) changer_num(o, LV_STYLE_Y, cote_y(p.y));
        if (p.l != kG) changer_num(o, LV_STYLE_WIDTH, cote_x(p.l));
        if (p.h != kG) changer_num(o, LV_STYLE_HEIGHT, cote_y(p.h));
    }
}

// L'interface s_montree, déjà choisie (interface_appliquer).
bool entrer() {
    InterfaceUI& u = g_interface_ui;
    const bool journee = interface_journee();
    const int max = kAutresEcritures + (journee ? nb_cotes(kPlacesJournee) + journee_ecritures() : nb_cotes(kPlacesAlertes));
    s_e = static_cast<Etat*>(lv_malloc_zeroed(sizeof(Etat)));
    if (s_e != nullptr) s_e->ecritures = static_cast<Ecriture*>(lv_malloc(static_cast<size_t>(max) * sizeof(Ecriture)));
    if (s_e == nullptr || s_e->ecritures == nullptr) {
        ESP_LOGW("tab5.interface", "Mémoire refusée : l'accueil classique reste");
        if (s_e != nullptr) lv_free(s_e);
        s_e = nullptr;
        return false;
    }
    s_e->ecritures_max = max;
    if (journee) placer(kPlacesJournee);
    else placer(kPlacesAlertes);
    // La rangée FLEX de chaque panneau Ok Nabu a la largeur de son panneau (rangee_panneau.yaml).
    for (InterfaceWidget w : {IW_NABU_A, IW_NABU_B})
        if (u.widget[w] != nullptr) changer_num(lv_obj_get_child(u.widget[w], 0), LV_STYLE_WIDTH, cote_x(296));
    // De même les trois panneaux sous l'horloge (plantes et capteurs, rangee.yaml), plus étroits.
    for (int i = 0; journee && u.widget[IW_RANGEE] != nullptr && i < 3; i++) {
        lv_obj_t* const panneau = lv_obj_get_child(u.widget[IW_RANGEE], i);
        for (lv_obj_t* o : {panneau, lv_obj_get_child(panneau, 0)}) changer_num(o, LV_STYLE_WIDTH, cote_x(318));
    }
    changer_police(u.widget[IW_MICRO], police(u.icone_70));
    changer_police(u.lbl_nabu, police(u.style_titre));
    // L'horloge est posée sur la page, sans tuile (son fond : horloge_fond_rejouer).
    for (lv_style_prop_t p : {LV_STYLE_BORDER_OPA, LV_STYLE_SHADOW_OPA, LV_STYLE_OUTLINE_OPA}) {
        changer_num(u.widget[IW_HORLOGE], p, LV_OPA_TRANSP);
        changer_num(u.widget[IW_COURBE], p, LV_OPA_TRANSP);
    }
    changer_num(u.widget[IW_COURBE], LV_STYLE_BG_OPA, LV_OPA_TRANSP);  // la courbe : sur la carte elle-même
    // Sous le doigt aussi : l'appui d'un bouton verre lui rendrait un fond (style_btn_pressed).
    changer_appui(u.widget[IW_COURBE], LV_STYLE_BG_OPA, LV_OPA_TRANSP);

    ui_hidden(u.centrale, true);
    ui_poser(u.panneau, forme().x, forme().y, forme().l, forme().h);
    if (journee) journee_entrer();
    else lv_obj_move_to_index(u.widget[IW_COURBE], lv_obj_get_index(u.panneau));  // devant la carte
    for (int i = 0; i < kBandes; i++) {
        BandeUI& b = s_e->bande[i];
        b.fond = ui_rectangle(u.panneau, LV_OPA_COVER, 0);
        b.bas = ui_rectangle(u.panneau, LV_OPA_COVER, 0);
        b.icone = libelle();
        b.titre = libelle();
        b.texte = libelle();
        b.compte = libelle();
        b.rond = ui_rectangle(u.panneau, LV_OPA_20, LV_RADIUS_CIRCLE);
        lv_obj_set_style_bg_opa(b.rond, LV_OPA_50, static_cast<lv_style_selector_t>(LV_PART_MAIN) | LV_STATE_PRESSED);
        lv_obj_set_clickable(b.rond, true);
        lv_obj_set_ext_click_area(b.rond, acc_x(16));
        for (lv_event_code_t code : {LV_EVENT_PRESSED, LV_EVENT_SHORT_CLICKED})
            lv_obj_add_event_cb(b.rond, sur_rond, code, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
        b.coche = libelle();
    }
    for (LigneUI& l : s_e->ligne) {
        l.icone = libelle();
        l.texte = libelle();
        l.droite = libelle();
    }
    for (lv_obj_t*& t : s_e->trait) t = ui_rectangle(u.panneau, LV_OPA_40, 0);
    lv_obj_add_event_cb(u.panneau, sur_panneau, LV_EVENT_SHORT_CLICKED, nullptr);
    lv_obj_add_event_cb(u.panneau, sur_panneau, LV_EVENT_LONG_PRESSED, nullptr);
    lv_obj_add_event_cb(u.widget[IW_COURBE], sur_courbe, LV_EVENT_LONG_PRESSED, nullptr);
    theme();
    s_e->minuteur = lv_timer_create(sur_minuteur, kRelectureMs, nullptr);
    return true;
}

void quitter() {
    const InterfaceUI& u = g_interface_ui;
    if (s_e == nullptr) return;
    lv_timer_delete(s_e->minuteur);
    lv_obj_remove_event_cb(u.panneau, sur_panneau);
    lv_obj_remove_event_cb(u.widget[IW_COURBE], sur_courbe);
    ui_hidden(u.panneau, true);
    lv_obj_clean(u.panneau);
    fond_carte(true);
    if (interface_journee()) journee_quitter();
    lv_obj_move_to_index(u.widget[IW_COURBE], lv_obj_get_index(u.widget[IW_VOCAL]) + 1);  // sa place du YAML
    while (s_e->nb_ecritures > 0) {
        const Ecriture& e = s_e->ecritures[--s_e->nb_ecritures];
        if (e.avait) lv_obj_set_local_style_prop(e.o, e.prop, e.avant, etat(e.appui));
        else lv_obj_remove_local_style_prop(e.o, e.prop, etat(e.appui));
    }
    ui_hidden(u.centrale, false);
    lv_free(s_e->ecritures);
    lv_free(s_e);
    s_e = nullptr;
}

}  // namespace

// ─── API (tab5_interface.h, tab5_internal.h) ───────────────────────────────────────────

bool interface_grande() { return s_montree != InterfaceAccueil::CLASSIQUE; }
bool interface_journee() { return s_montree == InterfaceAccueil::JOURNEE; }

// Le nom de la pièce qu'on vient de montrer reste lisible, comme sur la carte centrale.
constexpr uint32_t kNomMinMs = 4000;

void interface_tour() {
    if (s_e != nullptr && nom_dans_le_tour() && s_e->suite == 0 && lv_tick_elaps(s_e->nom_ms) < kNomMinMs) return;
    peindre(true);
}

void interface_page_changee() {
    if (s_e != nullptr && nom_dans_le_tour()) {  // une autre pièce, ou l'accueil revenu : son nom d'abord
        s_e->suite = 0;
        s_e->nom_ms = lv_tick_get();
    }
    peindre(false);
}

bool interface_courbe() {
    if (interface_journee()) return !piece_affichee() && g_central_ctx.forecast_page <= 2;
    return s_e != nullptr && s_e->bas_bandes == 0;
}

bool interface_sous_le_doigt() {
    lv_indev_t* indev = lv_indev_active();
    if (!interface_grande() || indev == nullptr) return false;
    if (ModalRegistry::any_popup_visible()) return false;  // la carte est derrière la fenêtre
    lv_point_t p;
    lv_area_t z;
    lv_indev_get_point(indev, &p);
    lv_obj_get_coords(g_interface_ui.panneau, &z);
    // « Journée » : ses cartes aussi, qui commencent plus haut que la rangée classique.
    if (interface_journee() && p.y >= cote_y(240) && p.x >= cote_x(140)) return true;
    return p.x >= z.x1 && p.x <= z.x2 && p.y >= z.y1 && p.y <= z.y2;
}

lv_obj_t* interface_ancre() { return interface_grande() ? g_interface_ui.panneau : nullptr; }

bool interface_choisir(int index) {
    const bool connu = index >= 0 && index < static_cast<int>(InterfaceAccueil::NB);
    s_choix = connu ? static_cast<InterfaceAccueil>(index) : InterfaceAccueil::CLASSIQUE;
    return interface_appliquer();
}

bool interface_appliquer() {
    if (g_interface_ui.panneau == nullptr || s_choix == s_montree) return false;
    const bool cartes = interface_journee() || s_choix == InterfaceAccueil::JOURNEE;
    if (interface_grande()) quitter();
    s_montree = s_choix;
    // Cartes des heures à leur forme classique AVANT que « Journée » note leurs cotes, à celle du
    // style météo une fois rendues (« Nuages » n'y est pas dessiné, ADR-0088).
    if (cartes) style_accueil_preparer();
    if (interface_grande() && !entrer()) s_montree = InterfaceAccueil::CLASSIQUE;
    // Les modules dont une cote suit l'interface.
    zones_bandeau_placer();
    horloge_fond_rejouer();
    zone_gauche_redimensionnee();
    rangee_rejouer_theme();
    lecteur_rejouer_theme();
    accueil_temperatures_ui();
    reglables_zones_poser();
    if (cartes) journee_cartes();
    peindre(false);
    zone_gauche_appliquer();
    ESP_LOGI("tab5.interface", "Accueil : %s", !interface_grande() ? "classique" : (interface_journee() ? "journée" : "alertes"));
    return true;
}

void interface_rejouer_theme() {
    if (s_e == nullptr) return;
    theme();
    s_e->empreinte = 0;
    peindre(false);
}
