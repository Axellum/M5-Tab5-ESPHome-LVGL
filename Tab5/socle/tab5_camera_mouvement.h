/**
 * [AI-CONTEXT]
 * @file tab5_camera_mouvement.h
 * @role Fonctions pures des caméras (tailles cibles « contenue » et « couvrante »,
 *       ce qu'on demande au PPA de l'ESP32-P4 — facteur au 1/16, fenêtre, choix de la
 *       méthode —, réduction d'échelle RGB565 en place par moyenne de zone (le repli),
 *       grille de luminance 16×9 et détecteur de mouvement insensible aux dérives
 *       globales d'exposition).
 *       Sans dépendance ESPHome ni LVGL : compilé et testé sur PC par
 *       tools/test_tab5_socle.cpp.
 * @architecture_constraint
 *   - reduire_rgb565_moyenne_en_place() parcourt la destination (dy, dx) dans l'ordre
 *     (lignes puis colonnes) avec dst <= src sur les deux côtés : la zone source d'un
 *     pixel commence toujours à une adresse >= celle où il est écrit, et les zones des
 *     pixels suivants plus loin encore ; la zone est lue en entier avant l'écriture.
 *     Aucun pixel lu n'a donc été écrasé (tools/test_tab5_socle.cpp le vérifie contre
 *     une référence hors place, sur toutes les tailles jusqu'à 24 × 14 et pas > l × 2).
 *   - Moyenne en entiers seulement (aucun flottant, aucune allocation, aucun appel de
 *     bibliothèque sur l'ESP32-P4) : les trois canaux sont sommés d'une seule addition
 *     (rgb565_etale, 32 pixels au plus), la division par l'aire passe par un décalage
 *     (puissance de deux) ou une table d'inverses exacte jusqu'à 64 pixels. Chemin
 *     rapide sans branche par pixel pour une réduction de moins de 2 fois (vue en grand).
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

// Plus petite taille homothétique qui COUVRE (min_l, min_h) — largeur >= min_l ET hauteur
// >= min_h —, sans agrandir : vignette de la mosaïque, que LVGL recadre ensuite au centre
// de sa case. Une source qui n'excède pas la borne sur un côté reste telle quelle (la
// réduire ferait passer ce côté sous la borne). Dimensions arrondies au pair au-dessus
// quand la source le permet.
inline TailleCible taille_couvrante(int src_l, int src_h, int min_l, int min_h) {
    if (src_l <= 0 || src_h <= 0 || min_l <= 0 || min_h <= 0) return {0, 0};
    if (src_l <= min_l || src_h <= min_h) return {src_l, src_h};
    int dst_l = 0;
    int dst_h = 0;
    // Le côté dont le rapport min / src est le plus grand commande ; l'autre, arrondi au-dessus.
    if (static_cast<int64_t>(min_l) * src_h >= static_cast<int64_t>(min_h) * src_l) {
        dst_l = min_l;
        dst_h = static_cast<int>((static_cast<int64_t>(src_h) * min_l + src_l - 1) / src_l);
    } else {
        dst_h = min_h;
        dst_l = static_cast<int>((static_cast<int64_t>(src_l) * min_h + src_h - 1) / src_h);
    }
    if ((dst_l & 1) != 0 && dst_l < src_l) dst_l++;
    if ((dst_h & 1) != 0 && dst_h < src_h) dst_h++;
    return {dst_l, dst_h};
}

// ─── Réduction par le PPA de l'ESP32-P4 (opération SRM, pilote esp_driver_ppa) ───────────
// Ce que fait le matériel (ESP-IDF 6.1.1, ppa_srm.c et docs/.../ppa.rst) : le facteur
// d'échelle a 4 bits de fraction (PPA_LL_SRM_SCALING_FRAG_MAX = 16), il est TRONQUÉ au
// 1/16 ; une réduction vaut donc k / 16, k de 1 à 15. La sortie n'est pas réglable : le
// pilote la calcule, floor(bloc × k / 16) sur chaque côté (exact aussi bloc par bloc : un
// macrobloc de 32 ou 16 pixels donne 2k ou k pixels). Interpolation bilinéaire (ppa.rst).
// Ici : le calcul pur de ce qu'on demande au PPA, testé sur PC ; l'appel est dans
// tab5_cameras_charge.cpp.
constexpr int kPpaSeiziemes = 16;

// Côté de sortie du PPA pour un bloc d'entrée de `bloc` pixels réduit de k / 16.
inline int ppa_cote_sortie(int bloc, int k) {
    return static_cast<int>((static_cast<int64_t>(bloc) * k) / kPpaSeiziemes);
}

struct PlanPpa {
    int k = 0;                       // facteur k / 16 (1 … 15) ; 0 : rien à demander au PPA
    int bloc_x = 0, bloc_y = 0;      // fenêtre lue dans la source (décalage, pixels)
    int bloc_l = 0, bloc_h = 0;      // … et sa taille
    int largeur = 0, hauteur = 0;    // taille de sortie (celle que le pilote écrira)
};

// CONTENIR (vue en grand) : le plus grand k dont la sortie TIENT dans max_l × max_h, image
// entière (rien n'est coupé). Le pas de 1/16 la laisse un peu plus petite que la borne quand
// le rapport n'est pas un seizième (1152 × 648 → 936 × 526 dans 960 × 540) ; 1280 × 720 →
// 960 × 540 et 1920 × 1080 → 960 × 540 tombent juste. k = 0 si la source tient déjà ou si
// même 1/16 dépasse.
inline PlanPpa plan_ppa_contenir(int src_l, int src_h, int max_l, int max_h) {
    PlanPpa p;
    if (src_l <= 0 || src_h <= 0 || max_l <= 0 || max_h <= 0) return p;
    if (src_l <= max_l && src_h <= max_h) return p;
    for (int k = kPpaSeiziemes - 1; k >= 1; k--) {
        const int l = ppa_cote_sortie(src_l, k), h = ppa_cote_sortie(src_h, k);
        if (l <= max_l && h <= max_h) {
            if (l <= 0 || h <= 0) return p;
            p = {k, 0, 0, src_l, src_h, l, h};
            return p;
        }
    }
    return p;
}

// COUVRIR (vignette) : le plus petit k dont la sortie COUVRE min_l × min_h, puis la fenêtre
// CENTRÉE la plus petite qui la couvre encore : la sortie fait min_l × min_h, à un pixel près
// au-dessus. LVGL recadrait déjà l'image au centre de sa case : ce qui est coupé ici est ce
// qu'il aurait caché, et l'image arrive presque à la taille de la case (pas de mise à
// l'échelle LVGL sur le cœur 1, kSansEchelleMin de tab5_cameras.cpp). Même règle que
// taille_couvrante() : une source qui ne dépasse pas la borne sur un côté reste telle quelle
// (k = 0), et jamais d'agrandissement (k = 16 : rien à réduire, k = 0).
inline PlanPpa plan_ppa_couvrir(int src_l, int src_h, int min_l, int min_h) {
    PlanPpa p;
    if (src_l <= 0 || src_h <= 0 || min_l <= 0 || min_h <= 0) return p;
    if (src_l <= min_l || src_h <= min_h) return p;
    for (int k = 1; k < kPpaSeiziemes; k++) {
        if (ppa_cote_sortie(src_l, k) < min_l || ppa_cote_sortie(src_h, k) < min_h) continue;
        // Plus petit bloc b tel que floor(b · k / 16) >= min : b = ceil(min · 16 / k) <= src.
        const int bl = (min_l * kPpaSeiziemes + k - 1) / k;
        const int bh = (min_h * kPpaSeiziemes + k - 1) / k;
        p = {k, (src_l - bl) / 2, (src_h - bh) / 2, bl, bh, ppa_cote_sortie(bl, k), ppa_cote_sortie(bh, k)};
        return p;
    }
    return p;
}

// Octets du tampon de sortie du PPA : largeur × hauteur × 2, arrondis à `alignement` (ligne
// de cache : adresse ET taille du tampon de sortie doivent l'être, ppa_check_buffer_alignment).
inline size_t ppa_octets_sortie(int largeur, int hauteur, size_t alignement) {
    if (largeur <= 0 || hauteur <= 0) return 0;
    const size_t n = static_cast<size_t>(largeur) * static_cast<size_t>(hauteur) * 2u;
    if (alignement <= 1) return n;
    return (n + alignement - 1u) / alignement * alignement;
}

// Comment réduire une image décodée : rien (elle tient), par le PPA, ou par la moyenne de
// zone du cœur 0 (reduire_rgb565_moyenne_en_place, le repli : PPA indisponible ou refusé,
// réduction de plus de 16 fois).
enum class MethodeReduction : uint8_t {
    AUCUNE,
    PPA,
    MOYENNE,
};

struct ChoixReduction {
    MethodeReduction methode = MethodeReduction::AUCUNE;
    PlanPpa ppa;            // methode == PPA
    TailleCible moyenne;    // methode == MOYENNE : taille_ajustee() ou taille_couvrante()
};

// `couvrir` : vignette (COUVRIR), sinon vue en grand (CONTENIR). `ppa` : le PPA est prêt et
// n'a pas encore refusé ; faux, c'est le repli (même borne, même mode, taille exacte).
inline ChoixReduction choisir_reduction(int src_l, int src_h, int max_l, int max_h, bool couvrir, bool ppa) {
    ChoixReduction c;
    if (src_l <= 0 || src_h <= 0 || max_l <= 0 || max_h <= 0) return c;
    const TailleCible cible =
        couvrir ? taille_couvrante(src_l, src_h, max_l, max_h) : taille_ajustee(src_l, src_h, max_l, max_h);
    if (cible.largeur <= 0 || cible.hauteur <= 0 || (cible.largeur >= src_l && cible.hauteur >= src_h)) return c;
    if (ppa) {
        const PlanPpa p = couvrir ? plan_ppa_couvrir(src_l, src_h, max_l, max_h)
                                  : plan_ppa_contenir(src_l, src_h, max_l, max_h);
        if (p.k > 0) {
            c.methode = MethodeReduction::PPA;
            c.ppa = p;
            return c;
        }
    }
    c.methode = MethodeReduction::MOYENNE;
    c.moyenne = cible;
    return c;
}

// Inverses de l'aire d'une zone (1 … kAireInverseMax pixels) en virgule fixe, 2^24 / n
// arrondi au-dessus : (x * inverse) >> 24 == x / n (division entière) tant que x · n < 2^24.
// Ici x = somme d'un canal (6 bits au plus) + n / 2 < 64 n et n <= 64 : x · n < 2^18, et
// x * inverse < 2^31 (pas de débordement). Au-delà de 64 pixels (réduction de plus de
// 8 fois), une vraie division.
constexpr int kAireInverseMax = 64;
struct InversesAire {
    uint32_t v[kAireInverseMax + 1];
    constexpr InversesAire() : v{} {
        for (int n = 1; n <= kAireInverseMax; n++) v[n] = ((1u << 24) + static_cast<uint32_t>(n) - 1u) / static_cast<uint32_t>(n);
    }
};
inline constexpr InversesAire kInversesAire{};

// Moyenne arrondie (somme + n / 2) / n, sans division pour n <= kAireInverseMax.
inline uint32_t moyenne_zone(uint32_t somme, uint32_t n) {
    const uint32_t x = somme + n / 2u;
    return n <= static_cast<uint32_t>(kAireInverseMax) ? (x * kInversesAire.v[n]) >> 24 : x / n;
}

// Un pixel RGB565 (petit-boutiste) « étalé » sur 32 bits : B en 0-4, R en 11-15, G en 21-26.
// Chaque canal a des bits libres au-dessus de lui, donc la somme de kAirePaquetMax pixels au
// plus se fait d'une seule addition par pixel, arrondi n / 2 compris : B tient en 0-10
// (31 × 32 + 16 < 2^11), R en 11-20 (31 × 32 + 16 < 2^10), G en 21-31 (63 × 32 + 16 < 2^11).
// Lu d'un seul accès 16 bits : `p` est aligné sur 2 (tampon aligné, pas pair, vérifié par
// l'appelant) et les cibles sont petit-boutistes (ESP32-P4, PC), comme le RGB565 de LVGL.
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__)
static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "RGB565 lu en petit-boutiste natif");
#endif
constexpr uint32_t kAirePaquetMax = 32;
// log2(n) des aires en puissance de deux jusqu'à kAirePaquetMax (sans __builtin_ctz, qui
// est un appel de bibliothèque sur l'ESP32-P4 sans l'extension Zbb).
struct Log2Aire {
    uint8_t k[kAirePaquetMax + 1];
    constexpr Log2Aire() : k{} {
        for (uint32_t n = 1, e = 0; n <= kAirePaquetMax; n *= 2, e++) k[n] = static_cast<uint8_t>(e);
    }
};
inline constexpr Log2Aire kLog2Aire{};
inline uint32_t rgb565_etale(const uint8_t* p) {
    uint16_t v16 = 0;
    std::memcpy(&v16, __builtin_assume_aligned(p, 2), 2);
    const uint32_t v = v16;
    return (v | (v << 16)) & 0x07E0F81Fu;
}

// Réduction RGB565 (2 octets/pixel petit-boutiste) en place, par moyenne de zone (box
// filter) : chaque pixel de sortie vaut la moyenne de R, G et B (séparément) du rectangle
// source [sx0, sx1) × [sy0, sy1) qu'il recouvre (au moins un pixel). Les zones pavent la
// source : chaque pixel source est lu une fois. Sortie tassée (pas = dst_l × 2).
// Faux (rien n'est touché) si la destination dépasse la source sur un côté, si le pas est
// trop petit ou impair, si le tampon n'est pas aligné sur 2 ou si une taille dépasse 16 384.
inline bool reduire_rgb565_moyenne_en_place(uint8_t* pixels, int src_l, int src_h, int src_pas, int dst_l,
                                            int dst_h) {
    if (pixels == nullptr || src_l <= 0 || src_h <= 0 || dst_l <= 0 || dst_h <= 0) return false;
    if (dst_l > src_l || dst_h > src_h || src_pas < src_l * 2 || (src_pas & 1) != 0) return false;
    if ((reinterpret_cast<uintptr_t>(pixels) & 1u) != 0) return false;
    if (src_l > 16384 || src_h > 16384) return false;
    if (dst_l == src_l && dst_h == src_h && src_pas == dst_l * 2) return true;
    const uint32_t sl = static_cast<uint32_t>(src_l), sh = static_cast<uint32_t>(src_h);
    const uint32_t dl = static_cast<uint32_t>(dst_l), dh = static_cast<uint32_t>(dst_h);
    const size_t pas = static_cast<size_t>(src_pas);
    // Bornes des zones sans division par pixel : s1 = floor((d + 1) · src / dst) avancé par
    // quotient + reste (Bresenham). src >= dst : chaque zone fait au moins un pixel.
    const uint32_t qx = sl / dl, rx = sl % dl, qy = sh / dh, ry = sh % dh;
    uint8_t* sortie = pixels;   // avance de 2 octets par pixel écrit, dans l'ordre
    uint32_t sy0 = 0, ey = 0;
    if (qx == 1 && qy == 1) {
        // Chemin rapide : réduction de moins de 2 fois sur chaque côté (1280 × 720 → 960 × 540,
        // la vue en grand) : zones de 1 ou 2 pixels de côté. Toujours 4 lectures — une colonne
        // ou une ligne seule est lue deux fois —, donc toujours une moyenne sur 4 : même résultat
        // exact que la moyenne sur 1 ou 2 (4v + 2 >> 2 = v ; 2(a + b) + 2 >> 2 = (a + b + 1) >> 1),
        // sans branche par pixel. Les lectures restent dans la zone du pixel.
        for (uint32_t dy = 0; dy < dh; dy++) {
            uint32_t sy1 = sy0 + 1u;
            ey += ry;
            if (ey >= dh) {
                ey -= dh;
                sy1++;
            }
            const uint8_t* p0 = pixels + static_cast<size_t>(sy0) * pas;
            const size_t bas = static_cast<size_t>(sy1 - sy0 - 1u) * pas;   // 0 : la même ligne
            uint32_t ex = 0;
            for (uint32_t dx = 0; dx < dl; dx++) {
                ex += rx;
                const uint32_t deux = ex >= dl ? 1u : 0u;   // zone de 2 colonnes
                ex -= deux * dl;
                const size_t c = static_cast<size_t>(deux) * 2u;
                const uint32_t s = rgb565_etale(p0) + rgb565_etale(p0 + c) + rgb565_etale(p0 + bas) +
                                   rgb565_etale(p0 + bas + c);
                const uint32_t m = ((s + 2u * 0x00200801u) >> 2) & 0x07E0F81Fu;
                const uint16_t v16 = static_cast<uint16_t>(m | (m >> 16));
                std::memcpy(__builtin_assume_aligned(sortie, 2), &v16, 2);
                sortie += 2;
                p0 += 2u + c;
            }
            sy0 = sy1;
        }
        return true;
    }
    for (uint32_t dy = 0; dy < dh; dy++) {
        uint32_t sy1 = sy0 + qy;
        ey += ry;
        if (ey >= dh) {
            ey -= dh;
            sy1++;
        }
        const uint32_t zh = sy1 - sy0;
        const uint8_t* ligne0 = pixels + static_cast<size_t>(sy0) * pas;
        uint32_t sx0 = 0, ex = 0;
        for (uint32_t dx = 0; dx < dl; dx++) {
            uint32_t sx1 = sx0 + qx;
            ex += rx;
            if (ex >= dl) {
                ex -= dl;
                sx1++;
            }
            const uint32_t zl = sx1 - sx0;
            const uint32_t n = zh * zl;
            const uint8_t* ligne = ligne0 + static_cast<size_t>(sx0) * 2u;
            uint32_t v = 0;
            if (n <= kAirePaquetMax) {
                // Les trois canaux sommés d'une seule addition (voir rgb565_etale).
                uint32_t s = 0;
                for (uint32_t y = 0; y < zh; y++, ligne += pas) {
                    const uint8_t* p = ligne;
                    for (uint32_t x = 0; x < zl; x++, p += 2) s += rgb565_etale(p);
                }
                if ((n & (n - 1u)) == 0u) {
                    // Aire en puissance de deux (1, 2, 4… : toute la réduction 1280 → 960) : les
                    // trois moyennes d'un seul décalage. n <= 32, donc k <= 5 : le décalage ne
                    // fait pas entrer les bits d'un canal dans le champ 5 ou 6 bits du voisin.
                    const uint32_t k = kLog2Aire.k[n];
                    const uint32_t m = ((s + (n >> 1) * 0x00200801u) >> k) & 0x07E0F81Fu;
                    v = (m | (m >> 16)) & 0xFFFFu;
                } else {
                    v = (moyenne_zone((s >> 11) & 0x3FFu, n) << 11) | (moyenne_zone(s >> 21, n) << 5) |
                        moyenne_zone(s & 0x7FFu, n);
                }
            } else {
                uint32_t r = 0, g = 0, b = 0;
                for (uint32_t y = 0; y < zh; y++, ligne += pas) {
                    const uint8_t* p = ligne;
                    for (uint32_t x = 0; x < zl; x++, p += 2) {
                        const uint32_t w = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8);
                        r += w >> 11;
                        g += (w >> 5) & 0x3Fu;
                        b += w & 0x1Fu;
                    }
                }
                v = (moyenne_zone(r, n) << 11) | (moyenne_zone(g, n) << 5) | moyenne_zone(b, n);
            }
            const uint16_t v16 = static_cast<uint16_t>(v);
            std::memcpy(__builtin_assume_aligned(sortie, 2), &v16, 2);
            sortie += 2;
            sx0 = sx1;
        }
        sy0 = sy1;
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
