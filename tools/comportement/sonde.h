/**
 * [AI-CONTEXT]
 * @file tools/comportement/sonde.h
 * @role Essai du comportement SEULEMENT (tools/comportement/tablette.yaml), jamais dans le
 *       firmware : ce que verrait quelqu'un devant l'écran, écrit au journal de la tablette
 *       virtuelle. Un objet visible par ligne : sa boîte, ses couleurs, son texte. L'essai y
 *       cherche un bouton par ce qu'il montre, plutôt qu'à des coordonnées écrites en dur.
 * @architecture_constraint Un popup ouvert est lu seul : il couvre l'accueil. Les commandes de
 *       la dalle (tab5_dalle.cpp) parlent au vrai écran : remplacées ici par rien.
 */
#pragma once
#include "esphome.h"
#include "tab5_geometrie.h"

#include <algorithm>
#include <string>

inline float& essai_retro() {
    static float niveau = 0.0f;
    return niveau;
}

template <typename Ecran>
void dalle_eteindre(Ecran*) {}
template <typename Ecran>
bool dalle_reveiller(Ecran*) { return false; }
template <typename Ecran>
void dalle_rallumer(Ecran*) {}
inline bool dalle_noire_pendant_ota() { return false; }

inline uint32_t essai_rgb(lv_color_t c) { return lv_color_to_u32(c) & 0xFFFFFF; }

inline void essai_objet(lv_obj_t* o, lv_area_t zone, int& n) {
    if (o == nullptr || lv_obj_is_hidden(o) || lv_obj_get_style_opa(o, LV_PART_MAIN) == LV_OPA_TRANSP) return;
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    const lv_area_t vu = {std::max(zone.x1, a.x1), std::max(zone.y1, a.y1),
                          std::min(zone.x2, a.x2), std::min(zone.y2, a.y2)};
    const bool visible = vu.x1 <= vu.x2 && vu.y1 <= vu.y2;
    if (visible) {
        std::string texte;
        if (lv_obj_check_type(o, &lv_label_class)) texte = lv_label_get_text(o);
        std::replace(texte.begin(), texte.end(), '\n', ' ');
        ESP_LOGI("essai", "OBJET %d %d %d %d %06x %06x %d %.200s", (int) a.x1, (int) a.y1, (int) a.x2, (int) a.y2,
                 (unsigned) essai_rgb(lv_obj_get_style_text_color(o, LV_PART_MAIN)),
                 (unsigned) essai_rgb(lv_obj_get_style_bg_color(o, LV_PART_MAIN)),
                 (int) lv_obj_get_style_bg_opa(o, LV_PART_MAIN), texte.c_str());
        n++;
    }
    if (!lv_obj_is_overflow_visible(o)) {
        if (!visible) return;
        zone = vu;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) essai_objet(lv_obj_get_child(o, (int32_t) i), zone, n);
}

// `popup` : la fenêtre ouverte, nullptr sur l'accueil.
inline int essai_lire(lv_obj_t* popup) {
    lv_obj_update_layout(lv_screen_active());
    const lv_area_t ecran = {0, 0, kEcranL - 1, kEcranH - 1};
    int n = 0;
    essai_objet(popup != nullptr ? popup : lv_screen_active(), ecran, n);
    if (popup == nullptr) essai_objet(lv_layer_top(), ecran, n);
    return n;
}
