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

// ─── Moteur physique « Boule à neige » interactive (Saint-Nicolas, pilotée par IMU) ──
// - Quantité de neige toujours généreuse et présente à l'écran, avec accumulation
//   progressive sans remise à zéro automatique sur tous les cadres, boutons et le bas.
// - Gravité verticale réelle (rotation 270 deg : gx = -ay_imu, gy = +ax_imu) : tous les
//   flocons descendent verticalement selon la vraie gravité quelle que soit l'inclinaison.
// - Petits écoulements réalistes en filets depuis le cadre central et les autres tuiles
//   vers les tuiles du dessous et le bas de l'écran, plus glissement fluide à l'inclinaison.
// - Retournement à l'envers : la neige tombe et s'accumule sur le rebord haut de l'écran ;
//   en la remettant à l'endroit, elle redescend en rideau et reremplit toutes les tuiles.

struct FetesRebordNeige {
    static constexpr int kCols = 16;

    int16_t x = 0;       // coords logiques 1280×720
    int16_t w = 0;
    int16_t y = 0;       // arête supérieure du cadre/bouton (720 en bas, 0 en haut)
    uint8_t h_max = 16;  // épaisseur maximale du tas (px en 720p)
    uint8_t graine = 0;
    bool est_bas = false;
    bool est_haut = false;  // congère au plafond (y = 0) quand la tablette est à l'envers
    bool sale = false;
    uint16_t col[kCols] = {};   // hauteur virgule fixe 0..65535 par colonne
    uint8_t rendu[kCols] = {};  // hauteur quantifiée en px déjà dessinée

    bool est_bord() const { return est_bas || est_haut; }

    void initialiser(int16_t rx, int16_t rw, int16_t ry, uint8_t rh_max, uint8_t rgraine, bool bas, bool haut,
                     uint16_t niv_init) {
        x = rx;
        w = rw;
        y = ry;
        h_max = rh_max;
        graine = rgraine;
        est_bas = bas;
        est_haut = haut;
        sale = true;
        for (int c = 0; c < kCols; c++) {
            const uint8_t prof = fetes_profil_congere(c, kCols, graine, !(bas || haut));
            const uint32_t base = haut ? 0u : ((static_cast<uint32_t>(niv_init) * (150u + (prof * 105u) / 255u)) / 255u);
            col[c] = base > 65535u ? 65535u : static_cast<uint16_t>(base);
            rendu[c] = 255;
        }
    }

    uint32_t masse_totale() const {
        uint32_t s = 0;
        for (int c = 0; c < kCols; c++) s += col[c];
        return s;
    }

    // Angle de talus naturel : adoucit les pics brusques pour garder des congères arrondies.
    void relacher_pente() {
        static constexpr uint32_t kSeuilPente = 5200u;
        for (int c = 0; c < kCols - 1; c++) {
            const uint32_t a = col[c];
            const uint32_t b = col[c + 1];
            if (a > b + kSeuilPente) {
                const uint32_t tr = (a - b - kSeuilPente) / 4u;
                col[c] = static_cast<uint16_t>(a - tr);
                col[c + 1] = static_cast<uint16_t>(b + tr);
            } else if (b > a + kSeuilPente) {
                const uint32_t tr = (b - a - kSeuilPente) / 4u;
                col[c + 1] = static_cast<uint16_t>(b - tr);
                col[c] = static_cast<uint16_t>(a + tr);
            }
        }
    }

    // Retourne la hauteur affichable en px (0..h_max) de la colonne c.
    uint8_t hauteur_px(int c) const {
        if (c < 0 || c >= kCols) return 0;
        const uint32_t v = (static_cast<uint32_t>(col[c]) * static_cast<uint32_t>(h_max) + 32767u) / 65535u;
        return v > h_max ? h_max : static_cast<uint8_t>(v);
    }

    // Marque `sale = true` uniquement si au moins une colonne a changé de >= 1 px.
    bool verifier_changement() {
        bool diff = false;
        for (int c = 0; c < kCols; c++) {
            const uint8_t h = hauteur_px(c);
            if (h != rendu[c]) {
                rendu[c] = h;
                diff = true;
            }
        }
        if (diff) sale = true;
        return diff;
    }
};

struct FetesCopeau {
    float x = 0.0f;  // coords logiques 1280×720
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    uint16_t masse = 0;       // masse de neige transportée (conservation lors des retournements)
    int16_t min_y_pose = 0;   // profondeur mini avant dépôt (répartit la neige sur tous les étages)
    int8_t origine = -1;      // rebord d'origine d'un écoulement (évite de s'y recoller aussitôt)
    uint8_t taille = 4;       // 2..7 px
    uint8_t phase = 0;        // très léger balancement perpendiculaire à la gravité
    uint8_t plan = 1;         // 0 = fin/lent, 1 = moyen, 2 = gros flocon lumineux
    bool actif = false;
    bool permanent = false;   // 32 flocons permanents toujours en chute verticale
    bool peut_poser = false;  // peut se déposer sur un rebord intermédiaire (sinon passe devant)
};

struct FetesBouleNeige {
    static constexpr int kMaxRebords = 18;
    static constexpr int kMaxCopeaux = 48;
    static constexpr int kNbPermanents = 24;

    FetesRebordNeige rebords[kMaxRebords] = {};
    int nb_rebords = 0;
    int idx_bas = -1;   // congère du bas d'écran (y = 720)
    int idx_haut = -1;  // congère du haut d'écran (y = 0, remplie tablette à l'envers)
    FetesCopeau copeaux[kMaxCopeaux] = {};

    // Gravité écran filtrée (rotation 270 deg : gx = -ay_imu, gy = +ax_imu)
    float gx = 0.0f;
    float gy = 1.0f;
    // Direction unitaire de la verticale réelle dans le repère écran
    float dir_x = 0.0f;
    float dir_y = 1.0f;
    float prev_ax = 0.0f;
    float prev_ay = 0.0f;
    float prev_az = 0.0f;
    bool imu_init = false;
    float energie_secousse = 0.0f;  // impulsion lissée (0..2.0)
    float impulsion_x = 0.0f;
    float impulsion_y = 0.0f;
    uint32_t reserve_haut = 0;  // masse conservée en transit vers le haut (retournement)
    uint32_t reserve_bas = 0;   // masse conservée en transit vers le bas (remise à l'endroit)
    uint32_t rng = 0x51A7C01Au;
    uint32_t tick = 0;

    static float vitesse_terminale(uint8_t plan) { return 2.1f + static_cast<float>(plan) * 0.95f; }

    void calculer_verticale() {
        const float mag = std::sqrt(gx * gx + gy * gy);
        if (mag <= 0.08f) {
            // Tablette quasiment à plat : chute douce vers le bas de l'écran
            dir_x = 0.0f;
            dir_y = 1.0f;
            return;
        }
        const float w = mag >= 0.25f ? 1.0f : (mag - 0.08f) / 0.17f;
        const float bx = (gx / mag) * w;
        const float by = (gy / mag) * w + (1.0f - w);
        const float bm = std::sqrt(bx * bx + by * by);
        if (bm > 0.001f) {
            dir_x = bx / bm;
            dir_y = by / bm;
        } else {
            dir_x = 0.0f;
            dir_y = 1.0f;
        }
    }

    int16_t tirer_etage_pose() {
        const uint32_t r = fetes_rand(rng) % 100u;
        if (r < 26u) return 15;   // rangée haute (horloge, boutons, gauche)
        if (r < 54u) return 225;  // Ok Nabu, Clim, cadre central
        if (r < 82u) return 425;  // les 5 tuiles du bas
        return 700;               // directement vers la congère du bas
    }

    void replacer_flocon_permanent(FetesCopeau& cp) {
        const float ax = dir_x >= 0.0f ? dir_x : -dir_x;
        const float ay = dir_y >= 0.0f ? dir_y : -dir_y;
        const float somme = ax + ay;
        const float p_vert = somme > 0.001f ? (ay / somme) : 1.0f;
        const bool par_bord_horiz = (static_cast<float>(fetes_rand(rng) % 1000u) / 1000.0f) < p_vert;
        if (par_bord_horiz) {
            cp.x = static_cast<float>(fetes_rand_plage(rng, 8, 1272));
            cp.y = dir_y >= 0.0f ? -4.0f : 724.0f;
        } else {
            cp.x = dir_x >= 0.0f ? -4.0f : 1284.0f;
            cp.y = static_cast<float>(fetes_rand_plage(rng, 8, 712));
        }
        const float vt = vitesse_terminale(cp.plan);
        cp.vx = dir_x * vt;
        cp.vy = dir_y * vt;
        cp.origine = -1;
        cp.masse = static_cast<uint16_t>(450u + static_cast<uint32_t>(cp.taille) * 180u);
        cp.peut_poser = (fetes_rand(rng) % 100u) < 42u;
        cp.min_y_pose = cp.peut_poser ? tirer_etage_pose() : 700;
    }

    void reinitialiser(bool vocal_visible, bool fond_clair) {
        nb_rebords = 0;
        idx_bas = -1;
        idx_haut = -1;
        gx = 0.0f;
        gy = 1.0f;
        dir_x = 0.0f;
        dir_y = 1.0f;
        imu_init = false;
        energie_secousse = 0.0f;
        impulsion_x = 0.0f;
        impulsion_y = 0.0f;
        reserve_haut = 0;
        reserve_bas = 0;
        tick = 0;

        auto aj = [&](int16_t rx, int16_t rw, int16_t ry, uint8_t rh, uint8_t gr, bool bas, bool haut, uint16_t niv) {
            if (nb_rebords >= kMaxRebords) return -1;
            const int id = nb_rebords++;
            rebords[id].initialiser(rx, rw, ry, rh, gr, bas, haut, niv);
            return id;
        };

        // Quantité de neige généreuse dès le départ (~48..58 %) qui continue de s'épaissir
        // jusqu'au maximum sans jamais se remettre à zéro.
        if (vocal_visible) {
            aj(24, 117, 90, 14, 3, false, false, 30000u);
            aj(304, 117, 90, 14, 17, false, false, 30000u);
        } else {
            aj(26, 393, 42, 15, 5, false, false, 31000u);
        }
        aj(26, 393, 236, 15, 11, false, false, 31000u);   // Ok Nabu / mini-lecteur
        aj(448, 385, 20, 16, 19, false, false, 32000u);   // Horloge centrale
        aj(861, 113, 20, 14, 29, false, false, 30000u);   // Bouton Maison
        aj(1001, 113, 20, 14, 37, false, false, 30000u);  // Bouton Engrenage
        aj(1141, 113, 20, 14, 43, false, false, 30000u);  // Bouton Manette
        if (fond_clair) {
            aj(861, 393, 132, 14, 53, false, false, 30000u);  // Températures du jour
        }
        aj(861, 393, 236, 15, 59, false, false, 31000u);  // Tuile Clim
        aj(28, 1224, 333, 21, 7, false, false, 36000u);   // Grand cadre central
        for (int t = 0; t < 5; t++) {
            aj(static_cast<int16_t>(33 + t * 250), 214, 435, 16, static_cast<uint8_t>(13 + t * 19), false, false,
               33000u);
        }
        // Congère tout en bas de l'écran (épaisse et chaleureuse)
        idx_bas = aj(0, 1280, 720, 36, 23, true, false, 40000u);
        // Congère tout en haut de l'écran (vide à l'endroit, se remplit à l'envers)
        idx_haut = aj(0, 1280, 0, 36, 31, false, true, 0u);

        // 32 flocons permanents + 28 flocons d'écoulement / cascade / retournement
        for (int i = 0; i < kMaxCopeaux; i++) {
            FetesCopeau& cp = copeaux[i];
            cp = {};
            cp.phase = static_cast<uint8_t>((i * 5) & 63);
            cp.plan = static_cast<uint8_t>(i % 3);
            cp.taille = cp.plan == 0 ? 3 : (cp.plan == 1 ? 5 : 7);
            if (i < kNbPermanents) {
                cp.actif = true;
                cp.permanent = true;
                cp.x = static_cast<float>(fetes_rand_plage(rng, 12, 1268));
                cp.y = static_cast<float>(fetes_rand_plage(rng, 8, 708));
                const float vt = vitesse_terminale(cp.plan);
                cp.vx = 0.0f;
                cp.vy = vt;
                cp.masse = static_cast<uint16_t>(450u + static_cast<uint32_t>(cp.taille) * 180u);
                cp.peut_poser = (i % 5) < 2;
                cp.min_y_pose = cp.peut_poser ? tirer_etage_pose() : 700;
            }
        }
    }

    // Reçoit un échantillon brut BMI270 (en g). Mapping rotation 270 deg (marble_game.cpp) :
    // X_écran = -ay_imu (+droite), Y_écran = +ax_imu (+bas tablette droite, -haut à l'envers).
    void recevoir_imu(float ax, float ay, float az) {
        if (ax != ax || ay != ay || az != az) return;  // garde NaN
        const float raw_gx = -ay;
        const float raw_gy = ax;
        if (!imu_init) {
            prev_ax = ax;
            prev_ay = ay;
            prev_az = az;
            gx = raw_gx;
            gy = raw_gy;
            imu_init = true;
            calculer_verticale();
            return;
        }
        // Passe-bas fluide sur la gravité (suit l'inclinaison sans tremblement)
        gx += (raw_gx - gx) * 0.24f;
        gy += (raw_gy - gy) * 0.24f;
        calculer_verticale();

        // Passe-haut sur les 3 axes : détecte uniquement une secousse franche
        const float dx = ax - prev_ax;
        const float dy = ay - prev_ay;
        const float dz = az - prev_az;
        prev_ax = ax;
        prev_ay = ay;
        prev_az = az;
        const float sec = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (sec > 0.30f) {
            const float exc = sec - 0.30f;
            energie_secousse += exc * 1.15f;
            if (energie_secousse > 2.0f) energie_secousse = 2.0f;
            impulsion_x += (-dy) * 4.5f;
            impulsion_y += dx * 4.5f;
            if (impulsion_x > 6.5f) impulsion_x = 6.5f;
            if (impulsion_x < -6.5f) impulsion_x = -6.5f;
            if (impulsion_y > 6.5f) impulsion_y = 6.5f;
            if (impulsion_y < -6.5f) impulsion_y = -6.5f;
        }
    }

    bool emettre_copeau(float cx, float cy, uint8_t taille, uint16_t masse, int8_t origine, bool peut_poser,
                        int16_t min_y_pose, float boost_x = 0.0f, float boost_y = 0.0f) {
        for (int i = kNbPermanents; i < kMaxCopeaux; i++) {
            FetesCopeau& cp = copeaux[i];
            if (cp.actif) continue;
            cp.actif = true;
            cp.permanent = false;
            cp.x = cx;
            cp.y = cy;
            cp.taille = taille;
            cp.plan = taille >= 6 ? 2 : (taille >= 4 ? 1 : 0);
            const float vt = vitesse_terminale(cp.plan);
            // Démarre aligné sur la verticale réelle (+ éventuelle petite impulsion de secousse)
            cp.vx = dir_x * vt + boost_x;
            cp.vy = dir_y * vt + boost_y;
            cp.masse = masse;
            cp.origine = origine;
            cp.peut_poser = peut_poser;
            cp.min_y_pose = min_y_pose;
            cp.phase = static_cast<uint8_t>(fetes_rand(rng) & 63u);
            return true;
        }
        return false;
    }

    static uint32_t poids_rebord(const FetesRebordNeige& rb) {
        if (rb.est_bord()) return 8u;
        if (rb.w >= 1000) return 4u;
        if (rb.w >= 300) return 2u;
        return 1u;
    }

    void deposer_dans_rebord(FetesRebordNeige& rb, float x_pos, uint32_t ajout) {
        if (rb.w <= 0 || ajout == 0u) return;
        int c = static_cast<int>(((x_pos - static_cast<float>(rb.x)) * FetesRebordNeige::kCols) / rb.w);
        if (c < 0) c = 0;
        if (c >= FetesRebordNeige::kCols) c = FetesRebordNeige::kCols - 1;
        const uint32_t nxt = static_cast<uint32_t>(rb.col[c]) + ajout;
        rb.col[c] = nxt > 65535u ? 65535u : static_cast<uint16_t>(nxt);
    }

    // Fait avancer la physique d'un pas (50 ms).
    void avancer() {
        tick++;
        calculer_verticale();

        // Inclinaison latérale pour le glissement sur les rebords (petite zone morte 0.08)
        float tx = 0.0f;
        if (dir_x > 0.08f) tx = dir_x - 0.08f;
        else if (dir_x < -0.08f) tx = dir_x + 0.08f;
        if (tx > 0.92f) tx = 0.92f;
        if (tx < -0.92f) tx = -0.92f;

        const bool renverse = (dir_y < -0.28f);
        const bool endroit = (dir_y > 0.28f);

        // 1. Retournement à l'envers : la neige se détache des tuiles et du bas, tombe en
        //    rideau vertical vers le haut de l'écran et vient remplir `rebords[idx_haut]`.
        if (renverse && idx_haut >= 0) {
            int budget_fl = 5;
            for (int r = 0; r <= idx_bas; r++) {
                FetesRebordNeige& rb = rebords[r];
                uint32_t draine = 0;
                int col_emis = -1;
                for (int c = 0; c < FetesRebordNeige::kCols; c++) {
                    if (rb.col[c] > 400u) {
                        const uint32_t d = (static_cast<uint32_t>(rb.col[c]) * 11u) / 256u + 160u;
                        const uint32_t eff = d < rb.col[c] ? d : rb.col[c];
                        rb.col[c] = static_cast<uint16_t>(rb.col[c] - eff);
                        draine += eff;
                        if (col_emis < 0 || (fetes_rand(rng) & 3u) == 0u) col_emis = c;
                    }
                }
                if (draine > 0u) {
                    // Volume physique pondéré par la surface du rebord (un petit bouton pèse
                    // moins qu'une grande congère de 1280 px) → vraie conservation de volume.
                    const uint32_t vol = (draine * poids_rebord(rb)) / 2u;
                    const uint32_t portion = vol > 3600u ? 3600u : vol;
                    bool emis = false;
                    if (budget_fl > 0 && col_emis >= 0) {
                        const float ex = static_cast<float>(rb.x + (col_emis * rb.w) / FetesRebordNeige::kCols +
                                                            fetes_rand_plage(rng, 2, 16));
                        const float ey = static_cast<float>(rb.y - 4);
                        const uint8_t sz = static_cast<uint8_t>(fetes_rand_plage(rng, 3, 7));
                        emis = emettre_copeau(ex, ey, sz, static_cast<uint16_t>(portion), static_cast<int8_t>(r), false,
                                              0);
                        if (emis) budget_fl--;
                    }
                    reserve_haut += emis ? (vol - portion) : vol;
                }
            }
            // Transfère la réserve de volume en transit vers la congère du haut (poids 8)
            if (reserve_haut > 0u) {
                const uint32_t flux = reserve_haut > 24000u ? (reserve_haut / 12u) : reserve_haut;
                const uint32_t par_col = flux / 16u;  // 4 cols × facteur surface congère haute
                for (int k = 0; k < 4; k++) {
                    const int c = static_cast<int>((tick + static_cast<uint32_t>(k * 4)) & 15u);
                    const uint32_t cap = 65535u - rebords[idx_haut].col[c];
                    const uint32_t eff = par_col < cap ? par_col : cap;
                    rebords[idx_haut].col[c] = static_cast<uint16_t>(rebords[idx_haut].col[c] + eff);
                }
                reserve_haut = reserve_haut > flux ? (reserve_haut - flux) : 0u;
            }
        }

        // 2. Remise à l'endroit : si la congère du haut contient de la neige, elle se vide en
        //    rideau dense vers le bas et reremplit toutes les tuiles + le cadre central + le bas !
        if (endroit && idx_haut >= 0) {
            FetesRebordNeige& haut = rebords[idx_haut];
            uint32_t vol_haut = 0;
            int budget_cascade = 6;
            for (int c = 0; c < FetesRebordNeige::kCols; c++) {
                if (haut.col[c] > 0u) {
                    const uint32_t d = (static_cast<uint32_t>(haut.col[c]) * 12u) / 256u + 260u;
                    const uint32_t eff = d < haut.col[c] ? d : haut.col[c];
                    haut.col[c] = static_cast<uint16_t>(haut.col[c] - eff);
                    // La congère du haut a un grand volume (1280×36) : 1 unité en haut alimente
                    // ~10 unités cumulées réparties sur les 16 rebords de l'écran.
                    const uint32_t vol_c = eff * 10u;
                    vol_haut += vol_c;
                    if (budget_cascade > 0 && eff > 300u && ((c + static_cast<int>(tick)) & 1) == 0) {
                        const float ex = static_cast<float>((c * 1280) / FetesRebordNeige::kCols +
                                                            fetes_rand_plage(rng, 4, 72));
                        const float ey = static_cast<float>(haut.hauteur_px(c) + 2);
                        const uint8_t sz = static_cast<uint8_t>(fetes_rand_plage(rng, 3, 7));
                        const uint16_t m = static_cast<uint16_t>(vol_c > 8000u ? 8000u : vol_c);
                        if (emettre_copeau(ex, ey, sz, m, static_cast<int8_t>(idx_haut), true, tirer_etage_pose())) {
                            vol_haut -= m;
                            budget_cascade--;
                        }
                    }
                }
            }
            reserve_bas += vol_haut;
            // Redistribue aussi en douceur le volume en transit sur tous les rebords (du plus
            // petit bouton au cadre central et au bas) pour les avoir tous bien enneigés.
            if (reserve_bas > 0u && idx_bas > 0) {
                const uint32_t flux = reserve_bas > 60000u ? (reserve_bas / 14u) : reserve_bas;
                const uint32_t lot = flux / 6u;
                for (int k = 0; k < 6; k++) {
                    const int r = static_cast<int>((tick * 3u + static_cast<uint32_t>(k)) %
                                                   static_cast<uint32_t>(idx_bas + 1));
                    const int c = static_cast<int>(fetes_rand(rng) & 15u);
                    const uint32_t cap = 65535u - rebords[r].col[c];
                    const uint32_t eff = lot < cap ? lot : cap;
                    rebords[r].col[c] = static_cast<uint16_t>(rebords[r].col[c] + eff);
                }
                reserve_bas = reserve_bas > flux ? (reserve_bas - flux) : 0u;
            }
        }

        // 3. Secousse franche : décroche un peu de neige et anime les flocons brièvement
        //    (puis le rappel vertical les ramène vite en chute calme).
        if (energie_secousse > 0.14f) {
            const float force = energie_secousse > 1.0f ? 1.0f : energie_secousse;
            const uint32_t taux = static_cast<uint32_t>(force * 12.0f);
            int budget = static_cast<int>(2.0f + force * 4.0f);
            for (int r = 0; r < nb_rebords; r++) {
                FetesRebordNeige& rb = rebords[r];
                if (rb.est_haut && !renverse) continue;
                uint32_t masse = 0;
                for (int c = 0; c < FetesRebordNeige::kCols; c++) {
                    if (rb.col[c] > 4000u) {
                        const uint32_t d = (static_cast<uint32_t>(rb.col[c]) * taux) / 256u;
                        rb.col[c] = static_cast<uint16_t>(rb.col[c] - d);
                        masse += d;
                    }
                }
                if (budget > 0 && masse > 300u) {
                    const float ex = static_cast<float>(rb.x + fetes_rand_plage(rng, 8, rb.w > 16 ? rb.w - 8 : 8));
                    const float ey = rb.est_haut ? static_cast<float>(rb.hauteur_px(8) + 2) : static_cast<float>(rb.y - 4);
                    const uint8_t sz = static_cast<uint8_t>(fetes_rand_plage(rng, 3, 7));
                    const uint16_t m = static_cast<uint16_t>(masse > 4500u ? 4500u : masse);
                    if (emettre_copeau(ex, ey, sz, m, static_cast<int8_t>(r), true, tirer_etage_pose(),
                                       impulsion_x * 0.45f, impulsion_y * 0.45f)) {
                        budget--;
                    }
                }
            }
            energie_secousse *= 0.72f;
            if (energie_secousse < 0.05f) energie_secousse = 0.0f;
        }
        impulsion_x *= 0.74f;
        impulsion_y *= 0.74f;

        // 4. Accumulation progressive sans remise à zéro + écoulements équitables en filets
        //    sur TOUS les rebords (tourniquet par pas pour éviter qu'un coin ne monopolise
        //    les slots de flocons) + dégringolade bien visible à l'inclinaison.
        const bool incline_fort = (tx > 0.08f || tx < -0.08f);
        for (int ri = 0; ri < nb_rebords; ri++) {
            const int r = (ri + static_cast<int>(tick * 5u)) % nb_rebords;
            FetesRebordNeige& rb = rebords[r];

            // Accumulation lente vers le plein quand la tablette est à l'endroit
            if (endroit && !rb.est_haut && energie_secousse < 0.15f && ((tick + static_cast<uint32_t>(r)) & 3u) == 0u) {
                const int c = static_cast<int>(fetes_rand(rng) & 15u);
                const uint8_t prof = fetes_profil_congere(c, FetesRebordNeige::kCols, rb.graine, !rb.est_bas);
                const uint32_t cible = 36000u + (static_cast<uint32_t>(prof) * 29535u) / 255u;
                if (rb.col[c] < cible) {
                    const uint32_t inc = rb.est_bas ? 820u : 680u;
                    const uint32_t nxt = static_cast<uint32_t>(rb.col[c]) + inc;
                    rb.col[c] = nxt > cible ? static_cast<uint16_t>(cible) : static_cast<uint16_t>(nxt);
                }
            }

            // Petit écoulement réaliste depuis les tuiles bien chargées (cadre central, horloge,
            // tuiles du haut et du bas) : 2 grains serrés qui tombent sur les étages du dessous.
            if (endroit && !incline_fort && !rb.est_bord() && ((tick + static_cast<uint32_t>(r * 3)) % 9u) == 0u) {
                const int c = static_cast<int>(fetes_rand(rng) & 15u);
                if (rb.col[c] > 38000u) {
                    const float base_x = static_cast<float>(rb.x + (c * rb.w) / FetesRebordNeige::kCols +
                                                            fetes_rand_plage(rng, 2, rb.w > 32 ? rb.w / 16 : 4));
                    const float base_y = static_cast<float>(rb.y + 3);
                    const int16_t cible_y = static_cast<int16_t>(rb.y + 28);
                    int emis_g = 0;
                    for (int g = 0; g < 2; g++) {
                        const float gx_ofs = static_cast<float>(fetes_rand_plage(rng, -3, 3));
                        const float gy_ofs = static_cast<float>(g * 6);
                        const uint8_t sz = static_cast<uint8_t>(g == 0 ? 5 : 4);
                        if (emettre_copeau(base_x + gx_ofs, base_y + gy_ofs, sz, 950u, static_cast<int8_t>(r), true,
                                           cible_y)) {
                            emis_g++;
                        }
                    }
                    if (emis_g > 0) {
                        const uint32_t pinch = static_cast<uint32_t>(emis_g) * 950u;
                        rb.col[c] = rb.col[c] > pinch ? static_cast<uint16_t>(rb.col[c] - pinch) : 0u;
                    }
                }
            }

            // Glissement fluide + dégringolade visible sur CHAQUE rebord quand on incline
            if (tx > 0.01f || tx < -0.01f) {
                const float abs_t = tx > 0.0f ? tx : -tx;
                const uint32_t flux_k = static_cast<uint32_t>(abs_t * 78.0f);  // 0..71 / 256
                if (tx > 0.0f) {
                    // Glisse vers la droite : dégringolade visible au bord droit de chaque tuile
                    if (!rb.est_bord() && rb.col[FetesRebordNeige::kCols - 1] > 7500u && abs_t > 0.08f) {
                        const uint32_t deb =
                            (static_cast<uint32_t>(rb.col[FetesRebordNeige::kCols - 1]) * flux_k) / 256u;
                        if (deb > 450u) {
                            const float bx = static_cast<float>(rb.x + rb.w + 2);
                            const float by = static_cast<float>(rb.y + 2);
                            const int nb_g = deb > 1800u ? 2 : 1;
                            int emis_g = 0;
                            for (int g = 0; g < nb_g; g++) {
                                if (emettre_copeau(bx + static_cast<float>(g * 2), by + static_cast<float>(g * 5),
                                                   static_cast<uint8_t>(fetes_rand_plage(rng, 4, 6)),
                                                   static_cast<uint16_t>(deb / static_cast<uint32_t>(nb_g)),
                                                   static_cast<int8_t>(r), true, static_cast<int16_t>(rb.y + 24))) {
                                    emis_g++;
                                }
                            }
                            // Ne vide le bord que si la dégringolade a bien été affichée en flocons
                            if (emis_g > 0) {
                                const uint32_t eff = (deb * static_cast<uint32_t>(emis_g)) / static_cast<uint32_t>(nb_g);
                                rb.col[FetesRebordNeige::kCols - 1] =
                                    rb.col[FetesRebordNeige::kCols - 1] > eff
                                        ? static_cast<uint16_t>(rb.col[FetesRebordNeige::kCols - 1] - eff)
                                        : 0u;
                            }
                        }
                    }
                    for (int c = FetesRebordNeige::kCols - 2; c >= 0; c--) {
                        const uint32_t tr = (static_cast<uint32_t>(rb.col[c]) * flux_k) / 256u;
                        if (tr == 0u) continue;
                        const uint32_t cap = 65535u - rb.col[c + 1];
                        const uint32_t eff = tr < cap ? tr : cap;
                        rb.col[c] = static_cast<uint16_t>(rb.col[c] - eff);
                        rb.col[c + 1] = static_cast<uint16_t>(rb.col[c + 1] + eff);
                    }
                } else {
                    // Glisse vers la gauche : dégringolade visible au bord gauche de chaque tuile
                    if (!rb.est_bord() && rb.col[0] > 7500u && abs_t > 0.08f) {
                        const uint32_t deb = (static_cast<uint32_t>(rb.col[0]) * flux_k) / 256u;
                        if (deb > 450u) {
                            const float bx = static_cast<float>(rb.x - 2);
                            const float by = static_cast<float>(rb.y + 2);
                            const int nb_g = deb > 1800u ? 2 : 1;
                            int emis_g = 0;
                            for (int g = 0; g < nb_g; g++) {
                                if (emettre_copeau(bx - static_cast<float>(g * 2), by + static_cast<float>(g * 5),
                                                   static_cast<uint8_t>(fetes_rand_plage(rng, 4, 6)),
                                                   static_cast<uint16_t>(deb / static_cast<uint32_t>(nb_g)),
                                                   static_cast<int8_t>(r), true, static_cast<int16_t>(rb.y + 24))) {
                                    emis_g++;
                                }
                            }
                            if (emis_g > 0) {
                                const uint32_t eff = (deb * static_cast<uint32_t>(emis_g)) / static_cast<uint32_t>(nb_g);
                                rb.col[0] = rb.col[0] > eff ? static_cast<uint16_t>(rb.col[0] - eff) : 0u;
                            }
                        }
                    }
                    for (int c = 1; c < FetesRebordNeige::kCols; c++) {
                        const uint32_t tr = (static_cast<uint32_t>(rb.col[c]) * flux_k) / 256u;
                        if (tr == 0u) continue;
                        const uint32_t cap = 65535u - rb.col[c - 1];
                        const uint32_t eff = tr < cap ? tr : cap;
                        rb.col[c] = static_cast<uint16_t>(rb.col[c] - eff);
                        rb.col[c - 1] = static_cast<uint16_t>(rb.col[c - 1] + eff);
                    }
                }
            }

            // Relaxation d'angle de talus (plus douce en inclinaison pour laisser la pente visible)
            const uint32_t masque_rel = incline_fort ? 3u : 1u;
            if (((tick + static_cast<uint32_t>(r)) & masque_rel) == 0u) {
                rb.relacher_pente();
            }
            rb.verifier_changement();
        }

        // 5. Physique des 60 flocons / copeaux : descente strictement verticale selon la
        //    gravité réelle `(dir_x, dir_y)` quelle que soit l'inclinaison de l'écran !
        for (int i = 0; i < kMaxCopeaux; i++) {
            FetesCopeau& cp = copeaux[i];
            if (!cp.actif) continue;
            const float prev_y = cp.y;

            const float vt = vitesse_terminale(cp.plan);
            const uint32_t idx_osc = ((tick / 3u) + cp.phase) & 63u;
            // Balancement minuscule perpendiculaire à la verticale (naturel, jamais désordonné)
            const float osc = (static_cast<float>(kFetesCos64[idx_osc]) - 128.0f) * 0.0022f;
            const float tvx = dir_x * vt + (-dir_y) * osc;
            const float tvy = dir_y * vt + dir_x * osc;

            cp.vx += (tvx - cp.vx) * 0.34f;
            cp.vy += (tvy - cp.vy) * 0.34f;

            cp.x += cp.vx;
            cp.y += cp.vy;

            bool depose = false;

            // A) Dépôt sur un rebord intermédiaire traversé en descendant (tablette à l'endroit)
            if (endroit && cp.vy > 0.25f && cp.peut_poser && cp.y >= static_cast<float>(cp.min_y_pose)) {
                for (int r = 0; r < idx_bas; r++) {
                    if (r == cp.origine) continue;
                    FetesRebordNeige& rb = rebords[r];
                    if (prev_y <= static_cast<float>(rb.y + 3) && cp.y >= static_cast<float>(rb.y) &&
                        cp.x >= static_cast<float>(rb.x) && cp.x <= static_cast<float>(rb.x + rb.w)) {
                        int c = static_cast<int>(((cp.x - static_cast<float>(rb.x)) * FetesRebordNeige::kCols) /
                                                 (rb.w > 0 ? rb.w : 1));
                        if (c < 0) c = 0;
                        if (c >= FetesRebordNeige::kCols) c = FetesRebordNeige::kCols - 1;
                        if (rb.col[c] < 64500u) {
                            deposer_dans_rebord(rb, cp.x, cp.masse > 0u ? cp.masse : 1200u);
                            rb.verifier_changement();
                            depose = true;
                            break;
                        }
                    }
                }
            }

            // B) Arrivée en bas de l'écran (y >= 718)
            if (!depose && cp.y >= 718.0f) {
                if (idx_bas >= 0 && dir_y > 0.0f) {
                    deposer_dans_rebord(rebords[idx_bas], cp.x, cp.masse > 0u ? cp.masse : 900u);
                    rebords[idx_bas].verifier_changement();
                }
                depose = true;
            }

            // C) Arrivée en haut de l'écran (y <= 2) : tablette à l'envers → dépôt dans la congère haute !
            if (!depose && cp.y <= 2.0f && cp.vy < -0.1f) {
                if (idx_haut >= 0 && renverse) {
                    deposer_dans_rebord(rebords[idx_haut], cp.x, cp.masse > 0u ? cp.masse : 1100u);
                    rebords[idx_haut].verifier_changement();
                }
                depose = true;
            }

            // D) Sortie par les bords gauche / droite (tablette très penchée ou de côté)
            if (!depose && (cp.x < -8.0f || cp.x > 1288.0f)) {
                if (cp.masse > 0u && idx_bas >= 0 && idx_haut >= 0) {
                    FetesRebordNeige& cible = renverse ? rebords[idx_haut] : rebords[idx_bas];
                    deposer_dans_rebord(cible, cp.x < 0.0f ? 8.0f : 1272.0f, cp.masse);
                    cible.verifier_changement();
                }
                depose = true;
            }

            if (depose) {
                if (cp.permanent) {
                    replacer_flocon_permanent(cp);
                } else {
                    cp.actif = false;
                }
            }
        }
    }
};
