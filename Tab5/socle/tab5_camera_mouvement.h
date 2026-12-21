/**
 * [AI-CONTEXT]
 * @file tab5_camera_mouvement.h
 * @role Fonctions pures de la caméra interne (réduction d'échelle RGB565 en place,
 *       grille de luminance 16×9 et détecteur de mouvement insensible aux dérives
 *       globales d'exposition). Sans dépendance ESPHome ni LVGL : compilé et testé
 *       sur PC par tools/test_tab5_socle.cpp.
 * @architecture_constraint
 *   - reduire_rgb565_en_place() parcourt destination (dy, dx) de manière monotone
 *     croissante avec dst <= src : la lecture (sy, sx) ne lit jamais un pixel déjà
 *     écrasé.
 *   - DetecteurMouvement n'utilise que des entiers (aucun flottant) et gère le
 *     rebouclage de millis() par soustraction signée.
 * @ai_instruction Ne pas ajouter d'allocation dynamique ni d'appel ESPHome/LVGL ici.
 */
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace camera_local {

constexpr int kGrilleL = 16;
constexpr int kGrilleH = 9;
constexpr int kGrilleN = kGrilleL * kGrilleH;

struct TailleCible {
    int largeur = 0;
    int hauteur = 0;
};

// Taille homothétique tenant dans (max_l, max_h), sans agrandir, dimensions paires (>= 2).
inline TailleCible taille_ajustee(int src_l, int src_h, int max_l, int max_h) {
    if (src_l <= 0 || src_h <= 0 || max_l <= 0 || max_h <= 0) return {0, 0};
    if (src_l <= max_l && src_h <= max_h) return {src_l, src_h};
    int dst_l = max_l;
    int dst_h = static_cast<int>((static_cast<int64_t>(src_h) * dst_l) / src_l);
    if (dst_h > max_h) {
        dst_h = max_h;
        dst_l = static_cast<int>((static_cast<int64_t>(src_l) * dst_h) / src_h);
    }
    dst_l &= ~1;
    dst_h &= ~1;
    if (dst_l < 2) dst_l = 2;
    if (dst_h < 2) dst_h = 2;
    return {dst_l, dst_h};
}

// Réduction RGB565 (2 octets/pixel petit-boutiste) en place, au plus proche voisin.
inline bool reduire_rgb565_en_place(uint8_t* pixels, int src_l, int src_h, int src_pas, int dst_l, int dst_h) {
    if (pixels == nullptr || src_l <= 0 || src_h <= 0 || dst_l <= 0 || dst_h <= 0) return false;
    if (dst_l > src_l || dst_h > src_h || src_pas < src_l * 2) return false;
    if (dst_l == src_l && dst_h == src_h && src_pas == dst_l * 2) return true;
    const size_t dst_pas = static_cast<size_t>(dst_l) * 2u;
    for (int dy = 0; dy < dst_h; dy++) {
        const int sy = static_cast<int>((static_cast<int64_t>(dy) * src_h) / dst_h);
        const uint8_t* ligne_src = pixels + static_cast<size_t>(sy) * static_cast<size_t>(src_pas);
        uint8_t* ligne_dst = pixels + static_cast<size_t>(dy) * dst_pas;
        for (int dx = 0; dx < dst_l; dx++) {
            const int sx = static_cast<int>((static_cast<int64_t>(dx) * src_l) / dst_l);
            const size_t off_s = static_cast<size_t>(sx) * 2u;
            const size_t off_d = static_cast<size_t>(dx) * 2u;
            ligne_dst[off_d] = ligne_src[off_s];
            ligne_dst[off_d + 1] = ligne_src[off_s + 1];
        }
    }
    return true;
}

// Extrait une grille de luminance BT.601 (0..255) de 16×9 cellules (4×4 échantillons/cellule).
inline void extraire_grille_luma_rgb565(const uint8_t* pixels, int largeur, int hauteur, int pas,
                                        uint8_t out[kGrilleN]) {
    if (out == nullptr) return;
    if (pixels == nullptr || largeur <= 0 || hauteur <= 0 || pas < largeur * 2) {
        std::memset(out, 0, kGrilleN);
        return;
    }
    for (int cy = 0; cy < kGrilleH; cy++) {
        const int y0 = (cy * hauteur) / kGrilleH;
        const int y1 = ((cy + 1) * hauteur) / kGrilleH;
        const int hy = y1 > y0 ? y1 - y0 : 1;
        for (int cx = 0; cx < kGrilleL; cx++) {
            const int x0 = (cx * largeur) / kGrilleL;
            const int x1 = ((cx + 1) * largeur) / kGrilleL;
            const int wx = x1 > x0 ? x1 - x0 : 1;
            uint32_t somme = 0;
            for (int sy_i = 0; sy_i < 4; sy_i++) {
                const int y = y0 + (hy * (2 * sy_i + 1)) / 8;
                const int yc = y < hauteur ? y : hauteur - 1;
                const uint8_t* ligne = pixels + static_cast<size_t>(yc) * static_cast<size_t>(pas);
                for (int sx_i = 0; sx_i < 4; sx_i++) {
                    const int x = x0 + (wx * (2 * sx_i + 1)) / 8;
                    const int xc = x < largeur ? x : largeur - 1;
                    const size_t off = static_cast<size_t>(xc) * 2u;
                    const uint16_t v = static_cast<uint16_t>(ligne[off]) |
                                       (static_cast<uint16_t>(ligne[off + 1]) << 8);
                    const uint32_t r = ((v >> 11) & 0x1Fu) * 255u / 31u;
                    const uint32_t g = ((v >> 5) & 0x3Fu) * 255u / 63u;
                    const uint32_t b = (v & 0x1Fu) * 255u / 31u;
                    somme += (r * 77u + g * 150u + b * 29u) >> 8;
                }
            }
            out[cy * kGrilleL + cx] = static_cast<uint8_t>(somme / 16u);
        }
    }
}

struct ConfigMouvement {
    int sensibilite = 50;           // 1 (très peu sensible) .. 100 (très sensible)
    uint32_t maintien_ms = 15000;   // durée de maintien après le dernier mouvement
    uint32_t masque_ms = 2500;      // délai ignoré après changement de rétroéclairage
    uint8_t luma_min = 12;          // garde obscurité (0..255)
    uint8_t saut_global_max = 28;   // saut lumineux global = ré-ancrage sans alerte
};

struct ResultatMouvement {
    bool actif = false;
    bool declenche = false;
    uint8_t score_pct = 0;
    uint8_t luma_moy = 0;
    bool trop_sombre = false;
    bool masque = false;
};

struct DetecteurMouvement {
    uint8_t ref[kGrilleN] = {};
    bool initialise = false;
    bool actif = false;
    uint32_t dernier_mvt_ms = 0;
    uint32_t ignorer_jusqua_ms = 0;
    bool masque_pose = false;

    void reinitialiser() {
        std::memset(ref, 0, sizeof(ref));
        initialise = false;
        actif = false;
        dernier_mvt_ms = 0;
        ignorer_jusqua_ms = 0;
        masque_pose = false;
    }

    // Ne raccourcit jamais un masquage plus long déjà actif (sûr au rebouclage de millis()).
    void ignorer_pendant(uint32_t now_ms, uint32_t duree_ms) {
        const uint32_t fin = now_ms + duree_ms;
        if (!masque_pose || static_cast<int32_t>(fin - ignorer_jusqua_ms) > 0) {
            ignorer_jusqua_ms = fin;
            masque_pose = true;
        }
    }

    bool tic_maintien(uint32_t now_ms, uint32_t maintien_ms) {
        if (actif && (now_ms - dernier_mvt_ms) >= maintien_ms) {
            actif = false;
        }
        return actif;
    }

    ResultatMouvement evaluer(const uint8_t grille[kGrilleN], uint32_t now_ms, const ConfigMouvement& cfg) {
        ResultatMouvement res{};
        if (grille == nullptr) {
            res.actif = tic_maintien(now_ms, cfg.maintien_ms);
            return res;
        }

        uint32_t somme_cur = 0;
        for (int i = 0; i < kGrilleN; i++) somme_cur += grille[i];
        const int moy_cur = static_cast<int>(somme_cur / kGrilleN);
        res.luma_moy = static_cast<uint8_t>(moy_cur);

        bool masquage_actif = false;
        if (masque_pose) {
            if (static_cast<int32_t>(now_ms - ignorer_jusqua_ms) < 0) {
                masquage_actif = true;
            } else {
                masque_pose = false;
            }
        }

        if (!initialise || masquage_actif) {
            std::memcpy(ref, grille, kGrilleN);
            initialise = true;
            res.masque = masquage_actif;
            res.actif = tic_maintien(now_ms, cfg.maintien_ms);
            return res;
        }

        if (moy_cur < cfg.luma_min) {
            for (int i = 0; i < kGrilleN; i++) {
                ref[i] = static_cast<uint8_t>((static_cast<int>(ref[i]) * 3 + grille[i] + 2) / 4);
            }
            res.trop_sombre = true;
            res.actif = tic_maintien(now_ms, cfg.maintien_ms);
            return res;
        }

        uint32_t somme_ref = 0;
        for (int i = 0; i < kGrilleN; i++) somme_ref += ref[i];
        const int moy_ref = static_cast<int>(somme_ref / kGrilleN);
        const int delta_global = std::abs(moy_cur - moy_ref);
        if (delta_global > cfg.saut_global_max) {
            std::memcpy(ref, grille, kGrilleN);
            res.masque = true;
            res.actif = tic_maintien(now_ms, cfg.maintien_ms);
            return res;
        }

        int s = cfg.sensibilite;
        if (s < 1) s = 1;
        if (s > 100) s = 100;
        const int seuil_cellule = 36 - ((s - 1) * 26) / 99;
        const int cellules_min = 10 - ((s - 1) * 7) / 99;

        int actives = 0;
        for (int i = 0; i < kGrilleN; i++) {
            const int ec = static_cast<int>(grille[i]) - moy_cur;
            const int er = static_cast<int>(ref[i]) - moy_ref;
            if (std::abs(ec - er) >= seuil_cellule) actives++;
        }

        int score = (actives * 100) / (cellules_min * 3);
        if (score > 100) score = 100;
        res.score_pct = static_cast<uint8_t>(score);

        if (actives >= cellules_min) {
            res.declenche = true;
            actif = true;
            dernier_mvt_ms = now_ms;
            for (int i = 0; i < kGrilleN; i++) {
                ref[i] = static_cast<uint8_t>((static_cast<int>(ref[i]) * 7 + grille[i] + 4) / 8);
            }
            res.actif = true;
        } else {
            for (int i = 0; i < kGrilleN; i++) {
                ref[i] = static_cast<uint8_t>((static_cast<int>(ref[i]) * 3 + grille[i] + 2) / 4);
            }
            res.actif = tic_maintien(now_ms, cfg.maintien_ms);
        }
        return res;
    }
};

}  // namespace camera_local
