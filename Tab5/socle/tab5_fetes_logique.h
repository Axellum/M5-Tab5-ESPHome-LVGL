/**
 * [AI-CONTEXT]
 * @file tab5_fetes_logique.h
 * @role Logique pure (sans LVGL ni ESPHome) des thèmes festifs : correspondance index de
 *       thème → type de décor, détection d'un fond clair saturé nécessitant des capsules
 *       de contraste, cycle météorologique de neige (intensité cyclique + accumulation/fonte
 *       des congères) et profils organiques de congères sans trigonométrie en boucle.
 * @architecture_constraint En-tête pur dans Tab5/socle/ (compilable et testable sur PC,
 *       sans dépendance LVGL). Les index 21..31 correspondent aux `ordre: 22..32` des
 *       11 thèmes festifs (5 Noël, 5 Nouvel An, 1 Anniversaire) dans THEMES[].
 */
#pragma once
#include <cmath>
#include <cstdint>

enum class DecorFete : uint8_t {
    AUCUN = 0,
    SAINT_NICOLAS,
    SUCRE_ORGE,
    CHALET,
    GIVRE,
    VICTORIEN,
    CHAMPAGNE,
    ART_DECO,
    ARTIFICE,
    MIROIR,
    CUVEE_ROSEE,
    ANNIVERSAIRE,
};

// Style de décor des coins (cadre central + 5 tuiles) propre à chaque thème de Noël.
enum class StyleCoinNoel : uint8_t {
    AUCUN = 0,
    GLACE,         // Givre polaire : cristaux et fougères de glace denses + poudrage
    HOUX_GIVRE,    // Saint-Nicolas : givre fin + feuilles de houx et baies brillantes
    SUCRE_GLACE,   // Sucre d'orge : glaçage sucré + fines diagonales rouge/blanc
    VITRE_CHALET,  // Chalet d'hiver : vitre givrée chaude aux reflets ambrés
    FILIGRANE_OR,  // Conte victorien : filet or ancien + fines aiguilles de givre
};

struct FetesParamsNoel {
    StyleCoinNoel style_coin;
    uint8_t amp_congere;  // 0..255 : amplitude relative des congères
    uint8_t amp_givre;    // 0..255 : intensité du givre/ornement dans les coins
    uint8_t flocons_min;  // flocons actifs en accalmie
    uint8_t flocons_max;  // flocons actifs en bourrasque (<= 22)
};

// Index dans THEMES[] (0-based) du premier thème festif (ordre: 22 = Saint-Nicolas).
inline constexpr int kPremierThemeFestif = 21;

inline DecorFete fetes_decor_du_theme(int theme_idx) {
    switch (theme_idx - kPremierThemeFestif) {
        case 0: return DecorFete::SAINT_NICOLAS;
        case 1: return DecorFete::SUCRE_ORGE;
        case 2: return DecorFete::CHALET;
        case 3: return DecorFete::GIVRE;
        case 4: return DecorFete::VICTORIEN;
        case 5: return DecorFete::CHAMPAGNE;
        case 6: return DecorFete::ART_DECO;
        case 7: return DecorFete::ARTIFICE;
        case 8: return DecorFete::MIROIR;
        case 9: return DecorFete::CUVEE_ROSEE;
        case 10: return DecorFete::ANNIVERSAIRE;
        default: return DecorFete::AUCUN;
    }
}

inline bool fetes_est_noel(DecorFete decor) {
    return decor == DecorFete::SAINT_NICOLAS || decor == DecorFete::SUCRE_ORGE || decor == DecorFete::CHALET ||
           decor == DecorFete::GIVRE || decor == DecorFete::VICTORIEN;
}

// Nombre de gerbes de feu d'artifice vectorielles (Anniversaire + les 5 thèmes Nouvel An).
inline uint8_t fetes_nb_gerbes(DecorFete decor) {
    switch (decor) {
        case DecorFete::ARTIFICE: return 4;
        case DecorFete::ANNIVERSAIRE:
        case DecorFete::CHAMPAGNE:
        case DecorFete::ART_DECO:
        case DecorFete::MIROIR:
        case DecorFete::CUVEE_ROSEE: return 2;
        default: return 0;
    }
}

// 12 directions radiales espacées de 30 deg (cos*100, sin*100) en Flash : zéro trigonométrie
// flottante lors du dessin LV_EVENT_DRAW_MAIN des gerbes de feu d'artifice.
// clang-format off
inline constexpr int8_t kFetesDir12[12][2] = {
    {100, 0}, {87, 50}, {50, 87}, {0, 100}, {-50, 87}, {-87, 50},
    {-100, 0}, {-87, -50}, {-50, -87}, {0, -100}, {50, -87}, {87, -50},
};
// clang-format on

inline FetesParamsNoel fetes_params_noel(DecorFete decor) {
    // Plafond <= 12 flocons actifs : 12 * 2 = 24 zones sales < LV_INV_BUF_SIZE (32),
    // évitant toute fusion plein écran 1280x720 par LVGL sur ESP32-P4.
    switch (decor) {
        case DecorFete::GIVRE: return {StyleCoinNoel::GLACE, 255, 255, 4, 12};
        case DecorFete::SAINT_NICOLAS: return {StyleCoinNoel::HOUX_GIVRE, 230, 220, 4, 11};
        case DecorFete::SUCRE_ORGE: return {StyleCoinNoel::SUCRE_GLACE, 200, 210, 3, 10};
        case DecorFete::CHALET: return {StyleCoinNoel::VITRE_CHALET, 215, 225, 3, 10};
        case DecorFete::VICTORIEN: return {StyleCoinNoel::FILIGRANE_OR, 185, 200, 3, 9};
        default: return {StyleCoinNoel::AUCUN, 0, 0, 0, 0};
    }
}

inline float fetes_luminance_srgb(uint32_t hex) {
    auto canal = [](uint32_t v) -> float {
        const float c = static_cast<float>(v) / 255.0f;
        return c <= 0.03928f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    };
    return 0.2126f * canal((hex >> 16) & 0xFF) + 0.7152f * canal((hex >> 8) & 0xFF) + 0.0722f * canal(hex & 0xFF);
}

// Vrai quand le contraste WCAG entre le texte courant (TEXT_SOFT) et le fond de page (BG)
// passe sous 5:1 (fonds de jour vifs/saturés : rouge Saint-Nicolas, vert houx, bleu paon,
// cannelle). Active alors des capsules verre sous les textes posés hors cartes.
inline bool fetes_contraste_faible(uint32_t text_hex, uint32_t bg_hex) {
    const float l1 = fetes_luminance_srgb(text_hex);
    const float l2 = fetes_luminance_srgb(bg_hex);
    const float hi = l1 > l2 ? l1 : l2;
    const float lo = l1 > l2 ? l2 : l1;
    return ((hi + 0.05f) / (lo + 0.05f)) < 5.0f;
}

// Table cosinus 64 entrées en 0..255 : round(127.5 + 127.5 * cos(2*pi*i/64)).
// Stockée en Flash : évite tout appel flottant sin/cos dans les callbacks LV_EVENT_DRAW_MAIN.
inline constexpr uint8_t kFetesCos64[64] = {
    255, 254, 253, 250, 245, 240, 234, 226, 218, 208, 198, 187, 176, 165, 152, 140,
    128, 115, 103, 90, 79, 68, 57, 47, 37, 29, 21, 15, 10, 5, 2, 1,
    0, 1, 2, 5, 10, 15, 21, 29, 37, 47, 57, 68, 79, 90, 103, 115,
    127, 140, 152, 165, 176, 187, 198, 208, 218, 226, 234, 240, 245, 250, 253, 254};

// Profil organique vallonné d'une congère (0..255) pour le segment `idx` sur `total`.
// Superpose trois harmoniques douces et amortit les extrémités sur 10 % de la largeur
// afin d'épouser proprement les coins arrondis des cadres.
inline uint8_t fetes_profil_congere(int idx, int total, uint8_t graine, bool amortir_bords = true) {
    if (total <= 1 || idx < 0 || idx >= total) return 0;
    const uint32_t u = static_cast<uint32_t>(idx) * 256u / static_cast<uint32_t>(total - 1);
    const uint8_t h1 = kFetesCos64[((u * 3u) / 4u + graine) & 63u];
    const uint8_t h2 = kFetesCos64[((u * 7u) / 4u + graine * 3u + 17u) & 63u];
    const uint8_t h3 = kFetesCos64[((u * 13u) / 4u + graine * 5u + 41u) & 63u];
    // Valeur de base dans ~96..255 : toujours une couche continue, jamais trouée au milieu
    uint32_t v = 104u + (static_cast<uint32_t>(h1) * 76u + static_cast<uint32_t>(h2) * 48u +
                         static_cast<uint32_t>(h3) * 27u) /
                            255u;
    if (amortir_bords) {
        const uint32_t dist = u < 128u ? u : (256u - u);
        if (dist < 28u) {
            // Rampe quadratique douce 0..256 aux deux bouts
            const uint32_t t = (dist * 256u) / 28u;
            const uint32_t courbe = (t * (512u - t)) / 256u;
            v = (v * courbe) / 256u;
        }
    }
    return v > 255u ? 255u : static_cast<uint8_t>(v);
}

// Simulateur cyclique de chute de neige et d'accumulation/fonte des tas de neige.
// Période complète : 1200 ticks (~78 s à 65 ms/tick).
// - Phase intense (intensite > 142) : davantage de flocons, légère brise, les tas grossissent.
// - Phase calme   (intensite < 142) : flocons raréfiés, les tas diminuent doucement.
struct FetesCycleNeige {
    static constexpr uint32_t kPeriodeTicks = 1200;
    static constexpr uint8_t kSeuilNeutre = 142;
    static constexpr uint16_t kTasMinQ8 = 42u << 8;   // ~16 % : fin ruban neigeux conservé
    static constexpr uint16_t kTasMaxQ8 = 250u << 8;  // ~98 % : congère bien formée

    uint32_t tick = 0;
    uint16_t accum_q8 = 112u << 8;  // ~44 % au démarrage : visible d'emblée et prêt à grossir
    uint8_t intensite = 176;

    void reinitialiser() {
        // Démarre en début de phase soutenue : l'utilisateur voit tout de suite la neige
        // tomber et les congères grossir progressivement avant la première accalmie.
        tick = 0;
        accum_q8 = 112u << 8;
        intensite = calculer_intensite(0);
    }

    static uint8_t calculer_intensite(uint32_t t) {
        // Phase principale + harmonique 3x en phase aux sommets et aux creux (28..255)
        const uint32_t ph1 = ((t % kPeriodeTicks) * 64u) / kPeriodeTicks;
        const uint32_t ph3 = ((t % (kPeriodeTicks / 3u)) * 64u) / (kPeriodeTicks / 3u);
        const uint8_t base = kFetesCos64[(ph1 + 54u) & 63u];
        const uint8_t mod = kFetesCos64[(ph3 + 34u) & 63u];
        const uint32_t brute = (static_cast<uint32_t>(base) * 210u + static_cast<uint32_t>(mod) * 45u) / 255u;
        const uint32_t res = 28u + (brute * 227u) / 255u;
        return res > 255u ? 255u : static_cast<uint8_t>(res);
    }

    void avancer() {
        tick++;
        intensite = calculer_intensite(tick);
        if (intensite > kSeuilNeutre) {
            const uint32_t gain = static_cast<uint32_t>(intensite - kSeuilNeutre) * 2u;
            const uint32_t nxt = static_cast<uint32_t>(accum_q8) + gain;
            accum_q8 = nxt > kTasMaxQ8 ? kTasMaxQ8 : static_cast<uint16_t>(nxt);
        } else if (intensite < kSeuilNeutre) {
            const uint32_t fonte = static_cast<uint32_t>(kSeuilNeutre - intensite) * 2u;
            accum_q8 = (accum_q8 > kTasMinQ8 + fonte) ? static_cast<uint16_t>(accum_q8 - fonte) : kTasMinQ8;
        }
    }

    uint8_t niveau_tas() const { return static_cast<uint8_t>(accum_q8 >> 8); }

    // Paliers quantifiés pour limiter les invalidations LVGL (~1 fois toutes les 3 s pour
    // les congères, ~1 fois toutes les 8 s pour le givre des coins).
    uint8_t palier_tas() const { return static_cast<uint8_t>((static_cast<uint32_t>(niveau_tas()) * 14u + 127u) / 255u); }
    uint8_t palier_givre() const { return static_cast<uint8_t>((static_cast<uint32_t>(niveau_tas()) * 5u + 127u) / 255u); }

    uint8_t flocons_actifs(uint8_t min_f, uint8_t max_f) const {
        if (max_f <= min_f) return min_f;
        return static_cast<uint8_t>(min_f + ((static_cast<uint32_t>(max_f - min_f) * intensite + 127u) / 255u));
    }

    // Dérive horizontale du vent (0 en accalmie, jusqu'à 3 px/tick en bourrasque).
    int8_t vent_x() const { return static_cast<int8_t>((static_cast<uint32_t>(intensite) * 3u) / 255u); }
};
