#pragma once
/**
 * [AI-CONTEXT]
 * @file tab5_frise_jours.h
 * @role La frise des jours (ADR-0088, ADR-0091) : plusieurs jours côte à côte de 0 h à 24 h, avec
 *       les nuages par tranche de 3 h et une seule courbe de température heure par heure d'un
 *       jour à l'autre. Commune aux cartes des jours de l'accueil (tab5_style_jours.cpp), à la
 *       page « N jours » du popup Météo (tab5_meteo.cpp) et à son « Ciel dessiné »
 *       (tab5_ciel_page.cpp) : un dessin à changer se change ici, pour les trois.
 * @curve_rule Trait plein entre deux heures connues, à 3 heures inconnues près (comme Vigie). Au-delà,
 *       pointillé pâle par la plus basse et la plus haute du jour, posées à 6 h et à 15 h : ce n'est
 *       pas une prévision heure par heure, elle ne doit pas y ressembler.
 * @memory_constraint ~3 Ko par frise : statique, en PSRAM (EXT_RAM_BSS_ATTR), jamais sur la pile.
 *       Aucune allocation ; tout est calculé par frise_calculer(), le dessin ne fait que lire.
 */
#include "tab5_ciel.h"
#include "tab5_geometrie.h"
#include "tab5_internal.h"

// Largeur de `n` jours dans le popup Météo : au-delà de sept, les colonnes gardent la leur et la page
// défile ; le huitième jour, coupé au bord, montre qu'il y a une suite.
constexpr int32_t frise_jours_largeur(int n) { return n <= 7 ? kGraphiqueL : static_cast<int32_t>(n * kGraphiqueL * 2 / 15); }
constexpr int32_t kFriseJoursL = frise_jours_largeur(kCielJours);

struct FriseJours {
    static constexpr int kMax = kCielJours;
    static constexpr int kTranches = DayForecastData::kTranches;
    static constexpr int32_t kPasX = 6;  // un point de courbe tous les kPasX pixels
    static constexpr int kPoints = (kFriseJoursL > kEcranL ? kFriseJoursL : kEcranL) / kPasX + 1;
    enum class Trait : uint8_t {
        RIEN,
        PLEIN,
        POINTILLE,
    };
    // La plus haute ou la plus basse d'un jour, à son heure ; `t` NAN : inconnue.
    struct Extreme {
        float t;
        float sur;             // la courbe à cette heure
        int32_t x, y;
        bool heure_connue;     // sinon posée à une heure supposée : pas de point sur la courbe
    };
    // Géométrie, posée par l'appelant, dans le repère de l'objet.
    int premier = 0, n = 0;    // jours `premier` … `premier + n - 1` de cal_jours_data
    float x0 = 0.0f;           // 0 h du premier jour
    float pas = 0.0f;          // d'un jour au suivant
    float journee = 0.0f;      // de 0 h à 24 h : égal à `pas`, la courbe n'a pas de raccourci
    int32_t y_haut = 0, y_bas = 0;                        // courbe : la plus haute, la plus basse
    int32_t bande_y = 0, bande_pas = 0, bande_h = 0;      // nuages par étage
    int32_t bande_marge = 0;                              // de minuit aux bandes
    int32_t seule_y = 0, seule_h = 0;                     // bande unique, sans nuages par étage
    uint32_t couleur_unie = 0;                            // courbe d'une seule couleur ; 0 : chaque température
    // Calculé par frise_calculer().
    Extreme hautes[kMax] = {}, basses[kMax] = {};
    float t_bas = 0.0f, t_haut = 0.0f;                    // températures de y_bas et y_haut
    int points = 0;
    int16_t y[kPoints] = {};
    uint32_t couleur[kPoints] = {};
    Trait trait[kPoints] = {};                            // du point au suivant

    float debut(int j) const { return x0 + static_cast<float>(j) * pas; }
    // Abscisse du début de la tranche `b` du jour `j`.
    int32_t tranche_x(int j, int b) const;
    // Le trait passe-t-il dans le vide à l'abscisse `x` (pointillé : un pas sur deux) ?
    static bool plein_a(int32_t x) { return x / kPasX % 2 == 0; }
};

// La courbe et les extrêmes des jours. Avec `y`, `opacite` (`largeur` valeurs) : la même courbe,
// pixel par pixel, pour le peintre du ciel (kCielSansCourbe : rien).
void frise_calculer(FriseJours& f, float* y = nullptr, float* opacite = nullptr, int largeur = 0);
float frise_temperature(const FriseJours& f, float y);  // température de l'ordonnée `y`
// Dernière tranche dont les nuages par étage sont connus, -1 sans aucune.
int frise_derniere_tranche(const DayForecastData& d);
// Dessin, dans LV_EVENT_DRAW_MAIN : (ox, oy) = coin de l'objet à l'écran.
void frise_dessiner_nuages(const FriseJours& f, lv_layer_t* layer, int j, int32_t ox, int32_t oy, int derniere);
// `fond` : la couleur derrière la courbe, celle du cerne des points (UIColor.BG ou PAGE).
void frise_dessiner_courbe(const FriseJours& f, lv_layer_t* layer, int32_t ox, int32_t oy, uint32_t fond);

// Les jours montrés par le popup Météo : combien (0 à kCielJours), à partir de quelle case de
// cal_jours_data ; `date` faux tant que l'horloge n'est pas réglée. Un jour sans prévision au
// milieu garde sa place (frise_jour_vide).
int frise_jours_montres(int& premier, bool& date);
bool frise_jour_vide(const DayForecastData& d);
