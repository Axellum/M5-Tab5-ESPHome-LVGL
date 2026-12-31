/**
 * [AI-CONTEXT]
 * @file tab5_style_jours.cpp
 * @role Style « Nuages » sur les cinq cartes des jours de l'accueil (ADR-0088, dessin choisi par
 *       Axel le 30/12/2026) : pas d'icône ; nuages par étage étalés sur la journée, gouttes au
 *       moment où il pleut, une seule courbe de température heure par heure d'une carte à
 *       l'autre, la plus haute et la plus basse du jour à leur heure, pluie en mm et vent.
 * @curve_rule Trait plein entre deux heures connues, à 3 heures inconnues près (comme Vigie). Au-delà,
 *       pointillé pâle par la plus basse et la plus haute du jour, posées à 6 h et à 15 h : ce n'est
 *       pas une prévision heure par heure, elle ne doit pas y ressembler.
 * @architecture_constraint Push-only : tout vient de cal_jours_data. Heures sans nuages par
 *       étage : une seule bande d'après le temps annoncé, dorée pour la part de soleil, grise
 *       pour le reste. Aucune donnée inconnue n'est remplacée par 0.
 * @memory_constraint Un objet à dessin direct (LV_EVENT_DRAW_MAIN), comme les heures
 *       (tab5_style_meteo.cpp) : une carte hors du morceau d'écran à repeindre est sautée,
 *       aucune allocation pendant le dessin, couleurs calculées avant.
 */
#include "tab5_style_meteo.h"
#include "tab5_custom.h"
#include "tab5_internal.h"
#include "tab5_geometrie.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <esp_attr.h>

namespace {

// Cotes pour 720 px de haut, ramenées à la carte ; les polices ne rétrécissent pas
// (cf. tab5_style_meteo.cpp).
constexpr int32_t ay(int32_t v) { return (v * kEcranH + 360) / 720; }
constexpr int32_t ax(int32_t v) { return (v * kEcranL + 640) / 1280; }
constexpr int kJours = 5;
constexpr int kTranches = DayForecastData::kTranches;
constexpr int32_t kX0 = (kEcranL - 4 * kAccTuilePas - kAccTuileL) / 2;
constexpr int32_t kBas = kAccTuileY + kAccTuileH;
constexpr int32_t kMarge = 9;                              // du bord de la carte aux bandes
constexpr int32_t kJourneeL = kAccTuileL - 2 * kMarge;     // de 0 h à 24 h
constexpr int32_t kBandeY = ay(54), kBandePas = ay(13), kBandeH = ay(10);
constexpr int32_t kSeuleY = kBandeY + kBandePas - ay(2), kSeuleH = kBandeH + ay(4);  // bande unique
constexpr int32_t kTexteY = kBas - 32;                     // pluie et vent, roboto_22
constexpr int32_t kSigneY = kBas - 19;                     // milieu de cette ligne

struct Carte {
    lv_obj_t* teinte = nullptr;  // part de soleil de la journée, en haut de la carte
    lv_obj_t* haut = nullptr;
    lv_obj_t* bas = nullptr;
    lv_obj_t* pluie = nullptr;
    lv_obj_t* vent = nullptr;
    int32_t fleche_x = 0;        // 0 : pas de flèche
    uint32_t fleche_couleur = 0;
};
// La courbe, un point tous les kPasX pixels.
enum class Trait : uint8_t {
    RIEN,
    PLEIN,
    POINTILLE,
};
constexpr int32_t kPasX = 6;
constexpr int kPoints = (4 * kAccTuilePas + kJourneeL) / kPasX + 1;
struct Courbe {
    int16_t y[kPoints] = {};
    uint32_t couleur[kPoints] = {};
    Trait trait[kPoints] = {};   // du point au suivant
};
// La plus haute ou la plus basse d'un jour, à son heure.
struct Extreme {
    float t = NAN;
    float sur = NAN;             // la courbe à cette heure
    int32_t x = 0, y = 0;
    bool heure_connue = false;   // sinon posée à une heure supposée : pas de point sur la courbe
};

lv_obj_t* s_obj = nullptr;
Carte s_cartes[kJours];
EXT_RAM_BSS_ATTR Courbe s_courbe;
Extreme s_hautes[kJours], s_basses[kJours];
int s_premier = 0;
bool s_forme = false;            // cartes à la forme de « Nuages »

int32_t centre(int j) { return kX0 + j * kAccTuilePas + kAccTuileL / 2; }
int32_t debut(int j) { return centre(j) - kAccTuileL / 2 + kMarge; }
// Abscisse du début de la tranche `b` dans la journée.
int32_t tranche_x(int j, int b) { return debut(j) + kJourneeL * b / kTranches; }

bool commence(const std::string& s, const char* debut_attendu) { return s.rfind(debut_attendu, 0) == 0; }

// Part de soleil (%) d'un jour dont on ne connaît que le temps annoncé.
int part_soleil(const std::string& c) {
    if (c == "sunny" || c == "Clear" || c == "clear-night" || c == "windy") return 100;
    return commence(c, "partlycloudy") || c == "windy-variant" ? 50 : 0;
}

// Dernière tranche dont les nuages par étage sont connus, -1 sans aucune.
int derniere_tranche(const DayForecastData& d) {
    for (int b = kTranches - 1; b >= 0; b--)
        for (const auto& etage : d.nuages)
            if (etage[b] >= 0) return b;
    return -1;
}

// Force de la pluie par tranche, 0 à 4. Quantité inconnue mais pluie annoncée : un signe une
// tranche sur deux, sans l'icône rien d'autre ne le dirait.
void forces_pluie(const DayForecastData& d, int (&force)[kTranches]) {
    bool connue = false;
    for (int b = 0; b < kTranches; b++) {
        connue |= d.averses[b] >= 0;
        force[b] = std::max<int>(d.averses[b], 0);
    }
    if (connue) return;
    const std::string& c = d.condition;
    int signe = c == "rainy" || c == "lightning-rainy" || c == "hail" || commence(c, "snowy") ? 1 : 0;
    if (c == "pouring") signe = 2;
    for (int b = 1; b < kTranches; b += 2) force[b] = signe;
}

void eclair(lv_layer_t* layer, int32_t x, int32_t y) {
    if (hors_decoupe(layer, x - 8, y - 11, 17, 23)) return;
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = lv_color_hex(UIColor.METEO_THUNDER);
    d.opa = fondu(layer, LV_OPA_COVER);
    constexpr int kP[2][3][2] = {{{3, -10}, {-7, 3}, {3, 2}}, {{-3, 11}, {7, -2}, {-3, -1}}};
    for (const auto& triangle : kP) {
        for (int k = 0; k < 3; k++) {
            d.p[k].x = x + triangle[k][0];
            d.p[k].y = y + triangle[k][1];
        }
        lv_draw_triangle(layer, &d);
    }
}

void flocon(lv_layer_t* layer, int32_t x, int32_t y) {
    if (hors_decoupe(layer, x - 7, y - 8, 15, 17)) return;
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.width = 2;
    d.color = lv_color_hex(UIColor.TEXT_PRIMARY);
    d.opa = fondu(layer, LV_OPA_COVER);
    constexpr int kBranche[3][2] = {{0, 6}, {5, 3}, {5, -3}};
    for (const auto& v : kBranche) {
        d.p1.x = x - v[0];
        d.p1.y = y - v[1];
        d.p2.x = x + v[0];
        d.p2.y = y + v[1];
        lv_draw_line(layer, &d);
    }
}

// Nuages par étage, puis la bande unique des heures où ils manquent.
void dessiner_ciel(lv_layer_t* layer, const DayForecastData& q, int j, int32_t ox, int32_t oy, int derniere) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = lv_color_hex(UIColor.METEO_CLOUD);
    for (int e = 0; e < 3; e++) {
        const int8_t* etage = q.nuages[e];
        for (int b = 0, f = 0; b < kTranches; b = f + 1) {
            f = b;
            if (etage[b] < 0) continue;
            // Tranches voisines de même couverture : une seule bande.
            while (f + 1 < kTranches && etage[f + 1] == etage[b]) f++;
            d.bg_opa = fondu(layer, opacite_nuage(etage[b] * 100.0f / 9.0f));
            const int32_t x = tranche_x(j, b);
            const int32_t w = tranche_x(j, f + 1) - x - (f + 1 < kTranches ? 1 : 0);
            rectangle(layer, d, ox + x, oy + kBandeY + e * kBandePas, w, kBandeH);
        }
    }
    if (derniere >= kTranches - 1) return;
    const int32_t x = derniere < 0 ? debut(j) : tranche_x(j, derniere + 1) + 2;
    const int32_t w = debut(j) + kJourneeL - x;
    const int32_t soleil = w * part_soleil(q.condition) / 100;
    d.bg_opa = fondu(layer, LV_OPA_COVER);
    if (soleil < w) rectangle(layer, d, ox + x, oy + kSeuleY, w, kSeuleH);
    d.bg_color = lv_color_hex(UIColor.METEO_CELESTIAL);
    if (soleil > 0) rectangle(layer, d, ox + x, oy + kSeuleY, soleil, kSeuleH);
}

// Gouttes ou flocons sous les bandes ; l'éclair à la tranche la plus arrosée, à défaut l'après-midi.
void dessiner_precipitations(lv_layer_t* layer, const DayForecastData& q, int j, int32_t ox, int32_t y) {
    const bool neige = commence(q.condition, "snowy"), orage = commence(q.condition, "lightning");
    int force[kTranches];
    forces_pluie(q, force);
    constexpr int kApresMidi = 4;  // 12 h à 15 h
    int fort = kApresMidi;
    for (int b = 0; b < kTranches; b++)
        if (force[b] > force[fort] || (force[b] == force[fort] && std::abs(b - kApresMidi) < std::abs(fort - kApresMidi)))
            fort = b;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_opa = fondu(layer, LV_OPA_COVER);
    d.bg_color = lv_color_hex(neige ? UIColor.TEXT_PRIMARY : UIColor.METEO_PRECIP);
    for (int b = 0; b < kTranches; b++) {
        const int32_t x = ox + (tranche_x(j, b) + tranche_x(j, b + 1)) / 2;
        const int n = force[b];
        if (orage && b == fort) {
            eclair(layer, x, y + 7);
        } else if (neige) {
            if (n > 0) flocon(layer, x - 4, y + 6);
            if (n > 1) rectangle(layer, d, x + 4, y + 11, 4, 4);
            if (n > 2) rectangle(layer, d, x + 5, y + 1, 4, 4);
        } else {
            // Une à trois gouttes en quinconce, plus grosses à la force 4.
            constexpr int kDx[3] = {-6, 4, -6}, kDy[3] = {0, 5, 10};
            for (int k = 0; k < std::min(n, 3); k++) rectangle(layer, d, x + kDx[k], y + kDy[k], n > 3 ? 5 : 3, 8);
        }
    }
}

void dessiner_brouillard(lv_layer_t* layer, int32_t cx, int32_t cy) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = lv_color_hex(UIColor.METEO_CLOUD);
    d.bg_opa = fondu(layer, LV_OPA_COVER);
    for (int k = -1; k < 2; k++) rectangle(layer, d, cx - 12 + k * 3, cy + k * 7 - 1, 24, 3);
}

void dessiner_courbe(lv_layer_t* layer, int32_t ox, int32_t oy) {
    const Courbe& c = s_courbe;
    lv_draw_line_dsc_t l;
    lv_draw_line_dsc_init(&l);
    l.width = 4;
    l.round_start = l.round_end = 1;
    const int32_t x0 = ox + debut(0);
    for (int k = 0; k + 1 < kPoints; k++) {
        // Pointillé : un pas sur deux.
        if (c.trait[k] == Trait::RIEN || (c.trait[k] == Trait::POINTILLE && k % 2 != 0)) continue;
        const int32_t x = x0 + k * kPasX, haut = std::min(c.y[k], c.y[k + 1]), bas = std::max(c.y[k], c.y[k + 1]);
        if (hors_decoupe(layer, x - 4, oy + haut - 4, kPasX + 9, bas - haut + 9)) continue;
        l.opa = fondu(layer, c.trait[k] == Trait::PLEIN ? LV_OPA_COVER : LV_OPA_50);
        l.color = lv_color_hex(c.couleur[k]);
        l.p1.x = x;
        l.p1.y = oy + c.y[k];
        l.p2.x = x + kPasX;
        l.p2.y = oy + c.y[k + 1];
        lv_draw_line(layer, &l);
    }
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_opa = d.border_opa = fondu(layer, LV_OPA_COVER);
    d.border_width = 2;
    d.border_color = lv_color_hex(UIColor.BG);
    for (const Extreme* extremes : {s_hautes, s_basses}) {
        for (int j = 0; j < kJours; j++) {
            const Extreme& p = extremes[j];
            if (!p.heure_connue) continue;
            d.bg_color = lv_color_hex(get_temperature_color(p.t));
            rectangle(layer, d, ox + p.x - 6, oy + p.y - 6, 12, 12);
        }
    }
}

void dessiner(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t c;
    lv_obj_get_coords(lv_event_get_target_obj(e), &c);
    const int32_t ox = c.x1, oy = c.y1;
    for (int j = 0; j < kJours; j++) {
        const DayForecastData& q = cal_jours_data[s_premier + j];
        if (q.est_passe || hors_decoupe(layer, ox + centre(j) - kAccTuileL / 2, oy + kBandeY, kAccTuileL, kBas - kBandeY)) continue;
        const int derniere = derniere_tranche(q);
        dessiner_ciel(layer, q, j, ox, oy, derniere);
        // Sous la bande unique, plus haut que sous les trois : l'éclair ne touche pas la température.
        const int32_t sous = derniere < 0 ? kSeuleY + kSeuleH : kBandeY + 2 * kBandePas + kBandeH;
        dessiner_precipitations(layer, q, j, ox, oy + sous + 3);
        if (q.condition == "fog") dessiner_brouillard(layer, ox + centre(j), oy + kSigneY);
        const Carte& u = s_cartes[j];
        if (u.fleche_x > 0) fleche_vent(layer, ox + u.fleche_x, oy + kSigneY, q.direction, u.fleche_couleur);
    }
    dessiner_courbe(layer, ox, oy);
}

// Une fois : la teinte au fond des cartes, puis le tracé et les textes par-dessus.
bool construire() {
    if (s_obj != nullptr) return true;
    lv_obj_t* calque = g_tuiles_ui.calque_jours;
    if (calque == nullptr || g_style_meteo_ui.police == nullptr) return false;
    for (const WeatherDaySlot& s : g_day_slots)
        if (s.icon_l1 == nullptr || s.icon_l2 == nullptr) return false;
    s_obj = ui_rectangle(calque, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(s_obj, dessiner, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_set_scrollable(s_obj, false);
    ui_poser(s_obj, 0, 0, kEcranL, kBas);
    for (int j = 0; j < kJours; j++) {
        Carte& u = s_cartes[j];
        u.teinte = style_teinte_creer(lv_obj_get_parent(g_day_slots[j].icon_l1));
        u.haut = style_etiquette(calque, g_style_meteo_ui.police_grasse);
        u.bas = style_etiquette(calque, g_style_meteo_ui.police);
        u.pluie = style_etiquette(calque, g_style_meteo_ui.police);
        u.vent = style_etiquette(calque, g_style_meteo_ui.police);
    }
    return true;
}

void cacher(Carte& u) {
    for (lv_obj_t* o : {u.teinte, u.haut, u.bas, u.pluie, u.vent}) ui_hidden(o, true);
    u.fleche_x = 0;
}

// Les points par où passe la courbe. `heure` compte depuis 0 h du premier jour de la page.
struct Noeud {
    float heure, t;
    bool connu;
};
constexpr int kNoeudsMax = kJours * 26 + 2;
constexpr float kLienMax = 4.0f;       // trait plein : 3 heures inconnues de suite au plus
constexpr float kPointilleMax = 24.0f;  // au-delà, un jour manque : rien
constexpr int kHeureBasse = 6, kHeureHaute = 15;

float abscisse(float heure) {
    const int j = static_cast<int>(std::floor(heure / 24.0f));
    return kX0 + j * kAccTuilePas + kMarge + (heure - 24.0f * j) * kJourneeL / 24.0f;
}

// Les heures connues d'un jour ; vrai si elles le couvrent jusqu'à minuit (depuis 0 h, sauf aujourd'hui).
bool heures_connues(const DayForecastData& q, bool aujourdhui, int& bas, int& haut) {
    int avant = -1;
    bool couvert = true;
    bas = haut = -1;
    for (int h = 0; h < 24; h++) {
        const float t = q.temperature_heure(h);
        if (!std::isfinite(t)) continue;
        if (h - avant > kLienMax && !(avant < 0 && aujourdhui)) couvert = false;
        if (bas < 0 || t < q.temperature_heure(bas)) bas = h;
        if (haut < 0 || t > q.temperature_heure(haut)) haut = h;
        avant = h;
    }
    return couvert && avant >= 0 && 24 - avant <= kLienMax;
}

// Une température extrême du jour peut-elle être posée à cette heure supposée ? Pas à côté d'une
// heure connue : elle y creuserait une fausse pointe (sources aux heures espacées de 6 h).
bool heure_libre(const DayForecastData& q, int heure) {
    for (int k = heure - 1; k <= std::min(heure + 1, 23); k++)
        if (std::isfinite(q.temperature_heure(k))) return false;
    return true;
}

// Le chiffre du jour à la place de celui de l'heure quand ils ne diffèrent que de l'arrondi.
float chiffre(float heure, float jour) { return std::fabs(heure - jour) <= 0.75f ? jour : heure; }

int noeuds_du_jour(int j, Noeud* n) {
    const DayForecastData& q = cal_jours_data[s_premier + j];
    Extreme &haute = s_hautes[j], &basse = s_basses[j];
    haute = basse = Extreme{};
    if (q.est_passe) return 0;
    int bas, haut, nb = 0;
    const bool couvert = heures_connues(q, s_premier + j == 0, bas, haut);
    int h_bas = bas, h_haut = haut;
    // Les heures connues ne montrent pas la plus basse ou la plus haute du jour : son chiffre est
    // celui du jour, et la courbe y passe si la place est libre.
    bool bas_cache = false, haut_cache = false, bas_suppose = false, haut_suppose = false;
    if (!couvert) {
        bas_cache = std::isfinite(q.tmin) && (bas < 0 || q.temperature_heure(bas) > q.tmin + 0.75f);
        haut_cache = std::isfinite(q.tmax) && (haut < 0 || q.temperature_heure(haut) < q.tmax - 0.75f);
        // Matin déjà connu : la plus basse est le soir, si rien n'est connu de l'après-midi.
        bool soir_inconnu = true;
        for (int h = 12; h < 24; h++) soir_inconnu = soir_inconnu && !std::isfinite(q.temperature_heure(h));
        if (bas_cache && heure_libre(q, kHeureBasse)) h_bas = kHeureBasse, bas_suppose = true;
        else if (bas_cache && soir_inconnu) h_bas = 23, bas_suppose = true;
        if (haut_cache && heure_libre(q, kHeureHaute)) h_haut = kHeureHaute, haut_suppose = true;
    }
    for (int h = 0; h < 24; h++) {
        const float t = q.temperature_heure(h);
        if (bas_suppose && h == h_bas) n[nb++] = {24.0f * j + h, q.tmin, false};
        else if (haut_suppose && h == h_haut) n[nb++] = {24.0f * j + h, q.tmax, false};
        else if (std::isfinite(t)) n[nb++] = {24.0f * j + h, t, true};
    }
    // Aujourd'hui, comme Vigie : la plus haute et la plus basse des heures qui restent.
    if (h_haut >= 0) {
        haute.t = haut_cache ? q.tmax : chiffre(q.temperature_heure(h_haut), q.tmax);
        haute.x = lroundf(abscisse(24.0f * j + h_haut));
        haute.sur = haut_suppose ? q.tmax : q.temperature_heure(h_haut);
        haute.heure_connue = !haut_cache;
    }
    if (h_bas >= 0 && h_bas != h_haut) {
        basse.t = bas_cache ? q.tmin : chiffre(q.temperature_heure(h_bas), q.tmin);
        basse.x = lroundf(abscisse(24.0f * j + h_bas));
        basse.sur = bas_suppose ? q.tmin : q.temperature_heure(h_bas);
        basse.heure_connue = !bas_cache;
    }
    return nb;
}

// Toute la courbe, entre `y_haut` et `y_bas`, sur 4 degrés au moins (comme les heures).
void calculer_courbe(int32_t y_haut, int32_t y_bas) {
    Noeud n[kNoeudsMax];
    int nb = 0;
    // Le pointillé entre et sort par les bords de la page : la plus haute de la veille, la suite du lendemain.
    if (s_premier > 0 && !cal_jours_data[s_premier - 1].est_passe && std::isfinite(cal_jours_data[s_premier - 1].tmax))
        n[nb++] = {kHeureHaute - 24.0f, cal_jours_data[s_premier - 1].tmax, false};
    const int premier = nb;
    for (int j = 0; j < kJours; j++) nb += noeuds_du_jour(j, n + nb);
    const int fin = nb;
    const int apres = s_premier + kJours;
    if (apres < 15 && !cal_jours_data[apres].est_passe) {
        const DayForecastData& q = cal_jours_data[apres];
        const float t = q.temperature_heure(0);
        if (std::isfinite(t)) n[nb++] = {24.0f * kJours, t, true};
        else if (std::isfinite(q.tmin)) n[nb++] = {24.0f * kJours + kHeureBasse, q.tmin, false};
    }
    float lo = 1e9f, hi = -1e9f;
    for (int k = premier; k < fin; k++) {
        lo = std::fmin(lo, n[k].t);
        hi = std::fmax(hi, n[k].t);
    }
    if (hi - lo < 4.0f) {
        const float milieu = (lo + hi) / 2.0f;
        lo = milieu - 2.0f;
        hi = milieu + 2.0f;
    }
    // Bornée : la veille et le lendemain, hors de la page, ne comptent pas dans l'échelle.
    const auto y_de = [&](float t) {
        const float part = std::clamp((t - lo) / (hi - lo), 0.0f, 1.0f);
        return static_cast<int16_t>(lroundf(y_bas - part * (y_bas - y_haut)));
    };
    int k = 0;
    for (int i = 0; i < kPoints; i++) {
        const float x = static_cast<float>(debut(0) + i * kPasX);
        s_courbe.trait[i] = Trait::RIEN;
        while (k + 1 < nb && abscisse(n[k + 1].heure) <= x) k++;
        if (k + 1 >= nb || abscisse(n[k].heure) > x) {
            // Le point d'arrivée du dernier trait.
            if (nb > 0 && k + 1 >= nb) s_courbe.y[i] = y_de(n[nb - 1].t);
            continue;
        }
        const Noeud &a = n[k], &b = n[k + 1];
        const float ecart = b.heure - a.heure, xa = abscisse(a.heure);
        float part = (x - xa) / (abscisse(b.heure) - xa);
        const bool plein = a.connu && b.connu && ecart <= kLienMax;
        if (!plein) part = part * part * (3.0f - 2.0f * part);  // plate à la plus haute et à la plus basse
        const float t = a.t + (b.t - a.t) * part;
        s_courbe.y[i] = y_de(t);
        s_courbe.couleur[i] = get_temperature_color(t);
        if (ecart <= kPointilleMax) s_courbe.trait[i] = plein ? Trait::PLEIN : Trait::POINTILLE;
    }
    for (Extreme* extremes : {s_hautes, s_basses})
        for (int j = 0; j < kJours; j++)
            if (std::isfinite(extremes[j].t)) extremes[j].y = y_de(extremes[j].sur);
}

// Part de soleil de 9 h à 18 h, 0 à 1, d'après les nuages par étage (les hauts comptent moitié).
float soleil_du_jour(const DayForecastData& d) {
    int couvert = 0, n = 0;
    for (int b = 3; b < 6; b++) {
        if (d.nuages[0][b] < 0 && d.nuages[1][b] < 0 && d.nuages[2][b] < 0) continue;
        couvert += std::max({static_cast<int>(d.nuages[2][b]), static_cast<int>(d.nuages[1][b]), d.nuages[0][b] / 2});
        n++;
    }
    return n > 0 ? 1.0f - static_cast<float>(couvert) / (9.0f * n) : 0.0f;
}

// Un chiffre au-dessus ou au-dessous de la courbe, à son heure, sans sortir de la carte.
void ecrire_temperature(lv_obj_t* l, const Extreme& p, uint32_t couleur, int j, int32_t dy) {
    if (!std::isfinite(p.t)) {
        ui_hidden(l, true);
        return;
    }
    char buf[16];
    snprintf(buf, sizeof(buf), "%ld\xC2\xB0", lroundf(p.t));
    const int32_t w = ui_largeur_texte(l, buf), demi = kAccTuileL / 2 - kMarge;
    style_texte(l, buf, couleur, std::clamp<int32_t>(p.x - w / 2, centre(j) - demi, centre(j) + demi - w), p.y + dy);
}

void peindre_carte(int j) {
    const DayForecastData& q = cal_jours_data[s_premier + j];
    Carte& u = s_cartes[j];
    ui_hidden(g_day_slots[j].icon_l1, true);
    ui_hidden(g_day_slots[j].icon_l2, true);
    const float soleil = soleil_du_jour(q);
    if (soleil > 0.05f) style_teinte(u.teinte, static_cast<lv_opa_t>(soleil * 80.0f), kAccTuileH / 2);
    else ui_hidden(u.teinte, true);
    ecrire_temperature(u.haut, s_hautes[j], get_temperature_color(s_hautes[j].t), j, -41);
    ecrire_temperature(u.bas, s_basses[j], couleur_petit_texte(UIColor, get_temperature_color(s_basses[j].t)), j, 5);
    char buf[16];
    if (q.pluie >= 0.5f) {
        snprintf(buf, sizeof(buf), "%ld mm", lroundf(q.pluie));
        style_texte(u.pluie, buf, couleur_petit_texte(UIColor, UIColor.METEO_PRECIP), centre(j) - kAccTuileL / 2 + ax(12), kTexteY);
    } else {
        ui_hidden(u.pluie, true);
    }
    u.fleche_x = 0;
    if (!std::isfinite(q.vent)) {
        ui_hidden(u.vent, true);
        return;
    }
    snprintf(buf, sizeof(buf), "%ld", lroundf(q.vent));
    const int32_t x = centre(j) + kAccTuileL / 2 - ax(12) - ui_largeur_texte(u.vent, buf);
    u.fleche_couleur = couleur_vent(q.vent);
    style_texte(u.vent, buf, u.fleche_couleur, x, kTexteY);
    if (std::isfinite(q.direction)) u.fleche_x = x - 13;
}

}  // namespace

bool style_jours_preparer() {
    // « Journée » (ADR-0090) garde ses cartes, comme pour les heures.
    // « Ciel dessiné » (ADR-0091) prend les cartes de « Nuages », comme pour les heures.
    const bool nuages = style_meteo() != StyleMeteo::CLASSIQUE && !interface_journee();
    if (!nuages && !s_forme) return false;  // jamais quitté « Classique » : rien n'est touché
    if (!construire()) return false;
    if (s_forme == nuages) return nuages;
    s_forme = nuages;
    ui_hidden(s_obj, !nuages);
    if (!nuages)
        for (Carte& u : s_cartes) cacher(u);
    return nuages;
}

void style_jours_peindre(int premier) {
    if (!s_forme) return;
    s_premier = premier;
    calculer_courbe(ay(162), ay(204));
    for (int j = 0; j < kJours; j++) {
        if (cal_jours_data[premier + j].est_passe) cacher(s_cartes[j]);
        else peindre_carte(j);
    }
    lv_obj_invalidate(s_obj);
}
