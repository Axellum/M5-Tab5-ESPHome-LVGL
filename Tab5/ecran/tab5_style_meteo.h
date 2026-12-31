#pragma once
/**
 * [AI-CONTEXT]
 * @file tab5_style_meteo.h
 * @role Style des prévisions, heures et jours (ADR-0088, 27/12/2026, planche choisie par Axel, les
 *       styles de l'appli Vigie) : « Classique » (l'écran d'avant, au départ) ou « Nuages »
 *       (nuages par étage, courbe des températures, lumière en pointillé, pluie, vent), sur
 *       les tuiles des heures et des jours de l'accueil et les pages « Aujourd'hui » et
 *       « N jours » du popup Météo.
 *       « Ciel dessiné » (ADR-0091) peint ces deux pages (tab5_ciel_page.cpp) ; l'accueil prend
 *       alors les tuiles de « Nuages », heures et jours.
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
// on_value du select : retient le style, puis repeint les tuiles de l'accueil et le popup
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

// ─── Tuiles des heures de l'accueil (refresh_hourly_forecast) ───
// Met les tuiles à la forme du style choisi (« Classique » dans l'interface « Journée ») ; vrai
// avec les tuiles de « Nuages » (« Nuages » et « Ciel dessiné »). Rien sans changement.
bool style_accueil_preparer();
// Peint « Nuages » sur les cinq tuiles, à partir de l'heure `premier`.
void style_accueil_peindre(int premier);

// ─── Cartes des jours de l'accueil (refresh_daily_forecast), tab5_style_jours.cpp ───
// Les mêmes deux temps, à partir du jour `premier`. Un jour sans prévision (`est_passe`) garde
// la carte de « Classique ».
bool style_jours_preparer();
void style_jours_peindre(int premier);

// ─── Outils de dessin communs aux heures et aux jours ───
// Rien de ce rectangle n'est dans le morceau d'écran à repeindre.
bool hors_decoupe(const lv_layer_t* layer, int32_t x, int32_t y, int32_t w, int32_t h);
// Opacité des parents (fondu d'une page de tuiles) : un tracé à la main doit la prendre.
lv_opa_t fondu(const lv_layer_t* layer, int32_t opa);
void rectangle(lv_layer_t* layer, const lv_draw_rect_dsc_t& d, int32_t x, int32_t y, int32_t w, int32_t h);
lv_opa_t opacite_nuage(float pct);  // 10 à 100 %
// Flèche pleine centrée en (cx, cy), dans le sens où va le vent (direction = d'où il vient).
void fleche_vent(lv_layer_t* layer, int32_t cx, int32_t cy, float direction, uint32_t couleur);
// Voile de pluie sous la courbe `pts` (abscisses croissantes), de x0 à x1, jusqu'à l'ordonnée
// `base`. `i` : 0 au départ, à reprendre d'un appel à l'autre tant que x croît.
void voile_pluie(lv_layer_t* layer, const lv_point_precise_t* pts, int n, int& i, int32_t x0, int32_t x1, int32_t base,
                 int32_t ox, int32_t oy);
// Label vide, caché, non cliquable ; puis son texte posé à (x, y), à sa largeur naturelle.
lv_obj_t* style_etiquette(lv_obj_t* parent, esphome::font::Font* police);
void style_texte(lv_obj_t* l, const char* txt, uint32_t couleur, int32_t x, int32_t y);
// Teinte dorée au fond d'une carte, de son haut à la hauteur `h`, en dégradé.
lv_obj_t* style_teinte_creer(lv_obj_t* carte);
void style_teinte(lv_obj_t* teinte, lv_opa_t opa, int32_t h);
