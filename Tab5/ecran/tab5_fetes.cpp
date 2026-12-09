/**
 * [AI-CONTEXT]
 * @file tab5_fetes.cpp
 * @role Décors LVGL animés des 11 thèmes festifs (5 Noël, 5 Nouvel An, 1 Anniversaire)
 *       et capsules de contraste automatiques pour les textes hors cartes sur fond de jour
 *       vif/saturé (Saint-Nicolas rouge, Chalet pain d'épices, Conte victorien vert houx,
 *       Art Déco bleu paon).
 * @architecture_constraint
 *   - Zéro couleur en dur (règle 8 de check_tab5_code_rules.py) : chaque ornement lit
 *     UIColor.* afin de s'adapter automatiquement au mode Jour et au mode Nuit.
 *   - Zéro fuite mémoire : deux conteneurs uniques (s_capsules à l'arrière-plan et s_decors
 *     juste sous reglables_liste, donc sous tous les popups), nettoyés par lv_obj_clean()
 *     au changement de thème, cachés sur les 21 thèmes classiques.
 *   - Coût CPU minimal : un seul timer LVGL (120 ms), mis en pause hors thème festif, si
 *     les décors sont coupés, si les animations ne sont pas « Complètes », si l'écran est
 *     éteint, si un jeu tourne ou si un popup est ouvert.
 *   - Coordonnées proportionnelles à la taille réelle de page_main (fonctionne sur Tab5
 *     1280×720 comme sur Waveshare 7B 1024×600).
 */
#include "tab5_internal.h"
#include "tab5_fetes_logique.h"
#include "tab5_registry.h"

#include <cmath>

namespace {

constexpr int kMaxParticules = 24;
constexpr uint32_t kPeriodeAnimMs = 120;

enum class MouvParticule : uint8_t {
    AUCUN = 0,
    TOMBE,       // neige / confettis descendants avec léger balancement
    MONTE,       // bulles de champagne / braises montantes
    SCINTILLE,   // ampoules de guirlande / étoiles / diamants (opacité)
    FLOTTE,      // ballons d'anniversaire (oscillation verticale lente + ficelle)
    GERBE,       // feux d'artifice (expansion radiale + scintillement)
};

struct Particule {
    lv_obj_t* obj = nullptr;
    lv_obj_t* aux = nullptr;   // ficelle de ballon ou barre croisée d'éclat
    MouvParticule mouv = MouvParticule::AUCUN;
    int16_t base_x = 0;
    int16_t base_y = 0;
    int16_t cur_y = 0;
    int8_t vx = 0;
    int8_t vy = 0;
    uint8_t phase = 0;
    uint8_t rayon = 0;
};

lv_obj_t* s_page = nullptr;
lv_obj_t* s_capsules = nullptr;
lv_obj_t* s_decors = nullptr;
lv_timer_t* s_timer = nullptr;

Particule s_part[kMaxParticules];
int s_nb_part = 0;
uint32_t s_tick = 0;

DecorFete s_decor_actif = DecorFete::AUCUN;
bool s_decors_actifs = true;
ChoixAnimations s_animations = ChoixAnimations::COMPLETES;
bool s_ecran_allume = true;
int32_t s_w = 1280;
int32_t s_h = 720;

inline int32_t sx(int32_t x1280) { return (x1280 * s_w) / 1280; }
inline int32_t sy(int32_t y720) { return (y720 * s_h) / 720; }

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

lv_obj_t* creer_forme(lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h,
                      int32_t radius, uint32_t couleur, lv_opa_t opa = LV_OPA_COVER) {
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

void ajouter_particule(lv_obj_t* obj, MouvParticule mouv, int16_t x, int16_t y,
                       int8_t vx, int8_t vy, uint8_t phase, lv_obj_t* aux = nullptr, uint8_t rayon = 0) {
    if (s_nb_part >= kMaxParticules) return;
    Particule& p = s_part[s_nb_part++];
    p.obj = obj;
    p.aux = aux;
    p.mouv = mouv;
    p.base_x = x;
    p.base_y = y;
    p.cur_y = y;
    p.vx = vx;
    p.vy = vy;
    p.phase = phase;
    p.rayon = rayon;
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

void maj_etat_timer() {
    if (s_timer == nullptr) return;
    const bool animer = s_decor_actif != DecorFete::AUCUN && s_decors_actifs && s_nb_part > 0 && s_animations == ChoixAnimations::COMPLETES && s_ecran_allume && s_page != nullptr && lv_screen_active() == s_page && !GameRegistry::any_open() && ModalRegistry::visible_name() == nullptr;
    if (animer) {
        lv_timer_resume(s_timer);
    } else {
        lv_timer_pause(s_timer);
    }
}

void tick_cb(lv_timer_t*) {
    if (s_decors == nullptr || lv_obj_has_flag(s_decors, LV_OBJ_FLAG_HIDDEN)) {
        maj_etat_timer();
        return;
    }
    if (!s_ecran_allume || s_animations != ChoixAnimations::COMPLETES || lv_screen_active() != s_page || GameRegistry::any_open() || ModalRegistry::visible_name() != nullptr) {
        lv_timer_pause(s_timer);
        return;
    }
    s_tick++;
    for (int i = 0; i < s_nb_part; i++) {
        Particule& p = s_part[i];
        if (p.obj == nullptr) continue;
        switch (p.mouv) {
            case MouvParticule::TOMBE: {
                p.cur_y += p.vy;
                if (p.cur_y > s_h) p.cur_y = -12;
                const float angle = static_cast<float>(s_tick + p.phase * 3) * 0.16f;
                const int32_t dx = static_cast<int32_t>(std::sin(angle) * static_cast<float>(p.vx));
                lv_obj_set_pos(p.obj, p.base_x + dx, p.cur_y);
                break;
            }
            case MouvParticule::MONTE: {
                p.cur_y -= p.vy;
                if (p.cur_y < -14) p.cur_y = static_cast<int16_t>(s_h - sy(20));
                const float angle = static_cast<float>(s_tick + p.phase * 4) * 0.18f;
                const int32_t dx = static_cast<int32_t>(std::sin(angle) * static_cast<float>(p.vx));
                lv_obj_set_pos(p.obj, p.base_x + dx, p.cur_y);
                break;
            }
            case MouvParticule::SCINTILLE: {
                const uint32_t cycle = (s_tick + p.phase * 2) % 16;
                const lv_opa_t opa = cycle < 8 ? static_cast<lv_opa_t>(110 + cycle * 18)
                                               : static_cast<lv_opa_t>(254 - (cycle - 8) * 18);
                lv_obj_set_style_bg_opa(p.obj, opa, LV_PART_MAIN);
                if (p.aux != nullptr) lv_obj_set_style_bg_opa(p.aux, opa, LV_PART_MAIN);
                break;
            }
            case MouvParticule::FLOTTE: {
                const float angle = static_cast<float>(s_tick + p.phase * 5) * 0.14f;
                const int32_t dy = static_cast<int32_t>(std::sin(angle) * static_cast<float>(p.vy));
                lv_obj_set_y(p.obj, p.base_y + dy);
                if (p.aux != nullptr) lv_obj_set_y(p.aux, p.base_y + dy + sy(32));
                break;
            }
            case MouvParticule::GERBE: {
                const uint32_t etape = (s_tick + p.phase * 3) % 18;
                const float frac = static_cast<float>(etape) / 17.0f;
                const float rad = static_cast<float>(p.vx) * 0.1745329f;  // pas de 10 deg
                const int32_t r = static_cast<int32_t>(static_cast<float>(p.rayon) * (0.25f + 0.75f * frac));
                const int32_t nx = p.base_x + static_cast<int32_t>(std::cos(rad) * static_cast<float>(r));
                const int32_t ny = p.base_y + static_cast<int32_t>(std::sin(rad) * static_cast<float>(r));
                lv_obj_set_pos(p.obj, nx, ny);
                const lv_opa_t opa = etape < 12 ? LV_OPA_COVER : static_cast<lv_opa_t>(255 - (etape - 12) * 38);
                lv_obj_set_style_bg_opa(p.obj, opa, LV_PART_MAIN);
                break;
            }
            case MouvParticule::AUCUN:
                break;
        }
    }
}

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
    // 1. Bandeau d'icônes d'état en haut à gauche
    pill(4, 2, 218, 34, 12);
    // 2. Micro central dans la colonne vocale (uniquement si zone_vocal visible)
    if (zone_vocal == nullptr || !lv_obj_has_flag(zone_vocal, LV_OBJ_FLAG_HIDDEN)) {
        pill(156, 46, 134, 134, 67);
    }
    // 3. Températures Salon / Serre hors carte (colonne droite)
    pill(855, 132, 405, 84, 16);
    // 4. Rangée plantes / capteurs sous l'horloge
    pill(440, 238, 401, 74, 16);
    // 5. Points de pagination au-dessus des tuiles météo
    pill(540, 416, 200, 14, 7);
    ui_hidden(s_capsules, false);
}

void construire_chapeaux_neige(lv_obj_t* parent) {
    // Fines touches de neige posées sur le bord supérieur des 5 cartes météo (y=495)
    static constexpr int16_t kCartesX[5] = {28, 278, 528, 778, 1028};
    for (int i = 0; i < 5; i++) {
        creer_forme(parent, sx(kCartesX[i]), sy(492), sx(214), sy(7), 4, UIColor.TEXT_PRIMARY, LV_OPA_90);
    }
}

void construire_guirlande(lv_obj_t* parent, bool chaude) {
    // Fil horizontal fin tout en haut + 12 ampoules scintillantes (hors horloge centrale)
    creer_forme(parent, sx(10), sy(3), sx(1260), 2, 1, UIColor.GLASS_RIM, LV_OPA_60);
    static constexpr int16_t kAmpX[12] = {30, 110, 195, 280, 365, 425, 855, 925, 1005, 1085, 1165, 1245};
    for (int i = 0; i < 12; i++) {
        const uint32_t col = chaude
                                 ? ((i % 3 == 0) ? UIColor.GOLD : (i % 3 == 1 ? UIColor.EARLY : UIColor.TEXT_PRIMARY))
                                 : ((i % 4 == 0) ? UIColor.GOLD : (i % 4 == 1 ? UIColor.ERROR : (i % 4 == 2 ? UIColor.SUCCESS : UIColor.TEXT_PRIMARY)));
        lv_obj_t* amp = creer_forme(parent, sx(kAmpX[i]), sy(5 + (i % 2) * 3), 10, 10, 5, col, LV_OPA_COVER);
        ajouter_particule(amp, MouvParticule::SCINTILLE, sx(kAmpX[i]), sy(5 + (i % 2) * 3), 0, 0,
                          static_cast<uint8_t>(i * 2));
    }
}

void construire_flocons(lv_obj_t* parent, int nb) {
    // Couloirs dégagés : marges gauche/droite, entre colonnes et bas
    static constexpr int16_t kX[14] = {14, 145, 315, 418, 434, 845, 862, 1015, 1140, 1262, 252, 505, 758, 1008};
    static constexpr int16_t kY[14] = {40, 180, 90, 260, 140, 60, 220, 110, 300, 170, 460, 540, 490, 610};
    for (int i = 0; i < nb && i < 14; i++) {
        const int32_t sz = (i % 3 == 0) ? 9 : ((i % 3 == 1) ? 7 : 5);
        const uint32_t col = (i % 4 == 0) ? UIColor.INFO : UIColor.TEXT_PRIMARY;
        lv_obj_t* f = creer_forme(parent, sx(kX[i]), sy(kY[i]), sz, sz, sz / 2, col, LV_OPA_90);
        ajouter_particule(f, MouvParticule::TOMBE, sx(kX[i]), sy(kY[i]),
                          static_cast<int8_t>(5 + (i % 4) * 2), static_cast<int8_t>(2 + (i % 3)),
                          static_cast<uint8_t>(i * 3));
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
        lv_obj_set_style_border_color(ballon, lv_color_hex(UIColor.TEXT_PRIMARY), LV_PART_MAIN);
        lv_obj_set_style_border_opa(ballon, LV_OPA_70, LV_PART_MAIN);
        // Petit reflet brillant sur le ballon
        creer_forme(ballon, 5, 6, 5, 7, 3, UIColor.TEXT_PRIMARY, LV_OPA_80);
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
        ajouter_particule(conf, MouvParticule::TOMBE, sx(kCX[i]), sy(kCY[i]),
                          static_cast<int8_t>(6 + (i % 3) * 3), static_cast<int8_t>(3 + (i % 3)),
                          static_cast<uint8_t>(i * 2));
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
    s_nb_part = 0;
    s_tick = 0;
    if (decor == DecorFete::AUCUN || !s_decors_actifs) {
        ui_hidden(s_decors, true);
        return;
    }
    switch (decor) {
        case DecorFete::SAINT_NICOLAS:
            construire_guirlande(s_decors, false);
            construire_flocons(s_decors, 10);
            construire_chapeaux_neige(s_decors);
            break;
        case DecorFete::SUCRE_ORGE: {
            // Ruban sucre d'orge alterné rouge/blanc en haut
            for (int i = 0; i < 24; i++) {
                const uint32_t col = (i % 2 == 0) ? UIColor.ERROR : UIColor.TEXT_PRIMARY;
                creer_forme(s_decors, sx(8 + i * 53), sy(3), sx(40), sy(7), 3, col, LV_OPA_COVER);
            }
            construire_eclats(s_decors, 10, UIColor.ACCENT, UIColor.TEXT_PRIMARY);
            break;
        }
        case DecorFete::CHALET:
            construire_guirlande(s_decors, true);
            // Braises dorées qui montent doucement
            for (int i = 0; i < 8; i++) {
                static constexpr int16_t kEX[8] = {16, 260, 424, 520, 760, 854, 1040, 1258};
                static constexpr int16_t kEY[8] = {640, 520, 440, 680, 600, 480, 660, 540};
                lv_obj_t* b = creer_forme(s_decors, sx(kEX[i]), sy(kEY[i]), 6, 6, 3,
                                          (i % 2 == 0) ? UIColor.GOLD : UIColor.EARLY, LV_OPA_90);
                ajouter_particule(b, MouvParticule::MONTE, sx(kEX[i]), sy(kEY[i]),
                                  4, static_cast<int8_t>(2 + (i % 2)), static_cast<uint8_t>(i * 3));
            }
            break;
        case DecorFete::GIVRE:
            construire_flocons(s_decors, 14);
            construire_chapeaux_neige(s_decors);
            break;
        case DecorFete::VICTORIEN:
            construire_coins_cadre(s_decors, true);
            construire_eclats(s_decors, 8, UIColor.GOLD, UIColor.GLASS_RIM);
            break;
        case DecorFete::CHAMPAGNE: {
            static constexpr int16_t kBX[14] = {16, 48, 250, 418, 434, 505, 760, 846, 862, 1012, 1244, 1262, 145, 1140};
            static constexpr int16_t kBY[14] = {650, 480, 590, 320, 190, 670, 540, 290, 140, 610, 520, 340, 410, 660};
            for (int i = 0; i < 14; i++) {
                const int32_t d = 6 + (i % 3) * 3;
                lv_obj_t* b = creer_forme(s_decors, sx(kBX[i]), sy(kBY[i]), d, d, d / 2, UIColor.GOLD, LV_OPA_20);
                lv_obj_set_style_border_width(b, 2, LV_PART_MAIN);
                lv_obj_set_style_border_color(b, lv_color_hex((i % 3 == 0) ? UIColor.TEXT_PRIMARY : UIColor.GOLD),
                                              LV_PART_MAIN);
                lv_obj_set_style_border_opa(b, LV_OPA_90, LV_PART_MAIN);
                ajouter_particule(b, MouvParticule::MONTE, sx(kBX[i]), sy(kBY[i]),
                                  3, static_cast<int8_t>(2 + (i % 3)), static_cast<uint8_t>(i * 3));
            }
            break;
        }
        case DecorFete::ART_DECO:
            construire_coins_cadre(s_decors, true);
            // Rayons géométriques Gatsby encadrant l'horloge
            creer_forme(s_decors, sx(420), sy(116), sx(16), 3, 0, UIColor.GOLD, LV_OPA_90);
            creer_forme(s_decors, sx(844), sy(116), sx(16), 3, 0, UIColor.GOLD, LV_OPA_90);
            construire_eclats(s_decors, 8, UIColor.GOLD, UIColor.ACCENT);
            break;
        case DecorFete::ARTIFICE: {
            // 4 gerbes de feu d'artifice (6 rayons chacune = 24 particules)
            static constexpr int16_t kFX[4] = {96, 414, 864, 1236};
            static constexpr int16_t kFY[4] = {68, 56, 286, 154};
            for (int b = 0; b < 4; b++) {
                const uint32_t col = couleur_fete(b);
                const int32_t cx = sx(kFX[b]);
                const int32_t cy = sy(kFY[b]);
                for (int r = 0; r < 6; r++) {
                    lv_obj_t* sp = creer_forme(s_decors, cx, cy, 6, 6, 3, col, LV_OPA_COVER);
                    ajouter_particule(sp, MouvParticule::GERBE, static_cast<int16_t>(cx), static_cast<int16_t>(cy),
                                      static_cast<int8_t>(r * 6), 0, static_cast<uint8_t>(b * 5), nullptr, 30);
                }
            }
            break;
        }
        case DecorFete::MIROIR:
            construire_eclats(s_decors, 12, UIColor.TEXT_PRIMARY, UIColor.ACCENT);
            break;
        case DecorFete::CUVEE_ROSEE: {
            static constexpr int16_t kRX[14] = {18, 125, 255, 418, 434, 515, 765, 846, 862, 1015, 1150, 1254, 340, 940};
            static constexpr int16_t kRY[14] = {45, 160, 520, 80, 270, 460, 580, 120, 310, 490, 210, 390, 620, 660};
            for (int i = 0; i < 14; i++) {
                const uint32_t col = (i % 3 == 0) ? UIColor.GOLD
                                                  : ((i % 3 == 1) ? UIColor.WARM_PINK : UIColor.ACCENT);
                lv_obj_t* c = creer_forme(s_decors, sx(kRX[i]), sy(kRY[i]), 10, 5, 2, col, LV_OPA_90);
                ajouter_particule(c, MouvParticule::TOMBE, sx(kRX[i]), sy(kRY[i]),
                                  static_cast<int8_t>(5 + (i % 3) * 2), static_cast<int8_t>(2 + (i % 2)),
                                  static_cast<uint8_t>(i * 3));
            }
            break;
        }
        case DecorFete::ANNIVERSAIRE:
            construire_anniversaire(s_decors);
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
    const bool besoin_capsules = clair && fetes_contraste_faible(UIColor.TEXT_SOFT, UIColor.BG);
    construire_capsules(zone_vocal, besoin_capsules);

    s_decor_actif = fetes_decor_du_theme(theme_index_actif());
    construire_decors(s_decor_actif);
    maj_etat_timer();
    ESP_LOGD("tab5.fetes", "Decor=%d capsules=%d anim=%d",
             static_cast<int>(s_decor_actif), besoin_capsules ? 1 : 0, s_nb_part);
}

void fetes_etat_ecran(ChoixAnimations animations, bool ecran_allume) {
    s_animations = animations;
    s_ecran_allume = ecran_allume;
    maj_etat_timer();
}
