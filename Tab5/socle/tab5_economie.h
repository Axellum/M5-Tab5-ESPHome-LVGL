/**
 * [AI-CONTEXT]
 * @file tab5_economie.h
 * @role Mode économie d'énergie (06/10/2026, demande d'Axel) : la logique PURE. Le select
 *       « Tab5 Économie d'énergie » (Tab5/paquets/tab5-economie.yaml) choisit Jamais / Sur
 *       batterie (défaut) / Toujours. Actif, le mode :
 *         - plafonne la luminosité à kEcoPlafond, et la baisse au plus bas
 *           (kEcoPlancher, le minimum du curseur des Réglages) après kEcoAssombrirMs
 *           sans toucher ou sous kEcoNiveauBas % de batterie ;
 *         - coupe les animations du projet (tab5_anim.cpp : panneau tournant, alertes,
 *           icônes, horloge, glissements) : le niveau « Aucune » du select « Tab5
 *           Animations », quel que soit le choix (09/10/2026, animations_effectives) ;
 *         - limite LVGL à 30 images/s (kEcoPeriodeMs), sauf pendant un jeu.
 *       « Sur batterie » se décide au courant de l'INA226 (economie_courant_lu).
 *       Aussi ici, parce qu'elles en dépendent (09/10/2026, ADR-0045) : le niveau des
 *       animations (ChoixAnimations) et le Wi-Fi éco (wifi_eco_voulu). Et l'antenne du
 *       Wi-Fi (antenne_externe_voulue, 27/12/2026), à côté de l'autre réglage de la radio.
 * @architecture_constraint Aucune dépendance ESPHome ni LVGL : ce fichier se compile sur
 *       PC (tools/test_alarm_clock.cpp l'inclut, g++ en CI). L'état vivant et les appels
 *       du YAML sont dans tab5_economie.cpp.
 * @ai_instruction L'ordre de ChoixEconomie (et de ChoixAnimations) est celui des options
 *       du select (la tablette garde l'INDEX choisi) : une option nouvelle s'ajoute à la
 *       fin (tests/test_economie.py relit les deux).
 */
#pragma once
#include <cmath>
#include <cstdint>

// Options du select « Tab5 Économie d'énergie », dans l'ordre. Le select « Tab5 Wi-Fi
// éco » (tab5-sensors-diagnostics.yaml) a les mêmes options, dans le même ordre, mais
// « Jamais » par défaut.
enum class ChoixEconomie : uint8_t {
    JAMAIS = 0,
    SUR_BATTERIE = 1,  // défaut : rien ne change sur secteur
    TOUJOURS = 2,
};

// ─── Animations (09/10/2026, demande d'Axel ; ADR-0045) ───
// Options du select « Tab5 Animations », dans l'ordre (la tablette garde l'INDEX). Un
// seul point de décision : economie_decider() rend le niveau appliqué (DecisionEconomie::
// animations), que tab5_anim.cpp reçoit par animations_niveau().
//   - COMPLETES : toutes les animations de tab5_anim.cpp (le comportement d'avant) ;
//   - ESSENTIELLES : seule la rotation de la carte centrale (et de la rangée sous
//     l'horloge, calée sur elle : transition_widgets), la seule animation gardée exprès
//     par Axel (AGENTS.md) ; glissements, fondus, alertes, icônes et horloge instantanés ;
//   - AUCUNE : tout instantané. C'est le niveau du mode économie actif (inchangé depuis
//     le 06/10/2026), quel que soit le choix.
// Les popups, les pages et les boutons n'ont déjà aucune transition, quel que soit le
// niveau (animate_popup_open, LV_THEME_DEFAULT_TRANSITION_TIME=0). Les jeux gardent les
// leurs.
enum class ChoixAnimations : uint8_t {
    COMPLETES = 0,     // défaut
    ESSENTIELLES = 1,
    AUCUNE = 2,
};

// Niveau appliqué : le mode économie actif impose « Aucune » ; sinon le choix (index
// inconnu : « Complètes »).
inline ChoixAnimations animations_effectives(uint8_t choix, bool economie_active) {
    if (economie_active) return ChoixAnimations::AUCUNE;
    switch (static_cast<ChoixAnimations>(choix)) {
        case ChoixAnimations::ESSENTIELLES: return ChoixAnimations::ESSENTIELLES;
        case ChoixAnimations::AUCUNE: return ChoixAnimations::AUCUNE;
        default: return ChoixAnimations::COMPLETES;
    }
}

// ─── Sur batterie ? (courant de l'INA226, lu toutes les 60 s) ───
// Sens : M5Unified (Power_Class.inl, getBatteryCurrent) note que le shunt du Tab5 est
// câblé pour que la charge se lise négative ; ESPHome publie le registre brut, signé.
// Donc ici + = la batterie se décharge (la tablette tourne sur elle). Non vérifié sur
// une tablette au 06/10/2026 (l'auteur n'a pas de batterie) : l'entité « Tab5 Courant
// batterie » le dit. Hystérésis : au-dessus de 50 mA de décharge on passe sur batterie,
// on en sort sous 20 mA. « En charge » (CHG_STAT) ou pas de batterie détectée : jamais.
constexpr float kEcoCourantEntreeA = 0.050f;
constexpr float kEcoCourantSortieA = 0.020f;

// ─── Batterie basse : la luminosité au plus bas ───
// Niveau d'après la tension (« Tab5 Batterie », NAN tant que la batterie n'est pas
// détectée). Hystérésis : basse à 35 % ou moins, plus basse à 60 % ou plus.
// Retour relevé de 40 à 60 % le 14/10/2026 (validé par Axel), avec la table Samsung de
// la 3.9.0-rc.2 : 35 % ≈ 7,542 V lus ; 40 % ≈ 7,556 V ne laissait que 14 mV, sur le
// plateau de la courbe, et la luminosité baissée (moins de courant, la tension remonte)
// pouvait suffire à repasser le retour et faire osciller le mode. 60 % ≈ 7,701 V : 159 mV
// d'écart, plus que les 111 mV de l'ancienne droite (35 % = 6,780 V, 40 % = 6,892 V).
// Avec la courbe mesurée du 15/10/2026 (tab5_batterie.h) : 35 % ≈ 7,723 V, 60 % ≈ 7,980 V,
// 257 mV (40 % serait à 7,746 V, 23 mV seulement). Sans coût sur secteur : « batterie basse » y
// retombe d'elle-même (economie_basse_maj) ; sur batterie, le niveau ne remonte guère.
// tools/test_alarm_clock.cpp vérifie l'écart en tension sur la courbe.
constexpr float kEcoNiveauBas = 35.0f;
constexpr float kEcoNiveauRetour = 60.0f;

// ─── Effets du mode ───
// Luminosités en fraction de la lumière « Display Backlight » (0-1, avant la correction
// gamma, comme HA et le curseur des Réglages). Le plancher est le minimum du curseur
// (reglages_popup.yaml, min_value: 10) : plus bas, l'écran devient illisible.
constexpr float kEcoPlafond = 0.50f;
constexpr float kEcoPlancher = 0.10f;
constexpr uint32_t kEcoAssombrirMs = 30u * 1000u;  // sans toucher, puis l'extinction auto
// Période de rafraîchissement de LVGL : 33 ms = 30 images/s. 16 ms = celle d'ESPHome
// (LvglComponent::refr_timer_period_, LV_DEF_REFR_PERIOD de lvgl/__init__.py).
constexpr uint32_t kEcoPeriodeMs = 33u;
constexpr uint32_t kEcoPeriodeNormaleMs = 16u;

struct EtatEconomie {
    bool sur_batterie = false;
    bool batterie_basse = false;
    // Dernier niveau reçu (%, NAN = inconnu). Gardé : le niveau n'est publié qu'à 50 mV
    // près ou toutes les 15 min, et une tablette débranchée à 30 % doit baisser dès
    // qu'elle se sait sur batterie, pas à la publication suivante.
    float niveau = NAN;
};

// Batterie basse d'après le dernier niveau : jamais sur secteur ; niveau inconnu, la
// décision reste.
inline void economie_basse_maj(EtatEconomie& e) {
    if (!e.sur_batterie) {
        e.batterie_basse = false;
    } else if (std::isfinite(e.niveau)) {
        if (e.niveau <= kEcoNiveauBas) e.batterie_basse = true;
        else if (e.niveau >= kEcoNiveauRetour) e.batterie_basse = false;
    }
}

// Une lecture du courant (A, + = décharge). Lecture ratée (NAN) : rien ne change.
// Vrai si « sur batterie » a changé (la batterie basse suit).
inline bool economie_courant_lu(EtatEconomie& e, float courant_a, bool batterie_presente, bool en_charge) {
    const bool avant = e.sur_batterie;
    if (!batterie_presente || en_charge) {
        e.sur_batterie = false;
    } else if (std::isfinite(courant_a)) {
        if (courant_a >= kEcoCourantEntreeA) e.sur_batterie = true;
        else if (courant_a <= kEcoCourantSortieA) e.sur_batterie = false;
    }
    economie_basse_maj(e);
    return e.sur_batterie != avant;
}

// La tablette se remet à charger : plus sur batterie tout de suite, sans attendre la
// lecture suivante du courant. Vrai si « sur batterie » a changé.
inline bool economie_en_charge(EtatEconomie& e, bool en_charge) {
    if (!en_charge || !e.sur_batterie) return false;
    e.sur_batterie = false;
    economie_basse_maj(e);
    return true;
}

// Un niveau de batterie (%, NAN = inconnu). Vrai si « batterie basse » a changé.
inline bool economie_niveau_lu(EtatEconomie& e, float niveau) {
    const bool avant = e.batterie_basse;
    e.niveau = niveau;
    economie_basse_maj(e);
    return e.batterie_basse != avant;
}

struct EntreesEconomie {
    uint8_t choix = 0;            // index du select (ChoixEconomie)
    bool sur_batterie = false;
    bool batterie_basse = false;
    bool ecran_allume = false;
    // Rien ne retient l'écran (réveil qui sonne, voix, jeu, mise à jour, démarrage) :
    // la même liste que l'extinction auto, qui la calcule (tab5-ha-controls.yaml).
    bool veille_permise = false;
    uint32_t inactif_ms = 0;      // depuis le dernier toucher ou le dernier allumage
    bool jeu_ouvert = false;
    uint8_t animations = 0;       // index du select « Tab5 Animations » (ChoixAnimations)
};

struct DecisionEconomie {
    bool active = false;
    bool assombri = false;
    float plafond = 1.0f;          // luminosité maximale (0-1, avant la correction gamma)
    uint32_t periode_ms = kEcoPeriodeNormaleMs;
    ChoixAnimations animations = ChoixAnimations::COMPLETES;  // niveau appliqué
};

inline bool economie_active(uint8_t choix, bool sur_batterie) {
    switch (static_cast<ChoixEconomie>(choix)) {
        case ChoixEconomie::TOUJOURS: return true;
        case ChoixEconomie::SUR_BATTERIE: return sur_batterie;
        default: return false;  // Jamais, ou un index inconnu
    }
}

inline DecisionEconomie economie_decider(const EntreesEconomie& in) {
    DecisionEconomie d;
    d.active = economie_active(in.choix, in.sur_batterie);
    d.animations = animations_effectives(in.animations, d.active);
    if (!d.active) return d;
    d.assombri = in.ecran_allume && in.veille_permise && in.inactif_ms >= kEcoAssombrirMs;
    d.plafond = (d.assombri || in.batterie_basse) ? kEcoPlancher : kEcoPlafond;
    // Un jeu garde ses 60 images/s (Neon Apron, Arcanoïde…) ; ses animations sont les
    // siennes, pas celles de tab5_anim.cpp.
    d.periode_ms = in.jeu_ouvert ? kEcoPeriodeNormaleMs : kEcoPeriodeMs;
    return d;
}

// ─── Wi-Fi éco (09/10/2026, demande d'Axel ; ADR-0045) ───
// Select « Tab5 Wi-Fi éco » : mêmes options que le mode économie (ChoixEconomie), défaut
// « Jamais » (le comportement d'avant : power_save_mode NONE). Actif, la station passe en
// économie légère (WIFI_PS_MIN_MODEM, « LIGHT » d'ESPHome) : la radio du C6 dort entre
// deux balises DTIM du point d'accès, un paquet qui arrive attend son réveil. Jamais
// pendant un flux (`flux_en_cours` : assistant vocal, lecteur qui joue ou annonce, mise à
// jour) : le son et l'OTA restent à pleine vitesse. Index inconnu : « Jamais ».
inline bool wifi_eco_voulu(uint8_t choix, bool sur_batterie, bool flux_en_cours) {
    return !flux_en_cours && economie_active(choix, sur_batterie);
}

// ─── Antenne Wi-Fi (27/12/2026) ───
// Select « WiFi Antenna » (tab5-sensors-diagnostics.yaml), gardé d'un démarrage à l'autre.
// [AI-WARNING] Ne pas appliquer « External » sans l'essai de l'autre antenne : gardé alors
// qu'aucune antenne n'est branchée, il isolerait la tablette à chaque démarrage, sans que
// HA puisse le corriger (avant, redémarrer remettait l'interne). Sans Wi-Fi pendant
// kAntenneEssaiMs, l'autre antenne est donc essayée, et ainsi de suite. « Internal » ne
// bascule jamais : elle est toujours là.
//   - Une connexion ne compte qu'une fois tenue kAntenneTenueMs : une antenne qui accroche
//     quelques secondes de temps en temps ne retient pas la bascule.
//   - Connectée par l'interne de secours depuis kAntenneRappelMs, l'externe a une seconde
//     chance : une box éteinte quelques minutes laissait la tablette sur l'interne. Une
//     seule, tant que l'externe n'a pas tenu kAntenneFiableMs : sans antenne, ou avec une
//     antenne qui lâche sans arrêt, la tablette finit sur l'interne. Jamais pendant un flux
//     (voix, son, mise à jour) : l'essai coupe le Wi-Fi.
// Deux minutes : en général plus qu'un essai d'ESPHome (point d'accès connu, puis
// balayage), et plusieurs essais avant le `reboot_timeout` du Wi-Fi (15 min).
enum class ChoixAntenne : uint8_t {
    INTERNE = 0,  // défaut
    EXTERNE = 1,
};
constexpr uint32_t kAntenneEssaiMs = 120u * 1000u;
constexpr uint32_t kAntenneTenueMs = 60u * 1000u;
constexpr uint32_t kAntenneRappelMs = 600u * 1000u;
constexpr uint32_t kAntenneFiableMs = 3600u * 1000u;

struct EtatAntenne {
    bool demandee = false;    // « External » déjà pris en compte
    bool externe = false;     // antenne en service
    bool connecte = false;    // au passage précédent
    bool rappelee = false;    // seconde chance de l'externe déjà donnée
    uint32_t depuis_ms = 0;   // début de l'essai, ou dernier instant d'une connexion tenue
    uint32_t connecte_ms = 0;  // début de la connexion en cours
};

// L'antenne externe doit-elle être en service ? Appelée chaque seconde. Index inconnu :
// interne.
inline bool antenne_externe_voulue(EtatAntenne& a, uint8_t choix, bool connecte, bool flux_en_cours,
                                   uint32_t maintenant_ms) {
    if (static_cast<ChoixAntenne>(choix) != ChoixAntenne::EXTERNE) {
        a = EtatAntenne{};
        return false;
    }
    if (!a.demandee) {
        a = EtatAntenne{};
        a.demandee = a.externe = true;
        a.depuis_ms = maintenant_ms;
    }
    if (connecte && !a.connecte) a.connecte_ms = maintenant_ms;
    a.connecte = connecte;
    const uint32_t tenue_ms = connecte ? maintenant_ms - a.connecte_ms : 0;
    if (tenue_ms >= kAntenneTenueMs) a.depuis_ms = maintenant_ms;
    if (a.externe && tenue_ms >= kAntenneFiableMs) a.rappelee = false;
    const bool muette = !connecte && maintenant_ms - a.depuis_ms >= kAntenneEssaiMs;
    const bool rappel = !a.externe && !a.rappelee && !flux_en_cours && tenue_ms >= kAntenneRappelMs;
    if (muette || rappel) {
        if (rappel) a.rappelee = true;
        a.externe = !a.externe;
        a.connecte = false;  // la connexion à venir est celle de l'autre antenne
        a.depuis_ms = maintenant_ms;
    }
    return a.externe;
}

// Choix refait dans HA : repartir de l'antenne demandée, même si l'autre servait.
inline void antenne_reprendre(EtatAntenne& a) { a.demandee = false; }

// ─── Appels du YAML (tab5_economie.cpp : un seul état, celui de la tablette) ───
// INA226 (tab5-sensors-diagnostics.yaml) et CHG_STAT : vrai si « sur batterie » a changé.
bool economie_courant(float courant_a, bool batterie_presente, bool en_charge);
bool economie_charge(bool en_charge);
void economie_niveau(float niveau);
bool economie_sur_batterie();
bool economie_batterie_basse();
// Rétroéclairage plafonné : la lumière écrit `demande` (après gamma) dans la sortie
// template, qui envoie au PWM le minimum de `demande` et du plafond courant.
float economie_sortie_retro(float demande);
// Nouveau plafond (après gamma). Vrai s'il a changé : le YAML renvoie alors
// economie_sortie_actuelle() au PWM, la lumière ne réécrivant rien d'elle-même.
bool economie_plafond_sortie(float plafond);
float economie_sortie_actuelle();
// Vrai si la période de LVGL demandée a changé (le YAML l'applique alors).
bool economie_periode(uint32_t periode_ms);
// Antenne Wi-Fi : le choix vient d'être fait ; l'antenne à mettre en service.
void antenne_choisie();
bool antenne_externe(uint8_t choix, bool connecte, bool flux_en_cours, uint32_t maintenant_ms);
