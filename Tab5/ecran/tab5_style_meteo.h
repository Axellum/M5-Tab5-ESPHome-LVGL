#pragma once
/**
 * [AI-CONTEXT]
 * @file tab5_style_meteo.h
 * @role Style des prévisions à l'heure (ADR-0088, 27/12/2026, planche choisie par Axel, les
 *       styles de l'appli Vigie) : « Classique » (l'écran d'avant, au départ) ou « Nuages »
 *       (nuages par étage, courbe des températures, lumière en pointillé, pluie, vent), sur
 *       les tuiles des heures de l'accueil et la page « Aujourd'hui » du popup Météo.
 *       « Ciel dessiné » (ADR-0091) peint cette page (tab5_ciel_page.cpp) ; l'accueil prend
 *       alors les tuiles de « Nuages ».
 * @ai_instruction Un style de plus : sa valeur ici, son option dans le select « Tab5 Style
 *       météo » (tab5-meteo.yaml, même ordre) et son bouton (reglages_popup.yaml).
 */
#include "lvgl.h"
#include "tab5_core.h"
#include "esphome/components/font/font.h"

// Même ordre que les options du select : la tablette garde l'INDEX.
enum class StyleMeteo : uint8_t { CLASSIQUE = 0,
                                  NUAGES = 1,
                                  CIEL = 2 };

struct StyleMeteoUI {
    esphome::font::Font* police = nullptr;          // roboto_22
    esphome::font::Font* police_grasse = nullptr;   // roboto_32_b
    esphome::font::Font* icone = nullptr;           // font_meteo_48
    esphome::font::Font* icone_petite = nullptr;    // font_meteo_32
    esphome::font::Font* carte = nullptr;           // font_meteo_card (tuiles, « Classique »)
    esphome::font::Font* carte_petite = nullptr;    // font_meteo_card_small
};
extern StyleMeteoUI g_style_meteo_ui;

StyleMeteo style_meteo();
// on_value du select : retient le style, puis repeint les tuiles des heures et le popup
// Météo s'ils ont déjà été peints. Un index inconnu vaut « Classique ».
void style_meteo_appliquer(int index);

// ─── Le tracé de « Nuages », commun à l'accueil et au popup ───
// Un seul objet, dessiné dans LV_EVENT_DRAW_MAIN : bandes des nuages, voile de pluie,
// lumière, flèches du vent et (accueil) courbe des températures. Les textes sont des labels.
struct TraceHeures {
    static constexpr int kMax = 15;
    static constexpr int kLisse = 8;
    static constexpr int kPoints = (kMax - 1) * kLisse + 1;
    // Géométrie, posée par l'appelant, dans le repère de l'objet.
    int n = 0;                          // heures dessinées
    int32_t cx[kMax] = {};              // centre de chaque heure
    int32_t largeur = 0;                // largeur d'une heure ; rien n'est dessiné entre deux
    int32_t bande_dx = 0, bande_l = 0;  // bandes : décalage depuis le centre, largeur
    int32_t bande_y = 0, bande_h = 0, bande_pas = 0;
    int32_t base = 0, pluie_h = 0, lumiere_h = 0;
    int32_t temp_haut = 0, temp_bas = 0;  // égaux : pas de courbe des températures
    int32_t fleche_x[kMax] = {}, fleche_y = 0;
    // Calculé par trace_remplir().
    lv_obj_t* obj = nullptr;
    int premier = 0;
    int n_pluie = 0, n_lumiere = 0, n_temp = 0;
    int32_t temp_y[kMax] = {};
    uint32_t temp_couleur[kMax] = {};  // de la courbe : une heure inconnue suit ses voisines
    uint32_t fleche_couleur[kMax] = {};  // calculée ici : le contraste coûte trop pour un dessin
    lv_point_precise_t pluie[kPoints];
    lv_point_precise_t lumiere[kPoints];
    lv_point_precise_t temp[kPoints];
};
void trace_creer(TraceHeures& t, lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h);
// Relit les heures `premier` … `premier + t.n - 1` de cal_heures_data et redessine.
void trace_remplir(TraceHeures& t, int premier);

// Une de ces heures a-t-elle des nuages (par étage ou au total), du vent ?
bool heures_ont_nuages(int premier, int n);
bool heures_ont_vent(int premier, int n);
// Couleur d'un vent moyen en km/h (20 et 30 : les seuils de l'appli), lisible en petit texte.
uint32_t couleur_vent(float kmh);

// Flèche pleine centrée en (x, y), dans le sens où va le vent (`direction` : d'où il vient).
void fleche_vent_dessiner(lv_layer_t* layer, int32_t x, int32_t y, float direction, uint32_t couleur);
// Ce rectangle est-il hors du morceau d'écran à repeindre ?
bool ciel_hors_decoupe(const lv_layer_t* layer, int32_t x, int32_t y, int32_t w, int32_t h);

// ─── Tuiles des heures de l'accueil (refresh_hourly_forecast) ───
// Met les tuiles à la forme du style choisi (« Classique » dans l'interface « Journée ») ; vrai
// avec les tuiles de « Nuages » (« Nuages » et « Ciel dessiné »). Rien sans changement.
bool style_accueil_preparer();
// Peint « Nuages » sur les cinq tuiles, à partir de l'heure `premier`.
void style_accueil_peindre(int premier);
