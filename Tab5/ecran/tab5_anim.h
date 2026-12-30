/**
 * [AI-CONTEXT]
 * @file tab5_anim.h
 * @role Animations et activité (tab5_anim.cpp) : inactivité et retour à l'accueil, tape de
 *       l'IMU (tab5_registry.cpp), popups, horloge à rouleau, appui des boutons verre.
 * @architecture_constraint Sorti de tab5_custom.h le 08/10/2026, lignes recopiées telles
 *       quelles : tab5_custom.h l'inclut, les lambdas YAML et les unités `tab5_*.cpp` n'ont
 *       rien à changer. Une fonction déclarée ici a un appelant hors de son fichier (règle 12
 *       de tools/check_tab5_code_rules.py, qui lit tab5_custom.h et ses en-têtes).
 * @ai_instruction Une déclaration nouvelle de ce module va ici ; un module nouveau = un
 *       en-tête de plus, inclus par tab5_custom.h et listé sous `includes:` des deux
 *       configurations racine (tab5-ha-hmi.yaml, tab5-rendu-host.yaml).
 */
#pragma once
#include "esphome.h"
#include "tab5_economie.h"  // ChoixAnimations

// UIAnim (durées/amplitudes d'animation) et UIIdle (retour à l'accueil par
// inactivité) : voir tab5_tokens.h.

// Millisecondes écoulées depuis la dernière activité (appui tactile ou
// ui_mark_activity()).
uint32_t ui_idle_ms();

// Remet le compteur d'inactivité à zéro sans qu'il y ait eu de toucher.
// À appeler sur toute activité « invisible » qui doit garder l'écran en place
// (événements du pipeline vocal, ouverture programmée d'un popup).
void ui_mark_activity();

// Un doigt est-il posé, tel que LVGL l'a lu en dernier ? Faux seulement une fois le levé lu,
// donc après l'`on_release` de la dalle (touchscreen, tab5-hardware.yaml), qui rallume un
// écran éteint : tab5_ecran_eteindre (tab5-ha-controls.yaml) l'attend.
bool ui_doigt_pose();

// Un doigt posé en ce moment ne fera rien en se levant. Deux appels : avant `lvgl.pause`
// (on_turn_off de `backlight`), sans quoi un doigt posé pendant le fondu et levé écran éteint
// restait « pressé » pour LVGL et cliquait ce qu'il y a dessous au rallumage ; et dans
// l'`on_release` de la dalle, pour un doigt posé et levé pendant le fondu.
void ui_doigt_ignorer();

// Retour automatique à l'accueil, un tick (interval 1 s de tab5-scripts.yaml ;
// 08/10/2026, audit YML-7). Ferme ce qui doit l'être (sous-fenêtres, popups) et dit au
// YAML ce qu'il lui reste à faire avec ses id() : QUITTER_ARCADE (revenir à page_main),
// POPUPS_FERMES (oublier l'état du popup Assistant), PREVISIONS (remettre la page
// principale des prévisions). Dans tab5_anim.cpp.
enum class RetourAuto : uint8_t { RIEN, QUITTER_ARCADE, POPUPS_FERMES, PREVISIONS };
RetourAuto retour_auto_tick(bool sur_page_arcade);

// IMU hors jeux (tab5-imu.yaml ; 08/10/2026, audit YML-7 : avant, deux `static` de
// lambda), dans tab5_registry.cpp. imu_tape_franche : (ax, ay, az) est une tape franche
// (> 2,5 g) au moins 500 ms après la dernière retenue (tap-to-wake). imu_cadence_a_changer :
// cadence de lecture voulue — 33 ms pour un jeu `imu_fast`, 100 ms pour un autre jeu ou
// pour écouter la tape (ecoute_tape : écran éteint et tap-to-wake activé), 0 sinon (plus
// de lecture) — ou -1 si elle n'a pas changé depuis l'appel précédent.
bool imu_tape_franche(float ax, float ay, float az, uint32_t maintenant_ms);
int32_t imu_cadence_a_changer(bool ecoute_tape);

// Ouverture d'un popup : affichage instantané (pas de fondu) ET passage au
// premier plan de son parent — ne pas le refaire après l'appel.
void animate_popup_open(lv_obj_t* card);

// Fermeture d'un popup : masquage instantané (LV_OBJ_FLAG_HIDDEN).
void animate_popup_close(lv_obj_t* card);

// Popup à voile translucide (Musique, ADR-0050 : le tableau de bord se devine autour de
// sa carte ; détail du jour, voile à 60 % sur le calendrier) : tant qu'il est ouvert, une
// zone à redessiner qui chevauche sa carte opaque est coupée entre la part que la carte
// couvre, que LVGL dessine à partir de la carte, et le reste, dessiné comme avant (ce que le
// voile laisse voir, le voile, le bord de la carte). Même image au pixel près, sans
// redessiner ce que la carte cache. À appeler avant chaque ouverture : seul le premier appel
// par popup compte (deux popups au plus). Pas pour un popup à voile opaque : LVGL y part
// déjà du voile, et la coupe y coûte plus qu'elle ne gagne (mesuré, tab5_anim.cpp).
void popup_voile_carte(lv_obj_t* popup, lv_obj_t* carte);

// Zone sensible plus grande que le dessin (28/12/2026) : ce qu'elle ajoute de chaque côté, en
// px (0 à 255). LVGL ne cherche un objet que dans son parent : la zone s'y arrête d'elle-même.
struct ZoneTactile {
    uint8_t gauche, haut, droite, bas;
};
// Donne sa zone à un bouton ; le dessin ne bouge pas. Rappelable.
void zone_tactile(lv_obj_t* obj, ZoneTactile z);
// Celle d'un curseur (lv_slider aligné TOP_LEFT, taille en px) : un toucher à côté le règle, un
// glissement parti de là change toujours de page. Une seule fois par curseur.
void zone_curseur(lv_obj_t* curseur, ZoneTactile z);
// Les zones de la barre de titre d'une fenêtre : la croix (modal_header.yaml) et les onglets
// (`adv_hittest: true` dans leur modèle YAML). Appelée par ModalRegistry::add().
void zones_entete_poser(lv_obj_t* popup);
// Toucher du voile (modal_scrim.yaml) : au-dessus d'un onglet, dans sa zone, c'est l'onglet
// qui est touché (vrai) ; ailleurs, faux, et le voile ferme la fenêtre.
bool voile_onglet_touche();

// Fondu croisé pur (sans glissement) entre deux calques plein cadre —
// bascule prévisions <-> switches HA (bouton « HA »). Le calque sortant est
// masqué à la fin. Durée UIAnim::SWIPE_DUR.
void animate_crossfade_layers(lv_obj_t* out_layer, lv_obj_t* in_layer);

// Suppression temporaire du rouleau d'icônes : mis à true pendant un
// changement de calque (le calque glisse déjà, un rouleau en plus = bruit).
extern bool g_forecast_roll_suppress;

// Niveau des animations de ce fichier (09/10/2026, ADR-0045), décidé par
// economie_decider() (tab5_economie.h : le select « Tab5 Animations », « Aucune » imposé
// par le mode économie actif) et posé par le script tab5_economie_appliquer :
// COMPLETES = toutes ; ESSENTIELLES = seule la rotation de la carte centrale et de la
// rangée sous l'horloge (transition_widgets) ; AUCUNE = chaque transition pose
// directement son état final. Les jeux gardent les leurs.
void animations_niveau(ChoixAnimations niveau);

// =============================================================================
// Horloge à rouleau — un rouleau PAR CHIFFRE (H H : M M)
// Chaque chiffre est un conteneur qui rogne (LVGL clippe les enfants au
// parent) contenant 2 labels : celui affiché et celui qui arrive. Au
// changement, les deux glissent d'une hauteur de boîte vers le haut — l'ancien
// sort, le nouveau entre.
// Découpage par chiffre et non par nombre : à 22 → 23 seule l'unité des
// minutes tourne, la dizaine ne bouge pas. C'est aussi 2× moins de surface
// repeinte par frame qu'un rouleau à deux chiffres.
// Repose sur des chiffres tabulaires (même avance pour 0-9, vrai pour Roboto :
// 75 px en 130 gras) — sinon les chiffres danseraient horizontalement.
// La géométrie (cadres, position des labels et du « : ») est posée dans
// tab5-lvgl.yaml seulement, vérifiée par tests/test_horloge.py ; la course du
// rouleau est la hauteur du cadre, lue dans son style.
// =============================================================================
struct ClockDigitRoller {
    lv_obj_t* wrap = nullptr;
    lv_obj_t* lbl[2] = {nullptr, nullptr};
    uint8_t   cur = 0;      // index du label actuellement affiché (0/1)
    char      shown = 0;    // chiffre peint ('0'..'9'), 0 = jamais peint
};

struct ClockRollerCtx {
    ClockDigitRoller d[4];    // HH:MM -> d[0] d[1] : d[2] d[3]
};
extern ClockRollerCtx g_clock_roller;

// --- 1D : Micro-interactions boutons verre ---

// Parcourt l'arbre LVGL depuis root et applique setup_button_press_animation()
// a tout objet clickable avec radius 18 (caracteristique du style_clim_btn verre).
// Appele une fois au boot via un interval one-shot (apres layout LVGL).
void apply_pressed_scale_to_tree(lv_obj_t* root);
// Marque (LV_OBJ_FLAG_USER_1) les boutons verre de l'état compilé, avant qu'un thème
// change leur rayon : apply_pressed_scale_to_tree les retient (tab5-themes.yaml).
void boutons_verre_marquer(lv_obj_t* root);

// Surbrillance bordure bouton (actif = couleur + active_width px, 2 par défaut ;
// inactif = GLASS_RIM + 1px). Le sélecteur du popup lumière passe 3 px.
void highlight_button_border(lv_obj_t* btn, bool active, uint32_t color, int32_t active_width = 2);

// Fond de la tuile de l'horloge (interrupteur « Tab5 Fond de l'horloge », 10/10/2026) :
// sans fond, la tuile garde sa bordure ; le dégradé du thème revient avec le fond.
void horloge_fond_ui(lv_obj_t* tuile, bool fond);

// L'heure passe par g_clock_roller (plus de label lbl_time unique) : seul le
// groupe qui change roule. La date reste un label simple.
void update_clock_date_ui(lv_obj_t* lbl_date,
    int hour, int minute, int day_of_week, int day_of_month, int month);
