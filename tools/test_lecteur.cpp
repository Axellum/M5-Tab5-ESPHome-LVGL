/**
 * Test hôte du lecteur de musique : le VRAI Tab5/ecran/tab5_lecteur.cpp, avec des widgets et
 * une horloge factices (tools/hote/lecteur/) et une image téléchargée qui se comporte comme
 * celle d'ESPHome 2026.12.2 (ImageHA, plus bas).
 *   - la pochette montrée est celle du morceau montré, même si deux morceaux se suivent
 *     pendant un téléchargement ;
 *   - une pochette ratée est redemandée une fois, quand Home Assistant est là ;
 *   - un appui sans Home Assistant ne change rien à l'écran.
 *
 * Build & run (CI, job `python` de .github/workflows/esphome-tab5.yml) : tab5_lecteur.cpp est
 * copié hors de Tab5/ecran/, à côté de bouchons_lecteur.h renommé tab5_internal.h : un
 * `#include "…"` cherche d'abord à côté du fichier. Dans le dépôt, un second tab5_internal.h
 * tromperait tools/cartographie_counts.py, qui cherche les fichiers par leur nom.
 */
#include "tab5_internal.h"
#include <cstdio>
#include <string>
#include <vector>

int32_t cal_jours_anchor_day = -1;  // tab5_core.cpp, hors sujet ici

static int g_ok = 0, g_fail = 0;
static void expect(bool cond, const char* quoi) {
    if (cond) {
        g_ok++;
    } else {
        g_fail++;
        std::printf("FAIL  %s\n", quoi);
    }
}

// L'image d'ESPHome (online_image.cpp, 2026.12.2) : une adresse donnée pendant un
// téléchargement est ignorée (« Image already being updated ») et la fin annoncée est celle
// de l'ancienne ; release() coupe le téléchargement sans rien annoncer.
struct ImageHA {
    bool en_cours = false;
    bool refus = false;  // l'hôte refuse ou ne répond pas : on_error part de set_url même
    uint32_t gel = 0;    // … après cette attente, boucle bloquée (ms)
    std::string adresse;  // en cours, ou dernière téléchargée
    std::vector<std::string> demandes;
    uint8_t pixel = 0;
    lv_image_dsc_t dsc;

    void demander(const char* url) {
        if (url[0] == '\0') {
            en_cours = false;
            adresse.clear();
            return;
        }
        if (en_cours) return;
        adresse = url;
        demandes.emplace_back(url);
        if (refus) {
            g_test_millis += gel;
            lecteur_image_erreur();
            return;
        }
        en_cours = true;
    }
    void finir(bool ok = true) {
        en_cours = false;
        dsc.header.w = dsc.header.h = 360;
        dsc.data = &pixel;
        if (ok) lecteur_image_prete(&dsc);
        else lecteur_image_erreur();
    }
};
static ImageHA g_img;
static std::vector<std::string> g_envois;  // « action valeur »

// Tous les widgets que les contrôles lisent ; les autres restent nuls (gardes du code réel).
static lv_obj_t w_popup, w_carte, w_cadre, w_pochette, w_vide, w_titre, w_lecture, w_ico, w_alea, w_repet, w_muet,
    w_volume, w_volume_t, w_position, w_ecoule, w_puce[2];

static void lier() {
    LecteurUI& u = g_lecteur_ui;
    w_vide.parent = &w_cadre;
    u.carte = &w_carte;
    u.pochette = &w_pochette;
    u.pochette_vide = &w_vide;
    u.titre = &w_titre;
    u.lecture = &w_lecture;
    u.ico_lecture = &w_ico;
    u.ico_aleatoire = &w_alea;
    u.ico_repetition = &w_repet;
    u.ico_muet = &w_muet;
    u.volume = &w_volume;
    u.volume_texte = &w_volume_t;
    u.position = &w_position;
    u.ecoule = &w_ecoule;
    u.puce[0] = &w_puce[0];
    u.puce[1] = &w_puce[1];
    u.envoyer = [](const char* action, const char*, const char* valeur) {
        g_envois.emplace_back(std::string(action) + " " + valeur);
    };
    u.image = [](const char* url) { g_img.demander(url); };
    u.popup = &w_popup;
}

static void pousser(const char* titre, const char* image, const char* etat = "playing") {
    char e[256];
    std::snprintf(e, sizeof(e), "0|Salon|speaker|%s|%s|Artiste|Album|App|83|254|45|0|0|off|lsvmpnaro|%s", etat, titre,
                  image);
    lecteur_recu("Salon|speaker;Cuisine|speaker", e);
}
static bool pochette_montree() { return !w_pochette.masque && w_vide.masque; }
static void attendre(int secondes) {
    for (int i = 0; i < secondes; i++) {
        g_test_millis += 1000;
        lecteur_tic();
    }
}
static void neuf() {  // plus aucun morceau, plus rien en cours
    pousser("", "", "off");
    g_img.refus = false;
    g_img.gel = 0;
    g_img.demandes.clear();
    g_envois.clear();
    g_test_ha_injoignable = false;
}

static void test_pochette_simple() {
    neuf();
    pousser("A", "http://ha/A");
    expect(!pochette_montree(), "simple : la note pendant le téléchargement");
    g_img.finir();
    expect(pochette_montree() && g_img.adresse == "http://ha/A", "simple : la pochette A montrée");
    pousser("A", "http://ha/A", "paused");
    expect(g_img.demandes.size() == 1 && pochette_montree(), "simple : même adresse, rien de redemandé");
}

static void test_deux_morceaux_de_suite() {
    neuf();
    pousser("A", "http://ha/A");
    pousser("B", "http://ha/B");  // pendant le téléchargement de A
    g_img.finir();
    expect(!pochette_montree(), "deux de suite : la pochette A n'est pas montrée sous le titre B");
    expect(g_img.demandes.size() == 2 && g_img.adresse == "http://ha/B", "deux de suite : B demandée après A");
    if (g_img.en_cours) g_img.finir();
    expect(pochette_montree() && g_img.adresse == "http://ha/B", "deux de suite : la pochette B montrée");

    neuf();
    pousser("A", "http://ha/A");
    pousser("B", "http://ha/B");
    pousser("C", "http://ha/C");
    g_img.finir(false);  // A ratée : elle ne compte pas contre C
    expect(g_img.adresse == "http://ha/C" && g_img.demandes.size() == 2, "trois de suite : la dernière seule");
    if (g_img.en_cours) g_img.finir();
    expect(pochette_montree(), "trois de suite : la pochette C montrée");

    neuf();
    pousser("A", "http://ha/A");
    pousser("B", "http://ha/B");
    pousser("A", "http://ha/A");  // revenu au premier avant la fin
    g_img.finir();
    expect(pochette_montree() && g_img.demandes.size() == 1, "aller-retour : A montrée sans la redemander");
}

static void test_morceau_sans_pochette_pendant_un_telechargement() {
    neuf();
    pousser("A", "http://ha/A");
    pousser("Radio", "");  // l'image est rendue : ESPHome n'annoncera pas la fin de A
    expect(!pochette_montree() && !g_img.en_cours, "sans pochette : la note, téléchargement coupé");
    pousser("B", "http://ha/B");
    expect(g_img.adresse == "http://ha/B", "sans pochette puis B : B est demandée");
    if (g_img.en_cours) g_img.finir();
    expect(pochette_montree(), "sans pochette puis B : B montrée");
}

static void test_pochette_ratee() {
    neuf();
    pousser("A", "http://ha/A");
    g_img.finir(false);
    expect(!pochette_montree(), "ratée : la note");
    attendre(5);
    expect(g_img.demandes.size() == 1, "ratée : pas redemandée tout de suite");
    attendre(10);
    expect(g_img.demandes.size() == 2, "ratée : redemandée");
    if (g_img.en_cours) g_img.finir();
    expect(pochette_montree(), "ratée puis réussie : montrée");

    // Un refus immédiat : un seul nouvel essai.
    neuf();
    g_img.refus = true;
    pousser("A", "http://ha/A");
    attendre(600);
    expect(g_img.demandes.size() == 2, "refus immédiat : deux demandes en tout");
    // Le morceau suivant repart avec ses propres essais.
    pousser("B", "http://ha/B");
    attendre(600);
    expect(g_img.demandes.size() == 4, "refus immédiat, morceau suivant : deux demandes aussi");

    // Une adresse qui ne répond pas fige l'écran le temps du délai : pas de nouvel essai.
    neuf();
    g_img.refus = true;
    g_img.gel = 12000;
    pousser("A", "http://ha/A");
    attendre(600);
    expect(g_img.demandes.size() == 1, "sans réponse : pas de nouvel essai");
    pousser("B", "http://ha/B");
    attendre(600);
    expect(g_img.demandes.size() == 2, "sans réponse, morceau suivant : une demande aussi");

    // Pause sans pochette, autre morceau, puis retour : la même adresse n'est pas redemandée.
    neuf();
    g_img.refus = true;
    g_img.gel = 12000;
    pousser("M", "http://ha/M");
    pousser("", "", "idle");
    pousser("M", "http://ha/M");
    expect(g_img.demandes.size() == 1, "sans réponse, retour après une pause : pas redemandée");
    g_img.refus = false;
    pousser("B", "http://ha/B");
    if (g_img.en_cours) g_img.finir();
    expect(pochette_montree(), "sans réponse puis B : B montrée");
    pousser("M", "http://ha/M");
    expect(g_img.demandes.size() == 2 && !pochette_montree(), "sans réponse, retour après B : la note, sans demande");
    pousser("B", "http://ha/B");
    if (g_img.en_cours) g_img.finir();
    expect(pochette_montree() && g_img.adresse == "http://ha/B", "sans réponse, B à nouveau : B montrée");
    // Pas écartée pour toujours : l'hôte a pu revenir.
    attendre(600);
    pousser("M", "http://ha/M");
    if (g_img.en_cours) g_img.finir();
    expect(pochette_montree() && g_img.adresse == "http://ha/M", "sans réponse, dix minutes après : essayée et montrée");

    // Deux adresses mortes qui alternent (deux lecteurs, précédent / suivant).
    neuf();
    g_img.refus = true;
    g_img.gel = 12000;
    for (int i = 0; i < 3; i++) {
        pousser("P", "http://ha/P");
        pousser("Q", "http://ha/Q");
    }
    expect(g_img.demandes.size() == 2, "deux adresses mortes alternées : une demande chacune");

    // Un logo de radio, toujours à la même adresse : refusé au retour, essayé une fois le délai passé.
    neuf();
    g_img.refus = true;
    g_img.gel = 3000;
    pousser("Radio", "http://ha/logo");
    pousser("", "", "idle");
    pousser("Radio", "http://ha/logo");
    g_img.refus = false;
    attendre(600);
    pousser("Radio, autre titre", "http://ha/logo");
    if (g_img.en_cours) g_img.finir();
    expect(g_img.demandes.size() == 2 && pochette_montree(), "logo à adresse fixe : montré après le délai");

    // Le seuil : 1 s est un échec rapide, 3 s non.
    neuf();
    g_img.refus = true;
    g_img.gel = 1000;
    pousser("R", "http://ha/R");
    attendre(60);
    expect(g_img.demandes.size() == 2, "échec en 1 s : redemandée");
    neuf();
    g_img.refus = true;
    g_img.gel = 3000;
    pousser("L", "http://ha/L");
    attendre(60);
    expect(g_img.demandes.size() == 1, "échec en 3 s : pas redemandée");

    // Le téléchargement commencé puis resté sans données : pas redemandé non plus.
    neuf();
    pousser("A", "http://ha/A");
    attendre(12);
    g_img.finir(false);
    attendre(600);
    expect(g_img.demandes.size() == 1, "resté sans données : pas de nouvel essai");

    // Home Assistant coupé : le nouvel essai attend son retour.
    neuf();
    pousser("A", "http://ha/A");
    g_img.finir(false);
    g_test_ha_injoignable = true;
    attendre(120);
    expect(g_img.demandes.size() == 1, "HA coupé : rien de redemandé");
    g_test_ha_injoignable = false;
    attendre(1);
    expect(g_img.demandes.size() == 2, "HA revenu : redemandée");
    if (g_img.en_cours) g_img.finir();
    expect(pochette_montree(), "HA revenu : montrée");

    // Le morceau a changé avant le nouvel essai : l'ancien n'est plus redemandé.
    neuf();
    pousser("A", "http://ha/A");
    g_img.finir(false);
    pousser("B", "http://ha/B");
    g_img.finir();
    attendre(60);
    expect(g_img.demandes.size() == 2 && pochette_montree(), "ratée puis B : A n'est plus redemandée");
}

struct Vue {
    std::string ico, alea, repet, muet, volume_t;
    int32_t volume, puce0, puce1;
    bool operator==(const Vue& o) const {
        return ico == o.ico && alea == o.alea && repet == o.repet && muet == o.muet && volume_t == o.volume_t &&
               volume == o.volume && puce0 == o.puce0 && puce1 == o.puce1;
    }
};
static Vue vue() {
    return {w_ico.texte, w_alea.texte, w_repet.texte, w_muet.texte, w_volume_t.texte,
            w_volume.valeur, w_puce[0].valeur, w_puce[1].valeur};
}

static void tout_toucher() {
    for (int b : {LECTEUR_BTN_LECTURE, LECTEUR_BTN_ALEATOIRE, LECTEUR_BTN_REPETITION, LECTEUR_BTN_MUET})
        lecteur_appui(b);
    w_volume.valeur = 90;
    lecteur_curseur(LECTEUR_CURSEUR_VOLUME, false);
    lecteur_curseur(LECTEUR_CURSEUR_VOLUME, true);
    lecteur_puce(1);
}

static void test_appuis_sans_home_assistant() {
    neuf();
    pousser("A", "");
    const Vue avant = vue();
    const std::string ecoule = w_ecoule.texte;
    const int32_t position = w_position.valeur;
    g_test_ha_injoignable = true;
    tout_toucher();
    w_position.valeur = 900;
    lecteur_curseur(LECTEUR_CURSEUR_POSITION, false);
    lecteur_curseur(LECTEUR_CURSEUR_POSITION, true);
    expect(g_envois.empty(), "sans HA : rien n'est envoyé");
    expect(vue() == avant, "sans HA : boutons, volume et pastille inchangés");
    expect(w_position.valeur == position && w_ecoule.texte == ecoule, "sans HA : la barre revient à sa place");

    // Durée connue, position inconnue : la barre revient au début.
    lecteur_recu("Salon|speaker", "0|Salon|speaker|paused|A|Artiste|Album|App||254|45|0|0|off|lsvmpnaro|");
    w_position.valeur = 900;
    lecteur_curseur(LECTEUR_CURSEUR_POSITION, false);
    lecteur_curseur(LECTEUR_CURSEUR_POSITION, true);
    expect(w_position.valeur == 0, "sans HA, position inconnue : la barre revient au début");
    pousser("A", "");

    // Avec Home Assistant : l'effet attendu se voit tout de suite, comme avant.
    g_test_ha_injoignable = false;
    tout_toucher();
    const Vue apres = vue();
    expect(g_envois.size() == 6, "avec HA : six commandes envoyées");
    expect(apres.ico != avant.ico && apres.alea != avant.alea && apres.repet != avant.repet &&
               apres.volume_t == "90 %" && apres.puce1 == 1,
           "avec HA : l'effet attendu tout de suite");
    expect(g_envois == std::vector<std::string>{"lecture ", "aleatoire 1", "repetition all", "muet 1", "volume 90",
                                                "choisir "},
           "avec HA : chaque commande porte sa valeur");
    pousser("A", "");
    w_position.valeur = 500;
    lecteur_curseur(LECTEUR_CURSEUR_POSITION, false);
    lecteur_curseur(LECTEUR_CURSEUR_POSITION, true);
    lecteur_tic();
    expect(g_envois.back() == "position 127" && w_position.valeur == 500 && w_ecoule.texte == "2:07",
           "avec HA : la barre reste où on l'a mise");
}

int main() {
    lier();
    test_pochette_simple();
    test_deux_morceaux_de_suite();
    test_morceau_sans_pochette_pendant_un_telechargement();
    test_pochette_ratee();
    test_appuis_sans_home_assistant();
    std::printf("=== %s (%d OK, %d FAIL) ===\n", g_fail ? "FAILED" : "ALL PASSED", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
