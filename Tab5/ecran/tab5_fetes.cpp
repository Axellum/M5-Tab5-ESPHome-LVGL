/**
 * [AI-CONTEXT]
 * @file tab5_fetes.cpp
 * @role Décors LVGL animés des 11 thèmes festifs (5 Noël, 5 Nouvel An, 1 Anniversaire)
 *       et capsules de contraste automatiques pour les textes hors cartes sur fond de jour
 *       vif/saturé (Saint-Nicolas rouge, Chalet pain d'épices, Conte victorien vert houx,
 *       Art Déco bleu paon).
 *       Sur les 5 thèmes de Noël : chute de neige cyclique (accalmie ↔ bourrasque),
 *       congères blanches ondulées qui grossissent puis fondent doucement en bas d'écran,
 *       sur le cadre central et sur le haut des 5 tuiles, et effets de glace/givre (ou
 *       ornement propre au thème : houx, sucre d'orge, vitre chaude, filigrane or) dans
 *       les coins du cadre central et des tuiles.
 * @architecture_constraint
 *   - Zéro couleur en dur (règle 8 de check_tab5_code_rules.py) : chaque ornement lit
 *     UIColor.* afin de s'adapter automatiquement au mode Jour et au mode Nuit.
 *   - Zéro fuite mémoire : deux conteneurs uniques (s_capsules à l'arrière-plan et s_decors
 *     juste sous reglables_liste, donc sous tous les popups), nettoyés par lv_obj_clean()
 *     au changement de thème, cachés sur les 21 thèmes classiques.
 *   - Coût CPU / RAM minimal : un seul timer LVGL (120 ms), mis en pause hors thème festif,
 *     si les décors sont coupés, si les animations ne sont pas « Complètes », si l'écran
 *     est éteint, si un jeu tourne ou si un popup est ouvert. Les congères et les coins de
 *     givre sont dessinés en LV_EVENT_DRAW_MAIN (zéro bitmap, zéro canvas, zéro allocation)
 *     et ré-invalidés uniquement au changement de palier (~1 fois toutes les 3 à 8 s).
 *   - Coordonnées proportionnelles à la taille réelle de page_main (fonctionne sur Tab5
 *     1280×720 comme sur Waveshare 7B 1024×600).
 */
#include "tab5_internal.h"
#include "tab5_fetes_logique.h"
#include "tab5_registry.h"

#include <cmath>
#include <ctime>

namespace {

constexpr int kMaxParticules = 36;
constexpr int kMaxCoinsTuiles = 10;  // 2 coins bas × 5 tuiles
constexpr int kMaxSlotsArtifice = 8; // jusqu'à 8 effets pyrotechniques en bouquet final :59
constexpr uint32_t kPeriodeAnimMs = 65;  // ~15,4 FPS fluide, < 24 zones sales par tick

enum class MouvParticule : uint8_t {
    AUCUN = 0,
    TOMBE,      // confettis / pétales descendants avec léger balancement
    FLOCON,     // flocon de neige de Noël piloté par le cycle d'intensité et le vent
    MONTE,      // bulles de champagne / braises montantes
    SCINTILLE,  // ampoules de guirlande / étoiles / diamants (opacité)
    FLOTTE,     // ballons d'anniversaire (oscillation verticale lente + ficelle)
};

struct Particule {
    lv_obj_t* obj = nullptr;
    lv_obj_t* aux = nullptr;  // ficelle de ballon ou barre croisée d'éclat
    MouvParticule mouv = MouvParticule::AUCUN;
    int16_t base_x = 0;
    int16_t base_y = 0;
    int16_t cur_x = 0;
    int16_t cur_y = 0;
    int8_t vx = 0;
    int8_t vy = 0;
    uint8_t phase = 0;
    uint8_t rayon = 0;   // rayon de gerbe ou rang de flocon (0..21)
    uint8_t plan = 0;    // profondeur parallaxe (0 = loin, 1 = moyen, 2 = proche)
};

// Métadonnées compactes passées en user_data aux widgets de coins (zéro alloc dynamique).
struct CoinTag {
    uint8_t flags;  // bit 0 = droite, bit 1 = tuile (fond clair possible), bit 2 = rappel haut
};

constexpr uint8_t kCoinDroite = 1u << 0;
constexpr uint8_t kCoinTuile = 1u << 1;
constexpr uint8_t kCoinRappelHaut = 1u << 2;

// 12 tags statiques (2 coins cadre central + 10 coins bas des 5 tuiles).
constexpr CoinTag kTagCentreG{kCoinRappelHaut};
constexpr CoinTag kTagCentreD{kCoinDroite | kCoinRappelHaut};
constexpr CoinTag kTagHorlogeG{0};
constexpr CoinTag kTagHorlogeD{kCoinDroite};
constexpr CoinTag kTagTuileG{kCoinTuile};
constexpr CoinTag kTagTuileD{kCoinDroite | kCoinTuile};

// Géométrie normalisée (0..100 depuis l'angle) des fougères de givre (troncs + rameaux).
struct SegmentGivre {
    uint8_t u1, v1, u2, v2;
    uint8_t opa_rel;  // 0..255
};

constexpr SegmentGivre kSegmentsGlace[] = {
    // 5 troncs rayonnants depuis le coin arrondi (départ légèrement en retrait de l'arrondi)
    {6, 12, 54, 18, 210},
    {10, 10, 74, 38, 225},
    {12, 10, 62, 62, 235},
    {10, 12, 36, 78, 215},
    {12, 6, 18, 56, 190},
    // Rameaux secondaires en arêtes de fougère (~35 deg)
    {26, 15, 42, 6, 165},
    {38, 17, 52, 28, 155},
    {34, 21, 56, 14, 175},
    {52, 29, 72, 24, 150},
    {48, 27, 64, 46, 150},
    {34, 34, 54, 32, 170},
    {44, 44, 42, 64, 150},
    {24, 36, 40, 48, 165},
    {26, 52, 16, 68, 150},
    {28, 56, 44, 68, 140},
    {15, 32, 8, 46, 145},
};

// Micro-cristaux poudrés concentrés vers l'angle (distribution organique r^2).
struct CristalGivre {
    uint8_t u, v;
    uint8_t taille;  // 1 ou 2 px
    uint8_t opa_rel;
};

// clang-format off
constexpr CristalGivre kCristauxGivre[] = {
    {8, 18, 2, 230},  {16, 8, 2, 225},  {14, 22, 1, 210}, {24, 12, 2, 220},
    {20, 28, 1, 200}, {32, 16, 1, 195}, {12, 34, 2, 215}, {28, 26, 2, 190},
    {40, 12, 1, 175}, {36, 30, 1, 170}, {18, 44, 1, 185}, {46, 22, 2, 165},
    {26, 42, 1, 165}, {54, 16, 1, 145}, {42, 42, 2, 150}, {14, 56, 1, 165},
    {32, 54, 1, 145}, {62, 26, 1, 130}, {50, 38, 1, 135}, {22, 66, 2, 145},
    {68, 18, 1, 115}, {44, 58, 1, 125}, {76, 34, 1, 105}, {34, 74, 1, 115},
};
// clang-format on

lv_obj_t* s_page = nullptr;
lv_obj_t* s_capsules = nullptr;
lv_obj_t* s_decors = nullptr;
lv_timer_t* s_timer = nullptr;

// Widgets dédiés aux effets de Noël et aux gerbes de feu d'artifice (enfants de s_decors).
lv_obj_t* s_congere_centre = nullptr;
lv_obj_t* s_congere_bas = nullptr;
lv_obj_t* s_congere_tuiles = nullptr;
lv_obj_t* s_givre_centre_g = nullptr;
lv_obj_t* s_givre_centre_d = nullptr;
lv_obj_t* s_givre_horloge_g = nullptr;
lv_obj_t* s_givre_horloge_d = nullptr;
lv_obj_t* s_givre_tuiles[kMaxCoinsTuiles] = {};

// Calque unique pour le feu d'artifice (invalidé par lv_obj_invalidate_area serrée).
lv_obj_t* s_calque_artifice = nullptr;

// Calques de la boule à neige interactive (Saint-Nicolas, pilotée par le BMI270).
lv_obj_t* s_calque_rebords = nullptr;
lv_obj_t* s_calque_copeaux = nullptr;
FetesBouleNeige s_boule{};
lv_area_t s_copeaux_prev[FetesBouleNeige::kMaxCopeaux] = {};
bool s_copeaux_has_prev[FetesBouleNeige::kMaxCopeaux] = {};
bool s_boule_active = false;
bool s_vocal_visible = false;

struct SlotRenduArtifice {
    FetesSlotArtifice etat{};
    lv_area_t prev_box{0, 0, -1, -1};
    bool has_prev = false;
};

SlotRenduArtifice s_slots_art[kMaxSlotsArtifice] = {};
uint8_t s_nb_slots_art = 0;
uint8_t s_niveau_final = 0;
uint32_t s_rng_art = 0xA531C97Du;

Particule s_part[kMaxParticules];
int s_nb_part = 0;
uint32_t s_tick = 0;

DecorFete s_decor_actif = DecorFete::AUCUN;
FetesParamsNoel s_params_noel{StyleCoinNoel::AUCUN, 0, 0, 0, 0};
FetesCycleNeige s_cycle_neige{};
uint8_t s_palier_tas_rendu = 255;
uint8_t s_palier_givre_rendu = 255;
uint8_t s_congere_etape = 0;  // échelonne les 3 bandes congères sur 3 ticks distincts
uint8_t s_givre_etape = 0;    // échelonne les 12 coins sur 12 ticks distincts

bool s_decors_actifs = true;
ChoixAnimations s_animations = ChoixAnimations::COMPLETES;
bool s_ecran_allume = true;
int32_t s_w = 1280;
int32_t s_h = 720;

inline int32_t sx(int32_t x1280) { return (x1280 * s_w) / 1280; }
inline int32_t sy(int32_t y720) { return (y720 * s_h) / 720; }

// Couleur neige toujours lumineuse (blanche/crème) en mode Jour comme en mode Nuit,
// sans aucune couleur codée en dur (règle 8).
inline uint32_t couleur_neige() { return theme_est_clair() ? UIColor.GLASS_HI : UIColor.TEXT_PRIMARY; }

// Liseré / reflet glacé ou chaleureux de la neige selon le thème actif.
inline uint32_t couleur_neige_ombre() {
    if (theme_est_clair()) {
        return (s_decor_actif == DecorFete::GIVRE) ? UIColor.GLASS_LO : UIColor.GLASS_LO_PAGE;
    }
    switch (s_decor_actif) {
        case DecorFete::GIVRE:
        case DecorFete::SAINT_NICOLAS: return UIColor.INFO;
        case DecorFete::SUCRE_ORGE: return UIColor.TEXT_DIM;
        default: return UIColor.GLASS_RIM;
    }
}

inline lv_opa_t echelle_opa(lv_opa_t base, uint8_t facteur_255) {
    const uint32_t v = (static_cast<uint32_t>(base) * static_cast<uint32_t>(facteur_255)) / 255u;
    return v > LV_OPA_COVER ? static_cast<lv_opa_t>(LV_OPA_COVER) : static_cast<lv_opa_t>(v);
}

lv_obj_t* creer_calque(lv_obj_t* parent) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_add_flag(o, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, 0, 0);
    lv_obj_set_size(o, s_w, s_h);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
    return o;
}

lv_obj_t* creer_zone_dessin(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h, lv_event_cb_t cb,
                            const void* tag = nullptr) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_add_flag(o, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_add_event_cb(o, cb, LV_EVENT_DRAW_MAIN, const_cast<void*>(tag));
    return o;
}

lv_obj_t* creer_forme(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius, uint32_t couleur,
                      lv_opa_t opa = LV_OPA_COVER) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, LV_PART_MAIN);
    lv_obj_set_style_bg_color(o, lv_color_hex(couleur), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(o, opa, LV_PART_MAIN);
    return o;
}

void ajouter_particule(lv_obj_t* obj, MouvParticule mouv, int16_t x, int16_t y, int8_t vx, int8_t vy, uint8_t phase,
                       lv_obj_t* aux = nullptr, uint8_t rayon = 0, uint8_t plan = 1) {
    if (s_nb_part >= kMaxParticules) return;
    Particule& p = s_part[s_nb_part++];
    p.obj = obj;
    p.aux = aux;
    p.mouv = mouv;
    p.base_x = x;
    p.base_y = y;
    p.cur_x = x;
    p.cur_y = y;
    p.vx = vx;
    p.vy = vy;
    p.phase = phase;
    p.rayon = rayon;
    p.plan = plan;
}

uint32_t couleur_fete(int i) {
    switch (i % 5) {
        case 0: return UIColor.ACCENT;
        case 1: return UIColor.GOLD;
        case 2: return UIColor.INFO;
        case 3: return UIColor.SUCCESS;
        default: return UIColor.EARLY;
    }
}

void reinitialiser_refs_noel() {
    s_congere_centre = nullptr;
    s_congere_bas = nullptr;
    s_congere_tuiles = nullptr;
    s_givre_centre_g = nullptr;
    s_givre_centre_d = nullptr;
    s_givre_horloge_g = nullptr;
    s_givre_horloge_d = nullptr;
    s_calque_artifice = nullptr;
    s_calque_rebords = nullptr;
    s_calque_copeaux = nullptr;
    s_boule_active = false;
    for (int i = 0; i < kMaxCoinsTuiles; i++) s_givre_tuiles[i] = nullptr;
    for (int i = 0; i < kMaxSlotsArtifice; i++) s_slots_art[i] = {};
    for (int i = 0; i < FetesBouleNeige::kMaxCopeaux; i++) s_copeaux_has_prev[i] = false;
    s_nb_slots_art = 0;
}

// ─── Rendu vectoriel des congères (LV_EVENT_DRAW_MAIN, zéro bitmap, zéro alloc) ─────

void dessiner_congere_bande(lv_layer_t* layer, int32_t x0, int32_t y_bas, int32_t w, int32_t h_max, uint8_t niveau,
                            uint8_t graine, uint32_t col_neige, uint32_t col_ombre, bool deborde_bas,
                            bool profil_bas_ecran, bool creux_centre) {
    if (w <= 8 || h_max <= 1 || niveau == 0) return;
    // Larges dômes arrondis qui se chevauchent : courbe organique plus moelleuse et
    // 3× moins de tâches lv_draw_fill (prévient tout pic de loop_time sur ESP32-P4).
    const int32_t step = w > 500 ? 32 : 24;
    const int nb = static_cast<int>((w + step - 1) / step) + 1;
    const int32_t demi_bulle = step - 2;

    lv_draw_fill_dsc_t dsc_ombre;
    lv_draw_fill_dsc_init(&dsc_ombre);
    dsc_ombre.color = lv_color_hex(col_ombre);
    dsc_ombre.opa = theme_est_clair() ? LV_OPA_70 : LV_OPA_60;

    lv_draw_fill_dsc_t dsc_neige;
    lv_draw_fill_dsc_init(&dsc_neige);
    dsc_neige.color = lv_color_hex(col_neige);
    dsc_neige.opa = LV_OPA_COVER;

    auto hauteur_loc = [&](int i, int32_t px) -> int32_t {
        uint32_t p = fetes_profil_congere(i, nb, graine, !profil_bas_ecran);
        if (profil_bas_ecran) {
            // Plus généreux dans les coins gauche/droite et les couloirs entre les 5 tuiles,
            // plus bas sous l'onglet température de chaque tuile pour ne rien gêner.
            const int32_t x1280 = (px * 1280) / (s_w > 0 ? s_w : 1280);
            bool dans_couloir = (x1280 < 34 || x1280 > 1246);
            if (!dans_couloir) {
                for (int t = 0; t < 4; t++) {
                    const int32_t cx = 265 + t * 250;
                    if (x1280 >= cx - 20 && x1280 <= cx + 20) {
                        dans_couloir = true;
                        break;
                    }
                }
            }
            p = dans_couloir ? p : ((p * 42u) / 100u);
        } else if (creux_centre) {
            // Sur le haut des tuiles : légèrement affiné au centre au-dessus de l'onglet titre.
            const int32_t rel = (i * 100) / (nb > 1 ? nb - 1 : 1);
            if (rel > 24 && rel < 76) {
                p = (p * 55u) / 100u;
            }
        }
        const uint32_t h = (static_cast<uint32_t>(h_max) * static_cast<uint32_t>(niveau) * p) / (255u * 255u);
        return static_cast<int32_t>(h);
    };

    // Passe 1 : liseré / halo glacé (1-2 px au-dessus de la crête pour un beau relief)
    for (int i = 0; i < nb; i++) {
        const int32_t px = x0 + (i * w) / (nb > 1 ? nb - 1 : 1);
        const int32_t h = hauteur_loc(i, px);
        if (h <= 0) continue;
        lv_area_t a;
        a.x1 = px - demi_bulle;
        a.x2 = px + demi_bulle;
        a.y1 = y_bas - h - 2;
        a.y2 = y_bas + 1;
        if (a.x1 < x0) a.x1 = x0;
        if (a.x2 > x0 + w) a.x2 = x0 + w;
        dsc_ombre.radius = h + 2;
        lv_draw_fill(layer, &dsc_ombre, &a);
    }

    // Passe 2 : corps blanc neige pur, bombé et continu
    for (int i = 0; i < nb; i++) {
        const int32_t px = x0 + (i * w) / (nb > 1 ? nb - 1 : 1);
        const int32_t h = hauteur_loc(i, px);
        if (h <= 0) continue;
        lv_area_t a;
        a.x1 = px - demi_bulle;
        a.x2 = px + demi_bulle;
        a.y1 = y_bas - h;
        a.y2 = y_bas;
        if (a.x1 < x0) a.x1 = x0;
        if (a.x2 > x0 + w) a.x2 = x0 + w;
        dsc_neige.radius = h + 1;
        lv_draw_fill(layer, &dsc_neige, &a);
    }

    // Socle fin anti-interstice au contact du rebord
    const int32_t marge_socle = profil_bas_ecran ? 0 : sx(14);
    if (w > 2 * marge_socle) {
        lv_area_t base;
        base.x1 = x0 + marge_socle;
        base.x2 = x0 + w - marge_socle;
        base.y1 = y_bas - 2;
        base.y2 = y_bas;
        dsc_neige.radius = 1;
        lv_draw_fill(layer, &dsc_neige, &base);
    }

    // Passe 3 : petites retombées neigeuses arrondies par-dessus le rebord du cadre central
    if (deborde_bas && niveau >= 100) {
        const int32_t goutte_h = static_cast<int32_t>(1 + ((niveau - 100) * 3) / 155);
        static constexpr uint8_t kPosPct[6] = {11, 26, 42, 59, 75, 89};
        for (int g = 0; g < 6; g++) {
            const int32_t gx = x0 + (w * kPosPct[g]) / 100;
            const int32_t gw = 10 + (g % 3) * 4;
            lv_area_t drop;
            drop.x1 = gx - gw / 2;
            drop.x2 = gx + gw / 2;
            drop.y1 = y_bas - 2;
            drop.y2 = y_bas + goutte_h + (g % 2);
            dsc_neige.radius = LV_RADIUS_CIRCLE;
            dsc_neige.opa = LV_OPA_90;
            lv_draw_fill(layer, &dsc_neige, &drop);
        }
    }
}

void draw_congere_centre_cb(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_obj_t* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (layer == nullptr || obj == nullptr) return;
    lv_area_t box;
    lv_obj_get_coords(obj, &box);
    const uint8_t niv = static_cast<uint8_t>(
        (static_cast<uint32_t>(s_cycle_neige.niveau_tas()) * s_params_noel.amp_congere) / 255u);
    dessiner_congere_bande(layer, box.x1, box.y1 + sy(21), box.x2 - box.x1, sy(18), niv, 7, couleur_neige(),
                           couleur_neige_ombre(), true, false, false);
}

void draw_congere_bas_cb(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_obj_t* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (layer == nullptr || obj == nullptr) return;
    lv_area_t box;
    lv_obj_get_coords(obj, &box);
    const uint8_t niv = static_cast<uint8_t>(
        (static_cast<uint32_t>(s_cycle_neige.niveau_tas()) * s_params_noel.amp_congere) / 255u);
    dessiner_congere_bande(layer, box.x1, box.y2, box.x2 - box.x1, sy(22), niv, 23, couleur_neige(),
                           couleur_neige_ombre(), false, true, false);
}

void draw_congere_tuiles_cb(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_obj_t* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (layer == nullptr || obj == nullptr) return;
    lv_area_t box;
    lv_obj_get_coords(obj, &box);
    const uint8_t niv = static_cast<uint8_t>(
        (static_cast<uint32_t>(s_cycle_neige.niveau_tas()) * s_params_noel.amp_congere) / 255u);
    const int32_t y_bas = box.y1 + sy(14);
    const int32_t tw = sx(214);
    for (int t = 0; t < 5; t++) {
        const int32_t tx = sx(33 + t * 250);
        dessiner_congere_bande(layer, tx, y_bas, tw, sy(12), niv, static_cast<uint8_t>(11 + t * 19), couleur_neige(),
                               couleur_neige_ombre(), false, false, true);
    }
}

// ─── Rendu vectoriel des effets glace / givre / thèmes dans les coins ───────────────

void dessiner_coin_decor(lv_layer_t* layer, const lv_area_t& box, bool droite, bool haut, bool sur_tuile,
                         uint8_t force_255) {
    const int32_t w = box.x2 - box.x1;
    const int32_t h = box.y2 - box.y1;
    if (w <= 8 || h <= 8 || force_255 == 0) return;

    const bool fond_clair = sur_tuile && theme_est_clair();
    const StyleCoinNoel style = s_params_noel.style_coin;

    // Coordonnées locales normalisées (u, v) ∈ [0..100] depuis l'angle actif.
    auto map_x = [&](int32_t u) -> int32_t {
        const int32_t dx = (u * w) / 100;
        return droite ? (box.x2 - dx) : (box.x1 + dx);
    };
    auto map_y = [&](int32_t v) -> int32_t {
        const int32_t dy = (v * h) / 100;
        return haut ? (box.y1 + dy) : (box.y2 - dy);
    };

    // Couleurs 100 % issues de la palette active (UIColor.*) :
    // - Sur bandeau sombre (central_card) et sur tuiles en nuit : glace blanche + cyan/or lumineux.
    // - Sur tuiles claires en mode jour : teinte cristalline douce pour rester finement lisible.
    const uint32_t col_glace = fond_clair ? UIColor.GLASS_RIM : couleur_neige();
    const uint32_t col_glace2 = fond_clair ? UIColor.INFO : couleur_neige_ombre();
    const uint8_t atten = fond_clair ? 175u : 255u;
    const uint8_t f_eff = static_cast<uint8_t>((static_cast<uint32_t>(force_255) * atten) / 255u);

    auto tracer_voile = [&](uint32_t col, lv_opa_t opa_max) {
        // 3 strates compactes et très arrondies nichées dans l'angle : fondu de buée gelée
        // organique sans aucun bord rectangulaire visible au bord du widget.
        lv_draw_fill_dsc_t fd;
        lv_draw_fill_dsc_init(&fd);
        fd.color = lv_color_hex(col);
        static constexpr uint8_t kTailles[3][2] = {{56, 50}, {38, 36}, {22, 22}};
        static constexpr uint8_t kOpas[3] = {12, 22, 36};
        for (int s = 0; s < 3; s++) {
            const int32_t x1 = map_x(kTailles[s][0]);
            const int32_t x2 = map_x(4);
            const int32_t y1 = map_y(kTailles[s][1]);
            const int32_t y2 = map_y(4);
            lv_area_t a;
            a.x1 = x1 < x2 ? x1 : x2;
            a.x2 = x1 < x2 ? x2 : x1;
            a.y1 = y1 < y2 ? y1 : y2;
            a.y2 = y1 < y2 ? y2 : y1;
            fd.radius = LV_RADIUS_CIRCLE;
            fd.opa = echelle_opa(static_cast<lv_opa_t>((kOpas[s] * opa_max) / 255u), f_eff);
            lv_draw_fill(layer, &fd, &a);
        }
    };

    auto tracer_fougeres = [&](int nb_seg, uint32_t col_a, uint32_t col_b, lv_opa_t opa_max) {
        lv_draw_line_dsc_t ld;
        lv_draw_line_dsc_init(&ld);
        ld.width = 1;
        ld.round_start = 1;
        ld.round_end = 1;
        const int lim = nb_seg < static_cast<int>(sizeof(kSegmentsGlace) / sizeof(kSegmentsGlace[0]))
                            ? nb_seg
                            : static_cast<int>(sizeof(kSegmentsGlace) / sizeof(kSegmentsGlace[0]));
        for (int i = 0; i < lim; i++) {
            const SegmentGivre& sg = kSegmentsGlace[i];
            ld.p1.x = static_cast<lv_value_precise_t>(map_x(sg.u1));
            ld.p1.y = static_cast<lv_value_precise_t>(map_y(sg.v1));
            ld.p2.x = static_cast<lv_value_precise_t>(map_x(sg.u2));
            ld.p2.y = static_cast<lv_value_precise_t>(map_y(sg.v2));
            ld.color = lv_color_hex((i % 3 == 0) ? col_b : col_a);
            const lv_opa_t base = static_cast<lv_opa_t>((static_cast<uint32_t>(sg.opa_rel) * opa_max) / 255u);
            ld.opa = echelle_opa(base, f_eff);
            lv_draw_line(layer, &ld);
        }
    };

    auto tracer_poudrage = [&](int nb_pts, uint32_t col_a, uint32_t col_b, lv_opa_t opa_max) {
        lv_draw_fill_dsc_t pd;
        lv_draw_fill_dsc_init(&pd);
        pd.radius = LV_RADIUS_CIRCLE;
        const int lim = nb_pts < static_cast<int>(sizeof(kCristauxGivre) / sizeof(kCristauxGivre[0]))
                            ? nb_pts
                            : static_cast<int>(sizeof(kCristauxGivre) / sizeof(kCristauxGivre[0]));
        for (int i = 0; i < lim; i++) {
            const CristalGivre& c = kCristauxGivre[i];
            const int32_t px = map_x(c.u);
            const int32_t py = map_y(c.v);
            const int32_t sz = (sur_tuile && c.taille > 1) ? 1 : c.taille;
            lv_area_t pt{px, py, px + sz - 1, py + sz - 1};
            pd.color = lv_color_hex((i % 3 == 0) ? col_b : col_a);
            const lv_opa_t base = static_cast<lv_opa_t>((static_cast<uint32_t>(c.opa_rel) * opa_max) / 255u);
            pd.opa = echelle_opa(base, f_eff);
            lv_draw_fill(layer, &pd, &pt);
        }
    };

    auto tracer_arete_coin = [&](uint32_t col, lv_opa_t opa) {
        lv_draw_line_dsc_t ld;
        lv_draw_line_dsc_init(&ld);
        ld.width = 2;
        ld.round_start = 1;
        ld.round_end = 1;
        ld.color = lv_color_hex(col);
        ld.opa = echelle_opa(opa, f_eff);
        ld.p1.x = static_cast<lv_value_precise_t>(map_x(10));
        ld.p1.y = static_cast<lv_value_precise_t>(map_y(3));
        ld.p2.x = static_cast<lv_value_precise_t>(map_x(62));
        ld.p2.y = static_cast<lv_value_precise_t>(map_y(3));
        lv_draw_line(layer, &ld);
        ld.p1.x = static_cast<lv_value_precise_t>(map_x(3));
        ld.p1.y = static_cast<lv_value_precise_t>(map_y(14));
        ld.p2.x = static_cast<lv_value_precise_t>(map_x(3));
        ld.p2.y = static_cast<lv_value_precise_t>(map_y(66));
        lv_draw_line(layer, &ld);
    };

    switch (style) {
        case StyleCoinNoel::GLACE:
            // Givre polaire : voile laiteux + fougères de glace complètes + poudrage dense
            tracer_voile(col_glace, sur_tuile ? 210 : 245);
            tracer_fougeres(sur_tuile ? 10 : 16, col_glace, col_glace2, sur_tuile ? 165 : 195);
            tracer_poudrage(sur_tuile ? 14 : 24, col_glace, col_glace2, sur_tuile ? 200 : 235);
            tracer_arete_coin(col_glace, 180);
            break;

        case StyleCoinNoel::HOUX_GIVRE: {
            // Saint-Nicolas : givre délicat + grappe de houx (2 feuilles vert sapin + 3 baies)
            tracer_voile(col_glace, 160);
            tracer_fougeres(sur_tuile ? 6 : 10, col_glace, UIColor.GOLD, 145);
            tracer_poudrage(sur_tuile ? 8 : 14, col_glace, UIColor.GOLD, 175);
            if (!haut) {
                // 2 feuilles de houx en V avec fin liseré lumineux (lisible même sur vert sapin)
                lv_draw_line_dsc_t lf;
                lv_draw_line_dsc_init(&lf);
                lf.round_start = 1;
                lf.round_end = 1;
                auto feuille = [&](int32_t u2, int32_t v2) {
                    lf.p1.x = static_cast<lv_value_precise_t>(map_x(16));
                    lf.p1.y = static_cast<lv_value_precise_t>(map_y(18));
                    lf.p2.x = static_cast<lv_value_precise_t>(map_x(u2));
                    lf.p2.y = static_cast<lv_value_precise_t>(map_y(v2));
                    lf.width = sur_tuile ? 6 : 8;
                    lf.color = lv_color_hex(col_glace);
                    lf.opa = LV_OPA_60;
                    lv_draw_line(layer, &lf);
                    lf.width = sur_tuile ? 4 : 6;
                    lf.color = lv_color_hex(UIColor.SUCCESS);
                    lf.opa = LV_OPA_COVER;
                    lv_draw_line(layer, &lf);
                };
                feuille(38, 13);
                feuille(13, 46);
                // 3 baies rouge vif + reflet brillant
                lv_draw_fill_dsc_t bd;
                lv_draw_fill_dsc_init(&bd);
                bd.radius = LV_RADIUS_CIRCLE;
                const int32_t br = sur_tuile ? 3 : 5;
                static constexpr uint8_t kBaies[3][2] = {{14, 16}, {22, 18}, {16, 26}};
                for (int b = 0; b < 3; b++) {
                    const int32_t bx = map_x(kBaies[b][0]);
                    const int32_t by = map_y(kBaies[b][1]);
                    bd.color = lv_color_hex(UIColor.ERROR);
                    bd.opa = LV_OPA_COVER;
                    lv_area_t ba{bx - br, by - br, bx + br, by + br};
                    lv_draw_fill(layer, &bd, &ba);
                    bd.color = lv_color_hex(couleur_neige());
                    bd.opa = LV_OPA_80;
                    lv_area_t ref{bx - 1, by - 1, bx, by};
                    lv_draw_fill(layer, &bd, &ref);
                }
            }
            break;
        }

        case StyleCoinNoel::SUCRE_GLACE: {
            // Sucre d'orge : glaçage sucré + 3 diagonales rouge/blanc dans le coin + sucre glace
            tracer_voile(col_glace, 165);
            tracer_poudrage(sur_tuile ? 10 : 18, col_glace, UIColor.ERROR, 185);
            if (!haut) {
                lv_draw_line_dsc_t ld;
                lv_draw_line_dsc_init(&ld);
                ld.width = sur_tuile ? 3 : 4;
                ld.round_start = 1;
                ld.round_end = 1;
                static constexpr uint8_t kBandes[3][4] = {{12, 26, 28, 8}, {10, 44, 42, 8}, {12, 60, 56, 10}};
                for (int b = 0; b < 3; b++) {
                    ld.p1.x = static_cast<lv_value_precise_t>(map_x(kBandes[b][0]));
                    ld.p1.y = static_cast<lv_value_precise_t>(map_y(kBandes[b][1]));
                    ld.p2.x = static_cast<lv_value_precise_t>(map_x(kBandes[b][2]));
                    ld.p2.y = static_cast<lv_value_precise_t>(map_y(kBandes[b][3]));
                    ld.color = lv_color_hex((b % 2 == 0) ? UIColor.ERROR : couleur_neige());
                    ld.opa = echelle_opa(b == 2 ? 120 : 185, f_eff);
                    lv_draw_line(layer, &ld);
                }
            }
            break;
        }

        case StyleCoinNoel::VITRE_CHALET:
            // Chalet d'hiver : vitre givrée réchauffée par la lueur ambrée de la cheminée
            tracer_voile(fond_clair ? UIColor.GOLD : UIColor.EARLY, 145);
            tracer_voile(col_glace, 140);
            tracer_fougeres(sur_tuile ? 8 : 13, col_glace, UIColor.GOLD, 165);
            tracer_poudrage(sur_tuile ? 10 : 18, col_glace, UIColor.GOLD, 195);
            tracer_arete_coin(UIColor.GOLD, 150);
            break;

        case StyleCoinNoel::FILIGRANE_OR: {
            // Conte victorien : double filet d'angle laiton doré + givre fin + poudre d'étoiles
            tracer_voile(col_glace, 130);
            tracer_fougeres(sur_tuile ? 6 : 10, UIColor.GOLD, col_glace, 150);
            tracer_poudrage(sur_tuile ? 8 : 14, UIColor.GOLD, col_glace, 185);
            tracer_arete_coin(UIColor.GOLD, 215);
            // Second filet intérieur raffiné
            lv_draw_line_dsc_t ld;
            lv_draw_line_dsc_init(&ld);
            ld.width = 1;
            ld.color = lv_color_hex(UIColor.GOLD);
            ld.opa = echelle_opa(175, f_eff);
            ld.p1.x = static_cast<lv_value_precise_t>(map_x(12));
            ld.p1.y = static_cast<lv_value_precise_t>(map_y(12));
            ld.p2.x = static_cast<lv_value_precise_t>(map_x(46));
            ld.p2.y = static_cast<lv_value_precise_t>(map_y(12));
            lv_draw_line(layer, &ld);
            ld.p2.x = static_cast<lv_value_precise_t>(map_x(12));
            ld.p2.y = static_cast<lv_value_precise_t>(map_y(52));
            lv_draw_line(layer, &ld);
            break;
        }

        case StyleCoinNoel::AUCUN:
            break;
    }
}

void draw_coin_noel_cb(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    lv_obj_t* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
    const auto* tag = static_cast<const CoinTag*>(lv_event_get_user_data(e));
    if (layer == nullptr || obj == nullptr || tag == nullptr) return;
    lv_area_t box;
    lv_obj_get_coords(obj, &box);

    const bool droite = (tag->flags & kCoinDroite) != 0;
    const bool sur_tuile = (tag->flags & kCoinTuile) != 0;
    const bool rappel_haut = (tag->flags & kCoinRappelHaut) != 0;

    // L'intensité du givre suit en douceur le cycle neigeux (entre 55 % et 100 % d'amp_givre).
    const uint32_t modul = 140u + (static_cast<uint32_t>(s_cycle_neige.niveau_tas()) * 115u) / 255u;
    const uint8_t force = static_cast<uint8_t>((modul * s_params_noel.amp_givre) / 255u);

    // Coin bas principal (exactement l'effet phare de vitre givrée dans les angles bas)
    dessiner_coin_decor(layer, box, droite, false, sur_tuile, force);

    // Sur le cadre central, léger rappel cristallin dans l'angle supérieur aussi
    if (rappel_haut) {
        lv_area_t haut_box = box;
        haut_box.y2 = box.y1 + ((box.y2 - box.y1) * 55) / 100;
        if (droite) {
            haut_box.x1 = box.x2 - ((box.x2 - box.x1) * 65) / 100;
        } else {
            haut_box.x2 = box.x1 + ((box.x2 - box.x1) * 65) / 100;
        }
        dessiner_coin_decor(layer, haut_box, droite, true, false, static_cast<uint8_t>((force * 58u) / 100u));
    }
}

// ─── Moteur pyrotechnique vectoriel (LV_EVENT_DRAW_MAIN + lv_obj_invalidate_area) ──

// 10 couleurs vives issues de la palette active (zéro couleur en dur, règle 8).
uint32_t couleur_pyro(uint8_t idx) {
    switch (idx % 10u) {
        case 0: return UIColor.GOLD;
        case 1: return UIColor.ACCENT;
        case 2: return UIColor.WARM_PINK;
        case 3: return UIColor.INFO;
        case 4: return UIColor.SUCCESS;
        case 5: return UIColor.ERROR;
        case 6: return UIColor.EARLY;
        case 7: return UIColor.POWER_GRID;
        case 8: return UIColor.ACCENT_ALT;
        default: return couleur_neige();
    }
}

void couleurs_artifice(uint8_t pal_idx, uint32_t& col1, uint32_t& col2, uint32_t& col3) {
    // 1 tir sur 2 sur les thèmes Nouvel An chics garde leur teinte signature + touche aléatoire ;
    // l'autre moitié (et 100 % en bouquet final / Anniversaire / Feu d'artifice) explose en
    // combinaisons multicolores aléatoires riches.
    const bool signature_theme = (s_niveau_final < 2) && ((pal_idx & 1u) == 0u);
    if (signature_theme) {
        switch (s_decor_actif) {
            case DecorFete::CHAMPAGNE:
                col1 = UIColor.GOLD;
                col2 = couleur_neige();
                col3 = couleur_pyro(static_cast<uint8_t>(pal_idx + 3u));
                return;
            case DecorFete::ART_DECO:
                col1 = UIColor.GOLD;
                col2 = UIColor.ACCENT;
                col3 = couleur_pyro(static_cast<uint8_t>(pal_idx + 5u));
                return;
            case DecorFete::MIROIR:
                col1 = couleur_neige();
                col2 = UIColor.INFO;
                col3 = couleur_pyro(static_cast<uint8_t>(pal_idx + 2u));
                return;
            case DecorFete::CUVEE_ROSEE:
                col1 = UIColor.WARM_PINK;
                col2 = UIColor.GOLD;
                col3 = couleur_pyro(static_cast<uint8_t>(pal_idx + 7u));
                return;
            default:
                break;
        }
    }
    col1 = couleur_pyro(pal_idx);
    col2 = couleur_pyro(static_cast<uint8_t>(pal_idx + 3u));
    col3 = couleur_pyro(static_cast<uint8_t>(pal_idx + 7u));
}

// Direction unitaire interpolée continûment sur 0..255 (1 tour complet = 256) via kFetesDir16.
// Permet des tourbillons rotatifs parfaitement fluides sans aucune trigonométrie flottante.
void dir_continue(uint8_t ang256, int32_t& dx, int32_t& dy) {
    const uint8_t i0 = static_cast<uint8_t>(ang256 >> 4);
    const uint8_t i1 = static_cast<uint8_t>((i0 + 1u) & 15u);
    const int32_t f = static_cast<int32_t>(ang256 & 15u);  // 0..15
    dx = (kFetesDir16[i0][0] * (16 - f) + kFetesDir16[i1][0] * f) / 16;
    dy = (kFetesDir16[i0][1] * (16 - f) + kFetesDir16[i1][1] * f) / 16;
}

uint8_t lire_niveau_final_horloge() {
    const std::time_t now = std::time(nullptr);
    if (now < 1577836800) return 0;  // horloge non synchronisée
    struct tm lt{};
    if (localtime_r(&now, &lt) == nullptr) return 0;
    return fetes_niveau_final(lt.tm_min, lt.tm_sec);
}

// Position balistique courbée de la fusée pendant sa montée depuis le sol (y = s_h).
void position_fusee_montee(const FetesSlotArtifice& s, int32_t pas_100, int32_t& ox, int32_t& oy) {
    // Courbe légèrement décélérée en hauteur (1 - (1-p)^2) et progression douce en X
    const int32_t inv = 100 - pas_100;
    const int32_t py = 100 - (inv * inv) / 100;
    const int32_t x0 = sx(s.x_sol);
    const int32_t x1 = sx(s.x_cible);
    const int32_t y1 = sy(s.y_cible);
    // Léger arc latéral (galbe de trajectoire réaliste)
    const int32_t galbe = ((x1 - x0) * pas_100 * inv) / 25000;
    ox = x0 + ((x1 - x0) * pas_100) / 100 + galbe;
    oy = s_h - ((s_h - y1) * py) / 100;
}

bool calculer_boite_slot(const FetesSlotArtifice& s, lv_area_t& out) {
    if (!s.est_actif()) return false;
    if (s.type == TypeArtifice::FONTAINE_SOL) {
        const int32_t cx = sx(s.x_sol);
        const int32_t demi = sx(s.rayon) + 18;
        const int32_t haut = sy(s.y_cible) + 18;
        out.x1 = cx - demi;
        out.x2 = cx + demi;
        out.y1 = s_h - haut;
        out.y2 = s_h;
    } else if (s.age < s.duree_montee) {
        const int32_t denom = s.duree_montee > 0 ? static_cast<int32_t>(s.duree_montee) : 1;
        const int32_t p2 = ((static_cast<int32_t>(s.age) + 1) * 100) / denom;
        const int32_t p1 = s.age > 0 ? ((static_cast<int32_t>(s.age) - 1) * 100) / denom : 0;
        int32_t x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        position_fusee_montee(s, p1, x1, y1);
        position_fusee_montee(s, p2, x2, y2);
        out.x1 = (x1 < x2 ? x1 : x2) - 14;
        out.x2 = (x1 > x2 ? x1 : x2) + 14;
        out.y1 = (y1 < y2 ? y1 : y2) - 14;
        out.y2 = (y1 > y2 ? y1 : y2) + 18;
    } else {
        const int32_t cx = sx(s.x_cible);
        const int32_t cy = sy(s.y_cible);
        const int32_t dt = static_cast<int32_t>(s.age - s.duree_montee);
        const int32_t de = s.duree_eclat > 1 ? static_cast<int32_t>(s.duree_eclat - 1) : 1;
        const int32_t p = (dt * 100) / de;
        const int32_t inv = 100 - p;
        const int32_t frac = 100 - (inv * inv) / 100;
        const int32_t r_extra = (s.type == TypeArtifice::DOUBLE_ECLAT) ? sx(38) : 22;
        const int32_t r = sx(s.rayon) * frac / 100 + r_extra;
        const int32_t grav_max = (s.type == TypeArtifice::SAULE_PLEUREUR) ? sy(46) : sy(28);
        out.x1 = cx - r;
        out.x2 = cx + r;
        out.y1 = cy - r;
        out.y2 = cy + r + grav_max;
    }
    if (out.x1 < 0) out.x1 = 0;
    if (out.y1 < 0) out.y1 = 0;
    if (out.x2 >= s_w) out.x2 = s_w - 1;
    if (out.y2 >= s_h) out.y2 = s_h - 1;
    return out.x1 <= out.x2 && out.y1 <= out.y2;
}

void dessiner_fontaine_sol(lv_layer_t* layer, const FetesSlotArtifice& s, uint32_t col1, uint32_t col2, uint32_t col3) {
    const int32_t cx = sx(s.x_sol);
    const int32_t h_max = sy(s.y_cible);
    const int32_t demi_w = sx(s.rayon);
    const int32_t de = s.duree_eclat > 1 ? static_cast<int32_t>(s.duree_eclat - 1) : 1;
    const int32_t age = static_cast<int32_t>(s.age);

    // Enveloppe d'intensité : montée rapide (3 pas), plein panache, extinction douce (5 pas)
    uint32_t env = 255u;
    if (age < 3) {
        env = static_cast<uint32_t>((age + 1) * 85);
    } else if (age > de - 5) {
        const int32_t rest = de - age;
        env = rest > 0 ? static_cast<uint32_t>(rest * 50) : 20u;
    }
    if (env > 255u) env = 255u;

    // Cœur incandescent au sol
    lv_draw_fill_dsc_t cd;
    lv_draw_fill_dsc_init(&cd);
    cd.radius = LV_RADIUS_CIRCLE;
    const int32_t r_coeur = 7 + (age & 1) * 2;
    cd.color = lv_color_hex(UIColor.GOLD);
    cd.opa = echelle_opa(LV_OPA_70, static_cast<uint8_t>(env));
    lv_area_t halo{cx - r_coeur * 2, s_h - r_coeur * 2, cx + r_coeur * 2, s_h};
    lv_draw_fill(layer, &cd, &halo);
    cd.color = lv_color_hex(couleur_neige());
    cd.opa = echelle_opa(LV_OPA_COVER, static_cast<uint8_t>(env));
    lv_area_t noyau{cx - r_coeur, s_h - r_coeur, cx + r_coeur, s_h};
    lv_draw_fill(layer, &cd, &noyau);

    // 14 jets paraboliques continus jaillissant en éventail depuis le sol
    lv_draw_line_dsc_t ld;
    lv_draw_line_dsc_init(&ld);
    ld.width = 2;
    ld.round_start = 1;
    ld.round_end = 1;

    lv_draw_fill_dsc_t pd;
    lv_draw_fill_dsc_init(&pd);
    pd.radius = LV_RADIUS_CIRCLE;

    for (int j = 0; j < 14; j++) {
        // Cycle local de chaque étincelle (0..9) déphasé pour un flux continu et vivant
        const int32_t ph = (age + j * 3 + s.angle_ofs) % 10;
        const int32_t t = ph * 10;  // 0..90
        // Angle latéral réparti de -100..+100 + petite variation aléatoire déterministe
        const int32_t spread = ((j * 200) / 13) - 100;
        const int32_t h_jet = (h_max * (68 + ((j * 17 + s.pal_idx) % 33))) / 100;

        // Parabole balistique : y(t) = s_h - h_jet * (4 * u * (1 - u)) pour u dans [0..1]
        auto pt_jet = [&](int32_t tt, int32_t& ox, int32_t& oy) {
            const int32_t u = tt > 100 ? 100 : (tt < 0 ? 0 : tt);
            const int32_t arc = (4 * u * (100 - u)) / 100;  // 0..100 (sommet à u=50)
            ox = cx + (demi_w * spread * u) / 10000;
            oy = s_h - 3 - (h_jet * arc) / 100;
        };

        int32_t x2 = 0, y2 = 0, x1 = 0, y1 = 0;
        pt_jet(t + 10, x2, y2);
        pt_jet(t > 12 ? t - 12 : 0, x1, y1);

        const uint32_t col = (j % 3 == 0) ? UIColor.GOLD : ((j % 3 == 1) ? col1 : ((j % 2 == 0) ? col2 : col3));
        const lv_opa_t opa_jet = echelle_opa(static_cast<lv_opa_t>(250 - ph * 18), static_cast<uint8_t>(env));

        ld.color = lv_color_hex(col);
        ld.opa = static_cast<lv_opa_t>((static_cast<uint32_t>(opa_jet) * 185u) / 255u);
        ld.p1.x = static_cast<lv_value_precise_t>(x1);
        ld.p1.y = static_cast<lv_value_precise_t>(y1);
        ld.p2.x = static_cast<lv_value_precise_t>(x2);
        ld.p2.y = static_cast<lv_value_precise_t>(y2);
        lv_draw_line(layer, &ld);

        const int32_t pr = (ph < 4) ? 2 : 1;
        pd.color = lv_color_hex(ph < 3 ? couleur_neige() : col);
        pd.opa = opa_jet;
        lv_area_t sp{x2 - pr, y2 - pr, x2 + pr, y2 + pr};
        lv_draw_fill(layer, &pd, &sp);
    }
}

void dessiner_slot_artifice(lv_layer_t* layer, const FetesSlotArtifice& s) {
    uint32_t col1 = UIColor.GOLD;
    uint32_t col2 = UIColor.ACCENT;
    uint32_t col3 = UIColor.WARM_PINK;
    couleurs_artifice(s.pal_idx, col1, col2, col3);

    if (s.type == TypeArtifice::FONTAINE_SOL) {
        dessiner_fontaine_sol(layer, s, col1, col2, col3);
        return;
    }

    // ─── Phase montée depuis le sol (trajectoire oblique + traînée incandescente) ───
    if (s.age < s.duree_montee) {
        const int32_t denom = s.duree_montee > 0 ? static_cast<int32_t>(s.duree_montee) : 1;
        const int32_t p_tete = ((static_cast<int32_t>(s.age) + 1) * 100) / denom;
        const int32_t p_queue = p_tete > 18 ? p_tete - 18 : 0;
        int32_t x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        position_fusee_montee(s, p_queue, x1, y1);
        position_fusee_montee(s, p_tete, x2, y2);

        lv_draw_line_dsc_t ld;
        lv_draw_line_dsc_init(&ld);
        ld.width = 2;
        ld.round_start = 1;
        ld.round_end = 1;
        ld.color = lv_color_hex(UIColor.GOLD);
        ld.opa = LV_OPA_90;
        ld.p1.x = static_cast<lv_value_precise_t>(x1);
        ld.p1.y = static_cast<lv_value_precise_t>(y1);
        ld.p2.x = static_cast<lv_value_precise_t>(x2);
        ld.p2.y = static_cast<lv_value_precise_t>(y2);
        lv_draw_line(layer, &ld);

        // Pointe lumineuse + micro-étincelle en queue
        lv_draw_fill_dsc_t fd;
        lv_draw_fill_dsc_init(&fd);
        fd.radius = LV_RADIUS_CIRCLE;
        fd.color = lv_color_hex(couleur_neige());
        fd.opa = LV_OPA_COVER;
        lv_area_t tip{x2 - 3, y2 - 3, x2 + 3, y2 + 3};
        lv_draw_fill(layer, &fd, &tip);
        fd.color = lv_color_hex(col1);
        fd.opa = LV_OPA_70;
        const int32_t mx = (x1 + x2) / 2 + ((s.age & 1) ? 2 : -2);
        const int32_t my = (y1 + y2) / 2 + 2;
        lv_area_t trail{mx - 1, my - 1, mx + 1, my + 1};
        lv_draw_fill(layer, &fd, &trail);
        return;
    }

    // ─── Phase explosion (4 styles pyrotechniques distincts) ─────────────────────────
    const int32_t cx = sx(s.x_cible);
    const int32_t cy = sy(s.y_cible);
    const int32_t r_max = sx(s.rayon);
    const int32_t dt = static_cast<int32_t>(s.age - s.duree_montee);
    const int32_t de = s.duree_eclat > 1 ? static_cast<int32_t>(s.duree_eclat - 1) : 1;
    const int32_t p = (dt * 100) / de;  // 0..100
    const int32_t inv = 100 - p;
    const int32_t frac = 100 - (inv * inv) / 100;  // ouverture rapide puis ralentie

    // Flash central lumineux aux premiers pas de l'éclatement
    if (dt < 3) {
        lv_draw_fill_dsc_t fd;
        lv_draw_fill_dsc_init(&fd);
        fd.radius = LV_RADIUS_CIRCLE;
        fd.color = lv_color_hex(couleur_neige());
        fd.opa = static_cast<lv_opa_t>(245 - dt * 75);
        const int32_t rf = 11 - dt * 3;
        lv_area_t fl{cx - rf, cy - rf, cx + rf, cy + rf};
        lv_draw_fill(layer, &fd, &fl);
    }

    const lv_opa_t opa_base =
        p < 52 ? static_cast<lv_opa_t>(LV_OPA_COVER) : static_cast<lv_opa_t>(255 - ((p - 52) * 235) / 48);

    lv_draw_line_dsc_t ld;
    lv_draw_line_dsc_init(&ld);
    ld.round_start = 1;
    ld.round_end = 1;

    lv_draw_fill_dsc_t pd;
    lv_draw_fill_dsc_init(&pd);
    pd.radius = LV_RADIUS_CIRCLE;

    switch (s.type) {
        case TypeArtifice::CHRYSANTHEME: {
            // 16 rayons volumineux en double couronne avec traînées lumineuses
            const int32_t r_tete = 8 + (r_max * frac) / 100;
            const int32_t r_queue = r_tete > 22 ? r_tete - 20 : 4;
            const int32_t grav = (sy(22) * p * p) / 10000;
            ld.width = p < 50 ? 2 : 1;
            for (int i = 0; i < 16; i++) {
                if (p > 66 && ((dt + i) % 3 == 0)) continue;
                const int d = (i + s.angle_ofs) & 15;
                const int32_t ech = (i % 2 == 0) ? 100 : 70;
                const int32_t rt = (r_tete * ech) / 100;
                const int32_t rq = (r_queue * ech) / 100;
                const int32_t x2 = cx + (kFetesDir16[d][0] * rt) / 100;
                const int32_t y2 = cy + (kFetesDir16[d][1] * rt) / 100 + grav;
                const int32_t x1 = cx + (kFetesDir16[d][0] * rq) / 100;
                const int32_t y1 = cy + (kFetesDir16[d][1] * rq) / 100 + (grav * 2) / 3;
                const uint32_t col = s.arc_en_ciel
                                         ? couleur_pyro(static_cast<uint8_t>(s.pal_idx + i))
                                         : ((i % 4 == 0) ? UIColor.GOLD : ((i % 2 == 0) ? col1 : col2));
                if (p < 78) {
                    ld.color = lv_color_hex(col);
                    ld.opa = static_cast<lv_opa_t>((static_cast<uint32_t>(opa_base) * 185u) / 255u);
                    ld.p1.x = static_cast<lv_value_precise_t>(x1);
                    ld.p1.y = static_cast<lv_value_precise_t>(y1);
                    ld.p2.x = static_cast<lv_value_precise_t>(x2);
                    ld.p2.y = static_cast<lv_value_precise_t>(y2);
                    lv_draw_line(layer, &ld);
                }
                const int32_t pr = (p < 55 && i % 2 == 0) ? 3 : 2;
                pd.color = lv_color_hex(p < 25 ? couleur_neige() : col);
                pd.opa = opa_base;
                lv_area_t sp{x2 - pr, y2 - pr, x2 + pr, y2 + pr};
                lv_draw_fill(layer, &pd, &sp);
            }
            break;
        }

        case TypeArtifice::SAULE_PLEUREUR: {
            // 14 longues mèches dorées / ivoire retombant amplement en cascade
            const int32_t r_tete = 10 + (r_max * frac) / 100;
            const int32_t r_queue = r_tete > 34 ? r_tete - 32 : 4;
            const int32_t grav = (sy(44) * p * p) / 10000;
            ld.width = 2;
            for (int i = 0; i < 14; i++) {
                if (p > 60 && ((dt + i) & 1) == 0) continue;  // scintillement de retombée
                const int d = (i + s.angle_ofs) & 15;
                const int32_t ech = 82 + ((i * 7) % 24);
                const int32_t rt = (r_tete * ech) / 100;
                const int32_t rq = (r_queue * ech) / 100;
                const int32_t x2 = cx + (kFetesDir16[d][0] * rt) / 100;
                const int32_t y2 = cy + (kFetesDir16[d][1] * rt) / 100 + grav;
                const int32_t x1 = cx + (kFetesDir16[d][0] * rq) / 100;
                const int32_t y1 = cy + (kFetesDir16[d][1] * rq) / 100 + (grav * 45) / 100;
                const uint32_t col = (i % 3 == 0) ? couleur_neige() : ((i % 2 == 0) ? UIColor.GOLD : col1);
                ld.color = lv_color_hex(col);
                ld.opa = static_cast<lv_opa_t>((static_cast<uint32_t>(opa_base) * 200u) / 255u);
                ld.p1.x = static_cast<lv_value_precise_t>(x1);
                ld.p1.y = static_cast<lv_value_precise_t>(y1);
                ld.p2.x = static_cast<lv_value_precise_t>(x2);
                ld.p2.y = static_cast<lv_value_precise_t>(y2);
                lv_draw_line(layer, &ld);
                pd.color = lv_color_hex(couleur_neige());
                pd.opa = opa_base;
                lv_area_t sp{x2 - 2, y2 - 2, x2 + 2, y2 + 2};
                lv_draw_fill(layer, &pd, &sp);
            }
            break;
        }

        case TypeArtifice::ANNEAU_DOUBLE: {
            // Couronne extérieure (16 perles vives) + couronne intérieure décalée (10 perles)
            const int32_t r_ext = 10 + (r_max * frac) / 100;
            const int32_t grav = (sy(18) * p * p) / 10000;
            for (int i = 0; i < 16; i++) {
                const int d = (i + s.angle_ofs) & 15;
                const int32_t x = cx + (kFetesDir16[d][0] * r_ext) / 100;
                const int32_t y = cy + (kFetesDir16[d][1] * r_ext) / 100 + grav;
                const int32_t pr = p < 55 ? 3 : 2;
                pd.color = lv_color_hex(
                    s.arc_en_ciel ? couleur_pyro(static_cast<uint8_t>(s.pal_idx + i)) : (i % 2 == 0 ? col1 : col3));
                pd.opa = opa_base;
                lv_area_t sp{x - pr, y - pr, x + pr, y + pr};
                lv_draw_fill(layer, &pd, &sp);
            }
            if (dt >= 2) {
                const int32_t r_int = (r_max * 58 * frac) / 10000;
                for (int i = 0; i < 8; i++) {
                    const int d = ((i * 2) + s.angle_ofs + 1) & 15;
                    const int32_t x = cx + (kFetesDir16[d][0] * r_int) / 100;
                    const int32_t y = cy + (kFetesDir16[d][1] * r_int) / 100 + grav / 2;
                    pd.color = lv_color_hex(i % 2 == 0 ? UIColor.GOLD : col2);
                    pd.opa = opa_base;
                    lv_area_t sp{x - 3, y - 3, x + 3, y + 3};
                    lv_draw_fill(layer, &pd, &sp);
                }
            }
            break;
        }

        case TypeArtifice::CRACKLING: {
            // 10 rayons vigoureux + éclatement secondaire crépitant en bout de rayon
            const int32_t r_tete = 10 + (r_max * frac) / 100;
            const int32_t r_queue = r_tete > 26 ? r_tete - 24 : 4;
            const int32_t grav = (sy(20) * p * p) / 10000;
            ld.width = 2;
            for (int i = 0; i < 10; i++) {
                const int d = ((i * 3) + s.angle_ofs) & 15;
                const int32_t x2 = cx + (kFetesDir16[d][0] * r_tete) / 100;
                const int32_t y2 = cy + (kFetesDir16[d][1] * r_tete) / 100 + grav;
                const int32_t x1 = cx + (kFetesDir16[d][0] * r_queue) / 100;
                const int32_t y1 = cy + (kFetesDir16[d][1] * r_queue) / 100 + grav / 2;
                const uint32_t col = (i % 2 == 0) ? col1 : col2;
                if (p < 62) {
                    ld.color = lv_color_hex(col);
                    ld.opa = opa_base;
                    ld.p1.x = static_cast<lv_value_precise_t>(x1);
                    ld.p1.y = static_cast<lv_value_precise_t>(y1);
                    ld.p2.x = static_cast<lv_value_precise_t>(x2);
                    ld.p2.y = static_cast<lv_value_precise_t>(y2);
                    lv_draw_line(layer, &ld);
                }
                // Micro-éclats crépitants autour de chaque pointe à partir de mi-course
                if (p >= 44) {
                    const int32_t cr_r = 4 + ((p - 44) * 14) / 56;
                    for (int k = 0; k < 2; k++) {
                        if (((dt + i + k) & 1) != 0) continue;
                        const int dk = (d + 3 + k * 6) & 15;
                        const int32_t kx = x2 + (kFetesDir16[dk][0] * cr_r) / 100;
                        const int32_t ky = y2 + (kFetesDir16[dk][1] * cr_r) / 100;
                        pd.color = lv_color_hex(k == 0 ? couleur_neige() : UIColor.GOLD);
                        pd.opa = opa_base;
                        lv_area_t sp{kx - 2, ky - 2, kx + 2, ky + 2};
                        lv_draw_fill(layer, &pd, &sp);
                    }
                } else {
                    pd.color = lv_color_hex(couleur_neige());
                    pd.opa = opa_base;
                    lv_area_t sp{x2 - 2, y2 - 2, x2 + 2, y2 + 2};
                    lv_draw_fill(layer, &pd, &sp);
                }
            }
            break;
        }

        case TypeArtifice::DOUBLE_ECLAT: {
            // Vague 1 (p 0..56 %) : premier bouquet qui s'ouvre jusqu'à 68 % du rayon
            const int32_t p1 = p < 56 ? (p * 100) / 56 : 100;
            const int32_t inv1 = 100 - p1;
            const int32_t f1 = 100 - (inv1 * inv1) / 100;
            const int32_t r1 = (r_max * 68 * f1) / 10000;
            const int32_t r1_q = r1 > 20 ? r1 - 18 : 4;
            const int32_t g1 = (sy(16) * p1 * p1) / 10000;

            if (p < 62) {
                const lv_opa_t opa1 =
                    p < 42 ? static_cast<lv_opa_t>(LV_OPA_COVER) : static_cast<lv_opa_t>(255 - ((p - 42) * 240) / 20);
                ld.width = 2;
                for (int i = 0; i < 10; i++) {
                    const int d = ((i * 3) + s.angle_ofs) & 15;
                    const int32_t x2 = cx + (kFetesDir16[d][0] * r1) / 100;
                    const int32_t y2 = cy + (kFetesDir16[d][1] * r1) / 100 + g1;
                    const int32_t x1 = cx + (kFetesDir16[d][0] * r1_q) / 100;
                    const int32_t y1 = cy + (kFetesDir16[d][1] * r1_q) / 100 + g1 / 2;
                    const uint32_t c = s.arc_en_ciel ? couleur_pyro(static_cast<uint8_t>(s.pal_idx + i))
                                                     : ((i % 2 == 0) ? col1 : UIColor.GOLD);
                    ld.color = lv_color_hex(c);
                    ld.opa = opa1;
                    ld.p1.x = static_cast<lv_value_precise_t>(x1);
                    ld.p1.y = static_cast<lv_value_precise_t>(y1);
                    ld.p2.x = static_cast<lv_value_precise_t>(x2);
                    ld.p2.y = static_cast<lv_value_precise_t>(y2);
                    lv_draw_line(layer, &ld);
                    pd.color = lv_color_hex(p < 22 ? couleur_neige() : c);
                    pd.opa = opa1;
                    lv_area_t sp{x2 - 2, y2 - 2, x2 + 2, y2 + 2};
                    lv_draw_fill(layer, &pd, &sp);
                }
            }

            // Vague 2 (p 44..100 %) : 5 des branches primaires explosent en mini-bouquets !
            if (p >= 44) {
                const int32_t p2 = ((p - 44) * 100) / 56;  // 0..100
                const int32_t inv2 = 100 - p2;
                const int32_t f2 = 100 - (inv2 * inv2) / 100;
                const int32_t r2 = 4 + (sx(34) * f2) / 100;
                const int32_t r2_q = r2 > 12 ? r2 - 10 : 2;
                const int32_t g2 = (sy(16) * p2 * p2) / 10000;
                const lv_opa_t opa2 = p2 < 55 ? static_cast<lv_opa_t>(LV_OPA_COVER)
                                              : static_cast<lv_opa_t>(255 - ((p2 - 55) * 235) / 45);
                ld.width = 1;
                for (int b = 0; b < 5; b++) {
                    const int db = ((b * 3) + s.angle_ofs) & 15;
                    const int32_t bx = cx + (kFetesDir16[db][0] * r1) / 100;
                    const int32_t by = cy + (kFetesDir16[db][1] * r1) / 100 + g1;
                    // Flash secondaire bref au démarrage de la 2e explosion
                    if (p2 < 18) {
                        pd.color = lv_color_hex(couleur_neige());
                        pd.opa = static_cast<lv_opa_t>(240 - p2 * 10);
                        lv_area_t fl2{bx - 5, by - 5, bx + 5, by + 5};
                        lv_draw_fill(layer, &pd, &fl2);
                    }
                    const uint32_t c_sub =
                        s.arc_en_ciel ? couleur_pyro(static_cast<uint8_t>(s.pal_idx + b * 2 + 1))
                                      : ((b % 2 == 0) ? col2 : col3);
                    for (int k = 0; k < 6; k++) {
                        if (p2 > 68 && ((dt + b + k) % 3 == 0)) continue;
                        const int dk = ((k * 3) + b + s.angle_ofs) & 15;
                        const int32_t sx2 = bx + (kFetesDir16[dk][0] * r2) / 100;
                        const int32_t sy2 = by + (kFetesDir16[dk][1] * r2) / 100 + g2;
                        const int32_t sx1 = bx + (kFetesDir16[dk][0] * r2_q) / 100;
                        const int32_t sy1 = by + (kFetesDir16[dk][1] * r2_q) / 100 + g2 / 2;
                        if (p2 < 75) {
                            ld.color = lv_color_hex(c_sub);
                            ld.opa = static_cast<lv_opa_t>((static_cast<uint32_t>(opa2) * 190u) / 255u);
                            ld.p1.x = static_cast<lv_value_precise_t>(sx1);
                            ld.p1.y = static_cast<lv_value_precise_t>(sy1);
                            ld.p2.x = static_cast<lv_value_precise_t>(sx2);
                            ld.p2.y = static_cast<lv_value_precise_t>(sy2);
                            lv_draw_line(layer, &ld);
                        }
                        pd.color = lv_color_hex(p2 < 25 ? couleur_neige() : c_sub);
                        pd.opa = opa2;
                        lv_area_t sp2{sx2 - 2, sy2 - 2, sx2 + 2, sy2 + 2};
                        lv_draw_fill(layer, &pd, &sp2);
                    }
                }
            }
            break;
        }

        case TypeArtifice::TOURBILLON: {
            // 12 spirales rotatives (girandoles) qui s'enroulent en tournoyant dans le ciel
            const int32_t r_tete = 8 + (r_max * frac) / 100;
            const int32_t r_mid = r_tete > 16 ? r_tete - 14 : 4;
            const int32_t r_queue = r_tete > 30 ? r_tete - 28 : 2;
            const int32_t grav = (sy(18) * p * p) / 10000;
            // Rotation cumulée (~165 deg sur toute la durée de l'éclat)
            const int32_t twist = (p * 118) / 100;
            const int32_t twist_m = (twist * 72) / 100;
            const int32_t twist_q = (twist * 44) / 100;
            ld.width = 2;
            for (int i = 0; i < 12; i++) {
                if (p > 70 && ((dt + i) % 3 == 0)) continue;
                const int32_t base_a = (i * 256) / 12 + static_cast<int32_t>(s.angle_ofs) * 16;
                const uint8_t a_t = static_cast<uint8_t>((base_a + s.sens_rot * twist) & 255);
                const uint8_t a_m = static_cast<uint8_t>((base_a + s.sens_rot * twist_m) & 255);
                const uint8_t a_q = static_cast<uint8_t>((base_a + s.sens_rot * twist_q) & 255);
                int32_t dxt = 0, dyt = 0, dxm = 0, dym = 0, dxq = 0, dyq = 0;
                dir_continue(a_t, dxt, dyt);
                dir_continue(a_m, dxm, dym);
                dir_continue(a_q, dxq, dyq);

                const int32_t xt = cx + (dxt * r_tete) / 100;
                const int32_t yt = cy + (dyt * r_tete) / 100 + grav;
                const int32_t xm = cx + (dxm * r_mid) / 100;
                const int32_t ym = cy + (dym * r_mid) / 100 + (grav * 2) / 3;
                const int32_t xq = cx + (dxq * r_queue) / 100;
                const int32_t yq = cy + (dyq * r_queue) / 100 + grav / 3;

                const uint32_t col = s.arc_en_ciel
                                         ? couleur_pyro(static_cast<uint8_t>(s.pal_idx + i))
                                         : ((i % 3 == 0) ? UIColor.GOLD : ((i % 2 == 0) ? col1 : col2));
                // Traînée en 2 segments pour dessiner la vraie courbure en spirale
                ld.color = lv_color_hex(col);
                ld.opa = static_cast<lv_opa_t>((static_cast<uint32_t>(opa_base) * 145u) / 255u);
                ld.p1.x = static_cast<lv_value_precise_t>(xq);
                ld.p1.y = static_cast<lv_value_precise_t>(yq);
                ld.p2.x = static_cast<lv_value_precise_t>(xm);
                ld.p2.y = static_cast<lv_value_precise_t>(ym);
                lv_draw_line(layer, &ld);

                ld.opa = static_cast<lv_opa_t>((static_cast<uint32_t>(opa_base) * 220u) / 255u);
                ld.p1.x = static_cast<lv_value_precise_t>(xm);
                ld.p1.y = static_cast<lv_value_precise_t>(ym);
                ld.p2.x = static_cast<lv_value_precise_t>(xt);
                ld.p2.y = static_cast<lv_value_precise_t>(yt);
                lv_draw_line(layer, &ld);

                const int32_t pr = (i % 2 == 0) ? 3 : 2;
                pd.color = lv_color_hex(p < 25 ? couleur_neige() : col);
                pd.opa = opa_base;
                lv_area_t sp{xt - pr, yt - pr, xt + pr, yt + pr};
                lv_draw_fill(layer, &pd, &sp);
            }
            break;
        }

        case TypeArtifice::FONTAINE_SOL:
            break;
    }
}

void draw_artifice_cb(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (layer == nullptr) return;
    const lv_area_t& clip = layer->_clip_area;
    for (uint8_t i = 0; i < s_nb_slots_art; i++) {
        const FetesSlotArtifice& s = s_slots_art[i].etat;
        if (!s.est_actif()) continue;
        lv_area_t box;
        if (!calculer_boite_slot(s, box)) continue;
        // Rejet AABB immédiat : ne dessine que les effets qui touchent la zone sale LVGL
        if (box.x2 < clip.x1 || box.x1 > clip.x2 || box.y2 < clip.y1 || box.y1 > clip.y2) continue;
        dessiner_slot_artifice(layer, s);
    }
}

void construire_gerbes_artifice(lv_obj_t* parent, DecorFete decor) {
    const uint8_t n_total = fetes_nb_gerbes(decor);
    if (n_total == 0) return;
    s_nb_slots_art = n_total > kMaxSlotsArtifice ? kMaxSlotsArtifice : n_total;
    s_niveau_final = lire_niveau_final_horloge();
    const uint8_t n_actifs = fetes_slots_actifs(decor, s_niveau_final);
    const uint8_t n_font = fetes_nb_fontaines_sol(decor, s_niveau_final);

    // Mélange la graine avec le compteur de ticks LVGL pour un spectacle toujours renouvelé
    s_rng_art ^= (lv_tick_get() * 2654435761u) ^ 0x9E3779B9u;
    if (s_rng_art == 0u) s_rng_art = 0x6D2B79F5u;

    s_calque_artifice = creer_zone_dessin(parent, 0, 0, s_w, s_h, draw_artifice_cb);
    for (uint8_t i = 0; i < s_nb_slots_art; i++) {
        // Les 2 derniers slots sont dédiés aux fontaines au sol (slot 7 en normal, 6 & 7 en final)
        const bool dedie_font = (i >= s_nb_slots_art - 2);
        s_slots_art[i] = {};
        fetes_tirer_slot(s_slots_art[i].etat, s_rng_art, dedie_font, s_niveau_final);
        const bool slot_ouvert = (i < n_actifs - n_font) || (i >= s_nb_slots_art - n_font);
        const uint16_t tot = s_slots_art[i].etat.duree_totale();
        if (slot_ouvert && tot > 2u) {
            s_slots_art[i].etat.age = static_cast<uint8_t>((static_cast<uint32_t>(i) * tot) / s_nb_slots_art);
        } else {
            // Slot en réserve (se réveillera automatiquement pendant la dernière minute :59)
            s_slots_art[i].etat.age = static_cast<uint8_t>(tot > 1u ? tot - 1u : 0u);
        }
    }
}

// ─── Rendu vectoriel « Boule à neige » Saint-Nicolas (rebords + copeaux devant tuiles) ─

lv_area_t boite_rebord_ecran(const FetesRebordNeige& rb) {
    lv_area_t a;
    a.x1 = sx(rb.x) - 6;
    a.x2 = sx(rb.x + rb.w) + 6;
    if (rb.est_haut) {
        a.y1 = 0;
        a.y2 = sy(rb.h_max) + 6;
    } else if (rb.est_bas) {
        a.y1 = s_h - sy(rb.h_max) - 4;
        a.y2 = s_h - 1;
    } else {
        a.y1 = sy(rb.y) - sy(rb.h_max) - 4;
        a.y2 = sy(rb.y) + 8;
    }
    if (a.x1 < 0) a.x1 = 0;
    if (a.y1 < 0) a.y1 = 0;
    if (a.x2 >= s_w) a.x2 = s_w - 1;
    if (a.y2 >= s_h) a.y2 = s_h - 1;
    return a;
}

void dessiner_rebord_boule(lv_layer_t* layer, const FetesRebordNeige& rb) {
    const int32_t x0 = sx(rb.x);
    const int32_t w = sx(rb.w);
    const int32_t y_bas = rb.est_bas ? s_h : (rb.est_haut ? 0 : sy(rb.y));
    if (w <= 8) return;

    // Sur les rebords étroits (< 260 px : boutons et 5 tuiles), 8 bulles (pas de 2) suffisent
    // et divisent par 2 le nombre de tâches lv_draw_fill (garde loop_time bas sur ESP32-P4).
    const int pas_col = rb.w < 260 ? 2 : 1;
    const int32_t step_w = (w * pas_col) / FetesRebordNeige::kCols;
    const int32_t demi_bulle = step_w > 10 ? (step_w * 95) / 100 : 10;

    lv_draw_fill_dsc_t dsc_ombre;
    lv_draw_fill_dsc_init(&dsc_ombre);
    dsc_ombre.color = lv_color_hex(couleur_neige_ombre());
    dsc_ombre.opa = theme_est_clair() ? LV_OPA_70 : LV_OPA_60;

    lv_draw_fill_dsc_t dsc_neige;
    lv_draw_fill_dsc_init(&dsc_neige);
    dsc_neige.color = lv_color_hex(couleur_neige());
    dsc_neige.opa = LV_OPA_COVER;

    // Passe 1 : liseré / halo glacé de volume + petit déport sous le rebord
    for (int c = 0; c < FetesRebordNeige::kCols; c += pas_col) {
        const int32_t h = sy(rb.hauteur_px(c));
        if (h <= 0) continue;
        const int32_t px = x0 + (c * w) / (FetesRebordNeige::kCols - 1);
        lv_area_t a;
        a.x1 = px - demi_bulle;
        a.x2 = px + demi_bulle;
        if (rb.est_haut) {
            a.y1 = 0;
            a.y2 = h + 2;
        } else {
            a.y1 = y_bas - h - 2;
            a.y2 = rb.est_bas ? s_h : (y_bas + 2);
        }
        if (a.x1 < x0) a.x1 = x0;
        if (a.x2 > x0 + w) a.x2 = x0 + w;
        dsc_ombre.radius = h + 2;
        lv_draw_fill(layer, &dsc_ombre, &a);
    }

    // Passe 2 : corps blanc neige bombé suivant l'écoulement réel de col[0..15]
    for (int c = 0; c < FetesRebordNeige::kCols; c += pas_col) {
        const int32_t h = sy(rb.hauteur_px(c));
        if (h <= 0) continue;
        const int32_t px = x0 + (c * w) / (FetesRebordNeige::kCols - 1);
        lv_area_t a;
        a.x1 = px - demi_bulle;
        a.x2 = px + demi_bulle;
        if (rb.est_haut) {
            a.y1 = 0;
            a.y2 = h;
        } else {
            a.y1 = y_bas - h;
            a.y2 = y_bas;
        }
        if (a.x1 < x0) a.x1 = x0;
        if (a.x2 > x0 + w) a.x2 = x0 + w;
        dsc_neige.radius = h + 1;
        lv_draw_fill(layer, &dsc_neige, &a);

        // Effet « petit déport » : petites retombées arrondies qui chevauchent l'arête supérieure
        if (!rb.est_bord() && h >= 4 && ((c + rb.graine) % 3 == 0)) {
            const int32_t gw = step_w > 14 ? 11 : 7;
            const int32_t gh = h >= 12 ? 5 : (h >= 7 ? 3 : 2);
            lv_area_t drop{px - gw / 2, y_bas - 1, px + gw / 2, y_bas + gh};
            dsc_neige.radius = LV_RADIUS_CIRCLE;
            dsc_neige.opa = LV_OPA_90;
            lv_draw_fill(layer, &dsc_neige, &drop);
            dsc_neige.opa = LV_OPA_COVER;
        }
    }
}

void draw_rebords_boule_cb(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (layer == nullptr) return;
    const lv_area_t& clip = layer->_clip_area;
    for (int r = 0; r < s_boule.nb_rebords; r++) {
        const lv_area_t b = boite_rebord_ecran(s_boule.rebords[r]);
        if (b.x2 < clip.x1 || b.x1 > clip.x2 || b.y2 < clip.y1 || b.y1 > clip.y2) continue;
        dessiner_rebord_boule(layer, s_boule.rebords[r]);
    }
}

lv_area_t boite_copeau_ecran(const FetesCopeau& cp) {
    const int32_t cx = sx(static_cast<int32_t>(cp.x));
    const int32_t cy = sy(static_cast<int32_t>(cp.y));
    const int32_t r = (cp.taille / 2) + 2;
    lv_area_t a{cx - r, cy - r, cx + r, cy + r};
    if (a.x1 < 0) a.x1 = 0;
    if (a.y1 < 0) a.y1 = 0;
    if (a.x2 >= s_w) a.x2 = s_w - 1;
    if (a.y2 >= s_h) a.y2 = s_h - 1;
    return a;
}

void draw_copeaux_boule_cb(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (layer == nullptr) return;
    const lv_area_t& clip = layer->_clip_area;
    const uint32_t col_clair = couleur_neige();
    const uint32_t col_glace = couleur_neige_ombre();

    lv_draw_fill_dsc_t fd;
    lv_draw_fill_dsc_init(&fd);
    fd.radius = LV_RADIUS_CIRCLE;

    for (int i = 0; i < FetesBouleNeige::kMaxCopeaux; i++) {
        const FetesCopeau& cp = s_boule.copeaux[i];
        if (!cp.actif) continue;
        const int32_t cx = sx(static_cast<int32_t>(cp.x));
        const int32_t cy = sy(static_cast<int32_t>(cp.y));
        const int32_t rad = static_cast<int32_t>(cp.taille) / 2;
        if (cx + rad + 2 < clip.x1 || cx - rad - 2 > clip.x2 || cy + rad + 2 < clip.y1 || cy - rad - 2 > clip.y2) {
            continue;
        }
        // Gros copeaux de premier plan : léger halo doux + cœur blanc neige duveteux
        if (cp.plan == 2) {
            fd.color = lv_color_hex(col_glace);
            fd.opa = LV_OPA_40;
            lv_area_t halo{cx - rad - 1, cy - rad - 1, cx + rad + 1, cy + rad + 1};
            lv_draw_fill(layer, &fd, &halo);
        }
        fd.color = lv_color_hex((i % 5 == 0) ? col_glace : col_clair);
        fd.opa = cp.plan == 0 ? LV_OPA_70 : (cp.plan == 1 ? LV_OPA_90 : LV_OPA_COVER);
        lv_area_t a{cx - rad, cy - rad, cx + rad, cy + rad};
        lv_draw_fill(layer, &fd, &a);
    }
}

void construire_boule_neige(lv_obj_t* parent) {
    s_boule.reinitialiser(s_vocal_visible, theme_est_clair());
    s_boule.rng ^= (lv_tick_get() * 2654435761u) ^ 0xA5A55A5Au;
    if (s_boule.rng == 0u) s_boule.rng = 0x51A7C01Au;
    s_boule_active = true;
    for (int i = 0; i < FetesBouleNeige::kMaxCopeaux; i++) s_copeaux_has_prev[i] = false;

    // 1. Rebords neigeux sur tous les cadres et boutons
    s_calque_rebords = creer_zone_dessin(parent, 0, 0, s_w, s_h, draw_rebords_boule_cb);
    // 2. Copeaux / flocons au-dessus pour passer devant les tuiles (effet boule à neige)
    s_calque_copeaux = creer_zone_dessin(parent, 0, 0, s_w, s_h, draw_copeaux_boule_cb);
}

// ─── Timer & boucle d'animation ─────────────────────────────────────────────────────

void maj_etat_timer() {
    if (s_timer == nullptr) return;
    lv_timer_set_period(s_timer, s_boule_active ? 60u : kPeriodeAnimMs);
    const bool animer = s_decor_actif != DecorFete::AUCUN && s_decors_actifs &&
                        (s_nb_part > 0 || s_nb_slots_art > 0 || s_boule_active) &&
                        s_animations == ChoixAnimations::COMPLETES && s_ecran_allume && s_page != nullptr &&
                        lv_screen_active() == s_page && !GameRegistry::any_open() &&
                        ModalRegistry::visible_name() == nullptr;
    if (animer) {
        lv_timer_resume(s_timer);
    } else {
        lv_timer_pause(s_timer);
    }
}

void invalider_congere_etape() {
    if (s_congere_etape == 0) return;
    switch (s_congere_etape) {
        case 1:
            if (s_congere_centre != nullptr) lv_obj_invalidate(s_congere_centre);
            break;
        case 3:
            if (s_congere_bas != nullptr) lv_obj_invalidate(s_congere_bas);
            break;
        case 5:
            if (s_congere_tuiles != nullptr) lv_obj_invalidate(s_congere_tuiles);
            break;
        default:
            break;
    }
    s_congere_etape = (s_congere_etape >= 5) ? 0 : static_cast<uint8_t>(s_congere_etape + 1);
}

void invalider_givre_etape() {
    if (s_givre_etape == 0) return;
    if ((s_givre_etape & 1u) == 1u) {
        const int idx = static_cast<int>((s_givre_etape - 1u) / 2u);
        if (idx == 0 && s_givre_centre_g != nullptr) {
            lv_obj_invalidate(s_givre_centre_g);
        } else if (idx == 1 && s_givre_centre_d != nullptr) {
            lv_obj_invalidate(s_givre_centre_d);
        } else if (idx == 2 && s_givre_horloge_g != nullptr) {
            lv_obj_invalidate(s_givre_horloge_g);
        } else if (idx == 3 && s_givre_horloge_d != nullptr) {
            lv_obj_invalidate(s_givre_horloge_d);
        } else if (idx >= 4 && idx < 4 + kMaxCoinsTuiles && s_givre_tuiles[idx - 4] != nullptr) {
            lv_obj_invalidate(s_givre_tuiles[idx - 4]);
        }
    }
    s_givre_etape = (s_givre_etape >= 27) ? 0 : static_cast<uint8_t>(s_givre_etape + 1);
}

void tick_cb(lv_timer_t*) {
    if (s_decors == nullptr || lv_obj_has_flag(s_decors, LV_OBJ_FLAG_HIDDEN)) {
        maj_etat_timer();
        return;
    }
    if (!s_ecran_allume || s_animations != ChoixAnimations::COMPLETES || lv_screen_active() != s_page ||
        GameRegistry::any_open() || ModalRegistry::visible_name() != nullptr) {
        lv_timer_pause(s_timer);
        return;
    }
    s_tick++;

    uint8_t flocons_cible = 0;
    int8_t vent = 0;
    if (s_boule_active && s_calque_rebords != nullptr && s_calque_copeaux != nullptr) {
        s_boule.avancer();
        // Invalidation échelonnée des rebords modifiés : 2 au repos, 3 en inclinaison/retournement
        const bool en_mouv = (s_boule.dir_x > 0.12f || s_boule.dir_x < -0.12f || s_boule.dir_y < 0.28f ||
                              s_boule.energie_secousse > 0.10f);
        int budget_reb = en_mouv ? 3 : 2;
        for (int r = 0; r < s_boule.nb_rebords && budget_reb > 0; r++) {
            const int idx = (r + static_cast<int>(s_tick)) % s_boule.nb_rebords;
            if (!s_boule.rebords[idx].sale) continue;
            s_boule.rebords[idx].sale = false;
            const lv_area_t box = boite_rebord_ecran(s_boule.rebords[idx]);
            lv_obj_invalidate_area(s_calque_rebords, &box);
            budget_reb--;
        }
        // Invalidation serrée des 48 flocons en 3 vagues (<= 16 flocons/tick, plafond 18
        // rectangles + 3 rebords = <= 21 zones sales << LV_INV_BUF_SIZE=32)
        int inv_restant = 18;
        const uint32_t vague = s_tick % 3u;
        for (int i = 0; i < FetesBouleNeige::kMaxCopeaux && inv_restant > 0; i++) {
            if (static_cast<uint32_t>(i % 3) != vague) continue;
            const FetesCopeau& cp = s_boule.copeaux[i];
            const bool has_cur = cp.actif;
            lv_area_t cur_box = has_cur ? boite_copeau_ecran(cp) : lv_area_t{0, 0, -1, -1};
            if (s_copeaux_has_prev[i] && has_cur) {
                const int32_t ux1 = s_copeaux_prev[i].x1 < cur_box.x1 ? s_copeaux_prev[i].x1 : cur_box.x1;
                const int32_t uy1 = s_copeaux_prev[i].y1 < cur_box.y1 ? s_copeaux_prev[i].y1 : cur_box.y1;
                const int32_t ux2 = s_copeaux_prev[i].x2 > cur_box.x2 ? s_copeaux_prev[i].x2 : cur_box.x2;
                const int32_t uy2 = s_copeaux_prev[i].y2 > cur_box.y2 ? s_copeaux_prev[i].y2 : cur_box.y2;
                if ((ux2 - ux1) <= 56 && (uy2 - uy1) <= 56) {
                    lv_area_t uni{ux1, uy1, ux2, uy2};
                    lv_obj_invalidate_area(s_calque_copeaux, &uni);
                    inv_restant--;
                } else if (inv_restant >= 2) {
                    lv_obj_invalidate_area(s_calque_copeaux, &s_copeaux_prev[i]);
                    lv_obj_invalidate_area(s_calque_copeaux, &cur_box);
                    inv_restant -= 2;
                } else {
                    continue;
                }
            } else if (s_copeaux_has_prev[i]) {
                lv_obj_invalidate_area(s_calque_copeaux, &s_copeaux_prev[i]);
                inv_restant--;
            } else if (has_cur) {
                lv_obj_invalidate_area(s_calque_copeaux, &cur_box);
                inv_restant--;
            }
            s_copeaux_prev[i] = cur_box;
            s_copeaux_has_prev[i] = has_cur;
        }
    } else if (fetes_est_noel(s_decor_actif)) {
        s_cycle_neige.avancer();
        flocons_cible = s_cycle_neige.flocons_actifs(s_params_noel.flocons_min, s_params_noel.flocons_max);
        vent = s_cycle_neige.vent_x();

        const uint8_t pt = s_cycle_neige.palier_tas();
        if (pt != s_palier_tas_rendu && s_congere_etape == 0) {
            s_palier_tas_rendu = pt;
            s_congere_etape = 1;
        }
        const uint8_t pg = s_cycle_neige.palier_givre();
        if (pg != s_palier_givre_rendu && s_givre_etape == 0) {
            s_palier_givre_rendu = pg;
            s_givre_etape = 1;
        }
        invalider_congere_etape();
        invalider_givre_etape();
    }

    // Feu d'artifice pyrotechnique aléatoire :
    // - Régime normal (00..58) : 3..4 slots légers et respirants « de temps en temps »
    // - Dernière minute avant l'heure (:59:00..:59:59 + :00:00..09) : crescendo jusqu'à 8 slots !
    // Toujours alternance pair/impair + invalidation serrée (<= 4 zones/tick).
    if (s_calque_artifice != nullptr && s_nb_slots_art > 0) {
        if ((s_tick & 15u) == 0u) {
            s_niveau_final = lire_niveau_final_horloge();
        }
        const uint8_t n_actifs = fetes_slots_actifs(s_decor_actif, s_niveau_final);
        const uint8_t n_font = fetes_nb_fontaines_sol(s_decor_actif, s_niveau_final);
        for (uint8_t i = 0; i < s_nb_slots_art; i++) {
            if ((s_tick & 1u) != (i & 1u)) continue;
            SlotRenduArtifice& sr = s_slots_art[i];
            const bool slot_ouvert = (i < n_actifs - n_font) || (i >= s_nb_slots_art - n_font);
            if (!slot_ouvert && !sr.etat.est_actif() && !sr.has_prev) continue;

            sr.etat.age++;
            if (sr.etat.age >= sr.etat.duree_totale()) {
                if (slot_ouvert) {
                    fetes_tirer_slot(sr.etat, s_rng_art, sr.etat.dedie_fontaine, s_niveau_final);
                } else {
                    sr.etat.age = static_cast<uint8_t>(sr.etat.duree_totale());
                }
            }
            lv_area_t cur_box;
            const bool has_cur = sr.etat.est_actif() && calculer_boite_slot(sr.etat, cur_box);
            if (sr.has_prev && has_cur) {
                const int32_t ux1 = sr.prev_box.x1 < cur_box.x1 ? sr.prev_box.x1 : cur_box.x1;
                const int32_t uy1 = sr.prev_box.y1 < cur_box.y1 ? sr.prev_box.y1 : cur_box.y1;
                const int32_t ux2 = sr.prev_box.x2 > cur_box.x2 ? sr.prev_box.x2 : cur_box.x2;
                const int32_t uy2 = sr.prev_box.y2 > cur_box.y2 ? sr.prev_box.y2 : cur_box.y2;
                if ((ux2 - ux1) <= 340 && (uy2 - uy1) <= 340) {
                    lv_area_t uni{ux1, uy1, ux2, uy2};
                    lv_obj_invalidate_area(s_calque_artifice, &uni);
                } else {
                    lv_obj_invalidate_area(s_calque_artifice, &sr.prev_box);
                    lv_obj_invalidate_area(s_calque_artifice, &cur_box);
                }
            } else if (sr.has_prev) {
                lv_obj_invalidate_area(s_calque_artifice, &sr.prev_box);
            } else if (has_cur) {
                lv_obj_invalidate_area(s_calque_artifice, &cur_box);
            }
            sr.prev_box = cur_box;
            sr.has_prev = has_cur;
        }
    }

    for (int i = 0; i < s_nb_part; i++) {
        Particule& p = s_part[i];
        if (p.obj == nullptr) continue;
        switch (p.mouv) {
            case MouvParticule::TOMBE: {
                // Alternance pair/impair : garde ~8 FPS et <= 14 zones sales/tick
                if (((s_tick + static_cast<uint32_t>(i)) & 1u) != 0u) break;
                p.cur_y += p.vy;
                if (p.cur_y > s_h) p.cur_y = -12;
                const uint32_t idx_osc = ((s_tick / 2u) + p.phase * 3u) & 63u;
                const int32_t dx = (static_cast<int32_t>(kFetesCos64[idx_osc]) - 128) * p.vx / 128;
                lv_obj_set_pos(p.obj, p.base_x + dx, p.cur_y);
                break;
            }
            case MouvParticule::FLOCON: {
                const bool actif = p.rayon < flocons_cible;
                const bool cache = lv_obj_has_flag(p.obj, LV_OBJ_FLAG_HIDDEN);
                if (cache) {
                    if (actif) {
                        // Réapparition naturelle en haut de l'écran quand la chute reprend
                        p.cur_y = -8 - static_cast<int16_t>((s_tick + p.phase * 7) % 24);
                        p.cur_x = p.base_x;
                        lv_obj_set_pos(p.obj, p.cur_x, p.cur_y);
                        ui_hidden(p.obj, false);
                    }
                    break;
                }
                // Chute fluide à ~15,4 FPS (31..75 px/s selon la profondeur et le vent)
                const int16_t boost_y = (s_cycle_neige.intensite > 175 && p.plan >= 1) ? 1 : 0;
                p.cur_y = static_cast<int16_t>(p.cur_y + p.vy + boost_y);
                if ((s_tick & 1u) == 0u) {
                    p.cur_x = static_cast<int16_t>(p.cur_x + (vent * (p.plan + 1)) / 2);
                }
                if (p.cur_x > s_w + 10) p.cur_x = static_cast<int16_t>(p.cur_x - s_w - 16);
                if (p.cur_y > s_h) {
                    if (!actif) {
                        // Fin de chute douce en accalmie : se cache une fois arrivé en bas
                        ui_hidden(p.obj, true);
                        break;
                    }
                    p.cur_y = -10;
                    p.cur_x = p.base_x;
                }
                const uint32_t idx_osc = ((s_tick / 2u) + p.phase * 3u) & 63u;
                const int32_t osc = (static_cast<int32_t>(kFetesCos64[idx_osc]) - 128) * p.vx / 128;
                lv_obj_set_pos(p.obj, p.cur_x + osc, p.cur_y);
                break;
            }
            case MouvParticule::MONTE: {
                if (((s_tick + static_cast<uint32_t>(i)) & 1u) != 0u) break;
                p.cur_y -= p.vy;
                if (p.cur_y < -14) p.cur_y = static_cast<int16_t>(s_h - sy(20));
                const uint32_t idx_osc = ((s_tick / 2u) + p.phase * 4u) & 63u;
                const int32_t dx = (static_cast<int32_t>(kFetesCos64[idx_osc]) - 128) * p.vx / 128;
                lv_obj_set_pos(p.obj, p.base_x + dx, p.cur_y);
                break;
            }
            case MouvParticule::SCINTILLE: {
                // Tourniquet 1/4 par tick : <= 3 zones sales/tick pour toute une guirlande
                if (((s_tick + static_cast<uint32_t>(i)) & 3u) != 0u) break;
                const uint32_t cycle = ((s_tick / 2u) + p.phase * 2u) % 16u;
                const lv_opa_t opa = cycle < 8 ? static_cast<lv_opa_t>(110 + cycle * 18)
                                               : static_cast<lv_opa_t>(254 - (cycle - 8) * 18);
                lv_obj_set_style_bg_opa(p.obj, opa, LV_PART_MAIN);
                if (p.aux != nullptr) lv_obj_set_style_bg_opa(p.aux, opa, LV_PART_MAIN);
                break;
            }
            case MouvParticule::FLOTTE: {
                if (((s_tick + static_cast<uint32_t>(i)) & 1u) != 0u) break;
                const uint32_t idx_osc = ((s_tick / 2u) + p.phase * 5u) & 63u;
                const int32_t dy = (static_cast<int32_t>(kFetesCos64[idx_osc]) - 128) * p.vy / 128;
                lv_obj_set_y(p.obj, p.base_y + dy);
                if (p.aux != nullptr) lv_obj_set_y(p.aux, p.base_y + dy + sy(32));
                break;
            }
            case MouvParticule::AUCUN:
                break;
        }
    }
}

// ─── Constructeurs de décors ────────────────────────────────────────────────────────

void construire_capsules(lv_obj_t* zone_vocal, bool actif) {
    if (s_capsules == nullptr) return;
    lv_obj_clean(s_capsules);
    if (!actif) {
        ui_hidden(s_capsules, true);
        return;
    }
    auto pill = [&](int32_t x, int32_t y, int32_t w, int32_t h, int32_t r) {
        lv_obj_t* c = creer_forme(s_capsules, sx(x), sy(y), sx(w), sy(h), r, UIColor.GLASS_HI_PAGE, LV_OPA_90);
        lv_obj_set_style_border_width(c, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(c, lv_color_hex(UIColor.GLASS_RIM), LV_PART_MAIN);
        lv_obj_set_style_border_opa(c, LV_OPA_70, LV_PART_MAIN);
    };
    // 1. Micro central dans la colonne vocale (uniquement si zone_vocal visible)
    if (zone_vocal == nullptr || !lv_obj_has_flag(zone_vocal, LV_OBJ_FLAG_HIDDEN)) {
        pill(156, 46, 134, 134, 67);
    }
    // 2. Températures Salon / Serre (carte alignée sur la colonne droite)
    pill(855, 132, 405, 84, 16);
    ui_hidden(s_capsules, false);
}

void construire_coins_noel(lv_obj_t* parent) {
    // 1. Effets glace / houx dans les coins du cadre central (x 20..1260, y 333..417)
    s_givre_centre_g = creer_zone_dessin(parent, sx(20), sy(333), sx(144), sy(84), draw_coin_noel_cb, &kTagCentreG);
    s_givre_centre_d = creer_zone_dessin(parent, sx(1116), sy(333), sx(144), sy(84), draw_coin_noel_cb, &kTagCentreD);

    // 2. Effets houx / thème dans les 2 coins bas de la tuile Horloge + date (x 440..840, y 20..229),
    //    de part et d'autre du jour centré en bas de la tuile.
    s_givre_horloge_g = creer_zone_dessin(parent, sx(442), sy(164), sx(64), sy(64), draw_coin_noel_cb, &kTagHorlogeG);
    s_givre_horloge_d = creer_zone_dessin(parent, sx(774), sy(164), sx(64), sy(64), draw_coin_noel_cb, &kTagHorlogeD);

    // 3. Effets glace / thème dans les 2 coins bas de chacune des 5 tuiles (zones libres
    //    autour de l'onglet température centré : tx+2..tx+54 et tx+176..tx+228, y 654..710).
    for (int t = 0; t < 5; t++) {
        const int32_t tx = 25 + t * 250;
        s_givre_tuiles[t * 2] =
            creer_zone_dessin(parent, sx(tx + 2), sy(654), sx(52), sy(56), draw_coin_noel_cb, &kTagTuileG);
        s_givre_tuiles[t * 2 + 1] =
            creer_zone_dessin(parent, sx(tx + 176), sy(654), sx(52), sy(56), draw_coin_noel_cb, &kTagTuileD);
    }
}

void construire_socle_noel(lv_obj_t* parent) {
    construire_coins_noel(parent);
    // 3. Congères blanches ondulées et cycliques :
    //    - sur le haut du cadre central (y 333, s'élève dans la bande libre 312..333)
    s_congere_centre = creer_zone_dessin(parent, sx(22), sy(312), sx(1236), sy(28), draw_congere_centre_cb);
    //    - sur le haut des 5 tuiles de Noël (y 435, bande unique légère 421..439)
    s_congere_tuiles = creer_zone_dessin(parent, sx(22), sy(421), sx(1236), sy(18), draw_congere_tuiles_cb);
    //    - tout en bas de l'écran (y 695..720, congères plus hautes entre les tuiles)
    s_congere_bas = creer_zone_dessin(parent, 0, sy(695), s_w, s_h - sy(695), draw_congere_bas_cb);
}

void construire_flocons_noel(lv_obj_t* parent, uint8_t nb_max) {
    // 12 couloirs bien répartis sur toute la largeur (<= 24 zones sales/tick < LV_INV_BUF_SIZE)
    static constexpr int16_t kX[12] = {24, 138, 254, 386, 496, 616, 738, 856, 976, 1094, 1188, 1258};
    static constexpr int16_t kY[12] = {28, 210, 96, 360, 148, 490, 62, 290, 420, 174, 540, 260};
    const uint8_t init_actifs = s_cycle_neige.flocons_actifs(s_params_noel.flocons_min, nb_max);
    const uint32_t col_clair = couleur_neige();
    const uint32_t col_reflet = couleur_neige_ombre();

    for (uint8_t i = 0; i < nb_max && i < 12; i++) {
        const uint8_t plan = static_cast<uint8_t>(i % 3);  // 0 = loin, 1 = moyen, 2 = proche
        const int32_t sz = plan == 0 ? 4 : (plan == 1 ? 6 : 8);
        const lv_opa_t opa = plan == 0 ? LV_OPA_60 : (plan == 1 ? LV_OPA_80 : LV_OPA_COVER);
        const uint32_t col = (i % 4 == 0) ? col_reflet : col_clair;
        const int16_t px = static_cast<int16_t>(sx(kX[i]));
        const int16_t py = static_cast<int16_t>(sy(kY[i]));
        lv_obj_t* f = creer_forme(parent, px, py, sz, sz, LV_RADIUS_CIRCLE, col, opa);
        if (i >= init_actifs) ui_hidden(f, true);
        ajouter_particule(f, MouvParticule::FLOCON, px, py, static_cast<int8_t>(5 + plan * 3),
                          static_cast<int8_t>(2 + plan), static_cast<uint8_t>(i * 5), nullptr, i, plan);
    }
}

void construire_guirlande(lv_obj_t* parent, bool chaude) {
    // Fil horizontal fin tout en haut + 12 ampoules scintillantes (hors horloge centrale)
    creer_forme(parent, sx(10), sy(3), sx(1260), 2, 1, UIColor.GLASS_RIM, LV_OPA_60);
    static constexpr int16_t kAmpX[12] = {30, 110, 195, 280, 365, 425, 855, 925, 1005, 1085, 1165, 1245};
    for (int i = 0; i < 12; i++) {
        const uint32_t col =
            chaude ? ((i % 3 == 0) ? UIColor.GOLD : (i % 3 == 1 ? UIColor.EARLY : couleur_neige()))
                   : ((i % 4 == 0) ? UIColor.GOLD
                                   : (i % 4 == 1 ? UIColor.ERROR
                                                 : (i % 4 == 2 ? UIColor.SUCCESS : couleur_neige())));
        lv_obj_t* amp = creer_forme(parent, sx(kAmpX[i]), sy(5 + (i % 2) * 3), 10, 10, 5, col, LV_OPA_COVER);
        ajouter_particule(amp, MouvParticule::SCINTILLE, sx(kAmpX[i]), sy(5 + (i % 2) * 3), 0, 0,
                          static_cast<uint8_t>(i * 2));
    }
}

void construire_coins_cadre(lv_obj_t* parent, bool double_filet) {
    const uint32_t col = UIColor.GOLD;
    auto coin = [&](int32_t x, int32_t y, int32_t dx, int32_t dy) {
        creer_forme(parent, sx(dx > 0 ? x : x - 34), sy(y), sx(34), 3, 0, col, LV_OPA_90);
        creer_forme(parent, sx(x), sy(dy > 0 ? y : y - 34), 3, sy(34), 0, col, LV_OPA_90);
        if (double_filet) {
            const int32_t ix = x + (dx > 0 ? 7 : -7);
            const int32_t iy = y + (dy > 0 ? 7 : -7);
            creer_forme(parent, sx(dx > 0 ? ix : ix - 20), sy(iy), sx(20), 2, 0, col, LV_OPA_70);
            creer_forme(parent, sx(ix), sy(dy > 0 ? iy : iy - 20), 2, sy(20), 0, col, LV_OPA_70);
        }
    };
    coin(8, 8, 1, 1);
    coin(1269, 8, -1, 1);
    coin(8, 709, 1, -1);
    coin(1269, 709, -1, -1);
}

void construire_eclats(lv_obj_t* parent, int nb, uint32_t col1, uint32_t col2) {
    static constexpr int16_t kX[12] = {24, 240, 424, 434, 846, 860, 1050, 1254, 256, 512, 768, 1018};
    static constexpr int16_t kY[12] = {54, 320, 48, 290, 52, 286, 320, 140, 434, 434, 434, 434};
    for (int i = 0; i < nb && i < 12; i++) {
        const uint32_t col = (i % 2 == 0) ? col1 : col2;
        const int32_t px = sx(kX[i]);
        const int32_t py = sy(kY[i]);
        lv_obj_t* h = creer_forme(parent, px - 6, py - 1, 13, 3, 1, col, LV_OPA_COVER);
        lv_obj_t* v = creer_forme(parent, px - 1, py - 6, 3, 13, 1, col, LV_OPA_COVER);
        ajouter_particule(h, MouvParticule::SCINTILLE, px, py, 0, 0, static_cast<uint8_t>(i * 2), v);
    }
}

void construire_anniversaire(lv_obj_t* parent) {
    // 1. Guirlande complète de 18 fanions multicolores tout en haut
    creer_forme(parent, 0, sy(2), s_w, 2, 0, UIColor.GOLD, LV_OPA_80);
    for (int i = 0; i < 18; i++) {
        const int32_t x = sx(14 + i * 70);
        const uint32_t col = couleur_fete(i);
        // Fanion étagé (3 bandes qui s'affinent vers le bas pour former un triangle propre)
        creer_forme(parent, x, sy(4), sx(28), sy(5), 2, col, LV_OPA_COVER);
        creer_forme(parent, x + sx(4), sy(9), sx(20), sy(5), 2, col, LV_OPA_COVER);
        creer_forme(parent, x + sx(9), sy(14), sx(10), sy(4), 2, col, LV_OPA_COVER);
    }
    // 2. 6 ballons colorés flottants (3 flanc gauche, 3 flanc droit) avec reflet + ficelle
    static constexpr int16_t kBX[6] = {12, 412, 16, 848, 1244, 1240};
    static constexpr int16_t kBY[6] = {152, 54, 444, 54, 146, 444};
    for (int i = 0; i < 6; i++) {
        const uint32_t col = couleur_fete(i);
        const int32_t bx = sx(kBX[i]);
        const int32_t by = sy(kBY[i]);
        lv_obj_t* ballon = creer_forme(parent, bx, by, sx(24), sy(30), 14, col, LV_OPA_COVER);
        lv_obj_set_style_border_width(ballon, 2, LV_PART_MAIN);
        lv_obj_set_style_border_color(ballon, lv_color_hex(couleur_neige()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(ballon, LV_OPA_70, LV_PART_MAIN);
        // Petit reflet brillant sur le ballon
        creer_forme(ballon, 5, 6, 5, 7, 3, couleur_neige(), LV_OPA_80);
        // Ficelle sous le ballon
        lv_obj_t* ficelle = creer_forme(parent, bx + sx(11), by + sy(30), 2, sy(24), 1, UIColor.GOLD, LV_OPA_80);
        ajouter_particule(ballon, MouvParticule::FLOTTE, bx, by, 0, static_cast<int8_t>(6 + (i % 2) * 3),
                          static_cast<uint8_t>(i * 3), ficelle);
    }
    // 3. 14 confettis multicolores tombant doucement dans les couloirs libres
    static constexpr int16_t kCX[14] = {130, 260, 398, 434, 520, 760, 846, 980, 1120, 1225, 250, 504, 756, 1008};
    static constexpr int16_t kCY[14] = {30, 120, 210, 300, 420, 425, 160, 80, 240, 340, 520, 600, 550, 640};
    for (int i = 0; i < 14; i++) {
        const uint32_t col = couleur_fete(i + 1);
        const int32_t w = (i % 2 == 0) ? 10 : 7;
        const int32_t h = (i % 2 == 0) ? 6 : 10;
        lv_obj_t* conf = creer_forme(parent, sx(kCX[i]), sy(kCY[i]), w, h, 2, col, LV_OPA_COVER);
        ajouter_particule(conf, MouvParticule::TOMBE, sx(kCX[i]), sy(kCY[i]), static_cast<int8_t>(6 + (i % 3) * 3),
                          static_cast<int8_t>(3 + (i % 3)), static_cast<uint8_t>(i * 2));
    }
    // 4. 4 étoiles scintillantes encadrant l'horloge
    static constexpr int16_t kSX[4] = {448, 824, 448, 824};
    static constexpr int16_t kSY[4] = {28, 28, 208, 208};
    for (int i = 0; i < 4; i++) {
        const int32_t px = sx(kSX[i]);
        const int32_t py = sy(kSY[i]);
        lv_obj_t* h = creer_forme(parent, px - 6, py - 1, 13, 3, 1, UIColor.GOLD, LV_OPA_COVER);
        lv_obj_t* v = creer_forme(parent, px - 1, py - 6, 3, 13, 1, UIColor.GOLD, LV_OPA_COVER);
        ajouter_particule(h, MouvParticule::SCINTILLE, px, py, 0, 0, static_cast<uint8_t>(i * 4), v);
    }
}

void construire_decors(DecorFete decor) {
    if (s_decors == nullptr) return;
    lv_obj_clean(s_decors);
    reinitialiser_refs_noel();
    s_nb_part = 0;
    s_tick = 0;
    s_congere_etape = 0;
    s_givre_etape = 0;
    s_params_noel = fetes_params_noel(decor);
    if (fetes_est_noel(decor)) {
        s_cycle_neige.reinitialiser();
        s_palier_tas_rendu = s_cycle_neige.palier_tas();
        s_palier_givre_rendu = s_cycle_neige.palier_givre();
    }
    if (decor == DecorFete::AUCUN || !s_decors_actifs) {
        ui_hidden(s_decors, true);
        return;
    }
    switch (decor) {
        case DecorFete::SAINT_NICOLAS:
            // Boule à neige interactive (IMU) : neige sur tous les cadres et boutons,
            // accumulation progressive sans reset + glissement à l'inclinaison + secousse.
            construire_coins_noel(s_decors);
            construire_guirlande(s_decors, false);
            construire_boule_neige(s_decors);
            break;
        case DecorFete::SUCRE_ORGE: {
            construire_socle_noel(s_decors);
            // Ruban sucre d'orge alterné rouge/blanc en haut
            for (int i = 0; i < 24; i++) {
                const uint32_t col = (i % 2 == 0) ? UIColor.ERROR : couleur_neige();
                creer_forme(s_decors, sx(8 + i * 53), sy(3), sx(40), sy(7), 3, col, LV_OPA_COVER);
            }
            construire_eclats(s_decors, 6, UIColor.ACCENT, couleur_neige());
            construire_flocons_noel(s_decors, s_params_noel.flocons_max);
            break;
        }
        case DecorFete::CHALET:
            construire_socle_noel(s_decors);
            construire_guirlande(s_decors, true);
            // 6 braises dorées qui montent doucement + neige cyclique dehors
            for (int i = 0; i < 6; i++) {
                static constexpr int16_t kEX[6] = {16, 260, 424, 760, 1040, 1258};
                static constexpr int16_t kEY[6] = {640, 520, 440, 600, 660, 540};
                lv_obj_t* b = creer_forme(s_decors, sx(kEX[i]), sy(kEY[i]), 6, 6, 3,
                                          (i % 2 == 0) ? UIColor.GOLD : UIColor.EARLY, LV_OPA_90);
                ajouter_particule(b, MouvParticule::MONTE, sx(kEX[i]), sy(kEY[i]), 4, static_cast<int8_t>(2 + (i % 2)),
                                  static_cast<uint8_t>(i * 3));
            }
            construire_flocons_noel(s_decors, s_params_noel.flocons_max);
            break;
        case DecorFete::GIVRE:
            construire_socle_noel(s_decors);
            construire_flocons_noel(s_decors, s_params_noel.flocons_max);
            break;
        case DecorFete::VICTORIEN:
            construire_socle_noel(s_decors);
            construire_coins_cadre(s_decors, true);
            construire_eclats(s_decors, 6, UIColor.GOLD, UIColor.GLASS_RIM);
            construire_flocons_noel(s_decors, s_params_noel.flocons_max);
            break;
        case DecorFete::CHAMPAGNE: {
            static constexpr int16_t kBX[12] = {16, 48, 250, 418, 434, 505, 760, 846, 862, 1012, 1244, 1262};
            static constexpr int16_t kBY[12] = {650, 480, 590, 320, 190, 670, 540, 290, 140, 610, 520, 340};
            for (int i = 0; i < 12; i++) {
                const int32_t d = 6 + (i % 3) * 3;
                lv_obj_t* b = creer_forme(s_decors, sx(kBX[i]), sy(kBY[i]), d, d, d / 2, UIColor.GOLD, LV_OPA_20);
                lv_obj_set_style_border_width(b, 2, LV_PART_MAIN);
                lv_obj_set_style_border_color(b, lv_color_hex((i % 3 == 0) ? UIColor.TEXT_PRIMARY : UIColor.GOLD),
                                              LV_PART_MAIN);
                lv_obj_set_style_border_opa(b, LV_OPA_90, LV_PART_MAIN);
                ajouter_particule(b, MouvParticule::MONTE, sx(kBX[i]), sy(kBY[i]), 3, static_cast<int8_t>(2 + (i % 3)),
                                  static_cast<uint8_t>(i * 3));
            }
            construire_gerbes_artifice(s_decors, decor);
            break;
        }
        case DecorFete::ART_DECO:
            construire_coins_cadre(s_decors, true);
            // Rayons géométriques Gatsby encadrant l'horloge
            creer_forme(s_decors, sx(420), sy(116), sx(16), 3, 0, UIColor.GOLD, LV_OPA_90);
            creer_forme(s_decors, sx(844), sy(116), sx(16), 3, 0, UIColor.GOLD, LV_OPA_90);
            construire_eclats(s_decors, 8, UIColor.GOLD, UIColor.ACCENT);
            construire_gerbes_artifice(s_decors, decor);
            break;
        case DecorFete::ARTIFICE:
            // Bouquet pyrotechnique complet (5 fusées du sol + 2 fontaines au sol aléatoires)
            construire_gerbes_artifice(s_decors, decor);
            break;
        case DecorFete::MIROIR:
            construire_eclats(s_decors, 10, UIColor.TEXT_PRIMARY, UIColor.ACCENT);
            construire_gerbes_artifice(s_decors, decor);
            break;
        case DecorFete::CUVEE_ROSEE: {
            static constexpr int16_t kRX[12] = {18, 125, 255, 418, 434, 515, 765, 846, 862, 1015, 1150, 1254};
            static constexpr int16_t kRY[12] = {45, 160, 520, 80, 270, 460, 580, 120, 310, 490, 210, 390};
            for (int i = 0; i < 12; i++) {
                const uint32_t col =
                    (i % 3 == 0) ? UIColor.GOLD : ((i % 3 == 1) ? UIColor.WARM_PINK : UIColor.ACCENT);
                lv_obj_t* c = creer_forme(s_decors, sx(kRX[i]), sy(kRY[i]), 10, 5, 2, col, LV_OPA_90);
                ajouter_particule(c, MouvParticule::TOMBE, sx(kRX[i]), sy(kRY[i]), static_cast<int8_t>(5 + (i % 3) * 2),
                                  static_cast<int8_t>(2 + (i % 2)), static_cast<uint8_t>(i * 3));
            }
            construire_gerbes_artifice(s_decors, decor);
            break;
        }
        case DecorFete::ANNIVERSAIRE:
            construire_anniversaire(s_decors);
            construire_gerbes_artifice(s_decors, decor);
            break;
        case DecorFete::AUCUN:
            break;
    }
    ui_hidden(s_decors, false);
}

}  // namespace

void fetes_appliquer(lv_obj_t* page_main, lv_obj_t* ancre_popups, lv_obj_t* zone_vocal, bool decors_actifs) {
    if (page_main == nullptr) return;
    s_page = page_main;
    s_decors_actifs = decors_actifs;
    const int32_t w = lv_obj_get_width(page_main);
    const int32_t h = lv_obj_get_height(page_main);
    if (w > 0 && h > 0) {
        s_w = w;
        s_h = h;
    }
    if (s_capsules == nullptr) {
        s_capsules = creer_calque(page_main);
        lv_obj_move_background(s_capsules);
    }
    if (s_decors == nullptr) {
        s_decors = creer_calque(page_main);
        if (ancre_popups != nullptr && lv_obj_get_parent(ancre_popups) == page_main) {
            lv_obj_move_to_index(s_decors, lv_obj_get_index(ancre_popups));
        }
    }
    if (s_timer == nullptr) {
        s_timer = lv_timer_create(tick_cb, kPeriodeAnimMs, nullptr);
        lv_timer_pause(s_timer);
    }

    const bool clair = theme_est_clair();
    s_vocal_visible = (zone_vocal == nullptr || !lv_obj_has_flag(zone_vocal, LV_OBJ_FLAG_HIDDEN));
    const bool besoin_capsules = clair && fetes_contraste_faible(UIColor.TEXT_SOFT, UIColor.BG);
    construire_capsules(zone_vocal, besoin_capsules);

    s_decor_actif = fetes_decor_du_theme(theme_index_actif());
    construire_decors(s_decor_actif);
    maj_etat_timer();
    ESP_LOGD("tab5.fetes", "Decor=%d capsules=%d anim=%d boule=%d", static_cast<int>(s_decor_actif),
             besoin_capsules ? 1 : 0, s_nb_part, s_boule_active ? 1 : 0);
}

void fetes_etat_ecran(ChoixAnimations animations, bool ecran_allume) {
    s_animations = animations;
    s_ecran_allume = ecran_allume;
    maj_etat_timer();
}

void fetes_imu_echantillon(float ax, float ay, float az) {
    if (!s_boule_active || !s_ecran_allume || !s_decors_actifs) return;
    if (s_animations != ChoixAnimations::COMPLETES || GameRegistry::any_open() ||
        ModalRegistry::visible_name() != nullptr) {
        return;
    }
    s_boule.recevoir_imu(ax, ay, az);
}

bool fetes_besoin_imu() {
    return s_boule_active && s_decors_actifs && s_ecran_allume && s_animations == ChoixAnimations::COMPLETES &&
           s_page != nullptr && lv_screen_active() == s_page && !GameRegistry::any_open() &&
           ModalRegistry::visible_name() == nullptr;
}
