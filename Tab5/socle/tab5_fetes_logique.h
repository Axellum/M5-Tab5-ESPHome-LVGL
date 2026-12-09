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

// Types d'effets pyrotechniques tirés aléatoirement sur Anniversaire et Nouvel An.
enum class TypeArtifice : uint8_t {
    CHRYSANTHEME = 0,  // 16 rayons en double couronne colorée avec traînées longues
    SAULE_PLEUREUR,    // 14 longues mèches retombantes et scintillantes
    ANNEAU_DOUBLE,     // double anneau concentrique bicolore/tricolore (16 + 8 perles)
    CRACKLING,         // 10 rayons puissants terminés en micro-éclats crépitants
    DOUBLE_ECLAT,      // 1re explosion puis 5 mini-bouquets secondaires en cascade
    TOURBILLON,        // 12 spirales rotatives horaires/antihoraires en vrille lumineuse
    FONTAINE_SOL,      // gerbe volcanique au sol (14 jets paraboliques en éventail)
};

// Niveau de crescendo pyrotechnique selon l'heure locale :
//   0 : régime normal calme « de temps en temps » (minutes 00..58 hors 00:00..09)
//   1 : début dernière minute (HH:59:00..24) — rythme accéléré
//   2 : montée en puissance   (HH:59:25..44) — salves denses
//   3 : apothéose / bouquet   (HH:59:45..59 et HH:00:00..09) — plein spectacle
inline uint8_t fetes_niveau_final(int minute, int sec) {
    if (minute == 59) {
        if (sec >= 45) return 3;
        if (sec >= 25) return 2;
        return 1;
    }
    if (minute == 0 && sec >= 0 && sec < 10) return 3;
    return 0;
}

// Nombre maximum de slots alloués pour un thème à feux d'artifice (jusqu'à 8 en bouquet final).
inline uint8_t fetes_nb_gerbes(DecorFete decor) {
    switch (decor) {
        case DecorFete::ARTIFICE:
        case DecorFete::ANNIVERSAIRE:
        case DecorFete::CHAMPAGNE:
        case DecorFete::ART_DECO:
        case DecorFete::MIROIR:
        case DecorFete::CUVEE_ROSEE: return 8;
        default: return 0;
    }
}

// Nombre de slots réellement actifs selon le thème et le niveau de crescendo (0..3).
inline uint8_t fetes_slots_actifs(DecorFete decor, uint8_t niveau_final) {
    if (fetes_nb_gerbes(decor) == 0) return 0;
    if (niveau_final >= 3) return 8;
    if (niveau_final == 2) return 7;
    if (niveau_final == 1) return (decor == DecorFete::ARTIFICE) ? 6 : 5;
    // Régime normal : léger, respirant, « de temps en temps »
    if (decor == DecorFete::ARTIFICE) return 4;
    return 3;
}

// Nombre de slots dédiés aux fontaines au sol (1 en normal, 2 dès le niveau 2).
inline uint8_t fetes_nb_fontaines_sol(DecorFete decor, uint8_t niveau_final) {
    if (fetes_nb_gerbes(decor) == 0) return 0;
    if (niveau_final >= 2 || decor == DecorFete::ARTIFICE) return 2;
    return 1;
}

// 16 directions radiales espacées de 22,5 deg (cos*100, sin*100) en Flash : zéro trigonométrie
// flottante lors du dessin LV_EVENT_DRAW_MAIN des feux d'artifice.
// clang-format off
inline constexpr int8_t kFetesDir16[16][2] = {
    {100, 0},   {92, 38},   {71, 71},   {38, 92},
    {0, 100},   {-38, 92},  {-71, 71},  {-92, 38},
    {-100, 0},  {-92, -38}, {-71, -71}, {-38, -92},
    {0, -100},  {38, -92},  {71, -71},  {92, -38},
};
// clang-format on

// Générateur pseudo-aléatoire rapide xorshift32 (zéro dépendance, déterministe pour tests).
inline uint32_t fetes_rand(uint32_t& etat) {
    uint32_t x = etat != 0u ? etat : 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    etat = x;
    return x;
}

inline int32_t fetes_rand_plage(uint32_t& etat, int32_t lo, int32_t hi) {
    if (hi <= lo) return lo;
    const uint32_t span = static_cast<uint32_t>(hi - lo + 1);
    return lo + static_cast<int32_t>(fetes_rand(etat) % span);
}

// État d'un tir pyrotechnique aléatoire en coordonnées logiques 1280×720.
struct FetesSlotArtifice {
    TypeArtifice type = TypeArtifice::CHRYSANTHEME;
    int16_t x_sol = 640;       // point de départ au sol (y = 720)
    int16_t x_cible = 640;     // point d'explosion en X (trajectoire oblique)
    int16_t y_cible = 180;     // hauteur d'explosion (75..370) ou hauteur panache fontaine
    uint8_t rayon = 84;        // volume de l'explosion (58..122 px)
    uint8_t duree_montee = 8;  // pas de montée depuis le sol (0 pour fontaine)
    uint8_t duree_eclat = 18;  // pas d'explosion (10..34) ou de durée de fontaine
    uint8_t duree_pause = 14;  // pas de repos aléatoire avant le tir suivant
    uint8_t age = 0;           // compteur dans [0 .. montee + eclat + pause)
    uint8_t pal_idx = 0;       // index de combinaison de couleurs aléatoires
    uint8_t angle_ofs = 0;     // décalage d'orientation aléatoire (0..15)
    int8_t sens_rot = 1;       // +1 ou -1 pour les tourbillons
    bool arc_en_ciel = false;  // vrai : chaque rayon pioche une couleur distincte
    bool dedie_fontaine = false;

    uint16_t duree_totale() const {
        return static_cast<uint16_t>(duree_montee) + static_cast<uint16_t>(duree_eclat) +
               static_cast<uint16_t>(duree_pause);
    }

    bool est_actif() const { return age < static_cast<uint16_t>(duree_montee) + static_cast<uint16_t>(duree_eclat); }
};

inline void fetes_tirer_slot(FetesSlotArtifice& s, uint32_t& rng, bool dedie_fontaine, uint8_t niveau_final = 0) {
    s.dedie_fontaine = dedie_fontaine;
    s.age = 0;
    s.pal_idx = static_cast<uint8_t>(fetes_rand(rng) & 0xFFu);
    s.angle_ofs = static_cast<uint8_t>(fetes_rand(rng) & 15u);
    s.sens_rot = (fetes_rand(rng) & 1u) ? 1 : -1;
    // 35 % arc-en-ciel en normal, 55 % pendant le bouquet final
    s.arc_en_ciel = (fetes_rand(rng) % 20u) < (niveau_final >= 2 ? 11u : 7u);

    auto tirer_pause = [&]() -> uint8_t {
        if (niveau_final >= 3) return static_cast<uint8_t>(fetes_rand_plage(rng, 0, 2));
        if (niveau_final == 2) return static_cast<uint8_t>(fetes_rand_plage(rng, 1, 5));
        if (niveau_final == 1) return static_cast<uint8_t>(fetes_rand_plage(rng, 3, 10));
        // Normal : imprévisible — parfois enchaînement rapide (25 %), souvent respiration calme
        if ((fetes_rand(rng) & 3u) == 0u) return static_cast<uint8_t>(fetes_rand_plage(rng, 3, 9));
        return static_cast<uint8_t>(fetes_rand_plage(rng, 16, 40));
    };

    const bool fontaine = dedie_fontaine || ((fetes_rand(rng) % 20u) < (niveau_final >= 2 ? 4u : 3u));
    if (fontaine) {
        s.type = TypeArtifice::FONTAINE_SOL;
        s.x_sol = static_cast<int16_t>(fetes_rand_plage(rng, 80, 1200));
        s.x_cible = s.x_sol;
        const int32_t bonus_h = static_cast<int32_t>(niveau_final) * 14;
        s.y_cible = static_cast<int16_t>(fetes_rand_plage(rng, 105 + bonus_h / 2, 175 + bonus_h));
        s.rayon = static_cast<uint8_t>(fetes_rand_plage(rng, 48, 76));
        s.duree_montee = 0;
        s.duree_eclat = static_cast<uint8_t>(fetes_rand_plage(rng, 16, 32));
        s.duree_pause = tirer_pause();
        return;
    }

    // Tirage parmi les 6 types aériens (poids renforcé sur double éclatement & tourbillon en final)
    static constexpr TypeArtifice kTypesNorm[8] = {
        TypeArtifice::CHRYSANTHEME,
        TypeArtifice::SAULE_PLEUREUR,
        TypeArtifice::ANNEAU_DOUBLE,
        TypeArtifice::CRACKLING,
        TypeArtifice::DOUBLE_ECLAT,
        TypeArtifice::TOURBILLON,
        TypeArtifice::CHRYSANTHEME,
        TypeArtifice::DOUBLE_ECLAT,
    };
    static constexpr TypeArtifice kTypesFinal[8] = {
        TypeArtifice::DOUBLE_ECLAT,
        TypeArtifice::TOURBILLON,
        TypeArtifice::CHRYSANTHEME,
        TypeArtifice::SAULE_PLEUREUR,
        TypeArtifice::DOUBLE_ECLAT,
        TypeArtifice::TOURBILLON,
        TypeArtifice::ANNEAU_DOUBLE,
        TypeArtifice::CRACKLING,
    };
    const uint32_t idx_t = fetes_rand(rng) & 7u;
    s.type = (niveau_final >= 2) ? kTypesFinal[idx_t] : kTypesNorm[idx_t];

    s.x_sol = static_cast<int16_t>(fetes_rand_plage(rng, 85, 1195));
    const int32_t derive = fetes_rand_plage(rng, -210, 210);
    int32_t xc = static_cast<int32_t>(s.x_sol) + derive;
    if (xc < 108) xc = 108;
    if (xc > 1172) xc = 1172;
    s.x_cible = static_cast<int16_t>(xc);
    s.y_cible = static_cast<int16_t>(fetes_rand_plage(rng, 76, 370));

    // Volume varié (58..112 px en normal, jusqu'à 122 px en bouquet final)
    const int32_t r_lo = 58 + static_cast<int32_t>(niveau_final) * 6;
    const int32_t r_hi = 108 + static_cast<int32_t>(niveau_final) * 5;
    s.rayon = static_cast<uint8_t>(fetes_rand_plage(rng, r_lo, r_hi > 122 ? 122 : r_hi));

    // Vitesse de montée imprévisible (fusées vives 4..6 pas ou majestueuses 8..11 pas)
    const int32_t dist_y = 720 - static_cast<int32_t>(s.y_cible);
    const int32_t base_m = 4 + (dist_y * 5) / 650;
    const int32_t var_m = fetes_rand_plage(rng, -1, 3);
    int32_t dm = base_m + var_m;
    if (dm < 4) dm = 4;
    if (dm > 11) dm = 11;
    s.duree_montee = static_cast<uint8_t>(dm);

    // Durée d'éclat imprévisible : claquements brefs (11..15) ↔ floraisons longues (22..33)
    if (s.type == TypeArtifice::DOUBLE_ECLAT || s.type == TypeArtifice::SAULE_PLEUREUR) {
        s.duree_eclat = static_cast<uint8_t>(fetes_rand_plage(rng, 20, 33));
    } else if (s.type == TypeArtifice::TOURBILLON) {
        s.duree_eclat = static_cast<uint8_t>(fetes_rand_plage(rng, 18, 29));
    } else {
        s.duree_eclat = static_cast<uint8_t>(fetes_rand_plage(rng, 11, 28));
    }
    s.duree_pause = tirer_pause();
}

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
