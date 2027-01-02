/**
 * [AI-CONTEXT]
 * @file tab5_pages.cpp
 * @role Popup à pages (ADR-0046, 09/10/2026, demande d'Axel) : LA brique commune des popups
 *       qui ont plusieurs pages — Réglages (quatre pages), Lumières et Volets (une page par
 *       pièce, tab5_tuiles_popups.cpp), Réveil (cinq pages, alarm_render.cpp)
 *       — et, plus tard, le carrousel des clims :
 *         - le glissement gauche / droite qui change de page (gauche = la suivante, droite
 *           = la précédente, en boucle : reglages_page_voisine, tab5_core.cpp) ;
 *         - les noms des pages (pages_onglet.yaml), toujours en bas de la fenêtre, centrés
 *           dans leur piste (pages_piste.yaml) : chacun à la largeur de son texte, celui de
 *           la page affichée rempli d'accent (choix_peindre, la même recette que l'option
 *           active d'un réglage). Moins de deux pages : ni onglets, ni piste, ni glissement.
 *       Le popup garde sa page et dit comment la compter, la lire et l'afficher
 *       (PagesPopup, tab5_internal.h) : rien n'est gardé ici.
 * @architecture_constraint Changement de page INSTANTANÉ (préférence d'Axel, AGENTS.md) :
 *       rien ne glisse ni ne fond, la page est repeinte. Couleurs par la palette active
 *       (UIColor.X) et les styles de rôle du YAML, jamais une couleur écrite ici.
 *       « Plein écran » (31/12/2026, choix d'Axel) : une seule place pour les onglets et un
 *       seul dessin du choix, dans toutes les fenêtres. Trop de noms pour la largeur : les
 *       plus longs seuls raccourcissent, avec « … ».
 * @ai_warning [AI-WARNING] Le geste s'arrête au popup : LV_OBJ_FLAG_GESTURE_BUBBLE retiré
 *       (pages_brancher). Sans ça, LVGL le remonte jusqu'à page_main, dont le on_gesture
 *       change les prévisions ou la pièce derrière le popup (handle_swipe_gesture,
 *       tab5_central.cpp). Un geste parti d'un curseur, d'un arc ou d'un rouleau
 *       (luminosité, volume, arc d'une lampe, rouleaux du réveil) est son réglage, pas une page : LVGL émet aussi LV_EVENT_GESTURE
 *       pendant qu'on le glisse. pages_brancher peut être rappelé (script de pose relancé) :
 *       son rappel est retiré avant d'être ajouté, sinon un glissement sautait autant de
 *       pages (vu sur le carrousel des clims dans le rendu du 09/10/2026).
 */
#include "tab5_internal.h"
#include "tab5_registry.h"
#include "tab5_geometrie.h"
#include "lvgl.h"

#include <algorithm>

namespace {

// Onglets (pages_onglet.yaml) dans leur piste (pages_piste.yaml) : 5 px autour d'eux, 4 px
// entre deux ; de l'air de chaque côté du nom, moins quand il faut le couper.
constexpr int32_t kPisteMarge = 5;
constexpr int32_t kVueMarge = 4;   // boutons de vue d'un graphique (vue_btn.yaml, vue_piste.yaml)
constexpr int32_t kOngletEcart = 4;
constexpr int32_t kOngletAir = acc_x(28);
constexpr int32_t kOngletAirMin = 8;
constexpr int kOngletsMax = 10;  // dix pièces au plus (ADR-0066)

// LV_EVENT_GESTURE du popup (pages_brancher). LVGL l'émet pendant l'appui, dès que le
// doigt a parcouru gesture_min_distance (lv_indev.c, indev_gesture), comme pour les
// prévisions. lv_indev_wait_release() : le lever du doigt qui suit ne déclenche rien (ni
// le bouton où le geste est parti, ni un appui long) — le « tap au bout d'un glissement
// ignoré » des autres popups, pour tout le popup.
void geste_rappel(lv_event_t* e) {
    const PagesPopup* p = static_cast<const PagesPopup*>(lv_event_get_user_data(e));
    lv_indev_t* const indev = lv_indev_active();
    if (p == nullptr || indev == nullptr || p->nombre == nullptr || p->courante == nullptr || p->afficher == nullptr)
        return;
    const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT) return;
    // Un curseur, un arc ou un rouleau glissé de côté : c'est son réglage, pas une page. Un
    // rouleau (lv_roller, réveil, 09/10/2026) se glisse de haut en bas, mais un doigt en
    // biais y donne aussi un geste gauche / droite.
    for (lv_obj_t* o = lv_indev_get_active_obj(); o != nullptr && o != p->popup; o = lv_obj_get_parent(o)) {
        if (lv_obj_check_type(o, &lv_slider_class) || lv_obj_check_type(o, &lv_arc_class)) return;
        // Une confirmation ouverte dans le popup : son bouton garde son appui, la page reste.
        if (ModalRegistry::est_fenetre(o)) return;
#if LV_USE_ROLLER
        if (lv_obj_check_type(o, &lv_roller_class)) return;
#endif
    }
    const int n = p->nombre();
    if (n < 2) return;
    lv_indev_wait_release(indev);
    p->afficher(reglages_page_voisine(p->courante(), n, dir == LV_DIR_LEFT));
}

// L'ombre des cartes posées en bas d'une page déborde d'elle, dans l'air au-dessus des onglets :
// LVGL la coupe au bord du conteneur, sauf dans sa marge de dessin, 0 quand il est transparent.
void marge_des_ombres(lv_event_t* e) { lv_event_set_ext_draw_size(e, kPageAirBas); }

// Chaque page posée dans `parent`, ou dans un calque de toute la fenêtre (reglages_camera.yaml).
void pages_ombrer(lv_obj_t* parent, bool calque = false) {
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t* const page = lv_obj_get_child(parent, static_cast<int32_t>(i));
        const int32_t h = lv_obj_get_style_height(page, LV_PART_MAIN);
        if (h == LV_PCT(100) && !calque) pages_ombrer(page, true);
        if (h != kPageH) continue;
        lv_obj_set_overflow_visible(page, true);
        lv_obj_remove_event_cb(page, marge_des_ombres);
        lv_obj_add_event_cb(page, marge_des_ombres, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
        lv_obj_refresh_ext_draw_size(page);
    }
}

}  // namespace

void pages_brancher(PagesPopup* p) {
    if (p == nullptr || p->popup == nullptr) return;
    // Geste gauche / droite : arrêté au popup ([AI-WARNING] de l'en-tête), traité ici.
    lv_obj_set_gesture_bubble(p->popup, false);
    for (uint32_t i = 0; i < lv_obj_get_child_count(p->popup); i++)
        pages_ombrer(lv_obj_get_child(p->popup, static_cast<int32_t>(i)));
    lv_obj_remove_event_cb_with_user_data(p->popup, geste_rappel, p);
    lv_obj_add_event_cb(p->popup, geste_rappel, LV_EVENT_GESTURE, p);
}

// L'option choisie remplie d'accent, son texte dans la couleur prévue pour lui ; les autres
// exactement au style du bouton (verre du thème, ou à plat dans une piste) : les propriétés
// locales sont retirées. Le texte est le premier enfant du bouton.
void choix_fond(lv_obj_t* b, bool on) {
    if (on) {
        ui_style_couleur(b, LV_STYLE_BG_COLOR, UIColor.ACCENT);
        ui_style_num(b, LV_STYLE_BG_GRAD_DIR, LV_GRAD_DIR_NONE);
        ui_style_num(b, LV_STYLE_BG_OPA, LV_OPA_COVER);
        ui_style_num(b, LV_STYLE_BORDER_OPA, LV_OPA_TRANSP);
        return;
    }
    for (lv_style_prop_t p : {LV_STYLE_BG_COLOR, LV_STYLE_BG_GRAD_DIR, LV_STYLE_BG_OPA, LV_STYLE_BORDER_OPA})
        lv_obj_remove_local_style_prop(b, p, LV_PART_MAIN);
}

void choix_peindre(lv_obj_t* const* boutons, int n, int actif) {
    for (int i = 0; i < n; i++) {
        lv_obj_t* const b = boutons[i];
        if (b == nullptr) continue;
        const bool on = (i == actif);
        choix_fond(b, on);
        ui_text_color(lv_obj_get_child(b, 0), on ? UIColor.TEXT_ON_ACCENT : UIColor.TEXT_SOFT);
    }
}

void piste_arrondir(lv_obj_t* piste, lv_obj_t* choix) {
    if (piste == nullptr || choix == nullptr) return;
    const int32_t r = lv_obj_get_style_radius(choix, LV_PART_MAIN);
    ui_style_num(piste, LV_STYLE_RADIUS, r > 0 ? r + kPisteMarge : 0);
}

void vues_peindre(lv_obj_t* const* boutons, int n, int actif) {
    if (n < 1 || boutons[0] == nullptr || boutons[n - 1] == nullptr) return;
    lv_obj_t* const piste = lv_obj_get_child(lv_obj_get_parent(boutons[0]), lv_obj_get_index(boutons[0]) - 1);
    // Boutons comptés depuis le bord droit de la carte (x négatifs), du premier au dernier.
    const int32_t droite = lv_obj_get_style_x(boutons[n - 1], LV_PART_MAIN);
    const int32_t gauche = lv_obj_get_style_x(boutons[0], LV_PART_MAIN) - lv_obj_get_style_width(boutons[0], LV_PART_MAIN);
    ui_x(piste, droite + kVueMarge);
    ui_style_num(piste, LV_STYLE_WIDTH, droite - gauche + 2 * kVueMarge);
    piste_arrondir(piste, boutons[0]);
    choix_peindre(boutons, n, actif);
}

void pages_onglets(lv_obj_t* const* onglets, int max, const char* const* noms, int n, int courante,
                   const char* const* suffixes) {
    if (max < 1 || onglets[0] == nullptr) return;
    n = n < 2 ? 0 : std::min({n, max, kOngletsMax});
    // La piste est posée juste avant le premier onglet (pages_piste.yaml).
    lv_obj_t* const piste = lv_obj_get_child(lv_obj_get_parent(onglets[0]), lv_obj_get_index(onglets[0]) - 1);
    ui_hidden(piste, n == 0);
    piste_arrondir(piste, onglets[0]);
    for (int i = 0; i < max; i++) ui_hidden(onglets[i], i >= n);
    if (n == 0) return;
    // Sans `noms` : ceux du YAML (Réglages, Météo, Réveil), traduits au démarrage.
    const auto nom = [&](int i) {
        lv_obj_t* const l = lv_obj_get_child(onglets[i], 0);
        return noms != nullptr && noms[i] != nullptr ? noms[i] : lv_label_get_text(l);
    };
    int32_t largeur[kOngletsMax] = {};
    int32_t plafond = 0;
    for (int i = 0; i < n; i++) {
        lv_obj_t* const l = lv_obj_get_child(onglets[i], 0);
        largeur[i] = ui_largeur_texte(l, nom(i)) + 2 * kOngletAir;
        if (suffixes != nullptr && suffixes[i] != nullptr) largeur[i] += ui_largeur_texte(l, suffixes[i]);
        plafond = std::max(plafond, largeur[i]);
    }
    // Trop larges : le plafond baisse jusqu'à ce que tout tienne dans le corps.
    const int32_t place = kCorpsW - 2 * kPisteMarge - (n - 1) * kOngletEcart;
    const auto somme = [&] {
        int32_t s = 0;
        for (int i = 0; i < n; i++) s += std::min(largeur[i], plafond);
        return s;
    };
    while (somme() > place) plafond--;
    const int32_t total = somme() + 2 * kPisteMarge + (n - 1) * kOngletEcart;
    if (piste != nullptr) lv_obj_set_width(piste, total);  // LVGL compare lui-même (lv_obj_pos.c)
    int32_t x = (kCarteL - total) / 2 + kPisteMarge;
    for (int i = 0; i < n; i++) {
        lv_obj_t* const b = onglets[i];
        const int32_t w = std::min(largeur[i], plafond);
        ui_x(b, x);
        lv_obj_set_width(b, w);
        if (noms != nullptr)
            texte_ha_coupe(lv_obj_get_child(b, 0), nom(i), w - 2 * kOngletAirMin,
                           suffixes != nullptr ? suffixes[i] : nullptr);
        x += w + kOngletEcart;
    }
    choix_peindre(onglets, n, courante);
}
