/**
 * [AI-CONTEXT]
 * @file tab5_reglages.cpp
 * @role Popup « Réglages » (06/10/2026, demande d'Axel), en quatre pages depuis le
 *       08/10/2026 : « Écran » (luminosité, accueil au démarrage, extinction auto, rallumage par « Okay Nabu »
 *       et par une tape), « Apparence » (thème, clair ou sombre, nuit du mode Auto,
 *       animations, langue), « Batterie » (limite et mode de charge, économie d'énergie,
 *       Wi-Fi éco, batterie montée ; état, niveau, tension et consommation lus ; mode de
 *       charge, Wi-Fi éco et animations depuis le 09/10/2026, ADR-0045) et « Système »
 *       (l'ancienne console système,
 *       console_sys.yaml, remplie par le YAML) ; « Caméra » en plus si le firmware contient la
 *       caméra interne (reglages_camera.yaml, 26/12/2026). Les noms des pages sont en bas,
 *       celle affichée remplie d'accent. « Plein écran » (31/12/2026) : un réglage par carte
 *       (reglage_carte.yaml), un interrupteur pour Oui / Non (reglage_bascule.yaml).
 *       Ouvert par un tap sur le bouton central du haut (engrenage, page Écran), son appui
 *       long (page Système) ou par « Aller à l'écran → Réglages / Console système ». Ce
 *       fichier ne fait que peindre et changer de page : les gestes écrivent les entités
 *       (script tab5_reglages_choisir, tab5-reglages.yaml), et chaque entité relance
 *       tab5_reglages_sync_ui quand elle change, qui appelle reglages_peindre(). Le popup
 *       montre donc toujours ce que HA voit.
 * @architecture_constraint Rien gardé ici, sauf la page affichée, la langue en attente de
 *       confirmation et une copie du dernier état peint (reglages_rejouer_theme, appelée par
 *       theme_rejouer_ui) : la vérité est dans les entités (restore_value / restore_mode).
 *       Changer de langue redémarre la tablette (on_value du select « Langue ») : ‹ ›
 *       montre une langue sans rien changer, et toucher son nom ouvre d'abord une confirmation,
 *       jamais le redémarrage direct.
 *       Changement de page INSTANTANÉ (préférence d'Axel, AGENTS.md) : les conteneurs des
 *       pages sont masqués / montrés, sans glissement ni fondu.
 * @ai_instruction Un réglage de plus : sa valeur dans ReglageId (tab5_custom.h, à la fin),
 *       son cas dans tab5_reglages_choisir, son champ dans ReglagesEtat et ReglagesUI, sa
 *       ligne dans tab5_reglages_sync_ui et tab5_reglages_ouvrir, et un
 *       `script.execute: tab5_reglages_sync_ui` dans le on_value / on_state de l'entité.
 *       Un texte affiché passe par tr(). Une page de plus : sa valeur dans ReglagesPage
 *       (avant REGLAGES_NB_PAGES), son conteneur et son nom (pages_onglet.yaml) dans
 *       reglages_popup.yaml, leurs lignes dans tab5_reglages_ouvrir.
 * @ai_warning [AI-WARNING] Le geste de changement de page s'arrête au popup et ne part
 *       pas d'un curseur (luminosité, volume de la page Système) : la brique commune des
 *       popups à pages, pages_brancher (tab5_pages.cpp, ADR-0046), branchée par
 *       reglages_preparer. Lire son [AI-WARNING] avant d'y toucher.
 */
#include "tab5_internal.h"
#include "tab5_economie.h"  // economie_sur_batterie() : ligne « État » de la page Batterie
#include "tab5_themes_data.h"  // THEMES[] : nom du thème choisi

#include <cstdio>
#include <string>

ReglagesUI g_reglages_ui;

namespace {

// Langue choisie, en attente de « Confirmer » (−1 : aucune).
int s_langue_choix = -1;

// Langue montrée entre ‹ et › (−1 : celle en service, s_etat.langue).
int s_langue_montree = -1;

// Page affichée (ReglagesPage) : posée par reglages_afficher_page(), jamais ailleurs.
int s_page = REGLAGES_PAGE_ECRAN;

// Dernier état peint, pour reglages_rejouer_theme() (repeinture d'un changement de thème).
ReglagesEtat s_etat;

// Les choix d'un réglage dans leur piste (reglage_carte.yaml) : le choix actif rempli d'accent
// (choix_peindre, tab5_pages.cpp : la même recette que les noms des pages en bas).
void peindre_choix(lv_obj_t* const* boutons, int n, int actif) {
    if (boutons[0] != nullptr) piste_arrondir(lv_obj_get_parent(boutons[0]), boutons[0]);
    choix_peindre(boutons, n, actif);
}

// Interrupteur d'un réglage Oui / Non (reglage_bascule.yaml, enfants : icône, nom, piste et son
// bouton rond) : piste d'accent et bouton à droite, ou creuse et bouton à gauche.
void bascule_peindre(lv_obj_t* ligne, bool oui) {
    if (ligne == nullptr) return;
    lv_obj_t* const piste = lv_obj_get_child(ligne, 2);
    lv_obj_t* const rond = lv_obj_get_child(piste, 0);
    ui_style_couleur(piste, LV_STYLE_BG_COLOR, oui ? UIColor.ACCENT : UIColor.ARC_TRACK);
    ui_style_couleur(rond, LV_STYLE_BG_COLOR, oui ? UIColor.TEXT_ON_ACCENT : UIColor.TEXT_DIM);
    ui_x(rond, oui ? 36 : 4);
}

// Un réglage sans effet tant qu'un autre est coupé (la détection sans la caméra) : atténué, mais
// réglable d'avance.
void attenuer(lv_obj_t* ligne, bool sans_effet) {
    ui_style_num(ligne, LV_STYLE_OPA, sans_effet ? LV_OPA_40 : LV_OPA_COVER);
}

// La langue montrée : son nom natif, rempli d'accent si la toucher change la langue.
void peindre_langue() {
    const ReglagesUI& u = g_reglages_ui;
    if (u.langue_nom == nullptr) return;
    const int langue = s_langue_montree < 0 ? s_etat.langue : s_langue_montree;
    ui_text(lv_obj_get_child(u.langue_nom, 0), i18n_language_name(langue));
    choix_peindre(&u.langue_nom, 1, langue != s_etat.langue ? 0 : -1);
}

// Page Batterie : état, niveau, tension et consommation d'après le dernier état gardé par
// le C++ (présence et mesures : tab5_batterie.cpp ; niveau publié et CHG_STAT :
// tab5_zones.cpp ; sur batterie : tab5_economie.cpp). Textes : tab5_core.cpp (testés).
void peindre_batterie() {
    const ReglagesUI& u = g_reglages_ui;
    if (u.popup == nullptr) return;
    const PresenceBatterie presence = batterie_presence();
    ui_text(u.batt_etat, batterie_etat_texte(presence, batterie_en_charge_lue(), economie_sur_batterie()));
    char buf[16];
    batterie_valeur_texte(buf, sizeof(buf), presence, batterie_niveau_lu(), MesureBatterie::NIVEAU);
    ui_text(u.batt_niveau, buf);
    batterie_valeur_texte(buf, sizeof(buf), presence, batterie_derniere_tension(), MesureBatterie::TENSION);
    ui_text(u.batt_tension, buf);
    batterie_valeur_texte(buf, sizeof(buf), presence, batterie_derniere_consommation(),
                          MesureBatterie::CONSOMMATION);
    ui_text(u.batt_conso, buf);
}

// Confirmations ouvertes (langue ; redémarrer HA ou la tablette, page Système) : refermées
// quand on change de page ou qu'on ferme le popup, comme « Annuler ».
void fermer_confirmations() {
    reglages_confirmation_fermer();
    ui_hidden(g_reglages_ui.confirm_ha, true);
    ui_hidden(g_reglages_ui.confirm_reboot, true);
}

// Geste gauche / droite du popup (popup à pages, ADR-0046) : quatre pages, en boucle ; une
// cinquième, « Caméra », si le firmware contient la caméra interne.
int nombre_pages() { return g_reglages_ui.page[REGLAGES_PAGE_CAMERA] != nullptr ? REGLAGES_NB_PAGES : REGLAGES_PAGE_CAMERA; }
int page_courante() { return s_page; }
PagesPopup s_pages{nullptr, nombre_pages, page_courante, reglages_afficher_page};

}  // namespace

void reglages_preparer() {
    const ReglagesUI& u = g_reglages_ui;
    // Geste gauche / droite : la brique des popups à pages ([AI-WARNING] de l'en-tête).
    s_pages.popup = u.popup;
    pages_brancher(&s_pages);
}

void reglages_luminosite_ui(int pourcent) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d %%", pourcent);
    ui_text(g_reglages_ui.lum_valeur, buf);
}

void reglages_peindre(const ReglagesEtat& e) {
    const ReglagesUI& u = g_reglages_ui;
    if (u.popup == nullptr) return;
    s_etat = e;

    // Curseur : borné à sa plage (10-100 %, reglages_popup.yaml) ; le rétroéclairage a pu
    // être réglé plus bas depuis HA. Pas pendant un glissement : une repeinture (thème,
    // entité changée par HA) ferait sauter le curseur sous le doigt (comme le volet,
    // tab5_tuiles.cpp).
    if (u.lum_slider != nullptr && !lv_obj_has_state(u.lum_slider, LV_STATE_PRESSED)) {
        if (lv_slider_get_value(u.lum_slider) != e.luminosite)
            lv_slider_set_value(u.lum_slider, e.luminosite, LV_ANIM_OFF);
        reglages_luminosite_ui(e.luminosite);
    }

    peindre_choix(u.accueil, REGLAGES_NB_ACCUEILS, e.accueil);
    peindre_choix(u.extinction, REGLAGES_NB_EXTINCTION, e.extinction);
    bascule_peindre(u.okay_nabu, e.okay_nabu);
    bascule_peindre(u.tape, e.tape);
    peindre_choix(u.interface, REGLAGES_NB_INTERFACES, e.interface);

    // Nom du thème dans la langue de l'écran : en anglais, celui du select de HA (`nom_ha`).
    const int theme = (e.theme >= 0 && e.theme < THEME_COUNT) ? e.theme : 0;
    ui_text(u.theme_nom, tr(THEMES[theme].nom));
    peindre_choix(u.mode, REGLAGES_NB_MODES, e.mode);
    bascule_peindre(u.nuit, e.nuit);
    peindre_choix(u.style_meteo, REGLAGES_NB_STYLES_METEO, e.style_meteo);
    peindre_choix(u.animations, REGLAGES_NB_ANIMATIONS, e.animations);

    peindre_langue();

    peindre_choix(u.limite, REGLAGES_NB_LIMITES, e.limite);
    peindre_choix(u.mode_charge, REGLAGES_NB_MODES_CHARGE, e.mode_charge);
    peindre_choix(u.economie, REGLAGES_NB_ECONOMIE, e.economie);
    peindre_choix(u.wifi_eco, REGLAGES_NB_WIFI_ECO, e.wifi_eco);
    bascule_peindre(u.montee, e.montee);
    bascule_peindre(u.horloge_fond, e.horloge_fond);

    // Page Caméra : interrupteurs nuls sans la caméra interne.
    bascule_peindre(u.camera, e.camera);
    bascule_peindre(u.camera_mouvement, e.camera_mouvement);
    bascule_peindre(u.camera_reveil, e.camera_reveil);
    attenuer(u.camera_mouvement, !e.camera);
    attenuer(u.camera_reveil, !e.camera || !e.camera_mouvement);
}

// Changement de thème (theme_rejouer_ui, tab5_theme.cpp) : les couleurs posées ici
// (accent de l'option active et du nom de la page, texte des autres) reprennent la
// palette active.
void reglages_rejouer_theme() {
    reglages_peindre(s_etat);
    if (g_reglages_ui.popup != nullptr) pages_onglets(g_reglages_ui.onglet, nombre_pages(), nullptr, nombre_pages(), s_page);
}

void reglages_afficher_page(int page) {
    const ReglagesUI& u = g_reglages_ui;
    if (u.popup == nullptr) return;
    if (page < 0 || page >= nombre_pages()) page = REGLAGES_PAGE_ECRAN;
    fermer_confirmations();
    s_langue_montree = -1;
    peindre_langue();
    s_page = page;
    for (int i = 0; i < REGLAGES_NB_PAGES; i++) ui_hidden(u.page[i], i != page);
    pages_onglets(u.onglet, nombre_pages(), nullptr, nombre_pages(), page);
    if (page == REGLAGES_PAGE_BATTERIE) peindre_batterie();
    if (u.page_montree != nullptr) u.page_montree(page);
}

bool reglages_page_visible(int page) {
    const ReglagesUI& u = g_reglages_ui;
    return u.popup != nullptr && s_page == page && !lv_obj_is_hidden(u.popup);
}

void reglages_batterie_peindre() {
    if (reglages_page_visible(REGLAGES_PAGE_BATTERIE)) peindre_batterie();
}

void reglages_fermer() {
    fermer_confirmations();
    animate_popup_close(g_reglages_ui.popup);
}

int reglages_inverse(int reglage) {
    bool oui = false;
    switch (reglage) {
        case REGLAGE_OKAY_NABU: oui = s_etat.okay_nabu; break;
        case REGLAGE_TAPE: oui = s_etat.tape; break;
        case REGLAGE_NUIT: oui = s_etat.nuit; break;
        case REGLAGE_BATTERIE_MONTEE: oui = s_etat.montee; break;
        case REGLAGE_HORLOGE_FOND: oui = s_etat.horloge_fond; break;
        case REGLAGE_CAMERA: oui = s_etat.camera; break;
        case REGLAGE_CAMERA_MOUVEMENT: oui = s_etat.camera_mouvement; break;
        case REGLAGE_CAMERA_REVEIL: oui = s_etat.camera_reveil; break;
        default: break;
    }
    return oui ? 0 : 1;
}

void reglages_langue_voisine(int sens) {
    const int n = static_cast<int>(i18n_language_count());
    if (n < 2) return;
    const int montree = s_langue_montree < 0 ? s_etat.langue : s_langue_montree;
    s_langue_montree = (montree + (sens < 0 ? n - 1 : 1)) % n;
    peindre_langue();
}

void reglages_langue_demander() {
    const ReglagesUI& u = g_reglages_ui;
    const int langue = s_langue_montree;
    if (u.confirmation == nullptr || langue < 0 || langue == static_cast<int>(i18n_language())) return;
    s_langue_choix = langue;
    const std::string texte = tr_fill("La tablette redémarre en {langue}.", {{"langue", i18n_language_name(langue)}});
    ui_text(u.confirmation_texte, texte.c_str());
    ui_hidden(u.confirmation, false);
    lv_obj_move_foreground(u.confirmation);
}

int reglages_langue_confirmer() {
    const int langue = s_langue_choix;
    reglages_confirmation_fermer();
    return langue;
}

void reglages_confirmation_fermer() {
    s_langue_choix = -1;
    ui_hidden(g_reglages_ui.confirmation, true);
}
