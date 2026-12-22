/**
 * [AI-CONTEXT]
 * @file Tab5/rendu/rendu_doigt.h
 * @role Rendu hors tablette SEULEMENT (tab5-rendu-host.yaml) : un doigt virtuel.
 *       Un périphérique d'entrée LVGL de type pointeur, posé et levé par les actions
 *       rendu_toucher / rendu_glisser (Tab5/rendu/bouchons.yaml), que
 *       tools/rendu/capturer.py appelle pour ouvrir chaque écran comme on le ferait
 *       sur la dalle : mêmes gestionnaires (on_click, on_long_press, gestes), même
 *       recherche du widget touché par LVGL. Jamais dans le firmware de la tablette
 *       (tests/test_rendu_host.py).
 *
 * @architecture_constraint Coordonnées LOGIQUES, celles des captures PNG (paysage
 *       1280×720, portrait 720×1280 pour Neon Apron) : ESPHome donne à LVGL la
 *       résolution déjà tournée et ne tourne que les points de SON écran tactile
 *       (LVTouchListener) ; ce pointeur-ci n'en a pas besoin.
 *
 * [AI-WARNING] Doigt LEVÉ : le point rendu à LVGL est ramené dans la résolution
 *       courante. Neon Apron passe l'écran en portrait (720 de large) juste après
 *       l'appui sur sa carte du sélecteur, en x = 797 : sans ce recadrage, LVGL
 *       écrivait « indev_pointer_proc: X is 797 which is greater than hor. res » à
 *       chaque lecture (~33 ms) tant qu'aucun autre appui ne venait (568 lignes par
 *       langue dans le journal du rendu, 17/10/2026). Même principe que
 *       recadrer_dernier_point() du flipper pour l'écran tactile de la tablette : levé,
 *       le point ne déclenche rien. Doigt POSÉ, le point reste tel quel : une étape de
 *       tools/rendu/ecrans.py hors de l'écran garde son avertissement.
 *
 * [AI-WARNING] Un appui n'est jamais perdu : LVGL lit le doigt toutes les ~33 ms, et quand
 *       un dessin dure (sanitizers, 22/12/2026), le doigt pouvait être posé PUIS levé entre
 *       deux lectures : l'écran ne s'ouvrait pas. Le point de départ et le dernier point
 *       sont donc toujours lus, doigt posé, avant que le doigt compte comme levé.
 */
#pragma once
#include "esphome.h"

struct RenduDoigt {
    lv_indev_t* indev = nullptr;
    bool appuye = false;
    bool depart_lu = true;  // LVGL a lu le point où le doigt s'est posé
    bool fin_lue = true;    // … et le dernier point demandé
    int32_t depart_x = 0;
    int32_t depart_y = 0;
    int32_t x = 0;
    int32_t y = 0;
};

inline RenduDoigt& rendu_doigt() {
    static RenduDoigt d;
    return d;
}

// Lu par LVGL à chaque période de son minuteur d'entrée (~33 ms). Doigt levé : point
// recadré dans la résolution courante (voir [AI-WARNING]).
inline void rendu_doigt_lire(lv_indev_t* indev, lv_indev_data_t* data) {
    RenduDoigt& d = rendu_doigt();
    if (!d.depart_lu) {
        d.depart_lu = true;
        d.fin_lue = d.x == d.depart_x && d.y == d.depart_y;
        data->point.x = d.depart_x;
        data->point.y = d.depart_y;
        data->state = LV_INDEV_STATE_PRESSED;
        return;
    }
    const bool pose = d.appuye || !d.fin_lue;
    d.fin_lue = true;
    data->point.x = d.x;
    data->point.y = d.y;
    data->state = pose ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    if (!pose) {
        lv_display_t* disp = lv_indev_get_display(indev);
        data->point.x = LV_CLAMP(0, d.x, lv_display_get_horizontal_resolution(disp) - 1);
        data->point.y = LV_CLAMP(0, d.y, lv_display_get_vertical_resolution(disp) - 1);
    }
}

// Pose (ou déplace) le doigt. Le pointeur est créé au premier appui : LVGL est prêt
// depuis longtemps quand la première action arrive par l'API.
inline void rendu_doigt_poser(int32_t x, int32_t y) {
    RenduDoigt& d = rendu_doigt();
    if (d.indev == nullptr) {
        d.indev = lv_indev_create();
        lv_indev_set_type(d.indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(d.indev, rendu_doigt_lire);
    }
    if (!d.appuye) {
        d.depart_x = x;
        d.depart_y = y;
        d.depart_lu = false;
    }
    d.x = x;
    d.y = y;
    d.fin_lue = false;
    d.appuye = true;
}

inline void rendu_doigt_lever() { rendu_doigt().appuye = false; }
