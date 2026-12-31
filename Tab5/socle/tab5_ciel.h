#pragma once
/**
 * [AI-CONTEXT]
 * @file tab5_ciel.h
 * @role Style « Ciel dessiné » des heures (ADR-0091) : le ciel peint pixel par pixel dans un
 *       tampon RGB565, colonne par colonne. **Pur** (ni ESPHome ni LVGL), testé sur un PC par
 *       tools/test_ciel.cpp. Dessin repris de Méridien (dépôt Axellum/meridien, licence MIT du
 *       même auteur, visuel_ciel72.hpp et visuel_ciel72_trame.hpp : fond jour / nuit, étoiles,
 *       lueur de l'aube, soleil, nappes de nuages, tramage), et de l'esquisse choisie par Axel
 *       pour la pluie au pied du ciel, les gouttes, les bords des nuages et la bande du vent.
 * @architecture_constraint Une donnée inconnue n'est jamais remplacée par 0 :
 *         - étages moyens ou bas absents d'une heure : pour elle, une seule nappe, au milieu, de la
 *           couverture totale ; sans elle non plus, de ce que dit la condition de l'heure (un ciel
 *           bleu sous « pluie » serait faux) ;
 *         - lumière absente : pas d'aire dorée, seulement l'arc ;
 *         - lever et coucher absents : pas d'arc, ni aube ni crépuscule ; la nuit vient des
 *           conditions de nuit de HA, sinon d'une lumière nulle, sinon de l'heure (19 h à 7 h),
 *           et l'aire dorée est la lumière prévue sur kCielLumiereRef ;
 *         - vent absent : une bande plus sombre que celle d'un vent calme.
 *       Le pas des heures est lu, pas supposé : certaines sources donnent un créneau toutes les 3 h.
 * @memory_constraint Aucune allocation. La colonne de travail (CielColonne, 5 Ko : trop pour la
 *       pile de la boucle) est à l'appelant, qui peint par tranches de colonnes.
 */
#include <cstdint>
#include "tab5_core.h"

constexpr int kCielHeures = 15;
constexpr int kCielHauteurMax = 420;

// Les couleurs du ciel : une image, la même sous tous les thèmes, clairs ou sombres.
struct CielPalette {
    uint32_t nuit, jour_gris, jour_bleu, ombre, voile;
    uint32_t etoile, lueur, soleil;
    uint32_t nuage_haut, nuage_bas, nuage_nuit;
    uint32_t pluie_haut, pluie_bas, pluie_trait, goutte, flocon, brume;
    uint32_t eclair;
    uint32_t encre;         // liseré sombre des textes et de la courbe
    uint32_t vent_inconnu, vent_calme, vent_frais, vent_fort;
    uint32_t heure_nuit, heure_soleil;   // fond du nom de l'heure
    uint32_t texte;
    uint32_t degres[5];     // températures : -12, 0, 14, 24 et 35 degrés
};
constexpr CielPalette kCielPalette = {
    0x131D36,
    0x46566E,
    0x5FA0E0,
    0x060A18,
    0xFFFFFF,
    0xEAF0FF,
    0xFF9A4A,
    0xF2C14E,
    0xFFFFFF,
    0xAEBBCB,
    0x5B6880,
    0x4F8FF0,
    0x2B5FC4,
    0x9CCBFF,
    0x8CD0FF,
    0xFFFFFF,
    0xD5DCE6,
    0xFFD93D,
    0x13203A,
    0x1B2230,
    0x33415A,
    0x7A5A17,
    0x8E4A1C,
    0x22304A,
    0x8A680F,
    0xFFFFFF,
    {0xD9B8FF, 0x9CCBFF, 0xFFFFFF, 0xF5936B, 0xFF6A5A},
};

struct CielScene {
    int n = 0;                              // heures, 0 à kCielHeures ; 0 : rien à peindre
    int debut[kCielHeures + 1] = {};        // début de chaque créneau (et fin du dernier), en minutes
                                            // depuis le minuit d'avant la première heure : croissant
    SoleilJour soleil;
    float nappe[3][kCielHeures] = {};       // couverture 0..1 : hauts, moyens, bas
    float part[kCielHeures] = {};           // part du soleil qui passe, 0..1 (couleur du ciel)
    float lumiere[kCielHeures] = {};        // l'aire dorée, NAN sans lumière connue : part de l'arc si
                                            // le soleil est connu, sinon part de kCielLumiereRef
    float pluie[kCielHeures] = {};          // mm
    float pluie_max = 2.0f;                 // échelle : une bruine reste basse
    float brume[kCielHeures] = {};          // 0..1
    float jour[kCielHeures] = {};           // 0 nuit, 1 jour : sans lever ni coucher connus
    uint32_t vent[kCielHeures] = {};        // couleur de la bande du vent
    bool neige[kCielHeures] = {};
    bool orage[kCielHeures] = {};
};

// Où tombe chaque chose, en pixels du tampon ; `echelle` 1 = le Tab5.
struct CielGeometrie {
    int largeur = 0, hauteur = 0;   // tampon : le ciel, puis la bande du vent
    int horizon = 0;                // bas du ciel
    int centre[3] = {};             // milieu de chaque nappe (hauts, moyens, bas)
    int epaisseur[3] = {};          // à pleine couverture
    int soleil_h = 0;               // hauteur de l'arc pour un soleil à kCielSoleilRef degrés
    int pluie_h = 0;                // hauteur de l'eau à pluie_max
    int gouttes_y = 0, gouttes_h = 0;
    float echelle = 1.0f;
};
constexpr float kCielSoleilRef = 70.0f;
constexpr float kCielLumiereRef = 1000.0f;  // W/m², sans lever ni coucher connus

// Colonne de travail du peintre : trois canaux, 0 à 255.
struct CielColonne {
    float r[kCielHauteurMax], v[kCielHauteurMax], b[kCielHauteurMax];
};

// Courbe des températures : une ordonnée par colonne du tampon (kCielSansCourbe : rien) et la
// couleur de chaque heure. Peinte avec le ciel, sous un liseré sombre.
constexpr float kCielSansCourbe = -1.0f;
struct CielCourbe {
    const float* y = nullptr;       // `largeur` valeurs, ou nul
    uint32_t couleur[kCielHeures] = {};
};

// Compose le ciel des `n` premières heures ; faux (et scène vide) si la première n'a pas d'heure.
bool ciel_composer(const HourForecastData* heures, int n, const SoleilJour& soleil, CielScene& s);

// Peint les colonnes [x0, x1) dans `px` (tampon entier, `pas` pixels par ligne). Le même pixel,
// quel que soit le découpage en tranches.
void ciel_peindre(const CielScene& s, const CielGeometrie& g, const CielCourbe& c, CielColonne& travail, uint16_t* px,
                  int pas, int x0, int x1);

// Couleur de la bande du vent (seuils de couleur_vent : 20 et 30 km/h ; NAN : inconnu) et du fond d'une heure.
uint32_t ciel_couleur_vent(float kmh);
// Couleur d'une température sur le ciel : claire partout (le bleu franc des thèmes sombres,
// vers 2 degrés, ne se lirait pas sur un ciel bleu).
uint32_t ciel_couleur_temperature(float t);
uint32_t ciel_couleur_heure(const CielScene& s, int k);

// Hauteur du soleil à la minute `m` du jour, 0 à 1 de `soleil_h` (0 : couché ou inconnue).
float ciel_soleil(const SoleilJour& s, float m);
// Part de jour à la minute `m`, 0 à 1 ; 1 h 24 d'aube et de crépuscule. NAN sans cycle connu.
float ciel_jour(const SoleilJour& s, float m);
// Lumière d'un ciel clair à la minute `m`, W/m² ; NAN sans la hauteur du soleil à midi.
float ciel_clair_wm2(const SoleilJour& s, float m);
