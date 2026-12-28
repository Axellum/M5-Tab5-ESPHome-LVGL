/**
 * Branche essai/mesure-accueil (27/12/2026) : JAMAIS MERGÉE.
 * Temps de dessin de l'accueil sur la tablette virtuelle (plateforme host).
 *   - mesure_plein() : l'écran entier invalidé puis redessiné N fois, temps processeur (µs) ;
 *   - mesure_zero() / mesure_fenetre() : pendant une fenêtre, pixels redessinés, images et
 *     temps processeur passé à dessiner.
 */
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <malloc.h>
#include <vector>
#include "lvgl.h"
#if __has_include("tab5_interface.h")
#include "tab5_interface.h"
#define MESURE_INTERFACES 1
#endif

namespace mesure {
inline double cpu_us() {
    timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}
struct Fenetre {
    double px = 0, us = 0, t0 = 0;
    int images = 0;
};
inline Fenetre& f() {
    static Fenetre x;
    return x;
}
inline void debut(lv_event_t*) { f().t0 = cpu_us(); }
inline void fin(lv_event_t*) {
    f().us += cpu_us() - f().t0;
    f().images++;
}
inline void envoi(lv_event_t* e) {
    const auto* a = static_cast<const lv_area_t*>(lv_event_get_param(e));
    if (a != nullptr) f().px += static_cast<double>(lv_area_get_size(a));
}
inline void brancher() {
    static bool fait = false;
    if (fait) return;
    fait = true;
    lv_display_t* d = lv_display_get_default();
    lv_display_add_event_cb(d, debut, LV_EVENT_RENDER_START, nullptr);
    lv_display_add_event_cb(d, fin, LV_EVENT_RENDER_READY, nullptr);
    lv_display_add_event_cb(d, envoi, LV_EVENT_FLUSH_START, nullptr);
}
inline void zero() {
    brancher();
    f() = Fenetre();
}
inline void fenetre(const char* nom) {
    std::printf("[mesure] fenetre %s images %d px %.0f us %.0f\n", nom, f().images, f().px, f().us);
    std::fflush(stdout);
}
inline void plein(const char* nom, int n = 80) {
    lv_display_t* d = lv_display_get_default();
    std::vector<double> v;
    for (int i = 0; i < n + 5; i++) {
        lv_obj_invalidate(lv_screen_active());
        const double t = cpu_us();
        lv_refr_now(d);
        if (i >= 5) v.push_back(cpu_us() - t);
    }
    std::sort(v.begin(), v.end());
    std::printf("[mesure] plein %s min %.0f mediane %.0f max %.0f\n", nom, v.front(), v[v.size() / 2], v.back());
    std::fflush(stdout);
}
inline double mediane(int n) {
    lv_display_t* d = lv_display_get_default();
    std::vector<double> v;
    for (int i = 0; i < n + 3; i++) {
        lv_obj_invalidate(lv_screen_active());
        const double t = cpu_us();
        lv_refr_now(d);
        if (i >= 3) v.push_back(cpu_us() - t);
    }
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}
// Ce que coûte une modification : écran entier avant, puis après, six fois en alternance.
template <class Faire, class Defaire>
inline void ecart(const char* nom, Faire faire, Defaire defaire) {
    std::vector<double> e, a;
    for (int k = 0; k < 6; k++) {
        const double avec = mediane(40);
        faire();
        const double sans = mediane(40);
        defaire();
        a.push_back(avec);
        e.push_back(avec - sans);
    }
    std::sort(e.begin(), e.end());
    std::sort(a.begin(), a.end());
    std::printf("[mesure] cout %s avec %.0f gain %.0f de %.0f a %.0f\n", nom, (a[2] + a[3]) / 2, (e[2] + e[3]) / 2,
                e.front(), e.back());
    std::fflush(stdout);
}
// Octets demandés et pas rendus, tout le programme.
inline void memoire(const char* nom) {
    lv_refr_now(lv_display_get_default());
    std::printf("[mesure] memoire %s %zu\n", nom, static_cast<size_t>(mallinfo2().uordblks));
    std::fflush(stdout);
}
#ifdef MESURE_INTERFACES
// Un aller et retour, `n` fois : temps processeur du changement (sans le dessin), puis de l'image d'après.
template <class Decors>
inline void bascule(const char* nom, int de, int vers, Decors decors, int n = 40) {
    std::vector<double> va, ia;
    for (int k = 0; k < n; k++) {
        double t = cpu_us();
        if (interface_choisir(vers)) decors();
        lv_obj_update_layout(lv_screen_active());
        va.push_back(cpu_us() - t);
        t = cpu_us();
        lv_refr_now(lv_display_get_default());
        ia.push_back(cpu_us() - t);
        if (interface_choisir(de)) decors();
        lv_refr_now(lv_display_get_default());
    }
    std::sort(va.begin(), va.end());
    std::sort(ia.begin(), ia.end());
    std::printf("[mesure] bascule %s changement %.0f max %.0f image %.0f max %.0f\n", nom, va[n / 2], va.back(), ia[n / 2], ia.back());
    std::fflush(stdout);
}
// Un objet masqué à la fois : la grande carte (parent 0), la courbe (parent 1), eux-mêmes (i -1).
// Renvoie vite : six objets par appel, la connexion ne doit pas tomber.
inline void cout(const char* nom, int quel, int debut) {
    lv_obj_t* const p = quel == 0 ? g_interface_ui.panneau : g_interface_ui.widget[IW_COURBE];
    if (p == nullptr) return;
    char b[96];
    if (debut < 0) {
        if (lv_obj_is_hidden(p)) return;
        std::snprintf(b, sizeof(b), "%s/%s", nom, quel == 0 ? "carte" : "courbe-entiere");
        ecart(b, [&] { lv_obj_set_hidden(p, true); }, [&] { lv_obj_set_hidden(p, false); });
        return;
    }
    const int n = static_cast<int>(lv_obj_get_child_count(p));
    for (int i = debut; i < n && i < debut + 6; i++) {
        lv_obj_t* const o = lv_obj_get_child(p, i);
        if (lv_obj_is_hidden(o)) continue;
        std::snprintf(b, sizeof(b), "%s/%s/%d/%s/%ldx%ld", nom, quel == 0 ? "carte" : "courbe", i,
                      lv_obj_check_type(o, &lv_image_class)   ? "image"
                      : lv_obj_check_type(o, &lv_line_class)  ? "ligne"
                      : lv_obj_check_type(o, &lv_label_class) ? "texte"
                                                              : "objet",
                      static_cast<long>(lv_obj_get_width(o)), static_cast<long>(lv_obj_get_height(o)));
        ecart(b, [&] { lv_obj_set_hidden(o, true); }, [&] { lv_obj_set_hidden(o, false); });
    }
}
// La courbe avec un point sur deux, sur trois.
inline void points(const char* nom) {
    lv_obj_t* const p = g_interface_ui.widget[IW_COURBE];
    if (p == nullptr) return;
    for (int i = 0; i < static_cast<int>(lv_obj_get_child_count(p)); i++) {
        lv_obj_t* const o = lv_obj_get_child(p, i);
        if (!lv_obj_check_type(o, &lv_line_class) || lv_obj_is_hidden(o)) continue;
        const lv_point_precise_t* const tous = lv_line_get_points(o);
        const uint32_t n = lv_line_get_point_count(o);
        for (uint32_t pas : {2u, 3u}) {
            std::vector<lv_point_precise_t> v;
            for (uint32_t k = 0; k < n; k += pas) v.push_back(tous[k]);
            if ((n - 1) % pas != 0) v.push_back(tous[n - 1]);
            char b[96];
            std::snprintf(b, sizeof(b), "%s/points-%u-au-lieu-de-%u", nom, static_cast<unsigned>(v.size()), static_cast<unsigned>(n));
            ecart(b, [&] { lv_line_set_points(o, v.data(), v.size()); }, [&] { lv_line_set_points(o, tous, n); });
        }
        return;
    }
}
#else
inline void cout(const char*, int, int) {}
inline void points(const char*) {}
#endif
}  // namespace mesure
