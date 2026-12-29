// [AI-CONTEXT] « esphome.h » du test hôte du lecteur de musique (tools/test_lecteur.cpp) :
// une horloge que le test avance lui-même, et des widgets réduits à ce que tab5_lecteur.cpp
// y écrit et y relit. Rien ici ne dessine : le vrai rendu est celui de tab5-rendu-host.yaml.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

inline uint32_t g_test_millis = 1000;
namespace esphome {
inline uint32_t millis() { return g_test_millis; }
inline uint32_t fnv1a_hash(const char* s) {
    uint32_t h = 2166136261u;
    for (; *s != '\0'; s++) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
    return h;
}
}  // namespace esphome

#define ESP_LOGE(tag, ...) ((void) (tag))
#define ESP_LOGW(tag, ...) ((void) (tag))
#define ESP_LOGI(tag, ...) ((void) (tag))
#define ESP_LOGD(tag, ...) ((void) (tag))

struct lv_font_t {};
struct lv_image_header_t {
    uint32_t w = 0, h = 0;
};
struct lv_image_dsc_t {
    lv_image_header_t header;
    const uint8_t* data = nullptr;
};
struct lv_obj_t {
    lv_obj_t* parent = nullptr;
    bool masque = false;
    std::string texte;
    int32_t valeur = 0;
    const lv_image_dsc_t* src = nullptr;
};
