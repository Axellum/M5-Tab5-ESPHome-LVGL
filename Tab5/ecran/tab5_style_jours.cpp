/**
 * [AI-CONTEXT]
 * @file tab5_style_jours.cpp
 * @role Style « Nuages » sur les cinq cartes des jours de l'accueil (ADR-0088, dessin choisi par
 *       Axel le 30/12/2026) : pas d'icône ; nuages par étage étalés sur la journée, gouttes au
 *       moment où il pleut, une seule courbe de température heure par heure d'une carte à
 *       l'autre, la plus haute et la plus basse du jour à leur heure, pluie en mm et vent.
 *       Bandes et courbe : tab5_frise_jours.h, communes avec la page « N jours » du popup Météo.
 * @architecture_constraint Push-only : tout vient de cal_jours_data. Aucune donnée inconnue
 *       n'est remplacée par 0.
 * @memory_constraint Un objet à dessin direct (LV_EVENT_DRAW_MAIN), comme les heures
 *       (tab5_style_meteo.cpp) : une carte hors du morceau d'écran à repeindre est sautée,
 *       aucune allocation pendant le dessin, couleurs calculées avant.
 */
#include "tab5_style_meteo.h"
#include "tab5_frise_jours.h"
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

lv_obj_t* s_obj = nullptr;
Carte s_cartes[kJours];
EXT_RAM_BSS_ATTR FriseJours s_frise;
bool s_forme = false;            // cartes à la forme de « Nuages »

int32_t centre(int j) { return kX0 + j * kAccTuilePas + kAccTuileL / 2; }

bool commence(const std::string& s, const char* debut_attendu) { return s.rfind(debut_attendu, 0) == 0; }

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

// Gouttes ou flocons sous les bandes ; l'éclair à la tranche la plus arrosée, à défaut l'après-midi.
void dessiner_precipitations(lv_layer_t* layer, const DayForecastData& q, int j, int32_t ox, int32_t y) {
    const bool neige = commence(q.condition, "snowy"), orage = commence(q.condition, "lightning");
    int force[kTranches];
    jour_forces_pluie(q, force);
    const int fort = jour_tranche_forte(force);
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = LV_RADIUS_CIRCLE;
    d.bg_opa = fondu(layer, LV_OPA_COVER);
    d.bg_color = lv_color_hex(neige ? UIColor.TEXT_PRIMARY : UIColor.METEO_PRECIP);
    for (int b = 0; b < kTranches; b++) {
        const int32_t x = ox + (s_frise.tranche_x(j, b) + s_frise.tranche_x(j, b + 1)) / 2;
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

void dessiner(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t c;
    lv_obj_get_coords(lv_event_get_target_obj(e), &c);
    const int32_t ox = c.x1, oy = c.y1;
    for (int j = 0; j < kJours; j++) {
        const DayForecastData& q = cal_jours_data[s_frise.premier + j];
        if (q.est_passe || hors_decoupe(layer, ox + centre(j) - kAccTuileL / 2, oy + kBandeY, kAccTuileL, kBas - kBandeY)) continue;
        const int derniere = frise_derniere_tranche(q);
        frise_dessiner_nuages(s_frise, layer, j, ox, oy, derniere);
        // Sous la bande unique, plus haut que sous les trois : l'éclair ne touche pas la température.
        const int32_t sous = derniere < 0 ? kSeuleY + kSeuleH : kBandeY + 2 * kBandePas + kBandeH;
        dessiner_precipitations(layer, q, j, ox, oy + sous + 3);
        if (q.condition == "fog") dessiner_brouillard(layer, ox + centre(j), oy + kSigneY);
        const Carte& u = s_cartes[j];
        if (u.fleche_x > 0) fleche_vent(layer, ox + u.fleche_x, oy + kSigneY, q.direction, u.fleche_couleur);
    }
    frise_dessiner_courbe(s_frise, layer, ox, oy, UIColor.BG);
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
void ecrire_temperature(lv_obj_t* l, const FriseJours::Extreme& p, uint32_t couleur, int j, int32_t dy) {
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
    const DayForecastData& q = cal_jours_data[s_frise.premier + j];
    Carte& u = s_cartes[j];
    ui_hidden(g_day_slots[j].icon_l1, true);
    ui_hidden(g_day_slots[j].icon_l2, true);
    const float soleil = soleil_du_jour(q);
    if (soleil > 0.05f) style_teinte(u.teinte, static_cast<lv_opa_t>(soleil * 80.0f), kAccTuileH / 2);
    else ui_hidden(u.teinte, true);
    ecrire_temperature(u.haut, s_frise.hautes[j], get_temperature_color(s_frise.hautes[j].t), j, -41);
    ecrire_temperature(u.bas, s_frise.basses[j], couleur_petit_texte(UIColor, get_temperature_color(s_frise.basses[j].t)), j, 5);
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
    FriseJours& f = s_frise;
    f.premier = premier;
    f.n = kJours;
    f.x0 = static_cast<float>(kX0 + kMarge);
    f.pas = static_cast<float>(kAccTuilePas);
    f.journee = static_cast<float>(kJourneeL);
    f.y_haut = ay(162);
    f.y_bas = ay(204);
    f.bande_y = kBandeY;
    f.bande_pas = kBandePas;
    f.bande_h = kBandeH;
    f.seule_y = kSeuleY;
    f.seule_h = kSeuleH;
    frise_calculer(f);
    for (int j = 0; j < kJours; j++) {
        if (cal_jours_data[premier + j].est_passe) cacher(s_cartes[j]);
        else peindre_carte(j);
    }
    lv_obj_invalidate(s_obj);
}
