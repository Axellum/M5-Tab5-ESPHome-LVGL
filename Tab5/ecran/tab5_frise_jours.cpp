/**
 * [AI-CONTEXT]
 * @file tab5_frise_jours.cpp
 * @role Implémentation de tab5_frise_jours.h : la courbe unique des jours, leurs nuages par
 *       tranche, et les jours que montre le popup Météo.
 * @architecture_constraint Push-only : tout vient de cal_jours_data. Heures sans nuages par
 *       étage : une seule bande d'après le temps annoncé, dorée pour la part de soleil, grise
 *       pour le reste. Aucune donnée inconnue n'est remplacée par 0.
 */
#include "tab5_frise_jours.h"
#include "tab5_custom.h"
#include "tab5_style_meteo.h"
#include <algorithm>
#include <cmath>
#include <esp_attr.h>

namespace {

using Trait = FriseJours::Trait;
using Extreme = FriseJours::Extreme;
constexpr int kTranches = FriseJours::kTranches;

// Part de soleil (%) d'un jour dont on ne connaît que le temps annoncé.
int part_soleil(const std::string& c) {
    if (c == "sunny" || c == "Clear" || c == "clear-night" || c == "windy") return 100;
    return c.rfind("partlycloudy", 0) == 0 || c == "windy-variant" ? 50 : 0;
}

// Les points par où passe la courbe. `heure` compte depuis 0 h du premier jour de la page.
struct Noeud {
    float heure, t;
    bool connu;
};
constexpr int kNoeudsMax = FriseJours::kMax * 24 + 2;
EXT_RAM_BSS_ATTR Noeud s_noeuds[kNoeudsMax];  // 3 Ko : pas sur la pile de la boucle
constexpr float kLienMax = 4.0f;       // trait plein : 3 heures inconnues de suite au plus
constexpr float kPointilleMax = 24.0f;  // au-delà, un jour manque : rien
constexpr int kHeureBasse = 6, kHeureHaute = 15;

float abscisse(const FriseJours& f, float heure) {
    const int j = static_cast<int>(std::floor(heure / 24.0f));
    return f.debut(j) + (heure - 24.0f * j) * f.journee / 24.0f;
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

int noeuds_du_jour(FriseJours& f, int j, Noeud* n) {
    const DayForecastData& q = cal_jours_data[f.premier + j];
    Extreme &haute = f.hautes[j], &basse = f.basses[j];
    haute = basse = {NAN, NAN, 0, 0, false};
    if (frise_jour_vide(q)) return 0;
    int bas, haut, nb = 0;
    const bool couvert = heures_connues(q, f.premier + j == 0, bas, haut);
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
        haute.x = lroundf(abscisse(f, 24.0f * j + h_haut));
        haute.sur = haut_suppose ? q.tmax : q.temperature_heure(h_haut);
        haute.heure_connue = !haut_cache;
    }
    if (h_bas >= 0 && h_bas != h_haut) {
        basse.t = bas_cache ? q.tmin : chiffre(q.temperature_heure(h_bas), q.tmin);
        basse.x = lroundf(abscisse(f, 24.0f * j + h_bas));
        basse.sur = bas_suppose ? q.tmin : q.temperature_heure(h_bas);
        basse.heure_connue = !bas_cache;
    }
    return nb;
}

}  // namespace

int32_t FriseJours::tranche_x(int j, int b) const {
    return static_cast<int32_t>(std::floor(debut(j) + journee * static_cast<float>(b) / kTranches));
}

int frise_derniere_tranche(const DayForecastData& d) {
    for (int b = kTranches - 1; b >= 0; b--)
        for (const auto& etage : d.nuages)
            if (etage[b] >= 0) return b;
    return -1;
}

// Nuages par étage, puis la bande unique des heures où ils manquent.
void frise_dessiner_nuages(const FriseJours& f, lv_layer_t* layer, int j, int32_t ox, int32_t oy, int derniere) {
    const DayForecastData& q = cal_jours_data[f.premier + j];
    // Bords d'une tranche, à la marge près autour de minuit.
    const int32_t gauche = f.tranche_x(j, 0) + f.bande_marge, droite = f.tranche_x(j, kTranches) - f.bande_marge;
    const auto bord = [&](int b) { return std::clamp(f.tranche_x(j, b), gauche, droite); };
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_color = lv_color_hex(UIColor.METEO_CLOUD);
    for (int e = 0; e < 3; e++) {
        const int8_t* etage = q.nuages[e];
        for (int b = 0, fin = 0; b < kTranches; b = fin + 1) {
            fin = b;
            if (etage[b] < 0) continue;
            // Tranches voisines de même couverture : une seule bande.
            while (fin + 1 < kTranches && etage[fin + 1] == etage[b]) fin++;
            d.bg_opa = fondu(layer, opacite_nuage(etage[b] * 100.0f / 9.0f));
            const int32_t x = bord(b);
            const int32_t w = bord(fin + 1) - x - (fin + 1 < kTranches ? 1 : 0);
            rectangle(layer, d, ox + x, oy + f.bande_y + e * f.bande_pas, w, f.bande_h);
        }
    }
    if (derniere >= kTranches - 1) return;
    const int32_t x = derniere < 0 ? gauche : bord(derniere + 1) + 2;
    const int32_t w = droite - x;
    const int32_t soleil = w * part_soleil(q.condition) / 100;
    d.bg_opa = fondu(layer, LV_OPA_COVER);
    if (soleil < w) rectangle(layer, d, ox + x, oy + f.seule_y, w, f.seule_h);
    d.bg_color = lv_color_hex(UIColor.METEO_CELESTIAL);
    if (soleil > 0) rectangle(layer, d, ox + x, oy + f.seule_y, soleil, f.seule_h);
}

void frise_dessiner_courbe(const FriseJours& f, lv_layer_t* layer, int32_t ox, int32_t oy, uint32_t fond) {
    lv_draw_line_dsc_t l;
    lv_draw_line_dsc_init(&l);
    l.width = 4;
    l.round_start = l.round_end = 1;
    const int32_t x0 = ox + lroundf(f.x0);
    for (int k = 0; k + 1 < f.points; k++) {
        // Pointillé : un pas sur deux.
        if (f.trait[k] == Trait::RIEN || (f.trait[k] == Trait::POINTILLE && k % 2 != 0)) continue;
        const int32_t x = x0 + k * FriseJours::kPasX, haut = std::min(f.y[k], f.y[k + 1]), bas = std::max(f.y[k], f.y[k + 1]);
        if (hors_decoupe(layer, x - 4, oy + haut - 4, FriseJours::kPasX + 9, bas - haut + 9)) continue;
        l.opa = fondu(layer, f.trait[k] == Trait::PLEIN ? LV_OPA_COVER : LV_OPA_50);
        l.color = lv_color_hex(f.couleur[k]);
        l.p1.x = x;
        l.p1.y = oy + f.y[k];
        l.p2.x = x + FriseJours::kPasX;
        l.p2.y = oy + f.y[k + 1];
        lv_draw_line(layer, &l);
    }
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_opa = d.border_opa = fondu(layer, LV_OPA_COVER);
    d.border_width = 2;
    d.border_color = lv_color_hex(fond);
    for (const Extreme* extremes : {f.hautes, f.basses}) {
        for (int j = 0; j < f.n; j++) {
            const Extreme& p = extremes[j];
            if (!p.heure_connue) continue;
            d.bg_color = lv_color_hex(get_temperature_color(p.t));
            rectangle(layer, d, ox + p.x - 6, oy + p.y - 6, 12, 12);
        }
    }
}

// Toute la courbe, entre `y_haut` et `y_bas`, sur 4 degrés au moins (comme les heures).
void frise_calculer(FriseJours& f, float* y, float* opacite, int largeur) {
    Noeud* const n = s_noeuds;
    int nb = 0;
    // Le pointillé entre et sort par les bords de la page : la plus haute de la veille, la suite du lendemain.
    if (f.premier > 0 && !frise_jour_vide(cal_jours_data[f.premier - 1]) && std::isfinite(cal_jours_data[f.premier - 1].tmax))
        n[nb++] = {kHeureHaute - 24.0f, cal_jours_data[f.premier - 1].tmax, false};
    const int premier = nb;
    for (int j = 0; j < f.n; j++) nb += noeuds_du_jour(f, j, n + nb);
    const int fin = nb;
    const int apres = f.premier + f.n;
    if (apres < 15 && !frise_jour_vide(cal_jours_data[apres])) {
        const DayForecastData& q = cal_jours_data[apres];
        const float t = q.temperature_heure(0);
        if (std::isfinite(t)) n[nb++] = {24.0f * f.n, t, true};
        else if (std::isfinite(q.tmin)) n[nb++] = {24.0f * f.n + kHeureBasse, q.tmin, false};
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
        return f.y_bas - part * (f.y_bas - f.y_haut);
    };
    f.t_bas = lo;
    f.t_haut = hi;
    // La courbe en `x`, de gauche à droite : `k` avance d'un appel à l'autre. NAN : avant elle.
    int k = 0;
    const auto lire = [&](float x, float& t) {
        t = NAN;
        while (k + 1 < nb && abscisse(f, n[k + 1].heure) <= x) k++;
        if (k + 1 >= nb || abscisse(f, n[k].heure) > x) {
            // Le point d'arrivée du dernier trait.
            if (nb > 0 && k + 1 >= nb) t = n[nb - 1].t;
            return Trait::RIEN;
        }
        const Noeud &a = n[k], &b = n[k + 1];
        const float ecart = b.heure - a.heure, xa = abscisse(f, a.heure);
        float part = (x - xa) / (abscisse(f, b.heure) - xa);
        const bool plein = a.connu && b.connu && ecart <= kLienMax;
        if (!plein) part = part * part * (3.0f - 2.0f * part);  // plate à la plus haute et à la plus basse
        t = a.t + (b.t - a.t) * part;
        return ecart > kPointilleMax ? Trait::RIEN : (plein ? Trait::PLEIN : Trait::POINTILLE);
    };
    f.points = f.n > 0 ? std::min<int>(FriseJours::kPoints, static_cast<int>((f.n - 1) * f.pas + f.journee) / FriseJours::kPasX + 1) : 0;
    float t = NAN;
    for (int i = 0; i < f.points; i++) {
        f.trait[i] = lire(static_cast<float>(lroundf(f.x0) + i * FriseJours::kPasX), t);
        if (!std::isfinite(t)) continue;
        f.y[i] = static_cast<int16_t>(lroundf(y_de(t)));
        f.couleur[i] = f.couleur_unie != 0 ? f.couleur_unie : get_temperature_color(t);
    }
    k = 0;
    for (int x = 0; y != nullptr && x < largeur; x++) {
        const Trait trait = lire(static_cast<float>(x) + 0.5f, t);
        y[x] = trait == Trait::RIEN ? kCielSansCourbe : y_de(t);
        opacite[x] = trait == Trait::PLEIN ? 1.0f : (FriseJours::plein_a(x) ? 0.5f : 0.0f);
    }
    for (Extreme* extremes : {f.hautes, f.basses})
        for (int j = 0; j < f.n; j++)
            if (std::isfinite(extremes[j].t)) extremes[j].y = lroundf(y_de(extremes[j].sur));
}

float frise_temperature(const FriseJours& f, float y) {
    return f.t_bas + (static_cast<float>(f.y_bas) - y) / static_cast<float>(f.y_bas - f.y_haut) * (f.t_haut - f.t_bas);
}

bool frise_jour_vide(const DayForecastData& d) { return d.est_passe || d.condition.empty(); }

int frise_jours_montres(int& premier, bool& date) {
    const int aujourdhui = cal_index_for_offset(0);
    date = aujourdhui >= 0;
    // L'horloge pas encore réglée : la case 0, comme les tuiles. Réglée, sans case pour
    // aujourd'hui : prévisions trop vieilles, rien.
    premier = std::max(aujourdhui, 0);
    if (!date && local_day_number_today() >= 0) return 0;
    int n = 0;
    for (int j = 0; j < kCielJours && premier + j < 15; j++)
        if (!frise_jour_vide(cal_jours_data[premier + j])) n = j + 1;
    return n;
}
