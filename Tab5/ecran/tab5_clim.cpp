/**
 * [AI-CONTEXT]
 * @file tab5_clim.cpp
 * @role Clim (ADR-0026, ADR-0027) : cible optimiste et retour de HA, réglages venus de
 *       l'appareil — clé « climr » —, clims des tuiles — clés « crRT » et « ceRT » —, clims
 *       des pièces — « crpR » et « cepR », ADR-0040, réglées par la tuile − / + quand la
 *       zone des températures montre la pièce — et clim
 *       affichée par le popup, carte de l'accueil, coloration (clim_recolorer) et ce que la
 *       roue d'actions rapides en lit (clim_capacites_connues, clim_roue_*). Sortie de
 *       tab5_cards.cpp le 08/10/2026 (lot L7 de l'audit du 07/10/2026), lignes identiques ;
 *       elle y était venue de tab5_services.cpp le 29/09/2026 (update_clim_from_ha_ui(),
 *       devenue clim_blueprint_recu() avec les clims des tuiles, et la coloration du script
 *       tab5_clim_recolor, clim_recolorer()) : tout l'affichage de la clim est ici.
 *       Carrousel des clims (ADR-0038, 09/10/2026) : le popup a une page par clim de
 *       clims_enumerer() — la seule liste des clims de la tablette —, la page étant la clim
 *       affichée ; geste gauche / droite et pastilles en bas (carrousel_*). Le carrousel
 *       s'arrête aux kClimPastilles premières ; la clim d'ici (clim_ref_ici) et la famille
 *       « Clims ▸ » de la roue lisent toute la liste (clims_toutes, tampon statique) : sinon
 *       une pièce de la fin d'une maison de plus de huit clims perd la sienne.
 * @architecture_constraint Deux clims ne se mélangent jamais. La carte de l'accueil montre
 *       la clim du blueprint (ses globals clim_*, que tab5_maj_clim écrit) ; le popup
 *       montre la « clim affichée » (s_vue) : celle du blueprint, ou une clim de tuile
 *       (table s_ct, une case en PSRAM par clim reçue), ou de pièce (mêmes cases, après celles
 *       des tuiles). Un
 *       retour de HA pour l'une ne touche jamais les widgets de l'autre ; les gestes du
 *       popup écrivent l'état de la clim affichée et partent à son emplacement (« clim »,
 *       « tRT » ou « cpR »).
 * @architecture_constraint Un geste s'affiche tout de suite, puis revient au dernier état réel si
 *       Home Assistant ne le confirme pas (OrdresClim, tab5_ordre.h, 27/12/2026) : un nouveau
 *       geste sur la clim passe par ordre_donner(), jamais par une écriture directe. Clim hors
 *       ligne : aucun ordre ne s'affiche.
 * @regle_absolue Seul point de contact avec l'API LVGL, comme avant : les YAML
 *                n'appellent que des helpers déclarés dans tab5_custom.h. Les
 *                helpers partagés entre unités sont déclarés dans tab5_internal.h.
 * @memory_constraint Pas de std::string dans une boucle de parsing : découper un char* en place.
 *       `split_fields()` (tab5_core.h) garde les champs vides ; `strtok_r` les fusionne.
 *       Les clims des tuiles et des pièces : 210 cases possibles (10 pièces × 20 éléments,
 *       ADR-0066, puis une par pièce), chacune allouée en PSRAM à sa première clé cr/ce : rien
 *       pour un élément qui n'est pas une clim. Réglages et état lus par clim_reglages_lire /
 *       clim_etat_lire, avec leurs
 *       structures (Tab5/socle/tab5_parse.h, lot F, testés sur PC).
 */
#include "tab5_custom.h"
#include "tab5_internal.h"
#include "tab5_geometrie.h"
#include "tab5_modele_ha.h"
#include "tab5_ordre.h"
#include "lvgl.h"
#include "esphome/components/lvgl/lvgl_esphome.h"
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <new>
#include <vector>
#include <map>

// =============================================================================
// Clim : réglages de l'appareil (ADR-0026), clims des tuiles et clim affichée par le
// popup (ADR-0027), cible optimiste (arc + boutons -/+) et retour de HA (tab5_maj_clim,
// clé ceRT)
// =============================================================================

// ─── Réglages venus de l'appareil (ADR-0026) ─────────────────────────────────────
// Clé « climr » de tab5_maj_emplacements : « climr|min|max|pas|unité|capacités|nom »,
// poussée par le blueprint avant tab5_maj_clim (connexion, rechargement, changement de
// la clim). Pas de NVS. Tant que rien n'est reçu, les valeurs par défaut ci-dessous
// sont celles de la 3.2 (Daikin de l'auteur) et aucun widget n'est touché : un
// blueprint plus ancien garde l'écran d'avant.
namespace {

// ClimReglages (bornes kClimBorneBasse/Haute, défauts de la 3.2, capacités) et ClimEtat :
// Tab5/socle/tab5_parse.h, qui les lit (lot F).
ClimReglages s_clim;
// Dernières valeurs affichées de la clim du blueprint : reposées quand ses réglages
// changent (bornes de l'arc, format de la cible, unité de la pièce) et quand le popup
// revient à elle.
float s_clim_consigne = NAN;
float s_clim_piece = NAN;

// ─── Clims des tuiles (ADR-0027) ─────────────────────────────────────────────────
// Une tuile cli sans l'option m (m = la clim du blueprint) a la sienne : réglages (clé
// « crRT », les champs de climr) et état (clé « ceRT », les champs de tab5_maj_clim),
// poussés par le blueprint avec les tuiles. Pas de NVS. Préfixes lus par le blueprint :
// ne pas les renommer sans lui (tests/test_clim.py).
constexpr char kCleReglagesTuile[] = "cr";
constexpr char kCleEtatTuile[] = "ce";
// kPiecesMax et kTuilesMax : tab5_geometrie.h. Modes bornés à kModeMax (tab5_parse.h).

// Ordres donnés depuis l'écran, pas encore confirmés par HA (tab5_ordre.h) : un par champ.
struct OrdresClim {
    Ordre<float> consigne;
    Ordre<std::string> mode;
    Ordre<std::string> preset;
    Ordre<std::string> ventilation;
    Ordre<std::string> oscillation;
};
OrdresClim s_ordres;  // ceux de la clim du blueprint

struct ClimTuile {
    ClimReglages reglages;  // reglages.recu : crRT reçue, l'appui de la tuile ouvre le popup
    ClimEtat etat;
    OrdresClim ordres;
};

// Clims des pièces (ADR-0040) : la clim déclarée dans la section « Pièce R » du blueprint,
// clés « crpR » / « cepR » (mêmes champs que crRT / ceRT), réglée par la tuile − / + quand
// la zone des températures montre la pièce. Une case par pièce (dix au plus, ADR-0066) après
// celles des tuiles ; emplacement de ses commandes « cpR » (« pR » est déjà « Pièce : tout
// éteindre »).
constexpr char kPrefixePiece = 'p';
constexpr int kCasesTuiles = kPiecesMax * kTuilesMax;
constexpr int kCases = kCasesTuiles + kPiecesMax;

// Une case (≈ 430 octets) par clim de tuile ou de pièce, allouée en PSRAM à sa première clé
// cr/ce (ADR-0066 : dix pièces de vingt éléments, la table entière ferait ≈ 90 Ko pour
// quelques clims) ; rien tant qu'aucune n'en a, rien en RAM interne. La table des pointeurs
// (≈ 840 octets) en BSS externe : remise à zéro au démarrage, nullptr partout (une case, elle,
// a des valeurs initiales : construite à son allocation, jamais en BSS externe).
EXT_RAM_BSS_ATTR ClimTuile* s_ct[kCases];
// Clim affichée par le popup : case r * kTuilesMax + t d'une tuile, kCasesTuiles + r d'une
// pièce ; -1 = celle du blueprint.
int s_vue = -1;
char s_vue_cle[4] = "";  // « tRT » de la tuile affichée, « cpR » de la pièce

// Consigne d'une clim de tuile ou de pièce en attente de son débounce : clé et valeur
// prises au geste.
struct Attente {
    char cle[4] = "";
    float valeur = NAN;
};
Attente s_attente;

ClimTuile* case_clim(int i, bool creer) {
    if (i < 0 || i >= kCases) return nullptr;
    if (s_ct[i] == nullptr) {
        if (!creer) return nullptr;
        void* p = heap_caps_malloc(sizeof(ClimTuile), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (p == nullptr) p = heap_caps_malloc(sizeof(ClimTuile), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (p == nullptr) {
            ESP_LOGE("tab5.clim", "Clim de tuile : %u octets introuvables", static_cast<unsigned>(sizeof(ClimTuile)));
            return nullptr;
        }
        s_ct[i] = new (p) ClimTuile();
    }
    return s_ct[i];
}

ClimTuile* tuile_clim(int r, int t, bool creer) {
    if (r < 0 || r >= kPiecesMax || t < 0 || t >= kTuilesMax) return nullptr;
    return case_clim(r * kTuilesMax + t, creer);
}

ClimTuile* piece_clim(int r, bool creer) {
    if (r < 0 || r >= kPiecesMax) return nullptr;
    return case_clim(kCasesTuiles + r, creer);
}

// Clim de tuile ou de pièce désignée comme dans ClimRef (t < 0 : la clim de la pièce r).
ClimTuile* ref_clim(int r, int t) { return t < 0 ? piece_clim(r, false) : tuile_clim(r, t, false); }

// Emplacement des commandes de la clim de la pièce R : « cpR » (modele_ha::clim_piece_cle).
void cle_piece(int r, char out[4]) { std::memcpy(out, modele_ha::clim_piece_cle(r).s, 4); }

bool vue_tuile() { return s_vue >= 0 && s_vue < kCases && s_ct[s_vue] != nullptr; }
const ClimReglages& vue_reglages() { return vue_tuile() ? s_ct[s_vue]->reglages : s_clim; }
// Pièce de la clim affichée : celle de sa tuile, ou la pièce elle-même (ADR-0040) ; -1 pour
// la clim du blueprint. Tuile de la clim affichée : -1 pour une clim de pièce.
int vue_piece_index() {
    if (!vue_tuile()) return -1;
    return s_vue >= kCasesTuiles ? s_vue - kCasesTuiles : s_vue / kTuilesMax;
}
int vue_tuile_index() { return (vue_tuile() && s_vue < kCasesTuiles) ? s_vue % kTuilesMax : -1; }

// Champs de l'état de la clim affichée : ceux du blueprint sont ses globals (pointeurs
// posés par tab5_clim_ui), ceux d'une tuile sa case de la table.
enum class ChampClim : uint8_t { MODE, PRESET, VENTILATION, OSCILLATION };

std::string& champ_vue(ChampClim c) {
    if (vue_tuile()) {
        ClimEtat& e = s_ct[s_vue]->etat;
        switch (c) {
            case ChampClim::MODE: return e.mode;
            case ChampClim::PRESET: return e.preset;
            case ChampClim::VENTILATION: return e.ventilation;
            default: return e.oscillation;
        }
    }
    const ClimUI& u = g_clim_ui;
    std::string* p = nullptr;
    switch (c) {
        case ChampClim::MODE: p = u.mode_bp; break;
        case ChampClim::PRESET: p = u.preset_bp; break;
        case ChampClim::VENTILATION: p = u.ventilation_bp; break;
        default: p = u.oscillation_bp; break;
    }
    // Pointeurs posés à la fin du setup, avant tout geste et toute poussée de HA.
    static std::string vide;
    if (p == nullptr) {
        vide.clear();
        return vide;
    }
    return *p;
}

// ─── Ordres en attente de confirmation (tab5_ordre.h) ────────────────────────────

// Les cinq champs que l'écran commande, où qu'ils vivent : les globals de la clim du
// blueprint, ou la case d'une clim de tuile ou de pièce.
struct ChampsClim {
    float* consigne;
    std::string* mode;
    std::string* preset;
    std::string* ventilation;
    std::string* oscillation;
};

ChampsClim champs_blueprint() {
    const ClimUI& u = g_clim_ui;
    return {u.consigne_bp, u.mode_bp, u.preset_bp, u.ventilation_bp, u.oscillation_bp};
}
ChampsClim champs_case(ClimEtat& e) { return {&e.consigne, &e.mode, &e.preset, &e.ventilation, &e.oscillation}; }

// L'état reçu dit-il ce que l'ordre voulait ? L'écran parle comme la Daikin (« away »,
// « quiet », « swing ») et l'appareil répond avec ses mots : comparés par ce que le bouton
// montre (clim_*_actif), jamais lettre à lettre.
bool preset_confirme(const std::string& voulu, const std::string& recu) {
    return clim_eco_actif(voulu) == clim_eco_actif(recu) && (voulu == "boost") == (recu == "boost");
}
bool ventilation_confirmee(const std::string& voulue, const std::string& recue) {
    return clim_silence_actif(voulue) == clim_silence_actif(recue);
}
bool oscillation_confirmee(const std::string& voulue, const std::string& recue) {
    return clim_oscillation_actif(voulue) == clim_oscillation_actif(recue) &&
           (voulue == "windnice") == (recue == "windnice");
}

bool ordres_abandonner(OrdresClim& o, const ChampsClim& c) {
    bool change = o.consigne.abandonner(*c.consigne);
    change |= o.mode.abandonner(*c.mode);
    change |= o.preset.abandonner(*c.preset);
    change |= o.ventilation.abandonner(*c.ventilation);
    change |= o.oscillation.abandonner(*c.oscillation);
    return change;
}

// Un état de HA vient d'être rangé dans `c` : confirmé, il reste ; sinon l'ordre reste montré.
void ordres_recevoir(OrdresClim& o, const ChampsClim& c, float pas) {
    const bool hors_ligne = *c.mode == "unavailable";
    o.consigne.recevoir(*c.consigne, ordre_nombre_confirme(o.consigne, *c.consigne, pas));
    o.mode.recevoir(*c.mode, *c.mode == o.mode.voulu);
    o.preset.recevoir(*c.preset, preset_confirme(o.preset.voulu, *c.preset));
    o.ventilation.recevoir(*c.ventilation, ventilation_confirmee(o.ventilation.voulu, *c.ventilation));
    o.oscillation.recevoir(*c.oscillation, oscillation_confirmee(o.oscillation.voulu, *c.oscillation));
    if (hors_ligne) ordres_abandonner(o, c);
}

// `options_poussees` : HA envoie aussi préréglage, ventilation et oscillation dès qu'ils changent.
// Vrai pour la clim du blueprint ; une clim de tuile ou de pièce ne part tout de suite qu'à un
// changement de mode ou de consigne (types_mesures, tab5_emplacements.yaml) : un « Éco » réussi
// s'éteindrait à tort, et l'appui suivant le redemanderait au lieu de l'arrêter.
bool ordres_expirer(OrdresClim& o, const ChampsClim& c, uint32_t t, bool options_poussees) {
    bool change = o.consigne.expirer(*c.consigne, t);
    change |= o.mode.expirer(*c.mode, t);
    if (!options_poussees) {
        o.preset.lacher(t);
        o.ventilation.lacher(t);
        o.oscillation.lacher(t);
        return change;
    }
    change |= o.preset.expirer(*c.preset, t);
    change |= o.ventilation.expirer(*c.ventilation, t);
    change |= o.oscillation.expirer(*c.oscillation, t);
    return change;
}

bool ordres_en_attente(const OrdresClim& o) {
    return o.consigne.attend || o.mode.attend || o.preset.attend || o.ventilation.attend || o.oscillation.attend;
}

// La montre des délais : tourne seulement tant qu'un ordre attend. Écran éteint, LVGL est en
// pause : le retour au réel se fait au rallumage, avant qu'on regarde.
constexpr uint32_t kOrdresTicMs = 500;
lv_timer_t* s_ordres_timer = nullptr;
void vue_verifier();
void blueprint_peindre();
void case_peindre_clim(int i);

void ordres_tic(lv_timer_t* timer) {
    vue_verifier();
    const uint32_t t = esphome::millis();
    bool reste = false;
    if (ordres_en_attente(s_ordres)) {
        if (ordres_expirer(s_ordres, champs_blueprint(), t, true)) {
            ESP_LOGW("tab5.clim", "Clim : ordre sans confirmation en %u s, retour a l'etat reel",
                     static_cast<unsigned>(kOrdreMs / 1000));
            s_clim_consigne = *g_clim_ui.consigne_bp;
            blueprint_peindre();
        }
        reste = ordres_en_attente(s_ordres);
    }
    for (int i = 0; i < kCases; i++) {
        ClimTuile* c = s_ct[i];
        if (c == nullptr || !ordres_en_attente(c->ordres)) continue;
        if (ordres_expirer(c->ordres, champs_case(c->etat), t, false)) {
            ESP_LOGW("tab5.clim", "Clim %d : ordre sans confirmation en %u s, retour a l'etat reel", i,
                     static_cast<unsigned>(kOrdreMs / 1000));
            case_peindre_clim(i);
        }
        reste = reste || ordres_en_attente(c->ordres);
    }
    if (reste) return;
    lv_timer_delete(timer);
    s_ordres_timer = nullptr;
}

template <typename T>
void ordre_donner(Ordre<T>& o, T& affiche, const T& v) {
    o.donner(affiche, v, esphome::millis());
    if (s_ordres_timer == nullptr) s_ordres_timer = lv_timer_create(ordres_tic, kOrdresTicMs, nullptr);
}

// La consigne de la clim du blueprint, choisie sur la carte de l'accueil ou dans le popup.
// La valeur d'avant est s_clim_consigne : la carte a déjà écrit clim_target_temp
// (climate_card.yaml), et avant le premier retour de HA ce global vaut 20 par défaut.
void blueprint_consigne_ordre(float t) {
    float* const consigne = g_clim_ui.consigne_bp;
    if (consigne != nullptr) {
        *consigne = s_clim_consigne;
        ordre_donner(s_ordres.consigne, *consigne, t);
    }
    s_clim_consigne = t;
}

// La clim affichée ne répond plus, ou Home Assistant n'est pas là : l'ordre serait perdu,
// l'écran ne le montre pas.
bool vue_sans_ordre() { return champ_vue(ChampClim::MODE) == "unavailable" || ha_injoignable(); }

// Un bouton du popup : son ordre sur la clim affichée, montré tout de suite.
void ordre_vue(ChampClim c, const std::string& v) {
    if (vue_sans_ordre()) return;
    OrdresClim& o = vue_tuile() ? s_ct[s_vue]->ordres : s_ordres;
    std::string& affiche = champ_vue(c);
    switch (c) {
        case ChampClim::MODE: ordre_donner(o.mode, affiche, v); break;
        case ChampClim::PRESET: ordre_donner(o.preset, affiche, v); break;
        case ChampClim::VENTILATION: ordre_donner(o.ventilation, affiche, v); break;
        default: ordre_donner(o.oscillation, affiche, v); break;
    }
    clim_recolorer();
}

// Consigne sur laquelle les boutons − / + du popup comptent : clim_target_temp pour la
// clim du blueprint (comme sa carte), la consigne reçue (ou choisie) pour une tuile.
float vue_consigne_base() {
    if (vue_tuile()) return s_ct[s_vue]->etat.consigne;
    return g_clim_ui.consigne_bp != nullptr ? *g_clim_ui.consigne_bp : NAN;
}

// Titre du popup : de x = 52 (modal_header.yaml) à la croix (80 px à 10 px du bord de la
// carte, 1250 sur le Tab5), avec de l'air : 1080 sur le Tab5.
constexpr int32_t kLargeurTitreClim = kCarteL - 170;

// Positions de la carte OPTIONS (climate_popup.yaml, tout affiché) : titre de section,
// son contenu 26 px dessous ; rangée des préréglages 92 px, bouton 88 px, 10 px entre deux
// boutons, 24 px entre deux sections (sur le Tab5 ; hauteurs ramenées au corps de la carte,
// lot 4 du portage — le titre, en roboto_22, garde ses 26 px).
constexpr int32_t kOptionsY0 = 50;
constexpr int32_t kOptionsSousTitre = 26;
constexpr int32_t kOptionsRangee = hauteur_carte(92);
constexpr int32_t kOptionsBouton = hauteur_carte(88);
constexpr int32_t kOptionsEntreBoutons = hauteur_carte(10);
constexpr int32_t kOptionsEntreSections = hauteur_carte(24);

// Un bouton que la clim affichée sait faire (lettre du tableau de l'ADR-0026).
bool clim_capacite(char lettre) {
    return lettre != '\0' && std::strchr(vue_reglages().capacites, lettre) != nullptr;
}

// Format de la cible : « %.1f » si le pas est fractionnaire (0,5), « %.0f » sinon (1 °F).
bool clim_pas_entier(const ClimReglages& r) {
    return std::fabs(r.pas - std::round(r.pas)) < 0.001f;
}

const char* clim_unite(const ClimReglages& r) {
    return r.fahrenheit ? "\xC2\xB0" "F" : "\xC2\xB0" "C";
}

// Consigne inconnue (capteur HA indisponible = NaN) : « -- », comme au boot — "%.1f"
// écrirait « nan », sans glyphe dans roboto_55_b (popup clim).
void clim_format_consigne(const ClimReglages& r, char* buf, size_t n, float t) {
    if (std::isnan(t)) snprintf(buf, n, "--");
    else snprintf(buf, n, clim_pas_entier(r) ? "%.0f" : "%.1f", t);
}

// La consigne d'une clim sur la tuile − / + et dans sa liste (ADR-0033), la même pour
// toutes les clims : « 21.5 ° », « -- » inconnue. Règle produit : « ° » toujours ; avant le
// 14/10/2026, la clim du blueprint (clim_target) s'écrivait « 20.0 » quand les autres
// avaient « 22.0 ° ». Le popup garde clim_format_consigne (son unité est à côté).
void clim_consigne_zone(const ClimReglages& r, char* buf, size_t n, float t) {
    clim_format_consigne(r, buf, n, t);
    if (std::isnan(t)) return;
    const size_t k = std::strlen(buf);
    snprintf(buf + k, n - k, " \xC2\xB0");
}

// Un pas de plus (sens > 0) ou de moins, borné aux limites de l'appareil.
float consigne_suivante(const ClimReglages& r, float t, int sens) {
    float v = t + (sens < 0 ? -r.pas : r.pas);
    if (v < r.min) v = r.min;
    if (v > r.max) v = r.max;
    return v;
}

// Réglages « min|max|pas|unité|capacités|nom » (climr ou crRT, sans la clé) : lus par
// clim_reglages_lire() (Tab5/socle/tab5_parse.cpp, lot F) ; le nom passe ici par
// texte_ha_copier (glyphes des polices). Moins de 5 champs : rien n'est changé.
int lire_reglages(const char* reste, size_t n, ClimReglages& r) {
    Champ nom{};
    const int k = clim_reglages_lire(reste, n, r, nom);
    if (k == 6) texte_ha_copier(r.nom, sizeof(r.nom), nom.p, nom.n);
    return k;
}

// Carte OPTIONS : les sections qui ont un bouton visible s'empilent depuis le haut, une
// section sans bouton disparaît avec son titre. Dans la rangée flex des préréglages et
// dans la pile des modes, LVGL saute les objets masqués : pas de trou.
void clim_options_empiler() {
    const ClimUI& u = g_clim_ui;
    const bool eco = clim_capacite('e');
    const bool boost = clim_capacite('b');
    const bool silence = clim_capacite('q');
    const bool oscillation = clim_capacite('s');
    const bool brise = clim_capacite('w');
    int32_t y = kOptionsY0;

    const bool presets = eco || boost;
    ui_hidden(u.eco, !eco);
    ui_hidden(u.boost, !boost);
    ui_hidden(u.titre_presets, !presets);
    ui_hidden(u.rangee_presets, !presets);
    if (presets) {
        ui_y(u.titre_presets, y);
        ui_y(u.rangee_presets, y + kOptionsSousTitre);
        y += kOptionsSousTitre + kOptionsRangee + kOptionsEntreSections;
    }

    ui_hidden(u.silence, !silence);
    ui_hidden(u.titre_ventilation, !silence);
    if (silence) {
        ui_y(u.titre_ventilation, y);
        ui_y(u.silence, y + kOptionsSousTitre);
        y += kOptionsSousTitre + kOptionsBouton + kOptionsEntreSections;
    }

    const bool flux = oscillation || brise;
    ui_hidden(u.oscillation, !oscillation);
    ui_hidden(u.brise, !brise);
    ui_hidden(u.titre_flux, !flux);
    if (flux) {
        ui_y(u.titre_flux, y);
        int32_t yb = y + kOptionsSousTitre;
        if (oscillation) {
            ui_y(u.oscillation, yb);
            yb += kOptionsBouton + kOptionsEntreBoutons;
        }
        if (brise) ui_y(u.brise, yb);
    }
}

// Cible du popup et son arc, au format de la clim affichée. Consigne inconnue : « -- »,
// l'arc reste où il est. Un retour de HA ne bouge pas l'arc pendant qu'on le glisse (il
// sauterait sous le doigt), comme celui du popup lumière.
void popup_consigne_ui(float t, bool depuis_ha) {
    const ClimUI& u = g_clim_ui;
    char buf[16];
    clim_format_consigne(vue_reglages(), buf, sizeof(buf), t);
    ui_text(u.consigne_popup, buf);
    if (!std::isfinite(t) || u.arc == nullptr) return;
    if (depuis_ha && lv_obj_has_state(u.arc, LV_STATE_PRESSED)) return;
    lv_arc_set_value(u.arc, tab5_float_vers_int(t, lv_arc_get_min_value(u.arc), lv_arc_get_max_value(u.arc), 0));
}

// Température de la pièce (popup), dans l'unité de la clim affichée ; inconnue : « -- ».
void popup_piece_ui(float p) {
    char buf[20];
    const char* unite = clim_unite(vue_reglages());
    if (std::isnan(p)) snprintf(buf, sizeof(buf), "-- %s", unite);
    else snprintf(buf, sizeof(buf), "%.1f %s", p, unite);
    ui_text(g_clim_ui.piece, buf);
}

// Réglages de la clim affichée sur le popup : bornes de l'arc, unité, titre, boutons.
void popup_reglages_ui(float consigne) {
    const ClimUI& u = g_clim_ui;
    const ClimReglages& r = vue_reglages();

    // Arc : bornes entières qui englobent celles de l'appareil, puis la consigne de
    // nouveau (lv_arc_set_range la ramène dans les anciennes bornes ; aucun des deux
    // n'émet LV_EVENT_VALUE_CHANGED, donc pas de on_value ni d'envoi à HA).
    if (u.arc != nullptr) {
        const int32_t bas = tab5_float_vers_int(std::floor(r.min), kClimBorneBasse, kClimBorneHaute, kClimBorneBasse);
        const int32_t haut = tab5_float_vers_int(std::ceil(r.max), kClimBorneBasse, kClimBorneHaute, kClimBorneHaute);
        if (lv_arc_get_min_value(u.arc) != bas || lv_arc_get_max_value(u.arc) != haut)
            lv_arc_set_range(u.arc, bas, haut);
        if (std::isfinite(consigne)) lv_arc_set_value(u.arc, tab5_float_vers_int(consigne, bas, haut, bas));
    }
    ui_text(u.unite, clim_unite(r));

    // Titre : le nom de la clim dans HA ; sans nom, celui de la pièce de sa tuile ou de la
    // pièce elle-même (les pages du carrousel se distinguent, ADR-0038, ADR-0040), sinon
    // « Climatisation ».
    char piece[49];
    const char* titre = r.nom;
    if (titre[0] == '\0') {
        titre = tuiles_piece_titre(vue_piece_index(), piece, sizeof(piece)) ? piece : tr("Climatisation");
    }
    texte_ha_coupe(u.titre, titre, kLargeurTitreClim);

    // Carte MODE : les modes que l'appareil n'a pas disparaissent (« Éteint » reste).
    ui_hidden(u.mode_froid, !clim_capacite('c'));
    ui_hidden(u.mode_chaud, !clim_capacite('h'));
    ui_hidden(u.mode_sec, !clim_capacite('d'));
    ui_hidden(u.mode_ventilation, !clim_capacite('f'));

    clim_options_empiler();
}

// Pastilles du carrousel (ADR-0038), plus bas : la page de la clim affichée.
void carrousel_pastilles();

// Tout le popup d'après la clim affichée (elle vient de changer) : réglages, cible,
// pièce, couleurs, pastille du carrousel.
void popup_peindre() {
    const float consigne = vue_tuile() ? s_ct[s_vue]->etat.consigne : s_clim_consigne;
    const float piece = vue_tuile() ? s_ct[s_vue]->etat.piece : s_clim_piece;
    popup_reglages_ui(consigne);
    popup_consigne_ui(consigne, false);
    popup_piece_ui(piece);
    clim_recolorer();
    carrousel_pastilles();
}

bool popup_visible() {
    const lv_obj_t* p = g_clim_ui.popup;
    return p != nullptr && !lv_obj_is_hidden(p);
}

// Popup refermé sans sa croix ni son voile (retour à l'accueil par inactivité, « Aller à
// l'écran ») alors qu'il montrait une tuile : la clim affichée redevient celle du
// blueprint, avant qu'un retour de HA ne soit rangé au mauvais endroit.
void vue_verifier() {
    if (s_vue < 0 || popup_visible()) return;
    s_vue = -1;
    popup_peindre();
}

// Carte de l'accueil (la tuile − / +) : la cible de la clim du blueprint, au format de son
// pas, avec « ° » comme les autres clims.
void carte_consigne_ui(float t) {
    char buf[16];
    clim_consigne_zone(s_clim, buf, sizeof(buf), t);
    ui_text(g_clim_ui.consigne_carte, buf);
}

// Geste sur la consigne du popup : affichage tout de suite, envoi au débounce de la clim
// affichée — celle du blueprint relit clim_target_temp (tab5_debounce_clim_temp), une
// tuile sa clé et sa valeur gardées ici (tab5_debounce_clim_tuile) : un popup fermé
// avant la fin du débounce envoie quand même à la bonne clim.
void consigne_geste(float t) {
    const ClimUI& u = g_clim_ui;
    if (vue_sans_ordre()) return;
    if (vue_tuile()) {
        ordre_donner(s_ct[s_vue]->ordres.consigne, s_ct[s_vue]->etat.consigne, t);
        std::memcpy(s_attente.cle, s_vue_cle, sizeof(s_attente.cle));
        s_attente.valeur = t;
        popup_consigne_ui(t, false);
        if (u.debounce_tuile != nullptr) u.debounce_tuile();
        reglables_clim_changee();  // la même consigne sur la tuile − / + quand elle y est
        return;
    }
    blueprint_consigne_ordre(t);
    popup_consigne_ui(t, false);
    if (u.debounce_blueprint != nullptr) u.debounce_blueprint();
}

// Couleur d'une cible selon le mode : bleu en froid, rouge en chaud, blanc sinon.
uint32_t couleur_consigne(const std::string& mode) {
    if (mode == "cool") return UIColor.CLIM_COOL_ACTIVE;
    if (mode == "heat") return UIColor.CLIM_HEAT_ACTIVE;
    return UIColor.TEXT_PRIMARY;
}

// Icône d'une clim sur la tuile − / + et dans sa liste : la couleur de la consigne en
// froid ou en chaud, discrète éteinte, grisée hors ligne, verte dans un autre mode.
uint32_t couleur_icone_carte(const std::string& mode) {
    if (mode == "cool" || mode == "heat") return couleur_consigne(mode);
    if (mode == "off") return UIColor.TEXT_DIM;
    if (mode == "unavailable" || mode == "unknown") return UIColor.INACTIVE;
    return UIColor.SUCCESS;
}

// L'état de la clim du blueprint a changé (HA, ou un ordre sans confirmation) : la carte de
// l'accueil, le popup s'il la montre, la tuile − / + et la roue.
void blueprint_peindre() {
    carte_consigne_ui(s_clim_consigne);
    // Le popup montre une clim de tuile : il n'est pas à elle.
    if (!vue_tuile()) {
        popup_consigne_ui(s_clim_consigne, true);
        popup_piece_ui(s_clim_piece);
    }
    clim_recolorer();
    reglables_clim_changee();  // sa ligne de la liste de la tuile − / + (ADR-0033)
    roue_clim_changee();
}

// La même chose pour la clim de tuile ou de pièce de la case `i`.
void case_peindre_clim(int i) {
    if (vue_tuile() && s_vue == i) {
        popup_consigne_ui(s_ct[i]->etat.consigne, true);
        popup_piece_ui(s_ct[i]->etat.piece);
        clim_recolorer();
    }
    reglables_clim_changee();  // sa consigne sur la tuile − / + quand elle y est
    roue_clim_changee();
}

}  // namespace

ClimUI g_clim_ui;

void clim_reglages_recu(const char* reste, size_t n) {
    const int k = lire_reglages(reste, n, s_clim);
    if (k < 5) {
        ESP_LOGW("tab5.clim", "Reglages de la clim illisibles (%d champs) : ignores", k);
        return;
    }
    ESP_LOGI("tab5.clim", "Reglages de la clim : %.1f-%.1f, pas %.2f, %s, [%s]",
             s_clim.min, s_clim.max, s_clim.pas, s_clim.fahrenheit ? "F" : "C", s_clim.capacites);
    vue_verifier();
    roue_clim_changee();
    // Carte de l'accueil : format de la cible. Consigne pas encore reçue : les labels
    // gardent leur texte de démarrage (tab5_maj_clim suit juste après).
    if (!std::isnan(s_clim_consigne)) carte_consigne_ui(s_clim_consigne);
    // Popup : seulement s'il montre la clim du blueprint.
    if (vue_tuile()) return;
    popup_reglages_ui(s_clim_consigne);
    if (!std::isnan(s_clim_consigne)) popup_consigne_ui(s_clim_consigne, true);
    if (!std::isnan(s_clim_piece)) popup_piece_ui(s_clim_piece);
}

bool clim_tuile_recu(const char* cle, size_t n_cle, const char* reste, size_t n_reste) {
    if (n_cle != 4) return false;
    const bool reglages = std::strncmp(cle, kCleReglagesTuile, 2) == 0;
    const bool etat = std::strncmp(cle, kCleEtatTuile, 2) == 0;
    if (!reglages && !etat) return false;
    // « crpR » / « cepR » : la clim de la pièce R (ADR-0040) ; « crRT » / « ceRT » : celle
    // de la tuile tRT. Un firmware d'avant l'ADR-0040 ignore « p » (chiffre attendu). Pièce
    // R de 0 à 9 (ADR-0066 lot A : modele_ha::piece_index), élément T = 0 … 9 puis a … j
    // (lot B : tuile_index) ; un firmware d'avant l'ADR-0066 ignore « a » … « j ».
    const bool piece = cle[2] == kPrefixePiece;
    int r = 0, t = -1;
    if (!modele_ha::piece_index(piece ? cle[3] : cle[2], r)) return false;
    if (!piece && (!modele_ha::tuile_index(cle[3], t) || t >= kTuilesMax)) return false;
    const int i = piece ? kCasesTuiles + r : r * kTuilesMax + t;
    ClimTuile* c = case_clim(i, true);
    if (c == nullptr) return true;  // pas de mémoire : ignorée (journal de case_clim)
    vue_verifier();
    const bool affichee = vue_tuile() && s_vue == i;
    if (reglages) {
        // Défauts de la 3.2 pour une clim encore inconnue, ses derniers réglages sinon.
        ClimReglages lu = c->reglages.recu ? c->reglages : ClimReglages{};
        const int k = lire_reglages(reste, n_reste, lu);
        if (k < 5) {
            ESP_LOGW("tab5.clim", "Reglages de la clim %.4s illisibles (%d champs) : ignores", cle, k);
            return true;
        }
        c->reglages = lu;
        ESP_LOGI("tab5.clim", "Reglages de la clim %.4s : %.1f-%.1f, pas %.2f, %s, [%s]", cle,
                 lu.min, lu.max, lu.pas, lu.fahrenheit ? "F" : "C", lu.capacites);
        // Tuile : son bouton apparaît (l'appui ouvre le popup). Tuile ou pièce : la clim
        // « d'ici » de la tuile − / + (clim_ref_ici) peut devenir celle-ci.
        if (!piece) tuiles_repeindre(r, t);
        reglables_clim_changee();
        roue_clim_changee();
        if (affichee) popup_peindre();
        else carrousel_pastilles();  // une page de plus (ou un nom changé) dans le carrousel
        return true;
    }
    clim_etat_lire(reste, n_reste, c->etat);  // Tab5/socle/tab5_parse.cpp (lot F)
    ordres_recevoir(c->ordres, champs_case(c->etat), c->reglages.pas);
    case_peindre_clim(i);
    return true;
}

bool clim_tuile_connue(int r, int t) {
    const ClimTuile* c = tuile_clim(r, t, false);
    return c != nullptr && c->reglages.recu;
}

bool clim_afficher_tuile(int r, int t) {
    if (!clim_tuile_connue(r, t)) return false;
    s_vue = r * kTuilesMax + t;
    std::memcpy(s_vue_cle, modele_ha::tuile_cle(r, t).s, sizeof(s_vue_cle));
    popup_peindre();
    return true;
}

void clim_afficher_blueprint() {
    if (s_vue < 0) return;
    s_vue = -1;
    popup_peindre();
}

void clim_tuile_oublier(int r, int t) {
    ClimTuile* c = tuile_clim(r, t, false);
    if (c == nullptr) return;
    *c = ClimTuile();
    // Une consigne en attente irait à l'appareil qui a pris sa place : elle ne part pas.
    if (std::strcmp(s_attente.cle, modele_ha::tuile_cle(r, t).s) == 0) s_attente = Attente{};
    roue_clim_changee();
    reglables_clim_changee();  // la clim « d'ici » de la tuile − / + a pu changer
    if (s_vue != r * kTuilesMax + t) {
        carrousel_pastilles();  // une page de moins dans le carrousel
        return;
    }
    if (popup_visible()) animate_popup_close(g_clim_ui.popup);
    s_vue = -1;
    popup_peindre();
}

bool clim_piece_connue(int r) {
    const ClimTuile* c = piece_clim(r, false);
    return c != nullptr && c->reglages.recu;
}

bool clim_afficher_piece(int r) {
    if (!clim_piece_connue(r)) return false;
    s_vue = kCasesTuiles + r;
    cle_piece(r, s_vue_cle);
    popup_peindre();
    return true;
}

void clim_ref_pas(const ClimRef& ref, int sens) {
    if (ref.r < 0) return;  // la clim du blueprint : clim_target (climate_card.yaml)
    if (ha_injoignable()) return;  // l'ordre serait perdu
    ClimTuile* c = ref_clim(ref.r, ref.t);
    if (c == nullptr || !c->reglages.recu || std::isnan(c->etat.consigne)) return;  // inconnue : rien
    const float v = consigne_suivante(c->reglages, c->etat.consigne, sens);
    ordre_donner(c->ordres.consigne, c->etat.consigne, v);
    // Même chemin que le popup sur une clim de tuile : clé et valeur gardées pour
    // tab5_debounce_clim_tuile, qui envoie « tRT » ou « cpR » / consigne 250 ms après le
    // dernier appui.
    if (ref.t < 0) cle_piece(ref.r, s_attente.cle);
    else std::memcpy(s_attente.cle, modele_ha::tuile_cle(ref.r, ref.t).s, sizeof(s_attente.cle));
    s_attente.valeur = v;
    const int i = ref.t < 0 ? kCasesTuiles + ref.r : ref.r * kTuilesMax + ref.t;
    if (vue_tuile() && s_vue == i) popup_consigne_ui(v, false);
    if (g_clim_ui.debounce_tuile != nullptr) g_clim_ui.debounce_tuile();
    reglables_clim_changee();
}

void clim_ordres_oublier(const ClimRef& ref) {
    if (ref.r < 0) {
        if (!ordres_en_attente(s_ordres)) return;
        ordres_abandonner(s_ordres, champs_blueprint());
        s_clim_consigne = *g_clim_ui.consigne_bp;
        blueprint_peindre();
        return;
    }
    ClimTuile* c = ref_clim(ref.r, ref.t);
    if (c == nullptr || !ordres_en_attente(c->ordres)) return;
    // Ses options restent montrées : HA ne redirait pas tout de suite qu'elles ont réussi
    // (ordres_expirer). Le prochain état reçu fait foi.
    OrdresClim& o = c->ordres;
    o.preset.attend = o.ventilation.attend = o.oscillation.attend = false;
    ordres_abandonner(o, champs_case(c->etat));
    case_peindre_clim(ref.t < 0 ? kCasesTuiles + ref.r : ref.r * kTuilesMax + ref.t);
}

void clim_piece_oublier(int r) {
    ClimTuile* c = piece_clim(r, false);
    if (c == nullptr) return;
    *c = ClimTuile();
    char cle[4];
    cle_piece(r, cle);
    // Une consigne en attente irait à une clim que la pièce n'a plus : elle ne part pas.
    if (std::strcmp(s_attente.cle, cle) == 0) s_attente = Attente{};
    roue_clim_changee();
    reglables_clim_changee();  // la clim « d'ici » de la tuile − / + a pu changer
    if (s_vue != kCasesTuiles + r) {
        carrousel_pastilles();  // une page de moins dans le carrousel
        return;
    }
    if (popup_visible()) animate_popup_close(g_clim_ui.popup);
    s_vue = -1;
    popup_peindre();
}

uint32_t clim_ref_carte(const ClimRef& ref, char* buf, size_t n, uint32_t& couleur_valeur) {
    const ClimTuile* c = ref.r < 0 ? nullptr : ref_clim(ref.r, ref.t);
    static const std::string kSansMode;
    const ClimReglages& g = c != nullptr ? c->reglages : s_clim;
    clim_consigne_zone(g, buf, n, c != nullptr ? c->etat.consigne : NAN);
    const std::string& mode = c != nullptr ? c->etat.mode : kSansMode;
    couleur_valeur = couleur_consigne(mode);
    return couleur_icone_carte(mode);
}

const char* clim_affichee_cle() {
    vue_verifier();
    return vue_tuile() ? s_vue_cle : "clim";
}

void clim_popup_consigne(float t) { consigne_geste(t); }

void clim_popup_relacher() {
    if (vue_sans_ordre()) popup_consigne_ui(vue_consigne_base(), false);
}

void clim_popup_pas(int sens) {
    const float base = vue_consigne_base();
    if (std::isnan(base)) return;  // consigne inconnue : l'arc la choisit
    consigne_geste(consigne_suivante(vue_reglages(), base, sens));
}

void clim_popup_mode(const char* mode) {
    ordre_vue(ChampClim::MODE, mode);
    reglables_clim_changee();  // l'icône de la clim sur la tuile − / + prend la couleur du mode
}

// Bascules : actif sous tous ses noms (clim_*_actif) → retour à none / auto / stop ; sinon
// le nom de la Daikin (away, boost, quiet, swing, windnice), que le blueprint traduit.
void clim_popup_preset(const char* bouton) {
    std::string p = champ_vue(ChampClim::PRESET);
    p = clim_preset_actif(p, bouton) ? std::string("none") : std::string(bouton);
    ordre_vue(ChampClim::PRESET, p);
}

void clim_popup_silence() {
    std::string f = champ_vue(ChampClim::VENTILATION);
    f = clim_silence_actif(f) ? std::string("auto") : std::string("quiet");
    ordre_vue(ChampClim::VENTILATION, f);
}

void clim_popup_oscillation() {
    std::string s = champ_vue(ChampClim::OSCILLATION);
    s = clim_oscillation_actif(s) ? std::string("stop") : std::string("swing");
    ordre_vue(ChampClim::OSCILLATION, s);
}

void clim_popup_brise() {
    std::string s = champ_vue(ChampClim::OSCILLATION);
    s = (s == "windnice") ? std::string("stop") : std::string("windnice");
    ordre_vue(ChampClim::OSCILLATION, s);
}

const std::string& clim_affichee_preset() { return champ_vue(ChampClim::PRESET); }
const std::string& clim_affichee_ventilation() { return champ_vue(ChampClim::VENTILATION); }
const std::string& clim_affichee_oscillation() { return champ_vue(ChampClim::OSCILLATION); }

const char* clim_tuile_attente_cle() { return s_attente.cle; }

std::string clim_tuile_attente_texte() { return clim_consigne_texte(s_attente.valeur); }

// ─── Carrousel des clims (ADR-0038) ──────────────────────────────────────────────
// Le popup a une page par clim que la tablette connaît (clims_enumerer, la seule liste) :
// la page est la clim affichée (s_vue), rien d'autre n'est gardé. Glisser à gauche ou à
// droite affiche la suivante ou la précédente, en boucle (reglages_page_voisine,
// tab5_core.cpp) ; les pastilles du bas (pagination_afficher, celles de la carte
// centrale) disent laquelle. Changement de page instantané, sans glissement ni fondu
// (préférence d'Axel, AGENTS.md). Une seule clim : ni pastilles ni glisse.

namespace {

// Toutes les clims possibles : celle du blueprint, une par tuile et une par pièce (la clim
// de la section « Pièce R » du blueprint, ADR-0040), dix pièces au plus de vingt éléments
// (ADR-0066).
constexpr int kClimsConnues = 1 + kPiecesMax * kTuilesMax + kPiecesMax;

// La liste entière, que lisent la clim d'ici et la famille « Clims ▸ » de la roue
// (clims_toutes) : statique, pas sur la pile de la boucle (kClimsConnues ClimRef de trois
// int8_t, 3 octets chacun).
ClimRef s_toutes[kClimsConnues];

bool meme_nom(const char* a, const char* b) {
    return a != nullptr && b != nullptr && a[0] != '\0' && std::strcmp(a, b) == 0;
}

const char* ref_nom(const ClimRef& c) {
    if (c.r < 0) return s_clim.nom;
    const ClimTuile* ct = c.t < 0 ? piece_clim(c.r, false) : tuile_clim(c.r, c.t, false);
    return ct != nullptr ? ct->reglages.nom : nullptr;
}

// Affiche la clim `c` dans le popup. Une sorte de clim de plus = un cas ici.
bool clim_ref_afficher(const ClimRef& c) {
    if (c.r < 0) {
        clim_afficher_blueprint();
        return true;
    }
    if (c.t < 0) return clim_afficher_piece(c.r);  // la clim de la pièce (ADR-0040)
    return clim_afficher_tuile(c.r, c.t);
}

// Rang de la clim affichée dans `l` : elle-même, sinon celle du même nom (le doublon
// écarté par clims_enumerer, ouvert par sa tuile) ; -1 si elle n'y est pas (au-delà des
// kClimPastilles premières : aucune pastille allumée).
int carrousel_rang(const ClimRef* l, int n) {
    const int r = vue_piece_index();
    const int t = vue_tuile_index();
    for (int i = 0; i < n; i++)
        if (l[i].r == r && l[i].t == t) return i;
    const char* nom = vue_reglages().nom;
    for (int i = 0; i < n; i++)
        if (meme_nom(ref_nom(l[i]), nom)) return i;
    return -1;
}

void carrousel_pastilles() {
    const ClimUI& u = g_clim_ui;
    if (u.pastilles_cadre == nullptr) return;
    ClimRef l[kClimPastilles];
    const int n = clims_enumerer(l, kClimPastilles);
    ui_hidden(u.pastilles_cadre, n < 2);
    for (int i = 0; i < kClimPastilles; i++) ui_hidden(u.pastilles[i], i >= n);
    if (n >= 2) pagination_afficher(u.pastilles, kClimPastilles, carrousel_rang(l, n));
}

// LV_EVENT_GESTURE du popup (clim_carrousel_preparer), comme les pages des Réglages
// (tab5_reglages.cpp) : gauche = clim suivante, droite = précédente. L'arc glissé de côté
// règle la consigne, ce n'est pas une page. lv_indev_wait_release() : le lever du doigt
// qui suit ne déclenche rien (ni le bouton où le geste est parti, ni un appui long).
void carrousel_geste(lv_event_t* /*e*/) {
    lv_indev_t* const indev = lv_indev_active();
    if (indev == nullptr) return;
    const lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT) return;
    for (lv_obj_t* o = lv_indev_get_active_obj(); o != nullptr && o != g_clim_ui.popup; o = lv_obj_get_parent(o)) {
        if (lv_obj_check_type(o, &lv_arc_class)) return;
    }
    ClimRef l[kClimPastilles];
    const int n = clims_enumerer(l, kClimPastilles);
    if (n < 2) return;
    lv_indev_wait_release(indev);
    clim_ref_afficher(l[reglages_page_voisine(carrousel_rang(l, n), n, dir == LV_DIR_LEFT)]);
    carrousel_pastilles();
}

}  // namespace

int clims_enumerer(ClimRef* out, int max) {
    if (out == nullptr || max <= 0) return 0;
    if (max > kClimsConnues) max = kClimsConnues;
    int n = 0;
    // Une clim du même nom qu'une clim déjà listée n'a pas sa page (même appareil). Les noms
    // relus par ref_nom, pas copiés : aucun tableau de kClimsConnues pointeurs sur la pile.
    auto ajouter = [&](int r, int t, int piece, const char* nom) {
        if (n >= max) return;
        for (int i = 0; i < n; i++)
            if (meme_nom(ref_nom(out[i]), nom)) return;
        out[n++] = ClimRef{static_cast<int8_t>(r), static_cast<int8_t>(t), static_cast<int8_t>(piece)};
    };
    // 1. La clim du blueprint (la carte de l'accueil), sauf si HA l'a déclarée absente.
    if (!zone_absente(Zone::CLIM)) ajouter(-1, -1, -1, s_clim.nom);
    // 2. Les clims des tuiles cli sans l'option m (ADR-0027), réglages reçus. Une pièce
    // R ≥ N (nombre de pièces choisi dans HA, ADR-0066) n'existe pas à l'écran.
    const int nb_pieces = tuiles_pieces_nombre();
    for (int r = 0; r < nb_pieces; r++)
        for (int t = 0; t < kTuilesMax; t++) {
            const ClimTuile* c = tuile_clim(r, t, false);
            if (c != nullptr && c->reglages.recu) ajouter(r, t, r, c->reglages.nom);
        }
    // 3. La clim de chaque pièce (section « Pièce R » du blueprint, ADR-0040), réglages
    // reçus (crpR) ; t = -1. Après les tuiles : la même clim posée aussi sur une tuile de
    // la pièce (même nom) n'a qu'une page, celle de la tuile.
    for (int r = 0; r < nb_pieces; r++) {
        const ClimTuile* c = piece_clim(r, false);
        if (c != nullptr && c->reglages.recu) ajouter(r, -1, r, c->reglages.nom);
    }
    return n;
}

int clims_toutes(const ClimRef*& l) {
    l = s_toutes;
    return clims_enumerer(s_toutes, kClimsConnues);
}

void clim_carrousel_preparer() {
    lv_obj_t* const p = g_clim_ui.popup;
    if (p == nullptr) return;
    // Geste arrêté au popup : sinon LVGL le remonte jusqu'à page_main, qui changerait les
    // prévisions ou la pièce derrière (handle_swipe_gesture, tab5_central.cpp).
    lv_obj_set_gesture_bubble(p, false);
    // [AI-WARNING] tab5_clim_ui est relancé par tab5_zones_apply après chaque réponse de
    // HA : sans ce retrait, un rappel de plus à chaque fois, et un glissement sautait
    // autant de pages (vu dans le rendu hors tablette du 09/10/2026, deux pages par geste).
    lv_obj_remove_event_cb(p, carrousel_geste);
    lv_obj_add_event_cb(p, carrousel_geste, LV_EVENT_GESTURE, nullptr);
    carrousel_pastilles();
}

bool clim_ref_ici(ClimRef& out) {
    // Toutes les clims, pas les kClimPastilles du carrousel : au-delà de huit, la clim d'une
    // pièce de la fin de la liste n'y était pas, et sa tuile − / + et sa roue retombaient sur
    // celle du blueprint ou sur aucune (relecture de l'ADR-0066, 18/10/2026).
    const ClimRef* l = nullptr;
    const int n = clims_toutes(l);
    // Une seule : elle ; plusieurs : celle de la pièce affichée en mode HA, sinon celle du
    // blueprint (règle pure, testée sur PC : modele_ha::clim_ici_rang).
    const int i = modele_ha::clim_ici_rang(l, n, tuiles_piece_mode_ha());
    if (i < 0) return false;
    out = l[i];
    return true;
}

bool clim_ref_choisir(ClimRef& out) {
    // La clim d'ici (la même que la tuile − / +) ; sinon, plusieurs clims et ni la pièce ni
    // le blueprint n'en ont : la première de la liste, pour que le toucher de la
    // température ouvre quand même une roue.
    if (clim_ref_ici(out)) return true;
    ClimRef l[1];
    if (clims_enumerer(l, 1) == 0) return false;
    out = l[0];
    return true;
}

bool clim_carrousel_ouvrir_sur(const ClimRef& c) {
    if (g_clim_ui.popup == nullptr) return false;
    if (!clim_ref_afficher(c)) return false;
    carrousel_pastilles();
    animate_popup_open(g_clim_ui.popup);
    return true;
}

bool clim_temperature_ouvrir(lv_obj_t* ancre) {
    ClimRef c;
    if (!clim_ref_choisir(c)) return false;  // aucune clim : la liste de la tuile − / +
    // Sa roue (ADR-0048) ; sans réglages reçus (la clim du blueprint avant climr), le
    // carrousel sur elle, comme avant.
    if (clim_roue_ouvrir(c, ancre)) return true;
    return clim_carrousel_ouvrir_sur(c);
}

float clim_consigne_suivante(float t, int sens) {
    return ha_injoignable() ? t : consigne_suivante(s_clim, t, sens);  // l'ordre serait perdu
}

std::string clim_consigne_texte(float t) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%.2f", t);
    // « 21.50 » → « 21.5 », « 72.00 » → « 72 » (« nan » reste « nan »).
    if (std::strchr(buf, '.') != nullptr) {
        size_t n = std::strlen(buf);
        while (n > 0 && buf[n - 1] == '0') buf[--n] = '\0';
        if (n > 0 && buf[n - 1] == '.') buf[--n] = '\0';
    }
    return std::string(buf);
}

bool clim_eco_actif(const std::string& preset) {
    return preset == "eco" || preset == "away";
}

bool clim_silence_actif(const std::string& fan) {
    return fan == "quiet" || fan == "silence" || fan == "Silence" || fan == "low";
}

bool clim_oscillation_actif(const std::string& swing) {
    return swing == "swing" || swing == "on" || swing == "both" || swing == "vertical" ||
           swing == "3d" || swing == "horizontal";
}

bool clim_preset_actif(const std::string& preset, const char* bouton) {
    return std::strcmp(bouton, "away") == 0 ? clim_eco_actif(preset) : preset == bouton;
}

// ─── Cible, températures et couleurs ─────────────────────────────────────────────

// Carte de l'accueil (climate_card.yaml) : label de la cible, sans arc (arc nullptr) ;
// une consigne inconnue s'écrit « -- » et l'arc reste où il est.
void update_clim_target_ui(lv_obj_t* lbl_target, lv_obj_t* arc, float target) {
    if (lbl_target == nullptr) return;
    // Consigne inconnue (« -- ») : − et + n'ont rien à compter, ce n'est pas un ordre.
    if (std::isfinite(target)) blueprint_consigne_ordre(target);
    char buf[16];
    clim_consigne_zone(s_clim, buf, sizeof(buf), target);
    ui_text(lbl_target, buf);
    if (!std::isfinite(target)) return;
    if (arc != nullptr)
        lv_arc_set_value(arc, tab5_float_vers_int(target, lv_arc_get_min_value(arc), lv_arc_get_max_value(arc), 0));
}

void clim_blueprint_recu(float consigne, float piece) {
    if (g_clim_ui.consigne_carte == nullptr) return;
    vue_verifier();
    // Les globals portent déjà l'état reçu : un ordre pas encore confirmé y reprend sa place.
    if (g_clim_ui.consigne_bp != nullptr) {
        ordres_recevoir(s_ordres, champs_blueprint(), s_clim.pas);
        consigne = *g_clim_ui.consigne_bp;
    }
    s_clim_consigne = consigne;
    s_clim_piece = piece;
    blueprint_peindre();
}

const char* clim_nom() { return s_clim.nom; }

uint32_t clim_carte_valeur(char* buf, size_t n, uint32_t& couleur_valeur) {
    clim_consigne_zone(s_clim, buf, n, s_clim_consigne);
    static const std::string kSansMode;
    const std::string& mode = g_clim_ui.mode_bp != nullptr ? *g_clim_ui.mode_bp : kSansMode;
    couleur_valeur = couleur_consigne(mode);
    return couleur_icone_carte(mode);
}

// Un bouton du popup : son icône à la couleur de l'état et, actif, un contour et un mot à la
// couleur d'accent, comme l'option choisie des Réglages (choix_peindre). Jusqu'au 27/12/2026,
// l'icône seule disait l'état : contraste de 1,3 à 1,8 en général. Contour
// rentré dans le bouton, pas une bordure plus large : elle décalerait l'icône et le mot.
// Éteint : les propriétés locales sont retirées, le style du thème revient.
constexpr int32_t kContourActif = 4;
static void bouton_peindre(lv_obj_t* icone, bool actif, uint32_t couleur_active, uint32_t couleur_inactive) {
    if (icone == nullptr) return;
    ui_text_color(icone, actif ? couleur_active : couleur_inactive);
    lv_obj_t* const bouton = lv_obj_get_parent(icone);
    lv_obj_t* const mot = lv_obj_get_child(bouton, 1);  // l'icône, puis le mot
    if (actif) {
        ui_style_couleur(bouton, LV_STYLE_OUTLINE_COLOR, UIColor.ACCENT);
        ui_style_num(bouton, LV_STYLE_OUTLINE_OPA, LV_OPA_COVER);
        ui_style_num(bouton, LV_STYLE_OUTLINE_PAD, -kContourActif);
        ui_style_num(bouton, LV_STYLE_OUTLINE_WIDTH, kContourActif);
        ui_text_color(mot, UIColor.ACCENT);
        return;
    }
    for (lv_style_prop_t p : {LV_STYLE_OUTLINE_COLOR, LV_STYLE_OUTLINE_OPA, LV_STYLE_OUTLINE_PAD, LV_STYLE_OUTLINE_WIDTH})
        lv_obj_remove_local_style_prop(bouton, p, LV_PART_MAIN);
    if (mot != nullptr) lv_obj_remove_local_style_prop(mot, LV_STYLE_TEXT_COLOR, LV_PART_MAIN);
}

void clim_recolorer() {
    const ClimUI& u = g_clim_ui;
    if (u.icone_froid == nullptr) return;

    // « Chaud » est aussi un blanc de lampe (« Warm » en anglais) : le mode de la clim a
    // sa propre traduction (« Heat »), clé « clim|Chaud » (lot 4).
    ui_text(u.libelle_chaud, tr_ctx("clim", "Chaud"));

    // Cible de la carte de l'accueil : la clim du blueprint, quoi que montre le popup.
    // Bleu si froid, rouge si chaud, blanc sinon.
    static const std::string kSansMode;
    ui_text_color(u.consigne_carte, couleur_consigne(u.mode_bp != nullptr ? *u.mode_bp : kSansMode));

    // Popup : la clim affichée.
    const std::string& mode = champ_vue(ChampClim::MODE);
    const std::string& preset = champ_vue(ChampClim::PRESET);
    const std::string& fan = champ_vue(ChampClim::VENTILATION);
    const std::string& swing = champ_vue(ChampClim::OSCILLATION);
    ui_text_color(u.consigne_popup, couleur_consigne(mode));

    // Mode (Cool/Heat/Dry/Fan/Off). Autre mode (heat_cool, auto… : pas de bouton,
    // ADR-0026) : aucun ne s'allume, plutôt que « Éteint » sur une clim qui tourne. Hors
    // ligne ou état inconnu : aucun non plus, on ne sait pas si elle est éteinte (27/12/2026).
    const bool eteint = mode == "off";
    bouton_peindre(u.icone_froid, mode == "cool", UIColor.CLIM_COOL_ACTIVE, UIColor.CLIM_COOL_INACTIVE);
    bouton_peindre(u.icone_chaud, mode == "heat", UIColor.CLIM_HEAT_ACTIVE, UIColor.CLIM_HEAT_INACTIVE);
    bouton_peindre(u.icone_sec, mode == "dry", UIColor.CLIM_COOL_ACTIVE, UIColor.CLIM_COOL_INACTIVE);
    bouton_peindre(u.icone_ventilation, mode == "fan_only", UIColor.CLIM_ECO, UIColor.CLIM_TRACK_INACTIVE);
    bouton_peindre(u.icone_eteint, eteint, UIColor.CLIM_OFF_ACTIVE, UIColor.CLIM_OFF_INACTIVE);

    // Actif ou non : clim_*_actif(), les mêmes que les bascules du popup et que les
    // listes du blueprint (ADR-0026, tests/test_clim.py). Éco : eco ou away ; Boost :
    // boost ; Silence : quiet, silence, Silence, low ; Oscillation : swing, on, both,
    // vertical, 3d, horizontal (windnice exclu : bouton « Brise » séparé, Daikin Onecta).
    bouton_peindre(u.icone_eco, clim_eco_actif(preset), UIColor.CLIM_ECO, UIColor.CLIM_TRACK_INACTIVE);
    bouton_peindre(u.icone_boost, preset == "boost", UIColor.CLIM_HEAT_ACTIVE, UIColor.CLIM_TRACK_INACTIVE);
    bouton_peindre(u.icone_silence, clim_silence_actif(fan), UIColor.CLIM_COOL_ACTIVE, UIColor.CLIM_TRACK_INACTIVE);
    bouton_peindre(u.icone_oscillation, clim_oscillation_actif(swing), UIColor.CLIM_COOL_ACTIVE, UIColor.CLIM_TRACK_INACTIVE);
    bouton_peindre(u.icone_brise, swing == "windnice", UIColor.CLIM_COOL_ACTIVE, UIColor.CLIM_TRACK_INACTIVE);
}

// Roue d'actions rapides (ADR-0036, tab5_tuiles_roue.cpp) : les modes qu'elle offre sont ceux que
// HA a poussés pour cette clim (climr pour celle du blueprint, crRT pour une tuile, crpR
// pour une pièce, ADR-0048) ; les capacités par défaut de la 3.2 ne comptent pas (rien
// reçu : pas de roue, le popup).
const char* clim_capacites_connues(int r, int t) {
    if (r < 0) return s_clim.recu ? s_clim.capacites : nullptr;
    const ClimTuile* c = ref_clim(r, t);
    return (c != nullptr && c->reglages.recu) ? c->reglages.capacites : nullptr;
}

const char* clim_mode_connu(int r, int t) {
    if (r < 0) return g_clim_ui.mode_bp != nullptr ? g_clim_ui.mode_bp->c_str() : "";
    const ClimTuile* c = ref_clim(r, t);
    return c != nullptr ? c->etat.mode.c_str() : "";
}

void clim_tete(int r, int t, ClimTete& out) {
    out = ClimTete{};
    const ClimTuile* c = r < 0 ? nullptr : ref_clim(r, t);
    const ClimReglages& g = c != nullptr ? c->reglages : s_clim;
    const char* mode = clim_mode_connu(r, t);
    const float piece = r < 0 ? s_clim_piece : (c != nullptr ? c->etat.piece : NAN);
    const float consigne = r < 0 ? (g_clim_ui.consigne_bp != nullptr ? *g_clim_ui.consigne_bp : NAN)
                                 : (c != nullptr ? c->etat.consigne : NAN);
    // Nom : comme le titre du popup (popup_reglages_ui).
    if (g.nom[0] != '\0') snprintf(out.nom, sizeof(out.nom), "%s", g.nom);
    else if (r < 0 || !tuiles_piece_titre(r, out.nom, sizeof(out.nom)))
        snprintf(out.nom, sizeof(out.nom), "%s", tr("Climatisation"));
    // Consigne comme celles de la roue (clim_roue_consignes : « 21.5° »), « -- » inconnue.
    char buf[8];
    clim_format_consigne(g, buf, sizeof(buf), consigne);
    if (std::isnan(consigne)) snprintf(out.consigne, sizeof(out.consigne), "%s", buf);
    else snprintf(out.consigne, sizeof(out.consigne), "%s\xC2\xB0", buf);
    // Ligne d'état et couleur comme la carte d'une tuile cli (vue_def, tab5_tuiles.cpp) :
    // rien reçu « -- », hors ligne grisé, sinon la température de la pièce.
    const bool vide = mode[0] == '\0';
    const bool hors_ligne = std::strcmp(mode, "unavailable") == 0 || std::strcmp(mode, "unknown") == 0;
    out.actif = !vide && !hors_ligne && std::strcmp(mode, "off") != 0;
    if (vide || hors_ligne) {
        snprintf(out.ligne, sizeof(out.ligne), "%s", vide ? "--" : tr("Hors ligne"));
        out.couleur = UIColor.INACTIVE;
        return;
    }
    if (!std::isnan(piece)) snprintf(out.ligne, sizeof(out.ligne), "%.1f \xC2\xB0", piece);
    else snprintf(out.ligne, sizeof(out.ligne), "%s", out.actif ? "--" : tr("Éteint"));
    out.couleur = couleur_icone_carte(mode);
}

namespace {

// Clim que vise la roue : réglages reçus, consigne et bascules de la clim du blueprint
// (r < 0 : ses globals, comme sa carte), de celle de la tuile tRT ou de la pièce r (t < 0). Faux si HA n'a pas
// poussé ses réglages (la roue ne lui offre alors rien de plus que le popup).
struct ClimRoue {
    const ClimReglages* reglages = nullptr;
    float consigne = NAN;
    const std::string* preset = nullptr;
    const std::string* ventilation = nullptr;
    const std::string* oscillation = nullptr;
};

bool clim_roue(int r, int t, ClimRoue& c) {
    static const std::string kVide;
    if (r < 0) {
        if (!s_clim.recu) return false;
        const ClimUI& u = g_clim_ui;
        c.reglages = &s_clim;
        c.consigne = u.consigne_bp != nullptr ? *u.consigne_bp : NAN;
        c.preset = u.preset_bp != nullptr ? u.preset_bp : &kVide;
        c.ventilation = u.ventilation_bp != nullptr ? u.ventilation_bp : &kVide;
        c.oscillation = u.oscillation_bp != nullptr ? u.oscillation_bp : &kVide;
        return true;
    }
    const ClimTuile* ct = ref_clim(r, t);
    if (ct == nullptr || !ct->reglages.recu) return false;
    c.reglages = &ct->reglages;
    c.consigne = ct->etat.consigne;
    c.preset = &ct->etat.preset;
    c.ventilation = &ct->etat.ventilation;
    c.oscillation = &ct->etat.oscillation;
    return true;
}

}  // namespace

int clim_roue_consignes(int r, int t, float valeurs[5], char textes[5][10], int& courant) {
    courant = -1;
    ClimRoue c;
    if (!clim_roue(r, t, c) || !std::isfinite(c.consigne)) return 0;
    const ClimReglages& g = *c.reglages;
    int n = 0;
    for (int k = -2; k <= 2; k++) {
        const float v = c.consigne + static_cast<float>(k) * g.pas;
        // Bornes de l'appareil (au millième près : 16 + 4 × 0,5 n'est pas toujours 18 pile).
        if (v < g.min - 0.001f || v > g.max + 0.001f) continue;
        char buf[8];
        clim_format_consigne(g, buf, sizeof(buf), v);
        valeurs[n] = v;
        snprintf(textes[n], 10, "%s\xC2\xB0", buf);
        if (k == 0) courant = n;
        n++;
    }
    return n;
}

int clim_roue_bascules(int r, int t, ClimBascule out[5]) {
    ClimRoue c;
    if (!clim_roue(r, t, c)) return 0;
    const char* capacites = c.reglages->capacites;
    auto a = [capacites](char lettre) { return std::strchr(capacites, lettre) != nullptr; };
    int n = 0;
    // Les mêmes « actif » et les mêmes valeurs que clim_popup_preset, _silence,
    // _oscillation et _brise (Éco envoie « away », actif sur eco ou away).
    if (a('e')) {
        const bool on = clim_eco_actif(*c.preset);
        out[n++] = {'e', on, "preset", on ? "none" : "away"};
    }
    if (a('b')) {
        const bool on = clim_preset_actif(*c.preset, "boost");
        out[n++] = {'b', on, "preset", on ? "none" : "boost"};
    }
    if (a('q')) {
        const bool on = clim_silence_actif(*c.ventilation);
        out[n++] = {'q', on, "ventilation", on ? "auto" : "quiet"};
    }
    if (a('s')) {
        const bool on = clim_oscillation_actif(*c.oscillation);
        out[n++] = {'s', on, "oscillation", on ? "stop" : "swing"};
    }
    if (a('w')) {
        const bool on = *c.oscillation == "windnice";
        out[n++] = {'w', on, "oscillation", on ? "stop" : "windnice"};
    }
    return n;
}

int clim_roue_jauge(int r, int t) {
    ClimRoue c;
    if (!clim_roue(r, t, c) || !std::isfinite(c.consigne) || !(c.reglages->max > c.reglages->min)) return -1;
    const float p = (c.consigne - c.reglages->min) * 100.0f / (c.reglages->max - c.reglages->min);
    return std::clamp(static_cast<int>(std::lround(p)), 0, 100);
}
