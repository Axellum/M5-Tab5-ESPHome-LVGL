/**
 * [AI-CONTEXT]
 * @file tab5_style_meteo.cpp
 * @role Style « Nuages » des prévisions à l'heure (ADR-0088) : le tracé commun
 *       (TraceHeures) et les cinq tuiles des heures de l'accueil. La page « Aujourd'hui » du
 *       popup Météo pose le même tracé dans sa zone (peindre_heures, tab5_meteo.cpp).
 * @architecture_constraint Push-only : tout vient de cal_heures_data. Une donnée inconnue
 *       (NAN) n'est PAS dessinée, jamais remplacée par 0 : sans nuages par étage, une seule
 *       bande (la couverture totale) ; sans aucun nuage, l'icône seule ; sans lumière, pas de
 *       pointillé ; sans vent, ni flèche ni valeur.
 * @memory_constraint Un objet à dessin direct (LV_EVENT_DRAW_MAIN) plutôt qu'un objet par
 *       trait : une image de l'accueil n'en crée aucun, et un morceau d'écran ne dessine que
 *       ce qu'il touche (cadre de découpe lu d'abord). Aucune allocation pendant le dessin.
 * @ai_warning LVGL ne trace de pointillés que sur les lignes droites : la lumière est une
 *       suite de points posés à la main.
 */
#include "tab5_style_meteo.h"
#include "tab5_ciel_page.h"
#include "tab5_custom.h"
#include "tab5_internal.h"
#include "tab5_geometrie.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <esp_attr.h>

StyleMeteoUI g_style_meteo_ui;

// ─── Outils de dessin communs aux heures et aux jours ───

bool hors_decoupe(const lv_layer_t* layer, int32_t x, int32_t y, int32_t w, int32_t h) {
    const lv_area_t& c = layer->_clip_area;
    return x > c.x2 || y > c.y2 || x + w <= c.x1 || y + h <= c.y1;
}

lv_opa_t fondu(const lv_layer_t* layer, int32_t opa) { return LV_OPA_MIX2(opa, layer->opa); }

void rectangle(lv_layer_t* layer, const lv_draw_rect_dsc_t& d, int32_t x, int32_t y, int32_t w, int32_t h) {
    // LVGL crée une tâche même hors du morceau d'écran à repeindre : on s'arrête avant.
    if (hors_decoupe(layer, x, y, w, h)) return;
    const lv_area_t a = {x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &d, &a);
}

lv_opa_t opacite_nuage(float pct) { return static_cast<lv_opa_t>(26 + lroundf(pct * 2.29f)); }

void fleche_vent(lv_layer_t* layer, int32_t cx, int32_t cy, float direction, uint32_t couleur) {
    if (hors_decoupe(layer, cx - 11, cy - 11, 23, 23)) return;
    const float a = direction * static_cast<float>(M_PI) / 180.0f;
    // Vecteur vers où va le vent, écran : y vers le bas.
    const float dx = -std::sin(a), dy = std::cos(a);
    const float x = static_cast<float>(cx), y = static_cast<float>(cy);
    const auto point = [&](float av, float cote) {
        return lv_point_precise_t{static_cast<lv_value_precise_t>(lroundf(x + av * dx - cote * dy)),
                                  static_cast<lv_value_precise_t>(lroundf(y + av * dy + cote * dx))};
    };
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = lv_color_hex(couleur);
    d.opa = fondu(layer, LV_OPA_COVER);
    for (float cote : {-6.0f, 6.0f}) {
        d.p[0] = point(8.0f, 0.0f);
        d.p[1] = point(-7.0f, cote);
        d.p[2] = point(-3.0f, 0.0f);
        lv_draw_triangle(layer, &d);
    }
}

lv_obj_t* style_etiquette(lv_obj_t* parent, esphome::font::Font* police) {
    lv_obj_t* l = lv_label_create(parent);
    if (police != nullptr) esphome::lvgl::lv_obj_set_style_text_font(l, police, LV_PART_MAIN);
    lv_label_set_text(l, "");
    lv_obj_set_clickable(l, false);
    lv_obj_set_hidden(l, true);
    return l;
}

void style_texte(lv_obj_t* l, const char* txt, uint32_t couleur, int32_t x, int32_t y) {
    ui_text(l, txt);
    ui_text_color(l, couleur);
    ui_x(l, x);
    ui_y(l, y);
    ui_hidden(l, false);
}

lv_obj_t* style_teinte_creer(lv_obj_t* carte) {
    lv_obj_t* t = ui_rectangle(carte, LV_OPA_COVER, 0);
    lv_obj_move_to_index(t, 0);
    lv_obj_set_style_bg_grad_dir(t, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_bg_grad_opa(t, LV_OPA_TRANSP, LV_PART_MAIN);
    return t;
}

void style_teinte(lv_obj_t* teinte, lv_opa_t opa, int32_t h) {
    ui_style_couleur(teinte, LV_STYLE_BG_COLOR, UIColor.METEO_CELESTIAL);
    ui_style_couleur(teinte, LV_STYLE_BG_GRAD_COLOR, UIColor.METEO_CELESTIAL);
    ui_style_num(teinte, LV_STYLE_BG_MAIN_OPA, opa);
    ui_style_num(teinte, LV_STYLE_RADIUS, lv_obj_get_style_radius(lv_obj_get_parent(teinte), LV_PART_MAIN));
    ui_poser(teinte, 0, 0, lv_pct(100), h);
}

namespace {

StyleMeteo s_style = StyleMeteo::CLASSIQUE;

constexpr float kLumierePleine = 1000.0f;   // W/m² : plein soleil d'été
constexpr float kPluieEchelleMin = 2.0f;    // mm : une bruine reste basse (comme le popup)
constexpr int32_t kPointPas = 8;            // pointillé de la lumière
constexpr int32_t kPointTaille = 3;
constexpr int32_t kPluiePas = 4;            // largeur d'une tranche du voile de pluie

// Ordonnée d'une courbe (points d'abscisses croissantes) en x ; constante hors de ses bouts.
// `i` avance avec x : à reprendre d'un appel à l'autre tant que x croît.
int32_t courbe_y(const lv_point_precise_t* p, int n, int32_t x, int& i) {
    if (x <= static_cast<int32_t>(p[0].x)) return static_cast<int32_t>(p[0].y);
    while (i < n - 1 && static_cast<int32_t>(p[i + 1].x) < x) i++;
    if (i >= n - 1) return static_cast<int32_t>(p[n - 1].y);
    const float x0 = p[i].x, x1 = p[i + 1].x, y0 = p[i].y, y1 = p[i + 1].y;
    return static_cast<int32_t>(lroundf(x1 > x0 ? y0 + (y1 - y0) * (x - x0) / (x1 - x0) : y1));
}

}  // namespace

void voile_pluie(lv_layer_t* layer, const lv_point_precise_t* pts, int n, int& i, int32_t x0, int32_t x1, int32_t base,
                 int32_t ox, int32_t oy) {
    if (n < 2) return;
    lv_draw_rect_dsc_t voile;
    lv_draw_rect_dsc_init(&voile);
    voile.bg_color = lv_color_hex(UIColor.METEO_PRECIP);
    voile.bg_opa = fondu(layer, LV_OPA_50);
    lv_draw_rect_dsc_t crete = voile;
    crete.bg_opa = fondu(layer, LV_OPA_COVER);
    // Tranches voisines de même hauteur : un seul rectangle (pluie régulière, plateau).
    int32_t debut = x0, y = courbe_y(pts, n, x0 + kPluiePas / 2, i);
    for (int32_t x = x0 + kPluiePas; debut < x1; x += kPluiePas) {
        const int32_t suivant = x < x1 ? courbe_y(pts, n, x + kPluiePas / 2, i) : y;
        if (x < x1 && suivant == y) continue;
        const int32_t w = std::min(x, x1) - debut;
        if (y < base) {
            rectangle(layer, voile, ox + debut, oy + y, w, base - y);
            rectangle(layer, crete, ox + debut, oy + y, w, 2);
        }
        debut = std::min(x, x1);
        y = suivant;
    }
}

namespace {

// Bords d'une heure : jamais au-delà du début de la suivante (le voile, translucide, y
// ferait un trait plus foncé).
int32_t gauche_heure(const TraceHeures& t, int k) { return t.cx[k] - t.largeur / 2; }
int32_t droite_heure(const TraceHeures& t, int k) {
    const int32_t x = gauche_heure(t, k) + t.largeur;
    return k + 1 < t.n ? std::min(x, gauche_heure(t, k + 1)) : x;
}

void dessiner_bandes(const TraceHeures& t, lv_layer_t* layer, int32_t ox, int32_t oy) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(UIColor.METEO_CLOUD);
    for (int k = 0; k < t.n; k++) {
        const HourForecastData& h = cal_heures_data[t.premier + k];
        const float etages[3] = {h.nuages_hauts, h.nuages_moyens, h.nuages_bas};
        const int32_t x = ox + t.cx[k] + t.bande_dx;
        bool par_etage = false;
        d.radius = LV_RADIUS_CIRCLE;
        for (int e = 0; e < 3; e++) {
            if (!std::isfinite(etages[e])) continue;
            par_etage = true;
            d.bg_opa = fondu(layer, opacite_nuage(etages[e]));
            rectangle(layer, d, x, oy + t.bande_y + e * t.bande_pas, t.bande_l, t.bande_h);
        }
        if (par_etage || !std::isfinite(h.nuages)) continue;
        // Couverture totale seulement : une bande plus épaisse, au milieu.
        d.bg_opa = fondu(layer, opacite_nuage(h.nuages));
        rectangle(layer, d, x, oy + t.bande_y + t.bande_pas - 2, t.bande_l, t.bande_h + 4);
    }
}

void dessiner_pluie(const TraceHeures& t, lv_layer_t* layer, int32_t ox, int32_t oy) {
    int i = 0;
    for (int k = 0; k < t.n; k++)
        voile_pluie(layer, t.pluie, t.n_pluie, i, gauche_heure(t, k), droite_heure(t, k), t.base, ox, oy);
}

void dessiner_lumiere(const TraceHeures& t, lv_layer_t* layer, int32_t ox, int32_t oy) {
    if (t.n_lumiere < 2) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(UIColor.METEO_CELESTIAL);
    d.bg_opa = fondu(layer, LV_OPA_80);
    d.radius = LV_RADIUS_CIRCLE;
    int i = 0;
    for (int k = 0; k < t.n; k++) {
        // Points aux multiples de kPointPas : le pas ne saute pas d'une heure à l'autre.
        const int32_t x0 = (gauche_heure(t, k) + kPointPas - 1) / kPointPas * kPointPas;
        for (int32_t x = x0; x < droite_heure(t, k); x += kPointPas) {
            const int32_t y = courbe_y(t.lumiere, t.n_lumiere, x, i);
            if (y >= t.base - 1) continue;  // la nuit : rien
            rectangle(layer, d, ox + x, oy + y - 1, kPointTaille, kPointTaille);
        }
    }
}

void dessiner_temperatures(const TraceHeures& t, lv_layer_t* layer, int32_t ox, int32_t oy) {
    if (t.n_temp < 2) return;
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.width = 4;
    d.opa = fondu(layer, LV_OPA_COVER);
    d.round_start = d.round_end = 1;
    for (int j = 0; j + 1 < t.n_temp; j++) {
        const int32_t xa = static_cast<int32_t>(t.temp[j].x), xb = static_cast<int32_t>(t.temp[j + 1].x);
        const int32_t ya = static_cast<int32_t>(std::min(t.temp[j].y, t.temp[j + 1].y));
        const int32_t yb = static_cast<int32_t>(std::max(t.temp[j].y, t.temp[j + 1].y));
        if (hors_decoupe(layer, ox + xa - 4, oy + ya - 4, xb - xa + 9, yb - ya + 9)) continue;
        // Couleur de la température de l'heure la plus proche.
        const int k = std::min((j + TraceHeures::kLisse / 2) / TraceHeures::kLisse, t.n - 1);
        d.color = lv_color_hex(t.temp_couleur[k]);
        d.p1.x = t.temp[j].x + ox;
        d.p1.y = t.temp[j].y + oy;
        d.p2.x = t.temp[j + 1].x + ox;
        d.p2.y = t.temp[j + 1].y + oy;
        lv_draw_line(layer, &d);
    }
}

void dessiner_fleches(const TraceHeures& t, lv_layer_t* layer, int32_t ox, int32_t oy) {
    for (int k = 0; k < t.n; k++) {
        const HourForecastData& h = cal_heures_data[t.premier + k];
        if (!std::isfinite(h.vent) || !std::isfinite(h.direction) || t.fleche_x[k] <= 0) continue;
        fleche_vent(layer, ox + t.fleche_x[k], oy + t.fleche_y, h.direction, t.fleche_couleur[k]);
    }
}

void dessiner(lv_event_t* e) {
    const TraceHeures& t = *static_cast<const TraceHeures*>(lv_event_get_user_data(e));
    if (t.n <= 0) return;
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_area_t c;
    lv_obj_get_coords(lv_event_get_target_obj(e), &c);
    if (t.bande_l > 0) dessiner_bandes(t, layer, c.x1, c.y1);
    dessiner_pluie(t, layer, c.x1, c.y1);
    dessiner_lumiere(t, layer, c.x1, c.y1);
    dessiner_temperatures(t, layer, c.x1, c.y1);
    dessiner_fleches(t, layer, c.x1, c.y1);
}

}  // namespace

StyleMeteo style_meteo() { return s_style; }

uint32_t couleur_vent(float kmh) {
    if (kmh < 20.0f) return UIColor.TEXT_PRIMARY;
    return couleur_petit_texte(UIColor, kmh < 30.0f ? UIColor.WARNING : UIColor.METEO_THUNDER);
}

bool heures_ont_nuages(int premier, int n) {
    for (int k = premier; k < premier + n; k++) {
        const HourForecastData& h = cal_heures_data[k];
        for (float v : {h.nuages, h.nuages_bas, h.nuages_moyens, h.nuages_hauts})
            if (std::isfinite(v)) return true;
    }
    return false;
}

bool heures_ont_vent(int premier, int n) {
    for (int k = premier; k < premier + n; k++)
        if (std::isfinite(cal_heures_data[k].vent)) return true;
    return false;
}

void trace_creer(TraceHeures& t, lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h) {
    if (t.obj != nullptr || parent == nullptr) return;
    t.obj = ui_rectangle(parent, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(t.obj, dessiner, LV_EVENT_DRAW_MAIN, &t);
    lv_obj_set_scrollable(t.obj, false);
    ui_poser(t.obj, x, y, w, h);
}

void trace_remplir(TraceHeures& t, int premier) {
    if (t.obj == nullptr) return;
    t.premier = premier;
    t.n_pluie = t.n_lumiere = t.n_temp = 0;
    const HourForecastData* h = &cal_heures_data[premier];
    float xs[TraceHeures::kMax], ys[TraceHeures::kMax], ts[TraceHeures::kMax];
    const int connues = temperatures_courbe(h, t.n, ts);
    float mm = kPluieEchelleMin, lo = 1e9f, hi = -1e9f;
    bool pluie = false, lumiere = t.n > 0;
    for (int k = 0; k < t.n; k++) {
        xs[k] = static_cast<float>(t.cx[k]);
        if (std::isfinite(h[k].vent)) t.fleche_couleur[k] = couleur_vent(h[k].vent);
        pluie |= h[k].pluvio >= 0.05f;
        lumiere &= std::isfinite(h[k].lumiere);  // une heure inconnue : pas de courbe inventée
        mm = std::fmax(mm, h[k].pluvio);
        lo = std::fmin(lo, ts[k]);
        hi = std::fmax(hi, ts[k]);
    }
    if (pluie) {
        for (int k = 0; k < t.n; k++) ys[k] = t.base - h[k].pluvio / mm * t.pluie_h;
        t.n_pluie = ui_courbe_lisse(xs, ys, t.n, TraceHeures::kLisse, t.pluie);
    }
    if (lumiere) {
        for (int k = 0; k < t.n; k++)
            ys[k] = t.base - std::fmin(h[k].lumiere / kLumierePleine, 1.0f) * t.lumiere_h;
        t.n_lumiere = ui_courbe_lisse(xs, ys, t.n, TraceHeures::kLisse, t.lumiere);
    }
    if (t.temp_bas > t.temp_haut && t.n > 0) {
        if (hi - lo < 4.0f) {  // 4 degrés au moins, comme le popup
            const float c = (lo + hi) / 2.0f;
            lo = c - 2.0f;
            hi = c + 2.0f;
        }
        for (int k = 0; k < t.n; k++) {
            ys[k] = t.temp_bas - (ts[k] - lo) / (hi - lo) * (t.temp_bas - t.temp_haut);
            t.temp_y[k] = static_cast<int32_t>(lroundf(ys[k]));
            t.temp_couleur[k] = get_temperature_color(ts[k]);
        }
        if (connues > 0) t.n_temp = ui_courbe_lisse(xs, ys, t.n, TraceHeures::kLisse, t.temp);
    }
    lv_obj_invalidate(t.obj);
}

// ─── Tuiles des heures de l'accueil ─────────────────────────────────────────────────────

namespace {

// Cotes pour 720 px de haut, ramenées à la carte (comme acc_*, tab5-ui-tokens.yaml), dans le
// calque des heures. Les polices, elles, ne rétrécissent pas : les textes sont posés à leur
// vraie hauteur. L'onglet de l'heure finit à y 58, la tuile à 280.
constexpr int32_t ay(int32_t v) { return (v * kEcranH + 360) / 720; }
constexpr int32_t ax(int32_t v) { return (v * kEcranL + 640) / 1280; }
constexpr int32_t kTuiles = 5;
constexpr int32_t kTuileX0 = (kEcranL - 4 * kAccTuilePas - kAccTuileL) / 2;
constexpr int32_t kTuileBas = kAccTuileY + kAccTuileH;
constexpr int32_t kCarteY = ay(35);              // acc_h_carte_y, dans la tuile
constexpr int32_t kBandeY = ay(70);
constexpr int32_t kBandePas = ay(16);
constexpr int32_t kBandeH = ay(8);
constexpr int32_t kIconeCy = kBandeY + kBandePas + kBandeH / 2;
constexpr int32_t kIconeDx = -kAccTuileL / 2 + ax(16) + 28;   // icône de 48 px, à gauche
constexpr int32_t kBandeDx = kIconeDx + 36;                   // les bandes, à sa droite
constexpr int32_t kBandeL = kAccTuileL / 2 - ax(16) - kBandeDx;
constexpr int32_t kValeurH = 40;                 // roboto_32_b
constexpr int32_t kCourbeHaut = kBandeY + 3 * kBandePas + kValeurH;
constexpr int32_t kTexteY = kTuileBas - 32;      // pluie et vent, roboto_22
constexpr int32_t kBase = kTexteY - 2;
constexpr int32_t kCourbeBas = kBase - ay(42);
static_assert(kCourbeHaut + 10 < kCourbeBas, "Nuages : la courbe n'a plus de place dans la tuile");

struct Tuile {
    lv_obj_t* carte = nullptr;       // corps de la tuile (parent de l'icône)
    lv_obj_t* onglet_bas = nullptr;  // onglet pluie et température de « Classique »
    int32_t carte_h = 0;             // hauteur de « Classique »
    lv_obj_t* teinte = nullptr;      // lumière de l'heure, en haut de la carte
    lv_obj_t* point = nullptr;
    lv_obj_t* temp = nullptr;
    lv_obj_t* pluie = nullptr;
    lv_obj_t* vent = nullptr;
    lv_obj_t* rafale = nullptr;
};
EXT_RAM_BSS_ATTR TraceHeures s_trace;
Tuile s_tuiles[kTuiles];
StyleMeteo s_forme = StyleMeteo::CLASSIQUE;      // forme actuelle des tuiles

// Une fois : la teinte sous l'icône, puis le tracé et les textes par-dessus les tuiles.
bool construire(lv_obj_t* calque) {
    if (s_trace.obj != nullptr) return true;
    if (calque == nullptr || g_style_meteo_ui.police == nullptr) return false;
    for (int i = 0; i < kTuiles; i++)
        if (g_hour_slots[i].icon_l1 == nullptr || g_hour_slots[i].prob_lbl == nullptr) return false;
    trace_creer(s_trace, calque, 0, 0, kEcranL, kTuileBas);
    for (int i = 0; i < kTuiles; i++) {
        Tuile& u = s_tuiles[i];
        u.carte = lv_obj_get_parent(g_hour_slots[i].icon_l1);
        u.onglet_bas = lv_obj_get_parent(g_hour_slots[i].prob_lbl);
        u.carte_h = lv_obj_get_style_height(u.carte, LV_PART_MAIN);
        u.teinte = style_teinte_creer(u.carte);
        u.point = ui_rectangle(calque, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        u.temp = style_etiquette(calque, g_style_meteo_ui.police_grasse);
        u.pluie = style_etiquette(calque, g_style_meteo_ui.police);
        u.vent = style_etiquette(calque, g_style_meteo_ui.police);
        u.rafale = style_etiquette(calque, g_style_meteo_ui.police);
    }
    return true;
}

void cacher(Tuile& u) {
    for (lv_obj_t* o : {u.teinte, u.point, u.temp, u.pluie, u.vent, u.rafale}) ui_hidden(o, true);
}

// La ligne du bas : pluie à gauche, vent et rafale à droite ; la rafale cède la place si les
// trois ne tiennent pas (tuiles de 184 px de la 7B).
void peindre_bas(int i, const HourForecastData& h) {
    Tuile& u = s_tuiles[i];
    constexpr int32_t kBord = ax(10), kFleche = 20, kEcart = 10;
    const int32_t gauche = s_trace.cx[i] - kAccTuileL / 2 + kBord;
    const int32_t droite = s_trace.cx[i] + kAccTuileL / 2 - kBord;
    char buf[32];
    int32_t libre = gauche;
    if (h.pluvio >= 0.05f) {
        snprintf(buf, sizeof(buf), h.pluvio < 9.95f ? "%.1fmm" : "%.0fmm", h.pluvio);
        style_texte(u.pluie, buf, couleur_petit_texte(UIColor, UIColor.METEO_PRECIP), gauche, kTexteY);
        libre += ui_largeur_texte(u.pluie, buf) + kEcart;
    } else {
        ui_hidden(u.pluie, true);
    }
    s_trace.fleche_x[i] = 0;
    if (!std::isfinite(h.vent)) {
        ui_hidden(u.vent, true);
        ui_hidden(u.rafale, true);
        return;
    }
    const uint32_t couleur = couleur_vent(h.vent);
    char vent[16];
    snprintf(vent, sizeof(vent), "%ld", lroundf(h.vent));
    const int32_t lv = ui_largeur_texte(u.vent, vent);
    int32_t x = droite;
    bool rafale = std::isfinite(h.rafale);
    if (rafale) {
        snprintf(buf, sizeof(buf), tr("raf. %d"), static_cast<int>(lroundf(h.rafale)));
        const int32_t lr = ui_largeur_texte(u.rafale, buf);
        rafale = droite - lr - kEcart - lv - kFleche >= libre;
        if (rafale) {
            x -= lr;
            style_texte(u.rafale, buf, couleur, x, kTexteY);
            x -= kEcart;
        }
    }
    if (!rafale) ui_hidden(u.rafale, true);
    x -= lv;
    style_texte(u.vent, vent, couleur, x, kTexteY);
    if (std::isfinite(h.direction)) s_trace.fleche_x[i] = x - kFleche / 2 - 2;
}

}  // namespace

bool style_accueil_preparer() {
    // « Journée » (ADR-0090) déplace et agrandit ces cartes : elle garde les siennes, le tracé est
    // posé aux places de l'accueil classique. interface_appliquer() rappelle ici à chaque passage.
    // « Ciel dessiné » (ADR-0091) : le ciel est dans le popup ; l'accueil prend les tuiles de « Nuages ».
    const StyleMeteo voulu =
        interface_journee() || s_style == StyleMeteo::CLASSIQUE ? StyleMeteo::CLASSIQUE : StyleMeteo::NUAGES;
    const bool nuages = voulu == StyleMeteo::NUAGES;
    if (!nuages && s_forme == StyleMeteo::CLASSIQUE) return false;  // jamais quitté : rien n'est touché
    if (!construire(g_tuiles_ui.calque_heures)) return false;
    if (s_forme == voulu) return nuages;
    s_forme = voulu;
    for (int i = 0; i < kTuiles; i++) {
        Tuile& u = s_tuiles[i];
        lv_obj_set_height(u.carte, nuages ? kAccTuileH - kCarteY : u.carte_h);
        ui_hidden(u.onglet_bas, nuages);
        if (nuages) continue;
        cacher(u);
        lv_obj_align(g_hour_slots[i].icon_l1, LV_ALIGN_CENTER, 0, 0);
        lv_obj_align(g_hour_slots[i].icon_l2, LV_ALIGN_CENTER, 0, 0);
    }
    ui_hidden(s_trace.obj, !nuages);
    return nuages;
}

void style_accueil_peindre(int premier) {
    TraceHeures& t = s_trace;
    if (t.obj == nullptr || s_forme != StyleMeteo::NUAGES) return;
    const int lisibles = previsions_heures_lisibles();
    t.n = std::max(0, std::min<int>(kTuiles, lisibles - premier));
    const bool bandes = heures_ont_nuages(premier, t.n);
    t.largeur = kAccTuileL - 6;
    t.bande_dx = kBandeDx;
    t.bande_l = bandes ? kBandeL : 0;
    t.bande_y = kBandeY;
    t.bande_h = kBandeH;
    t.bande_pas = kBandePas;
    t.base = kBase;
    t.pluie_h = ay(30);
    t.lumiere_h = ay(48);
    t.temp_haut = kCourbeHaut;
    t.temp_bas = kCourbeBas;
    t.fleche_y = kTexteY + 13;
    for (int i = 0; i < kTuiles; i++) {
        Tuile& u = s_tuiles[i];
        t.cx[i] = kTuileX0 + i * kAccTuilePas + kAccTuileL / 2;
        // Icône : à gauche des bandes, au milieu sans elles ; centrée dans le corps de la tuile.
        const int32_t dy = kIconeCy - (kAccTuileY + kCarteY) - (kAccTuileH - kCarteY) / 2;
        for (lv_obj_t* l : {g_hour_slots[i].icon_l1, g_hour_slots[i].icon_l2})
            lv_obj_align(l, LV_ALIGN_CENTER, bandes ? kIconeDx : 0, dy);
        if (i >= t.n) cacher(u);
        else peindre_bas(i, cal_heures_data[premier + i]);
    }
    trace_remplir(t, premier);
    for (int i = 0; i < t.n; i++) {
        Tuile& u = s_tuiles[i];
        const HourForecastData& h = cal_heures_data[premier + i];
        const uint32_t ct = get_temperature_color(h.temp);
        char buf[16];
        prevision_degres(buf, sizeof(buf) - 2, h.temp);
        strcat(buf, "\xC2\xB0");
        // Centré sur les chiffres : le « ° » dépasse à droite.
        style_texte(u.temp, buf, ct, t.cx[i] - ui_largeur_texte(u.temp, buf) / 2, t.temp_y[i] - kValeurH - 4);
        ui_style_couleur(u.point, LV_STYLE_BG_COLOR, ct);
        ui_style_num(u.point, LV_STYLE_BORDER_WIDTH, 2);
        ui_style_couleur(u.point, LV_STYLE_BORDER_COLOR, UIColor.BG);
        ui_style_num(u.point, LV_STYLE_BORDER_OPA, LV_OPA_COVER);
        ui_poser(u.point, t.cx[i] - 6, t.temp_y[i] - 6, 12, 12);
        if (!std::isfinite(h.temp)) ui_hidden(u.point, true);  // « --° » : pas de point
        // Teinte : la lumière de l'heure, du haut de la tuile à sa moitié.
        if (std::isfinite(h.lumiere) && h.lumiere >= 1.0f) {
            const lv_opa_t opa = static_cast<lv_opa_t>(std::fmin(h.lumiere / kLumierePleine, 1.0f) * static_cast<float>(LV_OPA_40));
            style_teinte(u.teinte, opa, (kAccTuileH - kCarteY) / 2);
        } else {
            ui_hidden(u.teinte, true);
        }
    }
}

void style_meteo_appliquer(int index) {
    const StyleMeteo voulu = index == static_cast<int>(StyleMeteo::NUAGES) ? StyleMeteo::NUAGES
                             : index == static_cast<int>(StyleMeteo::CIEL) ? StyleMeteo::CIEL
                                                                           : StyleMeteo::CLASSIQUE;
    if (voulu == s_style) return;
    s_style = voulu;
    ciel_page_actualiser(CielVue::HEURES);
    ciel_page_actualiser(CielVue::JOURS);
    // Au démarrage (préférence relue), rien n'est encore peint : les deux ne font rien.
    forecast_rejouer_style(g_style_meteo_ui.carte, g_style_meteo_ui.carte_petite);
    meteo_donnees_changees();
}
