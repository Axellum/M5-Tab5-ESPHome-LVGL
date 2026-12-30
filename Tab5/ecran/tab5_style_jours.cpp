/**
 * [AI-CONTEXT]
 * @file tab5_style_jours.cpp
 * @role Style « Nuages » sur les cinq cartes des jours de l'accueil (ADR-0088, dessin choisi par
 *       Axel le 30/12/2026) : pas d'icône ; nuages par étage étalés sur la journée, gouttes au
 *       moment où il pleut, deux courbes (la plus haute, la plus basse), pluie en mm et vent.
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

namespace {

// Cotes pour 720 px de haut, ramenées à la carte ; les polices ne rétrécissent pas
// (cf. tab5_style_meteo.cpp).
constexpr int32_t ay(int32_t v) { return (v * kEcranH + 360) / 720; }
constexpr int32_t ax(int32_t v) { return (v * kEcranL + 640) / 1280; }
constexpr int kJours = 5;
constexpr int kTranches = DayForecastData::kTranches;
constexpr int kLisse = 6;
constexpr int kPoints = (kJours - 1) * kLisse + 1;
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
// Courbe des plus hautes ou des plus basses, sur les jours dont la température est connue.
struct Courbe {
    int n = 0;                   // points de la ligne
    int jours = 0;               // jours connus
    uint32_t couleur[kJours] = {};
    int32_t y[kJours] = {};      // par carte ; valable si `connu`
    bool connu[kJours] = {};
    lv_point_precise_t p[kPoints];
};

lv_obj_t* s_obj = nullptr;
Carte s_cartes[kJours];
Courbe s_hautes, s_basses;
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

void dessiner_courbe(lv_layer_t* layer, const Courbe& c, int32_t ox, int32_t oy, int32_t rayon) {
    lv_draw_line_dsc_t l;
    lv_draw_line_dsc_init(&l);
    l.width = 4;
    l.opa = fondu(layer, LV_OPA_COVER);
    l.round_start = l.round_end = 1;
    for (int k = 0; k + 1 < c.n; k++) {
        const int32_t xa = static_cast<int32_t>(c.p[k].x), xb = static_cast<int32_t>(c.p[k + 1].x);
        const int32_t ya = static_cast<int32_t>(std::min(c.p[k].y, c.p[k + 1].y));
        const int32_t yb = static_cast<int32_t>(std::max(c.p[k].y, c.p[k + 1].y));
        if (hors_decoupe(layer, ox + xa - 4, oy + ya - 4, xb - xa + 9, yb - ya + 9)) continue;
        // Couleur du jour le plus proche.
        l.color = lv_color_hex(c.couleur[std::min((k + kLisse / 2) / kLisse, c.jours - 1)]);
        l.p1.x = c.p[k].x + ox;
        l.p1.y = c.p[k].y + oy;
        l.p2.x = c.p[k + 1].x + ox;
        l.p2.y = c.p[k + 1].y + oy;
        lv_draw_line(layer, &l);
    }
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_opa = d.border_opa = fondu(layer, LV_OPA_COVER);
    d.border_width = 2;
    d.border_color = lv_color_hex(UIColor.BG);
    for (int j = 0, k = 0; j < kJours; j++) {
        if (!c.connu[j]) continue;
        d.bg_color = lv_color_hex(c.couleur[k++]);
        rectangle(layer, d, ox + centre(j) - rayon, oy + c.y[j] - rayon, 2 * rayon, 2 * rayon);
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
    dessiner_courbe(layer, s_hautes, ox, oy, 6);
    dessiner_courbe(layer, s_basses, ox, oy, 5);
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

// Place les températures connues entre `y_haut` et `y_bas`, sur 4 degrés au moins (comme les heures).
void calculer_courbe(Courbe& c, float DayForecastData::* valeur, int32_t y_haut, int32_t y_bas) {
    const DayForecastData* q = &cal_jours_data[s_premier];
    float lo = 1e9f, hi = -1e9f, xs[kJours], ys[kJours];
    for (int j = 0; j < kJours; j++) {
        c.connu[j] = !q[j].est_passe && std::isfinite(q[j].*valeur);
        if (!c.connu[j]) continue;
        lo = std::fmin(lo, q[j].*valeur);
        hi = std::fmax(hi, q[j].*valeur);
    }
    if (hi - lo < 4.0f) {
        const float milieu = (lo + hi) / 2.0f;
        lo = milieu - 2.0f;
        hi = milieu + 2.0f;
    }
    c.jours = 0;
    for (int j = 0; j < kJours; j++) {
        if (!c.connu[j]) continue;
        xs[c.jours] = static_cast<float>(centre(j));
        ys[c.jours] = y_bas - (q[j].*valeur - lo) / (hi - lo) * (y_bas - y_haut);
        c.y[j] = static_cast<int32_t>(lroundf(ys[c.jours]));
        c.couleur[c.jours++] = get_temperature_color(q[j].*valeur);
    }
    c.n = ui_courbe_lisse(xs, ys, c.jours, kLisse, c.p);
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

void ecrire_temperature(lv_obj_t* l, float t, uint32_t couleur, int j, int32_t y) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%ld\xC2\xB0", lroundf(t));
    style_texte(l, buf, couleur, centre(j) - ui_largeur_texte(l, buf) / 2, y);
}

void peindre_carte(int j) {
    const DayForecastData& q = cal_jours_data[s_premier + j];
    Carte& u = s_cartes[j];
    ui_hidden(g_day_slots[j].icon_l1, true);
    ui_hidden(g_day_slots[j].icon_l2, true);
    const float soleil = soleil_du_jour(q);
    if (soleil > 0.05f) style_teinte(u.teinte, static_cast<lv_opa_t>(soleil * 80.0f), kAccTuileH / 2);
    else ui_hidden(u.teinte, true);
    if (s_hautes.connu[j]) ecrire_temperature(u.haut, q.tmax, get_temperature_color(q.tmax), j, s_hautes.y[j] - 41);
    else ui_hidden(u.haut, true);
    if (s_basses.connu[j])
        ecrire_temperature(u.bas, q.tmin, couleur_petit_texte(UIColor, get_temperature_color(q.tmin)), j, s_basses.y[j] + 3);
    else ui_hidden(u.bas, true);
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
    const bool nuages = style_meteo() == StyleMeteo::NUAGES && !interface_journee();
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
    calculer_courbe(s_hautes, &DayForecastData::tmax, ay(160), ay(172));
    calculer_courbe(s_basses, &DayForecastData::tmin, ay(196), ay(206));
    for (int j = 0; j < kJours; j++) {
        if (cal_jours_data[premier + j].est_passe) cacher(s_cartes[j]);
        else peindre_carte(j);
    }
    lv_obj_invalidate(s_obj);
}
