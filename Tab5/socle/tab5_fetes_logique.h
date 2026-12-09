/**
 * [AI-CONTEXT]
 * @file tab5_fetes_logique.h
 * @role Logique pure (sans LVGL ni ESPHome) des thèmes festifs : correspondance index de
 *       thème → type de décor, et détection d'un fond clair saturé nécessitant des capsules
 *       de contraste derrière les textes hors cartes.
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
