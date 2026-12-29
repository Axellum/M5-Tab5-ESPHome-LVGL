/**
 * [AI-CONTEXT]
 * @file tab5_interface_priv.h
 * @role Ce que partagent les deux fichiers des interfaces de l'accueil (ADR-0090) :
 *       tab5_interface.cpp (choix, déplacements, carte des alertes) et
 *       tab5_interface_journee.cpp (cartes de l'interface « Journée »).
 * @architecture_constraint Privé à ces deux fichiers. Dans `includes:` (tab5-ha-hmi.yaml,
 *       tab5-rendu-host.yaml), donc inclus aussi dans main.cpp : rien que des constantes et
 *       des déclarations, tout dans `interface_accueil`.
 */
#pragma once
#include "tab5_geometrie.h"
#include "tab5_interface.h"
#include "lvgl.h"
#include <cstdint>

namespace interface_accueil {

// Une cote du Tab5 (1280 × 720) laissée telle quelle.
constexpr int16_t kG = INT16_MIN;
constexpr int32_t cote_x(int32_t v) { return v < 0 ? -acc_x(-v) : acc_x(v); }
constexpr int32_t cote_y(int32_t v) { return v < 0 ? -acc_y(-v) : acc_y(v); }

// --- tab5_interface.cpp ---
// Change une propriété locale d'un widget de l'accueil et note ce qu'elle valait : quitter()
// rend tout, dans l'ordre inverse.
void changer_num(lv_obj_t* o, lv_style_prop_t prop, int32_t n);
void changer_appui(lv_obj_t* o, lv_style_prop_t prop, int32_t n);  // sous le doigt seulement
void changer_police(lv_obj_t* o, const lv_font_t* f);
const lv_font_t* police(esphome::font::Font* f);
const lv_font_t* police(const lv_style_t* s);  // celle du thème, lue dans son style
// Une pièce est à l'écran : mode HA, ou page de pièce de la météo.
bool piece_affichee();

// --- tab5_interface_journee.cpp ---
int journee_ecritures();  // combien de propriétés journee_entrer() change
void journee_entrer();
void journee_quitter();
void journee_theme();     // couleurs qui ne suivent pas un style ; après journee_entrer() aussi
// Les cartes à leur place, une fois l'interface choisie ou quittée.
void journee_cartes();
// Le nom de la pièce ("" : aucune) et la grande carte de la page montrée.
void journee_peindre(const char* piece);

}  // namespace interface_accueil
