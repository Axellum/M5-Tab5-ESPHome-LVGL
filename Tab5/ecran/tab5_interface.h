/**
 * [AI-CONTEXT]
 * @file tab5_interface.h
 * @role Interfaces de l'accueil au choix (ADR-0090, 27/12/2026, demande de l'auteur : « au choix,
 *       un peu comme les thèmes ») — tab5_interface.cpp. Contrat des lambdas YAML, inclus
 *       par tab5_custom.h.
 *         - « Classique » : l'accueil de toujours, celui du YAML. Départ. Ce module n'y
 *           touche à rien : pas un objet, pas un style, pas un minuteur ;
 *         - « Alertes » : une grande carte montre les alertes et les vigilances à lire, en
 *           une ou deux bandes de couleur lisibles de loin ; sans alerte, la courbe des
 *           heures. L'horloge, les températures et la tuile − / + passent à gauche, les trois
 *           boutons du haut en colonne à droite ;
 *         - « Journée » : les boutons et le vocal dans une barre à gauche, et la première carte
 *           (la journée et sa courbe des heures, ou le premier appareil de la pièce) en grand ;
 *           les quatre autres en grille à droite, sous une bande qui porte les alertes
 *           (tab5_interface_journee.cpp).
 * @architecture_constraint Les widgets de l'accueil sont DÉPLACÉS, jamais dupliqués : la
 *       table des déplacements (tab5_interface.cpp) garde leur place d'origine et la rend.
 *       Le contenu de la grande carte est créé en y entrant, détruit en la quittant.
 * @ai_instruction Une interface de plus : une valeur d'InterfaceAccueil (à la FIN : la
 *       tablette garde l'index du select), une option du select « Tab5 Interface »
 *       (tab5-interface.yaml), un bouton dans les Réglages, sa table de déplacements.
 */
#pragma once
#include <string>
#include "tab5_tokens.h"
#include "esphome/components/font/font.h"
#include "lvgl.h"

// Même ordre que les options du select « Tab5 Interface » et que les boutons des Réglages
// (REGLAGES_NB_INTERFACES).
enum class InterfaceAccueil : uint8_t {
    CLASSIQUE = 0,
    ALERTES = 1,
    JOURNEE = 2,
    NB,
};

// Les widgets que déplacent les tables kPlacesAlertes et kPlacesJournee (tab5_interface.cpp).
enum InterfaceWidget : uint8_t {
    IW_HORLOGE = 0,     // clock_tile
    IW_HEURES,          // btn_horloge_heures
    IW_MINUTES,         // btn_horloge_minutes
    IW_DATE,            // btn_horloge_date
    IW_FROID,           // btn_froid_alerte
    IW_CLIMAT,          // climate_card
    IW_RANGEE_SALON,    // rangee_temp_salon (icône et première température)
    IW_RANGEE_SERRE,    // rangee_temp_serre (icône et seconde température)
    IW_TEMP_GAUCHE,     // btn_reglables_liste (appui sur la première température)
    IW_TEMP_DROITE,     // btn_serre_games (appui sur la seconde)
    IW_MOINS,           // btn_clim_minus
    IW_PLUS,            // btn_clim_plus
    IW_BOUTON_MAISON,   // btn_control_ha
    IW_BOUTON_REGLAGES, // btn_control_console
    IW_BOUTON_MANETTE,  // btn_control_tv
    IW_VOCAL,           // zone_vocal
    IW_MICRO,           // icon_mic_status
    IW_MICRO_APPUI,     // btn_assist_trigger
    IW_DOMO,            // btn_mode_domo
    IW_DISCU,           // btn_mode_discu
    IW_NABU,            // btn_ok_nabu
    IW_NABU_ECOUTE,     // nabu_ecoute
    IW_NABU_A,          // nabu_a
    IW_NABU_B,          // nabu_b
    IW_NABU_PASTILLES,  // nabu_pastilles
    IW_LECTEUR_MINI,    // lecteur_mini
    IW_RANGEE,          // rangee_capteurs
    IW_RANGEE_APPUI,    // btn_rangee
    IW_RANGEE_PASTILLES,// rangee_pastilles
    IW_COURBE,          // zone_graphique
    IW_REGLABLES,       // reglables_panneau
    IW_CLIM_TUILE,      // climate_controls_zone (la tuile − / +)
    IW_PAGINATION,      // pagination_container
    IW_PERIMEES,        // previsions_perimees
    IW_NB,
};

// Widgets, styles, polices et rappels posés par le script tab5_interface_ui
// (tab5-interface.yaml) : id() n'existe que dans une lambda YAML.
struct InterfaceUI {
    lv_obj_t* widget[IW_NB] = {};
    lv_obj_t* centrale = nullptr;               // central_card : masquée, elle continue de vivre
    lv_obj_t* lbl_nabu = nullptr;               // lbl_ok_nabu
    lv_obj_t* planning = nullptr;               // lbl_planning_text
    lv_obj_t* vocal = nullptr;                  // lbl_vocal_text
    lv_obj_t* titre = nullptr;                  // lbl_page_title
    lv_obj_t* titre_cadre = nullptr;            // page_title_wrapper
    lv_obj_t* icone_pluie = nullptr;            // icon_rain_predict (goutte ou flocon)
    const std::string* vigilance_id = nullptr;  // info_meteo_dismiss_id : vide, la vigilance ne se marque pas lue
    lv_style_t* style_date = nullptr;           // style_police_date (la grande police du thème)
    lv_style_t* style_titre = nullptr;          // style_police_titre (la moyenne)
    esphome::font::Font* petite = nullptr;      // roboto_22
    esphome::font::Font* icone_70 = nullptr;    // mdi_font_70
    esphome::font::Font* icone_56 = nullptr;    // mdi_font_pas
    esphome::font::Font* icone_alerte = nullptr;// mdi_font_alert
    esphome::font::Font* texte_45 = nullptr;    // roboto_45_b, les textes de la grande carte (« Journée »)
    esphome::font::Font* chiffres_55 = nullptr; // roboto_55_b, sa température
    void (*lue)(int alerte) = nullptr;          // rond « vu » : 0-3 une alerte de HA, -1 la vigilance
    void (*alertes)() = nullptr;                // popup Alertes
    void (*maison)() = nullptr;                 // popup Maison (appui sur le nom de la pièce)
    void (*relancer)() = nullptr;               // tab5_central_rotator_auto : un tour entier après un appui
    lv_obj_t* panneau = nullptr;                // interface_panneau ; posé EN DERNIER
};
extern InterfaceUI g_interface_ui;

// Le choix du select « Tab5 Interface » (index d'InterfaceAccueil). Avant que les widgets
// soient posés (restauration au démarrage), seulement retenu. Vrai si l'écran a changé :
// l'appelant refait les décors du thème (fetes_appliquer).
bool interface_choisir(int index);
// Met l'écran d'accord avec le choix ; sans effet s'il l'est déjà. Vrai si l'écran a changé.
// Script tab5_interface_ui, à la fin de tab5_zones_apply.
bool interface_appliquer();
// Une autre interface que « Classique » est à l'écran : la carte centrale est masquée,
// interface_panneau la remplace. Lu par le script tab5_dismiss_info_tap et par les modules dont
// une cote change dans les deux ; interface_journee() pour celles de « Journée » seule.
bool interface_grande();
bool interface_journee();
// Un tour de la carte centrale (script tab5_central_rotator_auto, 8 s) : alertes et ligne
// suivantes. Sans effet dans l'interface classique.
void interface_tour();
