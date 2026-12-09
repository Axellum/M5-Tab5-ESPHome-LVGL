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
// - Accumulation progressive sur ~3,5..4 min sur tous les cadres et boutons, SANS remise
//   à zéro automatique (reste au max une fois rempli).
// - Inclinaison (axe X/Y écran en rotation 270 deg) : la neige glisse fluidement le long
//   des rebords et déborde en copeaux quand on penche fort.
// - Secousse / remuage : décroche une partie de la neige posée et libère un nuage de
//   copeaux multi-tailles qui tourbillonnent devant les tuiles puis redescendent se reposer.

struct FetesRebordNeige {
    static constexpr int kCols = 16;

    int16_t x = 0;       // coords logiques 1280×720
    int16_t w = 0;
    int16_t y = 0;       // arête supérieure du cadre/bouton (ou 720 pour le bas d'écran)
    uint8_t h_max = 12;  // épaisseur maximale du tas (px en 720p)
    uint8_t graine = 0;
    bool est_bas = false;
    bool sale = false;
    uint16_t col[kCols] = {};   // hauteur virgule fixe 0..65535 par colonne
    uint8_t rendu[kCols] = {};  // hauteur quantifiée en px déjà dessinée (évite invalidations inutiles)

    void initialiser(int16_t rx, int16_t rw, int16_t ry, uint8_t rh_max, uint8_t rgraine, bool bas, uint16_t niv_init) {
        x = rx;
        w = rw;
        y = ry;
        h_max = rh_max;
        graine = rgraine;
        est_bas = bas;
        sale = true;
        for (int c = 0; c < kCols; c++) {
            const uint8_t prof = fetes_profil_congere(c, kCols, graine, !bas);
            col[c] = static_cast<uint16_t>((static_cast<uint32_t>(niv_init) * prof) / 255u);
            rendu[c] = 255;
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
    uint8_t taille = 4;    // 3..8 px
    uint8_t phase = 0;     // balancement sinusoïdal
    uint8_t plan = 1;      // 0 = fin, 1 = moyen, 2 = gros copeau duveteux
    bool actif = false;
    bool permanent = false;  // 10 flocons permanents qui alimentent l'accumulation douce
    bool devant = true;      // passe devant les tuiles sans s'accrocher aux rebords intermédiaires
};

struct FetesBouleNeige {
    static constexpr int kMaxRebords = 16;
    static constexpr int kMaxCopeaux = 42;
    static constexpr int kNbPermanents = 10;

    FetesRebordNeige rebords[kMaxRebords] = {};
    int nb_rebords = 0;
    FetesCopeau copeaux[kMaxCopeaux] = {};

    // Gravité écran filtrée (rotation 270 deg : gx = -ay_imu, gy = ax_imu)
    float gx = 0.0f;
    float gy = 1.0f;
    float prev_ax = 0.0f;
    float prev_ay = 0.0f;
    float prev_az = 0.0f;
    bool imu_init = false;
    float energie_secousse = 0.0f;  // impulsion lissée (0..2.5)
    float impulsion_x = 0.0f;       // direction horizontale de la secousse
    float impulsion_y = 0.0f;       // direction verticale de la secousse
    uint32_t rng = 0x51A7C01Au;
    uint32_t tick = 0;

    void reinitialiser(bool vocal_visible, bool fond_clair) {
        nb_rebords = 0;
        gx = 0.0f;
        gy = 1.0f;
        imu_init = false;
        energie_secousse = 0.0f;
        impulsion_x = 0.0f;
        impulsion_y = 0.0f;
        tick = 0;

        auto aj = [&](int16_t rx, int16_t rw, int16_t ry, uint8_t rh, uint8_t gr, bool bas = false) {
            if (nb_rebords >= kMaxRebords) return;
            // Démarrage à ~12 % : fine pellicule fraîche, puis entassement sur ~3,5..4 min
            rebords[nb_rebords++].initialiser(rx, rw, ry, rh, gr, bas, 8000u);
        };

        // 1. Colonne gauche : boutons Domo/Discu si zone_vocal visible, sinon carte graphique/lecteur
        if (vocal_visible) {
            aj(24, 117, 90, 11, 3);
            aj(304, 117, 90, 11, 17);
        } else {
            aj(26, 393, 42, 13, 5);
        }
        // 2. Cadre Ok Nabu / mini-lecteur musique
        aj(26, 393, 236, 12, 11);
        // 3. Horloge centrale
        aj(448, 385, 20, 14, 19);
        // 4. Trois boutons du haut à droite (Maison, Engrenage, Manette)
        aj(861, 113, 20, 11, 29);
        aj(1001, 113, 20, 11, 37);
        aj(1141, 113, 20, 11, 43);
        // 5. Carte Températures Salon/Serre (visible en mode Jour saturé) + Tuile Clim
        if (fond_clair) {
            aj(861, 393, 132, 11, 53);
        }
        aj(861, 393, 236, 12, 59);
        // 6. Grand cadre central
        aj(28, 1224, 333, 17, 7);
        // 7. Les 5 tuiles du bas
        for (int t = 0; t < 5; t++) {
            aj(static_cast<int16_t>(33 + t * 250), 214, 435, 13, static_cast<uint8_t>(13 + t * 19));
        }
        // 8. Congère tout en bas de l'écran
        aj(0, 1280, 720, 24, 23, true);

        // 10 flocons permanents doux + 32 slots de copeaux libérés lors des secousses/débordements
        for (int i = 0; i < kMaxCopeaux; i++) {
            FetesCopeau& cp = copeaux[i];
            cp = {};
            cp.phase = static_cast<uint8_t>((i * 7) & 63);
            cp.plan = static_cast<uint8_t>(i % 3);
            cp.taille = cp.plan == 0 ? 3 : (cp.plan == 1 ? 5 : 7);
            cp.devant = (i % 5) != 0;  // la majorité passe devant les tuiles
            if (i < kNbPermanents) {
                cp.actif = true;
                cp.permanent = true;
                cp.x = static_cast<float>(fetes_rand_plage(rng, 16, 1264));
                cp.y = static_cast<float>(fetes_rand_plage(rng, 10, 700));
                cp.vy = 1.6f + static_cast<float>(cp.plan) * 0.9f;
            }
        }
    }

    // Reçoit un échantillon brut BMI270 (en g). Mapping rotation 270 deg (marble_game.cpp) :
    // X_écran = -ay_imu, Y_écran = +ax_imu (+1 g quand la tablette est posée droite).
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
            return;
        }
        // Passe-bas sur la gravité (inclinaison fluide)
        gx += (raw_gx - gx) * 0.25f;
        gy += (raw_gy - gy) * 0.25f;

        // Passe-haut sur les 3 axes : détecte un remuage / secousse franche
        const float dx = ax - prev_ax;
        const float dy = ay - prev_ay;
        const float dz = az - prev_az;
        prev_ax = ax;
        prev_ay = ay;
        prev_az = az;
        const float sec = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (sec > 0.24f) {
            const float exc = sec - 0.24f;
            energie_secousse += exc * 1.4f;
            if (energie_secousse > 2.5f) energie_secousse = 2.5f;
            // Impulsion directionnelle pour projeter les copeaux dans le sens du mouvement
            impulsion_x += (-dy) * 10.0f;
            impulsion_y += dx * 8.0f;
            if (impulsion_x > 16.0f) impulsion_x = 16.0f;
            if (impulsion_x < -16.0f) impulsion_x = -16.0f;
            if (impulsion_y > 14.0f) impulsion_y = 14.0f;
            if (impulsion_y < -14.0f) impulsion_y = -14.0f;
        }
    }

    void emettre_copeau(float cx, float cy, float vx, float vy, uint8_t taille) {
        for (int i = kNbPermanents; i < kMaxCopeaux; i++) {
            FetesCopeau& cp = copeaux[i];
            if (cp.actif) continue;
            cp.actif = true;
            cp.permanent = false;
            cp.x = cx;
            cp.y = cy;
            cp.vx = vx;
            cp.vy = vy;
            cp.taille = taille;
            cp.plan = taille >= 7 ? 2 : (taille >= 5 ? 1 : 0);
            cp.phase = static_cast<uint8_t>(fetes_rand(rng) & 63u);
            cp.devant = (fetes_rand(rng) % 10u) < 6u;  // 60 % passent devant les tuiles
            return;
        }
    }

    // Fait avancer la physique d'un pas (65 ms).
    void avancer() {
        tick++;

        // 1. Inclinaison effective avec zone morte douce (0.08 g) pour rester calme sur le pied
        float tx = 0.0f;
        if (gx > 0.08f) tx = gx - 0.08f;
        else if (gx < -0.08f) tx = gx + 0.08f;
        if (tx > 0.9f) tx = 0.9f;
        if (tx < -0.9f) tx = -0.9f;
        const bool renverse = (gy < -0.20f);

        // 2. Traitement d'une secousse active : décroche de la neige et projette des copeaux
        if (energie_secousse > 0.12f || renverse) {
            const float force = renverse ? 0.65f : (energie_secousse > 1.0f ? 1.0f : energie_secousse);
            // Décolle progressivement une fraction de la neige sur chaque rebord
            const uint32_t taux_drop = static_cast<uint32_t>(force * 18.0f);  // % par pas actif
            int budget_copeaux = renverse ? 6 : static_cast<int>(2.0f + force * 6.0f);
            for (int r = 0; r < nb_rebords; r++) {
                FetesRebordNeige& rb = rebords[r];
                uint32_t masse_perdue = 0;
                for (int c = 0; c < FetesRebordNeige::kCols; c++) {
                    if (rb.col[c] > 2000u) {
                        const uint32_t d = (static_cast<uint32_t>(rb.col[c]) * taux_drop) / 256u;
                        rb.col[c] = rb.col[c] > d ? static_cast<uint16_t>(rb.col[c] - d) : 0u;
                        masse_perdue += d;
                    }
                }
                if (budget_copeaux > 0 && masse_perdue > 250u) {
                    const float ex = static_cast<float>(rb.x + fetes_rand_plage(rng, 8, rb.w > 16 ? rb.w - 8 : 8));
                    const float ey = static_cast<float>(rb.y - 4);
                    const float rvx = static_cast<float>(fetes_rand_plage(rng, -90, 90)) * 0.1f + impulsion_x * 0.6f;
                    const float rvy =
                        renverse ? -5.0f : (static_cast<float>(fetes_rand_plage(rng, -110, -25)) * 0.1f + impulsion_y * 0.4f);
                    const uint8_t sz = static_cast<uint8_t>(fetes_rand_plage(rng, 4, 8));
                    emettre_copeau(ex, ey, rvx, rvy, sz);
                    budget_copeaux--;
                }
            }
            energie_secousse *= 0.78f;
            if (energie_secousse < 0.05f) energie_secousse = 0.0f;
        }
        impulsion_x *= 0.80f;
        impulsion_y *= 0.80f;

        // 3. Accumulation lente sans remise à zéro (~3,5..4 min pour 12 % → 100 % à 65 ms/tick)
        //    + glissement fluide des colonnes selon l'inclinaison `tx`.
        for (int r = 0; r < nb_rebords; r++) {
            FetesRebordNeige& rb = rebords[r];
            // Accumulation douce uniquement quand la tablette n'est pas renversée ni secouée
            if (!renverse && energie_secousse < 0.15f && ((tick + static_cast<uint32_t>(r)) & 3u) == 0u) {
                const int c = static_cast<int>(fetes_rand(rng) & 15u);
                const uint8_t prof = fetes_profil_congere(c, FetesRebordNeige::kCols, rb.graine, !rb.est_bas);
                const uint32_t cible = 28000u + (static_cast<uint32_t>(prof) * 37535u) / 255u;
                if (rb.col[c] < cible) {
                    const uint32_t inc = rb.est_bas ? 920u : 760u;
                    const uint32_t nxt = static_cast<uint32_t>(rb.col[c]) + inc;
                    rb.col[c] = nxt > cible ? static_cast<uint16_t>(cible) : static_cast<uint16_t>(nxt);
                }
            }

            // Écoulement fluide le long du rebord quand on incline la tablette
            if (tx > 0.01f || tx < -0.01f) {
                const float abs_t = tx > 0.0f ? tx : -tx;
                const uint32_t flux_k = static_cast<uint32_t>(abs_t * 58.0f);  // 0..52 / 256 par pas
                if (tx > 0.0f) {
                    // Glisse vers la droite : débordement par le bord droit (sauf bas d'écran)
                    if (!rb.est_bas && rb.col[FetesRebordNeige::kCols - 1] > 18000u && abs_t > 0.16f) {
                        const uint32_t deb = (static_cast<uint32_t>(rb.col[FetesRebordNeige::kCols - 1]) * flux_k) / 256u;
                        rb.col[FetesRebordNeige::kCols - 1] = static_cast<uint16_t>(rb.col[FetesRebordNeige::kCols - 1] - deb);
                        if (deb > 1400u && (tick & 1u) == 0u) {
                            emettre_copeau(static_cast<float>(rb.x + rb.w), static_cast<float>(rb.y), 2.5f + abs_t * 4.0f,
                                           1.5f, static_cast<uint8_t>(fetes_rand_plage(rng, 4, 7)));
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
                    // Glisse vers la gauche : débordement par le bord gauche
                    if (!rb.est_bas && rb.col[0] > 18000u && abs_t > 0.16f) {
                        const uint32_t deb = (static_cast<uint32_t>(rb.col[0]) * flux_k) / 256u;
                        rb.col[0] = static_cast<uint16_t>(rb.col[0] - deb);
                        if (deb > 1400u && (tick & 1u) == 0u) {
                            emettre_copeau(static_cast<float>(rb.x), static_cast<float>(rb.y), -(2.5f + abs_t * 4.0f),
                                           1.5f, static_cast<uint8_t>(fetes_rand_plage(rng, 4, 7)));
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
            rb.verifier_changement();
        }

        // 4. Physique des copeaux / flocons en suspension (gravité réelle + frottement + dépôt)
        const float grav_x = tx * 0.55f;
        const float grav_y = (gy >= 0.15f ? gy : (gy <= -0.15f ? gy : 0.35f)) * 0.35f;
        for (int i = 0; i < kMaxCopeaux; i++) {
            FetesCopeau& cp = copeaux[i];
            if (!cp.actif) continue;
            const float prev_y = cp.y;
            const uint32_t idx_osc = ((tick / 2u) + cp.phase) & 63u;
            const float osc = (static_cast<float>(kFetesCos64[idx_osc]) - 128.0f) * 0.012f;

            cp.vx = cp.vx * 0.93f + grav_x + osc;
            cp.vy = cp.vy * 0.94f + grav_y * (0.75f + static_cast<float>(cp.plan) * 0.25f);
            // Vitesse terminale douce (comme dans le liquide d'une boule à neige)
            const float vmax_y = 2.6f + static_cast<float>(cp.plan) * 1.3f;
            if (cp.vy > vmax_y && energie_secousse < 0.2f) cp.vy = vmax_y;
            if (cp.vy < -12.0f) cp.vy = -12.0f;

            cp.x += cp.vx;
            cp.y += cp.vy;

            // Rebonds doux sur les bords gauche/droite de la boule à neige
            if (cp.x < 4.0f) {
                cp.x = 4.0f;
                cp.vx = cp.vx < 0.0f ? -cp.vx * 0.4f : cp.vx;
            } else if (cp.x > 1276.0f) {
                cp.x = 1276.0f;
                cp.vx = cp.vx > 0.0f ? -cp.vx * 0.4f : cp.vx;
            }
            if (cp.y < -12.0f) {
                if (renverse) {
                    cp.y = 4.0f;
                    cp.vy = 0.0f;
                } else {
                    cp.y = 716.0f;
                }
            }

            // Dépôt sur un rebord traversé en descendant (pour les copeaux qui ne passent pas devant)
            bool depose = false;
            if (cp.vy > 0.3f && !cp.devant && energie_secousse < 0.2f) {
                for (int r = 0; r < nb_rebords - 1; r++) {
                    FetesRebordNeige& rb = rebords[r];
                    if (prev_y <= static_cast<float>(rb.y) && cp.y >= static_cast<float>(rb.y) &&
                        cp.x >= static_cast<float>(rb.x) && cp.x <= static_cast<float>(rb.x + rb.w)) {
                        int c = static_cast<int>(((cp.x - static_cast<float>(rb.x)) * FetesRebordNeige::kCols) /
                                                 (rb.w > 0 ? rb.w : 1));
                        if (c < 0) c = 0;
                        if (c >= FetesRebordNeige::kCols) c = FetesRebordNeige::kCols - 1;
                        if (rb.col[c] < 64000u) {
                            const uint32_t ajout = static_cast<uint32_t>(cp.taille) * 650u;
                            const uint32_t nxt = static_cast<uint32_t>(rb.col[c]) + ajout;
                            rb.col[c] = nxt > 65535u ? 65535u : static_cast<uint16_t>(nxt);
                            rb.verifier_changement();
                            depose = true;
                            break;
                        }
                    }
                }
            }

            // Arrivée tout en bas de l'écran : dépôt dans la congère du bas
            if (!depose && cp.y >= 716.0f) {
                if (nb_rebords > 0) {
                    FetesRebordNeige& bas = rebords[nb_rebords - 1];
                    int c = static_cast<int>((cp.x * FetesRebordNeige::kCols) / 1280.0f);
                    if (c < 0) c = 0;
                    if (c >= FetesRebordNeige::kCols) c = FetesRebordNeige::kCols - 1;
                    const uint32_t ajout = static_cast<uint32_t>(cp.taille) * 550u;
                    const uint32_t nxt = static_cast<uint32_t>(bas.col[c]) + ajout;
                    bas.col[c] = nxt > 65535u ? 65535u : static_cast<uint16_t>(nxt);
                    bas.verifier_changement();
                }
                depose = true;
            }

            if (depose) {
                if (cp.permanent) {
                    // Les 10 flocons permanents repartent du haut de l'écran
                    cp.x = static_cast<float>(fetes_rand_plage(rng, 16, 1264));
                    cp.y = -6.0f;
                    cp.vx = 0.0f;
                    cp.vy = 1.6f + static_cast<float>(cp.plan) * 0.9f;
                    cp.devant = (fetes_rand(rng) % 10u) < 6u;
                } else {
                    cp.actif = false;
                }
            }
        }
    }
};
