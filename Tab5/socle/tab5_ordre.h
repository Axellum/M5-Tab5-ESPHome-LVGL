/**
 * [AI-CONTEXT]
 * @file tab5_ordre.h
 * @role Ordre donné depuis l'écran et montré tout de suite, en attendant que Home Assistant le
 *       confirme : `Ordre<T>` garde la valeur voulue et la dernière valeur réelle d'UN champ.
 *       Pur, testé sur un PC (tools/test_tab5_socle.cpp), sans ESPHome ni LVGL. Servi par la
 *       clim (tab5_clim.cpp) et la tuile − / + (tab5_reglables.cpp).
 * @architecture_constraint Home Assistant n'envoie RIEN quand un ordre échoue (appareil qui refuse,
 *       hors ligne) ou ne change rien : sans délai, l'écran gardait pour toujours un ordre
 *       jamais exécuté (constaté le 27/12/2026). Trois issues, pas d'autre :
 *         - confirmé : l'état reçu est celui voulu, il s'affiche ;
 *         - reçu autre chose avant le délai (la température de la pièce a bougé, l'ordre
 *           précédent arrive) : gardé comme réel, l'écran montre toujours l'ordre ;
 *         - kOrdreMs sans confirmation (kOrdreVoletMs pour un volet, qui met le temps de sa
 *           course) : l'écran revient au dernier état réel.
 * @ai_instruction Le délai part du dernier geste. Un retour trop tôt ne perd rien : si l'ordre
 *       finit par passer, Home Assistant pousse le nouvel état et l'écran le suit. Ce n'est
 *       vrai que d'un champ que Home Assistant pousse dès qu'il change : pour les autres,
 *       lacher() au lieu d'expirer() (préréglage, ventilation et oscillation d'une clim de tuile
 *       ou de pièce, envoyés avec les mesures, toutes les 5 minutes).
 */
#pragma once
#include <cmath>
#include <cstdint>

// Une clim répond en une à trois secondes, par le nuage de sa marque compris ; le blueprint
// exécute ses commandes une par une et peut en avoir une devant. Dix secondes laissent la
// marge sans laisser croire longtemps à un ordre perdu.
constexpr uint32_t kOrdreMs = 10000;
// Un volet ou une vanne ne confirme qu'au bout de sa course, souvent 20 à 40 s. Revenir avant
// montrerait l'ancienne position pendant qu'il roule, et un appui de plus sur + partirait
// d'elle : il renverrait le volet en arrière (28/12/2026).
constexpr uint32_t kOrdreVoletMs = 60000;

template <typename T>
struct Ordre {
    T voulu{};
    T reel{};
    uint32_t depuis = 0;  // millis() du dernier geste
    bool attend = false;

    // Un geste : `affiche` prend la valeur voulue. Le premier garde la valeur réelle, les
    // suivants (− / + répétés) ne la remplacent pas par un ordre non confirmé.
    void donner(T& affiche, const T& v, uint32_t maintenant) {
        if (!attend) reel = affiche;
        voulu = v;
        affiche = v;
        depuis = maintenant;
        attend = true;
    }

    // Un état reçu, déjà rangé dans `affiche`. `confirme` : il dit ce que l'ordre voulait.
    void recevoir(T& affiche, bool confirme) {
        if (!attend) return;
        reel = affiche;
        if (confirme) attend = false;
        else affiche = voulu;
    }

    // Délai passé : `affiche` revient au réel. Vrai si l'écran est à repeindre.
    bool expirer(T& affiche, uint32_t maintenant, uint32_t delai = kOrdreMs) {
        if (!attend || maintenant - depuis < delai) return false;
        return abandonner(affiche);
    }

    // Délai passé sur un champ que HA ne pousse pas dès qu'il change : son silence ne dit rien.
    // La valeur voulue reste affichée, le prochain état reçu la remplace quoi qu'il dise.
    void lacher(uint32_t maintenant) {
        if (attend && maintenant - depuis >= kOrdreMs) attend = false;
    }

    // Plus la peine d'attendre (appareil hors ligne, autre commande) : retour au réel.
    bool abandonner(T& affiche) {
        if (!attend) return false;
        attend = false;
        affiche = reel;
        return true;
    }
};

// Un nombre reçu confirme-t-il l'ordre ? À un demi-pas près (HA arrondit, et convertit les °F),
// mais jamais s'il est plus près de la valeur d'avant : 37 % reçu après un + vers 40 (pas de 10)
// est l'état d'avant le geste.
inline bool ordre_nombre_confirme(const Ordre<float>& o, float recu, float pas) {
    const float ecart = std::fabs(recu - o.voulu);
    return ecart < pas / 2.0f && !(std::fabs(recu - o.reel) < ecart);
}
