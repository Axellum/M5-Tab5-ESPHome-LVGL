// [AI-CONTEXT] Remplace Tab5/ecran/tab5_internal.h pour le test hôte du lecteur de musique
// (tools/test_lecteur.cpp), copié sous ce nom à la compilation : ce que tab5_lecteur.cpp appelle, sans LVGL ni ESPHome. Les
// en-têtes purs (tab5_parse.h, tab5_tokens.h…) et tab5_lecteur.h restent les vrais.
// @ai_instruction tab5_lecteur.cpp appelle une fonction de plus : l'ajouter ici, au plus
//       simple. Une règle à vérifier ne se recopie pas ici : elle se teste sur le vrai code.
#pragma once
#include "esphome.h"
#include "tab5_champs.h"
#include "tab5_geometrie.h"
#include "tab5_i18n.h"
#include "tab5_lecteur.h"
#include "tab5_parse.h"
#include "tab5_tokens.h"
#include <cstring>
#include <string>

// ─── LVGL ───
constexpr int LV_PART_MAIN = 0;
constexpr int LV_ANIM_OFF = 0;
constexpr int LV_STYLE_RADIUS = 0;
constexpr int LV_IMAGE_ALIGN_COVER = 0;
inline bool lv_obj_is_hidden(const lv_obj_t* o) { return o->masque; }
inline lv_obj_t* lv_obj_get_parent(lv_obj_t* o) { return o->parent; }
inline int32_t lv_obj_get_style_width(lv_obj_t*, int) { return 400; }
inline int32_t lv_obj_get_style_height(lv_obj_t*, int) { return 200; }
inline int32_t lv_obj_get_style_radius(lv_obj_t*, int) { return 24; }
inline int32_t lv_obj_get_style_border_width(lv_obj_t*, int) { return 2; }
inline const lv_font_t* lv_obj_get_style_text_font(lv_obj_t*, int) { return nullptr; }
inline int32_t lv_font_get_line_height(const lv_font_t*) { return 26; }
inline void lv_obj_set_width(lv_obj_t*, int32_t) {}
inline void lv_obj_set_height(lv_obj_t*, int32_t) {}
inline void lv_obj_set_clickable(lv_obj_t*, bool) {}
inline int32_t lv_slider_get_value(const lv_obj_t* o) { return o->valeur; }
inline void lv_slider_set_value(lv_obj_t* o, int32_t v, int) { o->valeur = v; }
inline int32_t lv_bar_get_value(const lv_obj_t* o) { return o->valeur; }
inline void lv_bar_set_value(lv_obj_t* o, int32_t v, int) { o->valeur = v; }
inline void lv_image_cache_drop(const void*) {}
inline void lv_image_set_inner_align(lv_obj_t*, int) {}
inline void lv_image_set_src(lv_obj_t* o, const lv_image_dsc_t* d) { o->src = d; }

// ─── tab5_internal.h, tab5_anim.h, tab5_text.cpp ───
inline void ui_text(lv_obj_t* o, const char* t) {
    if (o != nullptr) o->texte = t;
}
inline void ui_text_color(lv_obj_t*, uint32_t) {}
inline void ui_style_num(lv_obj_t*, int, int32_t) {}
inline void ui_hidden(lv_obj_t* o, bool h) {
    if (o != nullptr) o->masque = h;
}
inline void ui_x(lv_obj_t*, int32_t) {}
inline void ui_y(lv_obj_t*, int32_t) {}
inline int32_t ui_largeur_texte(lv_obj_t*, const char* t) { return static_cast<int32_t>(12 * std::strlen(t)); }
inline bool ui_appui_glisse() { return false; }
inline void highlight_button_border(lv_obj_t* o, bool actif, uint32_t, int32_t = 2) {
    if (o != nullptr) o->valeur = actif ? 1 : 0;
}
inline void popup_voile_carte(lv_obj_t*, lv_obj_t*) {}
inline void texte_ha_copier(char* dst, size_t cap, const char* src, size_t n) {
    if (n > cap - 1) n = cap - 1;
    if (n > 0) std::memcpy(dst, src, n);
    dst[n] = '\0';
}
inline void texte_ha_coupe(lv_obj_t* o, const char* t, int32_t, const char* = nullptr) { ui_text(o, t); }
inline void payload_refuse(const char*, const char*, size_t) {}
inline bool payload_trop_long(const char*, size_t) { return false; }

// ─── Les autres modules ───
inline bool g_test_ha_injoignable = false;
inline bool ha_injoignable() { return g_test_ha_injoignable; }
inline void nabu_masquer(bool) {}
inline void zone_gauche_appliquer() {}
inline bool interface_grande() { return false; }  // l'accueil classique (ADR-0090)
constexpr int32_t kLecteurAppFinX = kLecteurCarteL - 100;
inline void musique_ouvrir() {}
inline bool musique_page_lecture() { return true; }
inline void musique_playlists_revoir() {}
inline int32_t musique_onglets_peindre() { return kLecteurAppFinX; }
inline int32_t musique_entete_reserve() { return 0; }
inline void musique_entete_peindre(lv_obj_t*) {}
inline void musique_lecture_peindre(bool) {}
bool lecteur_zone_disponible();  // tab5_lecteur.cpp
