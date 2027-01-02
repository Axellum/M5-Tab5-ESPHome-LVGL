/**
 * Tests hôte du socle C++ commun (audit du 07/10/2026, lot L5), sans ESPHome ni LVGL :
 *   - lecture bornée des payloads (Tab5/socle/tab5_champs.h/.cpp) : découpe, champs vides,
 *     nombres (longueur, illisible, non fini), entiers non signés, plafond commun ;
 *   - dates et heures (Tab5/socle/tab5_core.h/.cpp) : jour civil, jours du mois, heure
 *     valide, « HH:MM » strict, embauche tôt ;
 *   - le texte venu de HA réduit aux glyphes des polices (texte_glyphes, tab5_core.h,
 *     01/11/2026) : espaces insécable et fines → espace, caractères absents retirés, coupe
 *     sur une frontière de caractère ;
 *   - ce que les deux modèles de tuiles partagent (Tab5/socle/tab5_modele_ha.h), dont la
 *     clim « d'ici » de la tuile − / + (clim_ici_rang, 14/10/2026) ;
 *   - la géométrie partagée (Tab5/socle/tab5_geometrie.h), par des static_assert, et le sens
 *     de l'écran d'une carte montée à l'envers (rotation_sens, rotation_repos ; ADR-0069) ;
 *   - la chronologie du démarrage (Tab5/socle/tab5_demarrage.h, 10/10/2026) ;
 *   - le niveau de la batterie d'après sa tension (Tab5/socle/tab5_batterie.h, courbe de
 *     décharge mesurée sur un Tab5, 15/10/2026) ;
 *   - la découpe d'une zone à redessiner autour d'une carte opaque (Tab5/socle/tab5_decoupe.h,
 *     popup Musique, 17/10/2026) : part couverte alignée, morceaux disjoints dont l'union est
 *     la zone, pixel par pixel ;
 *   - la disposition des éléments d'une pièce sur les cinq places (Tab5/socle/tab5_disposition.h,
 *     ADR-0066, 18/10/2026) : table de l'ADR, n = 0 … 20, pièces à trous, positions fixes du mode
 *     météo, rectangles des cases ;
 *   - l'extraction des images d'un flux MJPEG en morceaux (Tab5/socle/tab5_flux_mjpeg.h,
 *     ADR-0073, 09/11/2026) : formats de HA et de ffmpeg, avec et sans Content-Length, lecture
 *     par morceaux de toute taille, flux abîmés ;
 *   - le créneau conseillé pour charger les voitures au soleil et les plages d'heures de charge
 *     (Tab5/socle/tab5_creneau.h, ADR-0082, 10/11/2026) : le pic du jour, la part retenue, l'heure
 *     courante, un nuage au milieu, une prévision absente ou trop faible, l'horloge non réglée ;
 *   - l'ordre montré avant que Home Assistant le confirme (Tab5/socle/tab5_ordre.h, 27/12/2026) :
 *     confirmé, sans réponse, réponse d'avant l'ordre, gestes répétés, abandon, millis() qui reboucle.
 *
 * Build & run (CI, job `python` de .github/workflows/esphome-tab5.yml) :
 *   g++ -std=c++17 -O2 -Wall -Wextra -I Tab5/socle -o test_tab5_socle \
 *       tools/test_tab5_socle.cpp Tab5/socle/tab5_champs.cpp Tab5/socle/tab5_core.cpp Tab5/socle/tab5_i18n.cpp
 *   ./test_tab5_socle
 * Le poste de dev n'a qu'un cross-compilateur RISC-V ; vérif locale possible :
 *   riscv32-esp-elf-g++ -std=c++17 -fsyntax-only -Wall -Wextra -I Tab5/socle tools/test_tab5_socle.cpp
 */
#include "tab5_barre.h"
#include "tab5_batterie.h"
#include "tab5_camera_mouvement.h"
#include "tab5_champs.h"
#include "tab5_core.h"
#include "tab5_creneau.h"
#include "tab5_decoupe.h"
#include "tab5_demarrage.h"
#include "tab5_disposition.h"
#include "tab5_fetes_logique.h"
#include "tab5_flux_mjpeg.h"
#include "tab5_geometrie.h"
#include "tab5_modele_ha.h"
#include "tab5_ordre.h"
#include "tab5_themes_data.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <string>
#include <vector>

// Globaux que le firmware définit dans tab5_custom.cpp (tab5_core.cpp s'en sert).
DayForecastData cal_jours_data[15];
HourForecastData cal_heures_data[15];
int32_t cal_jours_anchor_day = -1;

// ── Horloge simulée ─────────────────────────────────────────────────────────
static time_t g_now = 0;
static time_t fake_time(time_t* out) {
    if (out != nullptr) *out = g_now;
    return g_now;
}

// ── Assertions ──────────────────────────────────────────────────────────────
static int g_fail = 0;
static int g_ok = 0;

static void expect(bool cond, const char* msg) {
    if (cond) {
        g_ok++;
    } else {
        g_fail++;
        std::printf("FAIL : %s\n", msg);
    }
}

static bool champ_vaut(const Champ& c, const char* attendu) {
    return c.n == std::strlen(attendu) && std::memcmp(c.p, attendu, c.n) == 0;
}

static bool egal_ou_nan(float a, float b) { return (std::isnan(a) && std::isnan(b)) || a == b; }

// ── Géométrie (tab5_geometrie.h) : vérifiée à la compilation ────────────────
static_assert(kCorpsW == 1202, "corps des popups à cartes : x 24..1226");
static_assert(kCorpsX + kCorpsW + kCorpsX == kCarteL, "corps centré dans la carte");
static_assert(kPageMarge == 39 && kCarteH == kEcranH && (kEcranL - kCarteL) / 2 + kCorpsX == kPageMarge,
              "fenêtre en plein écran : ses cartes commencent à la marge de la page");
static_assert(kPageH == kPageHTab5 && kCorpsY + kPageH < kOngletsY && kOngletsY + kOngletsH < kEcranH,
              "page au-dessus de ses onglets");
static_assert(kGraphiqueL == kCorpsW - 2 * 18, "zone du graphique : 18 px de marge dans sa carte");
static_assert(kPiecesMax == 10 && kPiecesDefaut == 5 && kPagesMeteo == 5 && kPlacesTuiles == 5,
              "dix pièces au plus, cinq sans « pn », cinq pages de météo, cinq places (ADR-0023, ADR-0066)");
static_assert(kTuilesMax == 20 && kTuilesMax == disposition::kElementsMax && kPlacesTuiles == disposition::kPlaces,
              "vingt éléments par pièce sur cinq places (ADR-0066)");
static_assert(kTuilesMax == modele_ha::kTuilesCles, "une clé « tRT » par élément (ADR-0066)");

// ════════════════════════════════════════════════════════════════════════════

static void test_champ_suivant() {
    const std::string s = "a||bc;";
    const char* p = s.data();
    const char* fin = p + s.size();
    expect(champ_vaut(champ_suivant(p, fin, '|'), "a"), "champ_suivant : premier champ");
    expect(champ_vaut(champ_suivant(p, fin, '|'), ""), "champ_suivant : champ vide compté");
    const Champ c = champ_suivant(p, fin, '|');
    expect(champ_vaut(c, "bc;") && p == fin, "champ_suivant : dernier champ jusqu'à la fin");
    expect(champ_vaut(champ_suivant(p, fin, '|'), "") && p == fin, "champ_suivant : après la fin, vide");
    // « 3.1;; » : trois valeurs, la dernière vide (DO-11, énergie) — p avance après un « ; ».
    const std::string v = "3.1;;";
    p = v.data();
    fin = p + v.size();
    const Champ c1 = champ_suivant(p, fin, ';');
    expect(p > c1.p + c1.n, "champ_suivant : terminé sur un séparateur");
    champ_suivant(p, fin, ';');
    expect(p == fin, "champ_suivant : « ;; » mange le second séparateur");
}

static void test_decouper() {
    Champ f[4];
    const char* s = "a|b|c|d|e";
    int n = champs_decouper(s, std::strlen(s), '|', f, 3);
    expect(n == 3 && champ_vaut(f[2], "c"), "champs_decouper : au-delà de max, le reste est ignoré");
    n = champs_decouper_reste(s, std::strlen(s), '|', f, 3);
    expect(n == 3 && champ_vaut(f[2], "c|d|e"), "champs_decouper_reste : le dernier prend le reste");
    n = champs_decouper("", 0, '|', f, 4);
    expect(n == 1 && f[0].n == 0, "champs_decouper : un texte vide donne un champ vide");
    n = champs_decouper("|", 1, '|', f, 4);
    expect(n == 2 && f[0].n == 0 && f[1].n == 0, "champs_decouper : « | » donne deux champs vides");
    n = champs_decouper("a||b", 4, '|', f, 4);
    expect(n == 3 && f[1].n == 0 && champ_vaut(f[2], "b"), "champs_decouper : champs vides gardés");
    n = champs_decouper_reste("1|2", 3, '|', f, 1);
    expect(n == 1 && champ_vaut(f[0], "1|2"), "champs_decouper_reste : max 1 = tout");
    expect(champs_decouper("a|b", 3, '|', f, 0) == 0, "champs_decouper : max 0");
    expect(champ_est(Champ{"1", 1}, "1") && !champ_est(Champ{"10", 2}, "1") && !champ_est(Champ{"", 0}, "1"),
           "champ_est : longueur et octets");
}

static void test_nombres() {
    expect(champ_nombre("21.5", 4, NAN) == 21.5f, "nombre : 21.5");
    expect(champ_nombre("-3", 2, NAN) == -3.0f, "nombre : négatif");
    expect(champ_nombre("21.5 °C", 8, NAN) == 21.5f, "nombre : unité après le nombre ignorée");
    expect(std::isnan(champ_nombre("", 0, NAN)), "nombre : champ vide = défaut");
    expect(champ_nombre("", 0, 7.0f) == 7.0f, "nombre : défaut rendu tel quel");
    expect(champ_nombre("unknown", 7, 1.0f) == 1.0f, "nombre : illisible = défaut");
    expect(champ_nombre("nan", 3, 2.0f) == 2.0f, "nombre : « nan » = défaut");
    expect(champ_nombre("inf", 3, 2.0f) == 2.0f, "nombre : « inf » = défaut");
    expect(champ_nombre("1e99", 4, 2.0f) == 2.0f, "nombre : hors des float = défaut");
    // Un flottant de HA écrit en entier (18 caractères) : lu (la clim le perdait, tampon 16).
    const char* long_ha = "21.299999999999997";
    expect(std::fabs(champ_nombre(long_ha, std::strlen(long_ha), NAN) - 21.3f) < 1e-4f,
           "nombre : 18 caractères lus");
    // 31 caractères : la limite ; 32 : défaut, jamais un nombre tronqué.
    std::string borne(kChampNombreMax, '0');
    borne[0] = '1';
    expect(champ_nombre(borne.data(), borne.size(), NAN) > 1e29f, "nombre : 31 caractères lus");
    std::string trop = "1" + std::string(kChampNombreMax, '0');
    expect(std::isnan(champ_nombre(trop.data(), trop.size(), NAN)), "nombre : 32 caractères = défaut");
    // Le champ n'est pas zéro-terminé : seuls ses n octets comptent.
    expect(champ_nombre("12|34", 2, NAN) == 12.0f, "nombre : lu dans ses n octets seulement");
    expect(egal_ou_nan(champ_nombre(Champ{"0.5", 3}, NAN), 0.5f), "nombre : surcharge Champ");
    expect(std::isnan(champ_nombre(nullptr, 3, NAN)), "nombre : pointeur nul = défaut");
}

static void test_entiers() {
    const uint32_t kMax = 4102444800u;  // l'epoch maximal des alertes (2100)
    expect(champ_entier("1790000000", 10, kMax, 0) == 1790000000u, "entier : epoch");
    expect(champ_entier("", 0, kMax, 0) == 0, "entier : vide = défaut");
    expect(champ_entier("abc", 3, kMax, 9) == 9, "entier : illisible = défaut");
    expect(champ_entier("-1", 2, kMax, 0) == 0, "entier : « -1 » au-dessus du maximum = défaut");
    expect(champ_entier("4102444801", 10, kMax, 0) == 0, "entier : au-dessus du maximum = défaut");
    expect(champ_entier("4102444800", 10, kMax, 0) == kMax, "entier : maximum compris");
    expect(champ_entier("1234567890123456", 16, kMax, 5) == 5, "entier : 16 caractères = défaut");
    expect(champ_entier(Champ{"42|", 2}, 100, 0) == 42, "entier : surcharge Champ, n octets");
    expect(kPayloadMax == 16u * 1024u, "plafond commun : 16 Ko");
}

static void test_majuscules() {
    char t[64];
    std::snprintf(t, sizeof(t), "batterie r\xC3\xA9seau \xC2\xB7 d\303\251cembre");
    texte_majuscules(t);
    expect(std::strcmp(t, "BATTERIE R\xC3\x89SEAU \xC2\xB7 D\303\211CEMBRE") == 0,
           "majuscules : é → É, le point médian (C2 B7) ne bouge pas");
    std::snprintf(t, sizeof(t), "ao\xC3\xBBt \xC5\x93uvre \xC3\xB7 \xC3\xBF \xC3\x9F 1-2");
    texte_majuscules(t);
    expect(std::strcmp(t, "AO\xC3\x9BT \xC5\x92UVRE \xC3\xB7 \xC3\xBF \xC3\x9F 1-2") == 0,
           "majuscules : û, œ ; ÷, ÿ, ß et les chiffres restent");
    std::snprintf(t, sizeof(t), "\xE2\x89\x88 a");   // ≈ sur trois octets
    texte_majuscules(t);
    expect(std::strcmp(t, "\xE2\x89\x88 A") == 0, "majuscules : un caractère sur trois octets reste");
    texte_majuscules(nullptr);
    t[0] = '\0';
    texte_majuscules(t);
    expect(t[0] == '\0', "majuscules : chaîne vide");
}

// Un nom plus long que sa place finit par « … » au lieu d'être tranché net (27/12/2026).
static void test_noms_longs() {
    char d[25];
    const auto nom = [&d](const char* s) {
        texte_glyphes_copier_nom(d, sizeof(d), s, std::strlen(s));
        return std::string(d);
    };
    expect(nom("Salon") == "Salon", "nom : court, tel quel");
    expect(nom("abcdefghijklmnopqrstuvwx") == "abcdefghijklmnopqrstuvwx", "nom : 24 octets, tel quel");
    expect(nom("abcdefghijklmnopqrstuvwxy") == "abcdefghijklmnopqrstu\xE2\x80\xA6", "nom : 25 octets, « … »");
    // Tranché net avant le 27/12/2026 : « Chambre d'amis à l'éta ».
    expect(nom("Chambre d'amis \xC3\xA0 l'\xC3\xA9tage") == "Chambre d'amis \xC3\xA0 l'\xE2\x80\xA6",
           "nom : « é » coupé entier, puis « … »");
    expect(nom("Guirlande lumineuse  de la terrasse") == "Guirlande lumineuse\xE2\x80\xA6", "nom : pas d'espace avant « … »");
    expect(nom("Lampe du petit salon \xF0\x9F\x92\xA1\xF0\x9F\x92\xA1") == "Lampe du petit salon ",
           "nom : les caractères retirés ne comptent pas");
}

// Fond des lignes de Lumières et Volets (style_clim_btn : haut, bas du dégradé) dans les thèmes
// qui le redessinent (`formes:`) ; ailleurs, le verre de la carte. Les formes vivent dans
// tab5_theme.cpp, avec LVGL : tests/test_textes_lisibles.py compare cette table à leur source.
struct FondsLigne {
    int theme;
    uint32_t sombre[2], clair[2];
};
static constexpr FondsLigne kFondsLignes[] = {
    {1, {0x363C44, 0x25292E}, {0xEFF2F6, 0xDADFE7}},  // Relief doux
    {2, {0x2D3138, 0x24272C}, {0xE4E8EE, 0xD4DAE2}},  // Relief plat
    {3, {0x181B20, 0x292E36}, {0xFFFFFF, 0xEEF1F5}},  // Graphite
    {4, {0x211B15, 0x2B231B}, {0xFBF6EA, 0xF1E8D3}},  // Almanach imprimé
    {5, {0x1B222D, 0x131921}, {0xFFFFFF, 0xF3F5F8}},  // Ardoise douce
    {6, {0x2B221C, 0x1A1411}, {0xFCF8F2, 0xEEE3D3}},  // Terre cuite
    {9, {0x2A2A27, 0x232321}, {0xFFFFFF, 0xEDEAE3}},  // Béton brut
    {10, {0x070C14, 0x0A2230}, {0xFAFCFE, 0xD6ECF3}},  // Néon calme
    {12, {0x1C2130, 0x123A66}, {0xFFFFFF, 0xB9DEFF}},  // Bento
    {13, {0x211F31, 0x131120}, {0xFFFEFA, 0xF2EEE3}},  // Obsidienne
    {14, {0x22232D, 0x0E0F14}, {0xFDFDFE, 0xECEDF3}},  // Platine et or
    {15, {0x0C3F8F, 0x262B33}, {0xE4EDF9, 0xEEF2F7}},  // Signalisation
    {16, {0x553424, 0x42281B}, {0xFFFFFF, 0xFBF3E4}},  // Capsule
    {17, {0x333C57, 0x11132A}, {0xDDE6F4, 0xFFFFFF}},  // Pixel
    {18, {0x5E1849, 0x47123A}, {0xFFFFFF, 0xFFE9F1}},  // Bonbon
    {19, {0x3C4F52, 0x324345}, {0xEAF7F0, 0xD8EFE3}},  // Sorbet
    {20, {0x141218, 0x0C0B10}, {0xF7F6FA, 0xECEAF2}},  // Ultraviolet
    {21, {0x1D6640, 0x12452A}, {0xFFF8EB, 0xFDE8C8}},  // Saint-Nicolas
    {22, {0x145334, 0x0D3B24}, {0xFFE4E8, 0xFECDD6}},  // Sucre d'orge
    {23, {0x572B12, 0x3B1B0A}, {0xF5E3C8, 0xEBD2AE}},  // Chalet d'hiver
    {24, {0x14476E, 0x104A45}, {0xE6F6FF, 0xC9ECFF}},  // Givre
    {25, {0x123D2B, 0x0B291C}, {0xF7EBD2, 0xEAD5AC}},  // Conte victorien
    {26, {0x332918, 0x1C160D}, {0xFFFBF0, 0xF5E6BE}},  // Minuit champagne
    {27, {0x17375C, 0x0D223B}, {0xF5EAD2, 0xE6D3AA}},  // Art Déco
    {28, {0x281859, 0x191E54}, {0xFEF3C7, 0xFDE68A}},  // Feu d'artifice
    {29, {0x303E54, 0x1B2433}, {0xDBEAFE, 0xBFDBFE}},  // Gala miroir
    {30, {0x521D70, 0x36114D}, {0xFDE4DE, 0xF7CEC6}},  // Cuvée rosée
    {31, {0x352580, 0x1E1654}, {0xFFF7D6, 0xFDE68A}},  // Anniversaire
};

static void test_couleurs_lisibles() {
    // Lampes (rgb_color de Home Assistant), pluies et « Hors ligne » (TEXT_DIM), sur les cartes et
    // les lignes de chaque thème : les six fonds de couleur_lisible_carte (tab5_tuiles.cpp).
    static constexpr uint32_t kLampes[] = {0xFF8C1A, 0xFFD9A0, 0xFFFFFF, 0x000000, 0x00FF00, 0x0000FF,
                                           0xFF0000, 0xFFFF00, 0x8000FF, 0x4B0082, 0x00FFFF};
    int rates = 0, lignes = 0;
    for (const Theme& t : THEMES) {
        const FondsLigne* dessine = nullptr;
        for (const FondsLigne& f : kFondsLignes)
            if (&THEMES[f.theme] == &t) dessine = &f;
        if (dessine != nullptr) lignes++;
        for (const Palette* p : {&t.sombre, &t.clair}) {
            const uint32_t verre[] = {p->GLASS_HI, p->GLASS_LO};
            const uint32_t* ligne = verre;
            if (dessine != nullptr) ligne = p == &t.sombre ? dessine->sombre : dessine->clair;
            const uint32_t fonds[] = {p->GLASS_HI, p->GLASS_LO, p->GLASS_HI_PAGE, p->GLASS_LO_PAGE, ligne[0], ligne[1]};
            const auto essayer = [&](uint32_t c) {
                const uint32_t x = couleur_lisible_sur(c, fonds, 6);
                for (uint32_t f : fonds)
                    if (couleur_contraste(x, f) < kContrasteTexte) rates++;
            };
            for (uint32_t c : kLampes) essayer(c);
            for (uint32_t c : {p->RAIN_LIGHT, p->RAIN_MODERATE, p->RAIN_HEAVY, p->RAIN_EXTREME, p->TEXT_DIM}) essayer(c);
        }
    }
    expect(rates == 0, "couleurs : lampes, pluies et « Hors ligne » lisibles (4,5) dans tous les thèmes");
    expect(lignes == static_cast<int>(sizeof(kFondsLignes) / sizeof(kFondsLignes[0])), "couleurs : chaque fond de ligne a son thème");
    const uint32_t noir = 0x000000;
    expect(couleur_lisible_sur(0x0000FF, &noir, 1) != 0x0000FF, "couleurs : un bleu pur s'éclaircit sur le noir");
}

// Texte venu de HA : glyphes des polices (texte_glyphes, 01/11/2026). Le popup vocal
// montrait « tarte tatin▯? » : le STT fr-FR de HA Cloud écrit « mercredi ? » avec U+00A0
// (pipeline_debug du 01/11/2026) et les polices n'ont pas l'espace insécable.
static void test_glyphes() {
    expect(texte_glyphes("mercredi\xC2\xA0?") == "mercredi ?", "glyphes : U+00A0 (insécable) → espace");
    expect(texte_glyphes("tatin\xE2\x80\xAF?") == "tatin ?", "glyphes : U+202F (fine insécable) → espace");
    expect(texte_glyphes("1\xE2\x80\x89km \xE2\x80\x8A;") == "1 km  ;", "glyphes : U+2009, U+200A (fines) → espace");
    expect(texte_glyphes("x\xE3\x80\x80y\xE2\x81\x9Fz") == "x y z", "glyphes : U+3000, U+205F → espace");
    // Ce que les polices ont reste tel quel : Latin-1, cp1252, lettres turques.
    const char* garde = "\xC3\x80 quelle heure ? \xC2\xAB oui \xC2\xBB \xE2\x82\xAC \xE2\x80\xA6 \xE2\x80\xA2 \xC4\x9F \xC4\xB0";
    expect(texte_glyphes(garde) == garde, "glyphes : À « » € … • ğ İ restent");
    // Ce qu'elles n'ont pas disparaît (un rectangle vide sinon).
    expect(texte_glyphes("ok \xF0\x9F\x98\x80!") == "ok !", "glyphes : emoji (4 octets) retiré");
    expect(texte_glyphes("\xC5\x81\xC3\xB3w\xC5\xBA") == "\xC3\xB3w", "glyphes : Ł ź (absents des polices) retirés");
    expect(texte_glyphes("mi\xC2\xADnute") == "minute", "glyphes : trait conditionnel U+00AD retiré");
    expect(texte_glyphes("x\xFFy\xC3") == "xy", "glyphes : UTF-8 invalide ou tronqué retiré");
    expect(texte_glyphes(std::string("a\0b", 3)) == "ab", "glyphes : zéro au milieu retiré");
    expect(texte_glyphes("").empty(), "glyphes : texte vide");
    // Lignes : retirées d'un nom (une ligne), gardées dans la réponse de l'assistant.
    expect(texte_glyphes("a\nb\tc") == "abc", "glyphes : « \\n » et tabulation retirés d'un nom");
    expect(texte_glyphes("a\nb", true) == "a\nb", "glyphes : « \\n » gardé avec lignes");
    // Copie bornée (noms des tuiles, 24 octets) : coupe sur une frontière de caractère.
    char d[8];
    texte_glyphes_copier(d, 4, "ab\xC3\xA9", 4);
    expect(std::strcmp(d, "ab") == 0, "glyphes : « é » coupé entier, pas à moitié (cap 4)");
    texte_glyphes_copier(d, 5, "ab\xC3\xA9", 4);
    expect(std::strcmp(d, "ab\xC3\xA9") == 0, "glyphes : « é » tient avec son zéro final (cap 5)");
    texte_glyphes_copier(d, 3, "a\xE2\x80\xAFz", 5);
    expect(std::strcmp(d, "a ") == 0, "glyphes : l'espace fine compte pour un octet une fois remplacée");
    texte_glyphes_copier(d, sizeof(d), nullptr, 3);
    expect(d[0] == '\0', "glyphes : source nulle → texte vide");
    // utf8_suivant : point de code et avance.
    const char* s = "\xC3\xA9z";
    const char* p = s;
    expect(utf8_suivant(p, s + 3) == 0xE9 && p == s + 2, "utf8_suivant : é sur deux octets");
    expect(utf8_suivant(p, s + 3) == 'z' && p == s + 3, "utf8_suivant : ASCII");
}

static void test_dates() {
    expect(jour_civil(1970, 1, 1) == 0, "jour civil : 01/01/1970 = 0");
    expect(jour_civil(1969, 12, 31) == -1, "jour civil : la veille = -1");
    expect(jour_civil(2000, 2, 29) == 11016, "jour civil : 29/02/2000");
    expect(jour_civil(2026, 9, 25) == 20721, "jour civil : 25/09/2026 (= local_day_number_today)");
    expect(jour_civil(2100, 3, 1) == 47541, "jour civil : 01/03/2100 (2100 pas bissextile)");
    expect(jour_civil(2200, 12, 31) == 84370, "jour civil : 31/12/2200 (borne de l'historique)");

    expect(annee_bissextile(2024) && annee_bissextile(2000) && !annee_bissextile(2100) && !annee_bissextile(2026),
           "bissextile : 4, 100, 400");
    expect(jours_du_mois(2026, 2) == 28 && jours_du_mois(2024, 2) == 29, "jours du mois : février");
    expect(jours_du_mois(2026, 4) == 30 && jours_du_mois(2026, 12) == 31, "jours du mois : avril, décembre");
    expect(jours_du_mois(2026, 0) == 31 && jours_du_mois(2026, 13) == 31, "jours du mois : hors bornes = 31");

    expect(!tab5_heure_valide(0) && !tab5_heure_valide(kHeureValideMin - 1), "heure valide : avant 2020");
    expect(tab5_heure_valide(kHeureValideMin) && tab5_heure_valide(1790000000), "heure valide : dès 2020");
    g_now = kHeureValideMin - 3600 * 24;  // 31/12/2019 : pas encore réglée
    expect(local_day_number_today() == -1, "jour d'aujourd'hui : -1 avant l'heure valide");
    g_now = 1790000000;
    expect(local_day_number_today() > 20000, "jour d'aujourd'hui : connu après");
}

static void test_hhmm() {
    expect(hhmm_minutes("00:00") == 0 && hhmm_minutes("23:59") == 23 * 60 + 59, "HH:MM : bornes");
    expect(hhmm_minutes("08:30-16:00") == 510, "HH:MM : suivi d'autre chose");
    expect(hhmm_minutes("24:00") == -1 && hhmm_minutes("12:60") == -1, "HH:MM : hors bornes");
    expect(hhmm_minutes("8:30") == -1 && hhmm_minutes("08h30") == -1 && hhmm_minutes("ab:cd") == -1,
           "HH:MM : format strict");
    expect(hhmm_minutes("") == -1 && hhmm_minutes("0") == -1 && hhmm_minutes("08:3") == -1,
           "HH:MM : texte court (pas de lecture au-delà du zéro final)");
    expect(hhmm_minutes(static_cast<const char*>(nullptr)) == -1, "HH:MM : pointeur nul");
    const std::string h = "08:00-16:30";
    expect(hhmm_minutes(h, 0) == 480 && hhmm_minutes(h, 6) == 990, "HH:MM : début et fin d'un créneau");
    expect(hhmm_minutes(h, 11) == -1 && hhmm_minutes(h, 99) == -1, "HH:MM : position hors du texte");
    expect(cal_is_early_shift("08:59-16:00") && !cal_is_early_shift("09:00-17:00"), "embauche tôt : avant 09:00");
    expect(!cal_is_early_shift("") && !cal_is_early_shift("xx:yy-16:00") && !cal_is_early_shift("08"),
           "embauche tôt : heure illisible = non");
}

static void test_modele_ha() {
    char ic[modele_ha::kIcone];
    modele_ha::copier_icone(ic, "ampoule_2", 9);
    expect(std::strcmp(ic, "ampoule_2") == 0, "icône : code valide copié");
    modele_ha::copier_icone(ic, "mdi:lamp", 8);
    expect(ic[0] == '\0', "icône : caractère hors [a-z0-9_] = vide");
    modele_ha::copier_icone(ic, "abcdefghijklmnop", 16);
    expect(ic[0] == '\0', "icône : 16 caractères = vide, pas coupé");
    modele_ha::copier_icone(ic, "abcdefghijklmno", 15);
    expect(std::strlen(ic) == 15, "icône : 15 caractères gardés");
    modele_ha::copier_icone(ic, "x", 0);
    expect(ic[0] == '\0', "icône : vide");
    expect(modele_ha::etat_indisponible("unavailable") && modele_ha::etat_indisponible("unknown") &&
               !modele_ha::etat_indisponible("on") && !modele_ha::etat_indisponible(""),
           "état indisponible : unavailable, unknown");
    expect(modele_ha::kNom == 25 && modele_ha::kEtat == 16, "tailles gardées");
    expect(std::strcmp(modele_ha::tuile_cle(0, 4).s, "t04") == 0 && std::strcmp(modele_ha::tuile_cle(4, 0).s, "t40") == 0,
           "clé de tuile : tRT");
    // ADR-0066 : T = 0 … 19, « 0 » … « 9 » puis « a » … « j » ; la lecture fait l'inverse.
    expect(std::strcmp(modele_ha::tuile_cle(2, 10).s, "t2a") == 0 && std::strcmp(modele_ha::tuile_cle(4, 19).s, "t4j") == 0,
           "clé de tuile : T au-delà de 9 en lettre");
    bool aller_retour = modele_ha::kTuilesCles == 20;
    for (int t = 0; t < modele_ha::kTuilesCles; t++) {
        int lu = -1;
        aller_retour = aller_retour && modele_ha::tuile_index(modele_ha::tuile_car(t), lu) && lu == t;
    }
    expect(aller_retour, "clé de tuile : tuile_index relit tuile_car, 0 … 19");
    int lu = -1;
    expect(!modele_ha::tuile_index('k', lu) && !modele_ha::tuile_index('A', lu) && !modele_ha::tuile_index('/', lu) &&
               !modele_ha::tuile_index(':', lu) && !modele_ha::tuile_index('`', lu) && lu == -1,
           "clé de tuile : ni « k », ni majuscule, ni voisin des chiffres et des lettres");
    expect(std::strcmp(modele_ha::piece_cle(3).s, "p3") == 0, "clé de pièce : pR");
    expect(std::strcmp(modele_ha::clim_piece_cle(0).s, "cp0") == 0 && std::strcmp(modele_ha::clim_piece_cle(4).s, "cp4") == 0,
           "clé de la clim d'une pièce : cpR (ADR-0040)");
    // Dix pièces (ADR-0066) : clés à un chiffre, de 0 à 9.
    expect(std::strcmp(modele_ha::tuile_cle(9, 4).s, "t94") == 0 && std::strcmp(modele_ha::piece_cle(9).s, "p9") == 0 &&
               std::strcmp(modele_ha::clim_piece_cle(7).s, "cp7") == 0,
           "clés des pièces 5 à 9 : un chiffre");
    int r = -1;
    expect(modele_ha::piece_index('0', r) && r == 0 && modele_ha::piece_index('9', r) && r == 9,
           "chiffre de pièce : 0 à 9");
    r = 3;
    expect(!modele_ha::piece_index('n', r) && !modele_ha::piece_index('a', r) && !modele_ha::piece_index('/', r) && r == 3,
           "chiffre de pièce : « pn » n'est pas une pièce, r intact");
}

// ── Nombre de pièces et pages du bas (ADR-0066, lot A) ──────────────────────
static void test_pieces_pages() {
    expect(pieces_nombre_lire("8", 1) == 8 && pieces_nombre_lire("10", 2) == 10 && pieces_nombre_lire("1", 1) == 1,
           "pn : 1 à 10 lus");
    expect(pieces_nombre_lire("0", 1) == 1 && pieces_nombre_lire("12", 2) == 10, "pn : borné à 1 .. 10");
    expect(pieces_nombre_lire("", 0) == 5 && pieces_nombre_lire("x", 1) == 5 && pieces_nombre_lire("100", 3) == 5 &&
               pieces_nombre_lire("-3", 2) == 5 && pieces_nombre_lire(nullptr, 0) == 5,
           "pn illisible : cinq, comme sans pn");
    // Pages 0 à 4 : la table de l'ADR-0023 ; 5 et plus : page = pièce.
    const int attendu[kPiecesMax] = {4, 3, 0, 1, 2, 5, 6, 7, 8, 9};
    bool table = true;
    for (int p = 0; p < kPiecesMax; p++) table = table && piece_de_page(p) == attendu[p] && page_de_piece(attendu[p]) == p;
    expect(table, "pièce de chaque page et page de chaque pièce, l'une l'inverse de l'autre");
    expect(piece_de_page(-1) == -1 && piece_de_page(10) == -1 && page_de_piece(-1) == -1 && page_de_piece(10) == -1,
           "pièce et page hors bornes : -1");
    // Météo à cinq pages : l'[AI-WARNING] de forecast_page_suivante, inchangé.
    expect(meteo_page_suivante(2, true, 5) == 3 && meteo_page_suivante(3, true, 5) == 4 &&
               meteo_page_suivante(4, true, 5) == 2,
           "cinq pages, vers la gauche : 2 → 3 → 4 → 2");
    expect(meteo_page_suivante(2, false, 5) == 1 && meteo_page_suivante(1, false, 5) == 0 &&
               meteo_page_suivante(0, false, 5) == 2 && meteo_page_suivante(0, true, 5) == 1,
           "cinq pages, vers la droite : 2 → 1 → 0 → 2 ; 0 vers la gauche : 1");
    // Huit pièces : trois pages de plus après les jours 10-14, à gauche seulement.
    expect(meteo_page_suivante(4, true, 8) == 5 && meteo_page_suivante(5, true, 8) == 6 &&
               meteo_page_suivante(7, true, 8) == 2,
           "huit pièces, vers la gauche : 4 → 5 → 6 → 7 → 2");
    expect(meteo_page_suivante(2, false, 8) == 1 && meteo_page_suivante(0, false, 8) == 2 &&
               meteo_page_suivante(5, false, 8) == 4 && meteo_page_suivante(7, false, 8) == 6,
           "huit pièces, vers la droite : inchangé, et une page de pièce revient sur la précédente");
    expect(meteo_page_suivante(7, true, 5) == 2 && meteo_page_suivante(9, false, 6) == 2 &&
               meteo_page_suivante(4, true, 3) == 2 && meteo_page_suivante(9, true, 12) == 2,
           "page disparue (moins de pièces) : l'accueil ; pages bornées à 5 .. 10");
    // Mode HA : la page non vide la plus proche (pièces 0, 3 et 6 occupées).
    const uint32_t occupees = (1u << 0) | (1u << 3) | (1u << 6);
    expect(page_non_vide_proche(2, 7, occupees) == 2, "page de la pièce 0 occupée : elle-même");
    expect(page_non_vide_proche(0, 7, (1u << 3) | (1u << 6)) == 1, "page 0 vide : la page 1 (pièce 3)");
    expect(page_non_vide_proche(4, 7, (1u << 6) | (1u << 3)) == 6, "page 4 vide : la page 6 (à deux), pas la page 1 (à trois)");
    expect(page_non_vide_proche(4, 5, 1u << 6) == -1, "la pièce 6 hors des cinq pages : aucune");
    expect(page_non_vide_proche(4, 7, 1u << 6) == 6, "la pièce 6 sur sa page");
    expect(page_non_vide_proche(3, 5, (1u << 2) | (1u << 0)) == 2, "à égalité (pages 2 et 4), la plus proche de l'accueil");
    expect(page_non_vide_proche(2, 10, 0) == -1, "aucune pièce occupée : -1");
    // Popup Maison : cinq colonnes au plus par page, réparties.
    const int cas[][3] = {{0, 0, 0}, {1, 1, 1}, {5, 1, 5}, {6, 2, 3}, {7, 2, 4}, {8, 2, 4}, {9, 2, 5}, {10, 2, 5}};
    bool reparti = true;
    for (const auto& c : cas) {
        const PagesRepartition p = pages_repartir(c[0], 5);
        reparti = reparti && p.pages == c[1] && p.par_page == c[2];
    }
    expect(reparti, "Maison : 6 → 3 + 3, 7 → 4 + 3, 10 → 5 + 5");
}

// ── Clim « d'ici » de la tuile − / + (modele_ha::clim_ici_rang, 14/10/2026) ──
// Rangées comme clims_enumerer : blueprint (r = t = piece = -1), tuiles (t >= 0), puis la
// clim propre de chaque pièce (t = -1, r = piece).
struct RefClim {
    signed char r, t, piece;
};

static void test_clim_ici() {
    using modele_ha::clim_ici_rang;
    const RefClim bp = {-1, -1, -1};
    const RefClim tuile_salon = {0, 2, 0};      // tuile cli sans m, pièce 0
    const RefClim tuile_salon_2 = {0, 4, 0};
    const RefClim propre_salon = {0, -1, 0};    // clim propre de la pièce 0 (ADR-0040)
    const RefClim propre_bureau = {3, -1, 3};

    expect(clim_ici_rang<RefClim>(nullptr, 0, 0) == -1, "clim d'ici : aucune clim, aucune");
    // Une seule clim dans la maison : partout, mode météo compris, même hors de sa pièce.
    const RefClim une[] = {propre_bureau};
    expect(clim_ici_rang(une, 1, 3) == 0 && clim_ici_rang(une, 1, 0) == 0 && clim_ici_rang(une, 1, -1) == 0,
           "clim d'ici : une seule clim (celle du bureau), sur toutes les pièces");
    const RefClim une_bp[] = {bp};
    expect(clim_ici_rang(une_bp, 1, 2) == 0, "clim d'ici : seule la clim du blueprint, partout");
    // Plusieurs, avec la clim du blueprint.
    const RefClim l[] = {bp, tuile_salon, tuile_salon_2, propre_salon, propre_bureau};
    expect(clim_ici_rang(l, 5, 0) == 3, "clim d'ici : la clim propre de la pièce avant ses tuiles");
    expect(clim_ici_rang(l, 5, 3) == 4, "clim d'ici : la clim propre du bureau sur le bureau");
    expect(clim_ici_rang(l, 5, 1) == 0, "clim d'ici : pièce sans clim, celle du blueprint");
    expect(clim_ici_rang(l, 5, -1) == 0, "clim d'ici : mode météo, celle du blueprint");
    const RefClim tuiles[] = {bp, tuile_salon, tuile_salon_2, propre_bureau};
    expect(clim_ici_rang(tuiles, 4, 0) == 1, "clim d'ici : sans clim propre, la première tuile cli de la pièce");
    // Plusieurs, sans clim du blueprint : rien sur une pièce sans clim ni en mode météo.
    const RefClim sans_bp[] = {tuile_salon, propre_bureau};
    expect(clim_ici_rang(sans_bp, 2, 0) == 0 && clim_ici_rang(sans_bp, 2, 3) == 1,
           "clim d'ici : sans clim du blueprint, celle de la pièce");
    expect(clim_ici_rang(sans_bp, 2, 1) == -1 && clim_ici_rang(sans_bp, 2, -1) == -1,
           "clim d'ici : sans clim du blueprint, aucune sur une pièce sans clim");
    // Plus de huit clims (dix pièces, ADR-0066 ; relecture du 18/10/2026) : la clim de la
    // dixième pièce est la douzième de la liste, au-delà des huit pastilles du carrousel.
    // La règle voit toute la liste qu'on lui donne ; clim_ref_ici lui donne clims_toutes.
    RefClim maison[12] = {bp, tuile_salon};
    for (int r = 0; r < 10; r++) maison[2 + r] = {static_cast<signed char>(r), -1, static_cast<signed char>(r)};
    expect(clim_ici_rang(maison, 12, 9) == 11 && clim_ici_rang(maison, 12, 7) == 9,
           "clim d'ici : plus de huit clims, celle des pièces 8 et 10 (au-delà de la huitième)");
    expect(clim_ici_rang(maison, 12, 0) == 2 && clim_ici_rang(maison, 12, -1) == 0,
           "clim d'ici : plus de huit clims, la pièce 1 et le mode météo inchangés");
    // Les huit premières seules (l'ancien appel, plafonné aux pastilles) : la pièce 10 tombait
    // sur la clim du blueprint.
    expect(clim_ici_rang(maison, 8, 9) == 0, "clim d'ici : coupée à huit, la pièce 10 perdait la sienne");
    // Sans clim du blueprint, neuf clims de pièce : la neuvième pièce a la sienne (coupée à huit,
    // aucune : pas de ligne « Clim », et le toucher de la température visait la pièce 1).
    const RefClim* const pieces = maison + 2;
    expect(clim_ici_rang(pieces, 9, 8) == 8 && clim_ici_rang(pieces, 8, 8) == -1,
           "clim d'ici : sans clim du blueprint, la neuvième pièce, au-delà de huit");
}

// ── Chronologie du démarrage (tab5_demarrage.h, 10/10/2026) ─────────────────
static void test_chronologie() {
    ChronoDemarrage c;
    char buf[kChronoTexteMax];
    chrono_texte(c, PartieChrono::SUITE, buf, sizeof(buf));
    expect(std::strcmp(buf, "ordo=-; retro=-; dessin=-; image=-; tard=-; wifi=-; api=-; fin600=-; chargeur=-") == 0,
           "chronologie : rien de vu, chaque étape à « - »");
    chrono_texte(c, PartieChrono::SETUP, buf, sizeof(buf));
    expect(std::strncmp(buf, "ctor=-; objets=-; setup=-; bus=-; expandeur=-;", 46) == 0 &&
               std::strstr(buf, "zones=-") != nullptr && std::strstr(buf, "ordo") == nullptr,
           "chronologie : le premier texte s'arrête avant « ordo »");
    expect(chrono_marquer(c, EtapeDemarrage::EXPANDEUR, 1490) && chrono_vue(c, EtapeDemarrage::EXPANDEUR),
           "chronologie : étape marquée");
    expect(!chrono_marquer(c, EtapeDemarrage::EXPANDEUR, 9000) &&
               c.ms[static_cast<size_t>(EtapeDemarrage::EXPANDEUR)] == 1490,
           "chronologie : une seule fois par démarrage (la première)");
    chrono_marquer(c, EtapeDemarrage::IMAGE, 8650);
    chrono_marquer(c, EtapeDemarrage::RETRO, 0);
    chrono_texte(c, PartieChrono::SUITE, buf, sizeof(buf));
    expect(std::strcmp(buf, "ordo=-; retro=0; dessin=-; image=8650; tard=-; wifi=-; api=-; fin600=-; chargeur=-") == 0,
           "chronologie : ordre des étapes, pas celui des marques ; 0 ms est une valeur");
    expect(!chrono_marquer(c, EtapeDemarrage::NOMBRE, 1) && !chrono_vue(c, EtapeDemarrage::NOMBRE),
           "chronologie : étape hors liste ignorée");
    // Au pire : premier texte à 6 chiffres par étape (setup() fini avant 1 000 s), second
    // à 10 (uint32_t). Chacun sous 255 caractères (état texte de Home Assistant).
    ChronoDemarrage pleine;
    for (size_t i = 0; i < kEtapesDemarrage; i++)
        chrono_marquer(pleine, static_cast<EtapeDemarrage>(i), i < kEtapesSuite ? 999999u : 0xFFFFFFFFu);
    size_t n = chrono_texte(pleine, PartieChrono::SETUP, buf, sizeof(buf));
    expect(n == std::strlen(buf) && n <= 255 && std::strstr(buf, "; zones=999999") != nullptr,
           "chronologie : premier texte au pire, entier et sous 255 caractères");
    n = chrono_texte(pleine, PartieChrono::SUITE, buf, sizeof(buf));
    expect(n == std::strlen(buf) && n <= 255 && std::strstr(buf, "; chargeur=4294967295") != nullptr,
           "chronologie : second texte au pire, entier et sous 255 caractères");
    ChronoDemarrage enorme;
    for (size_t i = 0; i < kEtapesDemarrage; i++)
        chrono_marquer(enorme, static_cast<EtapeDemarrage>(i), 0xFFFFFFFFu);
    n = chrono_texte(enorme, PartieChrono::SETUP, buf, sizeof(buf));
    expect(n == sizeof(buf) - 1 && std::strlen(buf) == n, "chronologie : au-delà, texte coupé, jamais débordé");
    char petit[12];
    const size_t m = chrono_texte(enorme, PartieChrono::SUITE, petit, sizeof(petit));
    expect(m == sizeof(petit) - 1 && std::strlen(petit) == m && std::strncmp(petit, "ordo=429496", 11) == 0,
           "chronologie : tampon trop petit, texte coupé et terminé");
    expect(chrono_texte(enorme, PartieChrono::SETUP, nullptr, 8) == 0 &&
               chrono_texte(enorme, PartieChrono::SETUP, petit, 0) == 0,
           "chronologie : pas de tampon, rien d'écrit");
    expect(demarrage_noter(EtapeDemarrage::WIFI, 10550) && !demarrage_noter(EtapeDemarrage::WIFI, 1) &&
               chrono_demarrage().ms[static_cast<size_t>(EtapeDemarrage::WIFI)] == 10550,
           "chronologie de la tablette : un seul état");
    expect(chrono_ordo(9300, 7191) == 2109 && chrono_ordo(5, 5) == 0 && chrono_ordo(4, 5) == 0,
           "chronologie : ordo = horloge - millis(), jamais négatif");
}

// ── Niveau de la batterie d'après sa tension (tab5_batterie.h, 15/10/2026) ──
// Courbe de décharge par élément mesurée sur un Tab5 (deux nuits à 1,2 W, discussion #278),
// batterie 2S : la droite 6,0 → 8,23 V de la 3.9.0-rc.1 donnait 63 % à 7,4 V, la table
// Samsung de la rc.2 19 %, la mesure 7 %.
static bool proche(float a, float b) { return std::fabs(a - b) < 0.05f; }

static void test_niveau_batterie() {
    // Bornes : 2 × 3,300 V = 0 %, 2 × 4,175 V = 100 %, borné au-delà.
    expect(kBatterieVideV == 6.6f && kBatteriePleineV == 8.35f, "niveau : bornes de la table pour 2 éléments");
    expect(batterie_niveau_pct(6.6f) == 0.0f && batterie_niveau_pct(6.0f) == 0.0f &&
               batterie_niveau_pct(0.0f) == 0.0f && batterie_niveau_pct(-3.0f) == 0.0f,
           "niveau : 0 % à 6,6 V et dessous");
    expect(batterie_niveau_pct(8.35f) == 100.0f && batterie_niveau_pct(8.4f) == 100.0f &&
               batterie_niveau_pct(12.0f) == 100.0f,
           "niveau : 100 % à 8,35 V et au-dessus");
    expect(std::isnan(batterie_niveau_pct(NAN)) && std::isnan(batterie_niveau_pct(INFINITY)) &&
               std::isnan(batterie_niveau_pct(-INFINITY)),
           "niveau : tension non finie, NAN");
    // Points de la table (tension d'un élément × 2) : valeur exacte, aux arrondis près.
    expect(proche(batterie_niveau_pct(8.0f), 62.0f), "niveau : 4,000 V par élément = 62 %");
    expect(proche(batterie_niveau_pct(7.7f), 30.0f), "niveau : 3,850 V par élément = 30 %");
    expect(proche(batterie_niveau_pct(7.6f), 18.0f), "niveau : 3,800 V par élément = 18 %");
    expect(proche(batterie_niveau_pct(7.4f), 7.0f), "niveau : 7,4 V = 7 % (la droite disait 63 %, la rc.2 19 %)");
    expect(proche(batterie_niveau_pct(8.2f), 97.0f), "niveau : 8,2 V = 97 %");
    expect(proche(batterie_niveau_pct(7.0f), 2.0f), "niveau : 7,0 V = 2 %");
    // Entre deux points : interpolation linéaire.
    expect(proche(batterie_niveau_pct(8.03f), 73.4f), "niveau : 8,03 V ≈ 73 % (sur le plateau)");
    expect(proche(batterie_niveau_pct(7.81f), 47.8f), "niveau : 7,81 V ≈ 48 %");
    expect(proche(batterie_niveau_pct(7.3f), 4.5f), "niveau : 7,3 V ≈ 4,5 %");
    // Table croissante (tension et capacité), puis courbe monotone et continue, mV par mV.
    bool table_croissante = true;
    for (int i = 1; i < kCourbePoints; i++)
        table_croissante = table_croissante && kCourbeDecharge[i].mv > kCourbeDecharge[i - 1].mv &&
                           kCourbeDecharge[i].pct > kCourbeDecharge[i - 1].pct;
    expect(table_croissante && kCourbeDecharge[0].pct == 0 && kCourbeDecharge[kCourbePoints - 1].pct == 100,
           "niveau : table strictement croissante, de 0 à 100 %");
    bool monotone = true;
    bool sans_saut = true;
    float avant = batterie_niveau_pct(6.0f);
    for (int mv = 6001; mv <= 8600; mv++) {
        const float p = batterie_niveau_pct(mv / 1000.0f);
        if (!(p >= avant) || p < 0.0f || p > 100.0f) monotone = false;
        // Le plus raide : 19 % pour 25 mV par élément (62 → 81 %), soit 0,38 % par mV de la
        // batterie entière ; au-delà de 1 %, ce serait un saut.
        if (p - avant > 1.0f) sans_saut = false;
        avant = p;
    }
    expect(monotone, "niveau : croissant avec la tension, dans 0..100");
    expect(sans_saut, "niveau : pas de saut d'un millivolt à l'autre");
}

// ── Barre de chargement du démarrage (tab5_barre.h, 16/10/2026) ─────────────
static void test_barre_demarrage() {
    expect(barre::rgb565(0xFFFFFF) == 0xFFFF && barre::rgb565(0x000000) == 0, "barre : blanc et noir en RGB565");
    expect(barre::rgb565(0xFF0000) == 0xF800 && barre::rgb565(0x00FF00) == 0x07E0 && barre::rgb565(0x0000FF) == 0x001F,
           "barre : rouge, vert, bleu en RGB565");
    const barre::Rect g = barre::geometrie(1280, 720);
    expect(g.x == 384 && g.y == 354 && g.l == 512 && g.h == 12, "barre : 512 × 12 centrée sur le Tab5");
    const barre::Rect g7 = barre::geometrie(1024, 600);
    expect(g7.l == 409 && g7.h == 10 && g7.x == 307 && g7.y == 295, "barre : 409 × 10 centrée en 1024 × 600");

    // Rotation : chaque point de l'interface arrive où LVGL l'enverrait (draw_buffer_ d'ESPHome).
    const int rotations[] = {0, 90, 180, 270};
    for (int rot : rotations) {
        const bool couche = rot == 90 || rot == 270;
        const int dl = couche ? 720 : 1280, dh = couche ? 1280 : 720;  // la dalle
        const barre::Rect ui{100, 50, 7, 3};
        const barre::Rect d = barre::rect_dalle(ui, rot, dl, dh);
        uint16_t src[21], dst[21];
        for (int i = 0; i < 21; i++) src[i] = static_cast<uint16_t>(i + 1);
        barre::tourner(src, dst, ui.l, ui.h, rot);
        bool juste = d.l * d.h == 21 && d.x >= 0 && d.y >= 0 && d.x + d.l <= dl && d.y + d.h <= dh;
        for (int r = 0; r < ui.h && juste; r++) {
            for (int c = 0; c < ui.l; c++) {
                const int u = ui.x + c, v = ui.y + r;
                int xn = u, yn = v;  // 0°
                if (rot == 270) {
                    xn = v;
                    yn = dh - 1 - u;
                } else if (rot == 180) {
                    xn = dl - 1 - u;
                    yn = dh - 1 - v;
                } else if (rot == 90) {
                    xn = dl - 1 - v;
                    yn = u;
                }
                const int i = (yn - d.y) * d.l + (xn - d.x);
                if (xn < d.x || yn < d.y || xn >= d.x + d.l || yn >= d.y + d.h || dst[i] != src[r * ui.l + c]) juste = false;
            }
        }
        char msg[64];
        std::snprintf(msg, sizeof msg, "barre : rotation %d, chaque pixel à sa place", rot);
        expect(juste, msg);
    }

    // Dessin : piste, partie pleine, bords arrondis (coins au fond).
    constexpr int L = 64, H = 12;
    uint16_t buf[L * H];
    const uint32_t fond = 0x101010, piste = 0x404040, plein = 0x20A0FF;
    barre::peindre(buf, L, H, barre::remplis(0.5f, L), fond, piste, plein);
    expect(barre::remplis(0.5f, L) == 32 && barre::remplis(0.0f, L) == 0 && barre::remplis(1.5f, L) == L,
           "barre : pixels remplis bornés");
    expect(buf[0] == barre::rgb565(fond) && buf[L - 1] == barre::rgb565(fond), "barre : coins arrondis au fond");
    expect(buf[(H / 2) * L + 16] == barre::rgb565(plein), "barre : la moitié gauche pleine");
    expect(buf[(H / 2) * L + 48] == barre::rgb565(piste), "barre : la moitié droite en piste");
    barre::peindre(buf, L, H, 0, fond, piste, plein);
    expect(buf[(H / 2) * L + 16] == barre::rgb565(piste), "barre : vide = piste seule");

    // Progression : part de la fraction montrée, avance, ne dépasse pas la cible.
    expect(barre::progression(0.2f, 0.5f, 0, 6000) == 0.2f, "barre : au départ, la fraction montrée");
    float avant = 0.2f;
    bool monte = true;
    for (uint32_t t = 100; t <= 60000; t += 100) {
        const float f = barre::progression(0.2f, 0.5f, t, 6000);
        if (f < avant || f > 0.5f) monte = false;
        avant = f;
    }
    expect(monte, "barre : croissante, jamais au-delà de la cible");
    expect(barre::progression(0.2f, 0.5f, 18000, 6000) < 0.5f, "barre : toujours sous la cible à trois fois la durée");
    expect(barre::progression(0.0f, 1.0f, 6000, 6000) > 0.85f, "barre : 86 % du chemin à la durée typique");
    expect(barre::progression(0.6f, 0.5f, 1000, 6000) == 0.6f, "barre : ne recule jamais");
    expect(barre::kEtapes == 3 && barre::kJalons[barre::kEtapes - 1].cible == 1.0f, "barre : la dernière étape va au bout");
}

// ── Sens de l'écran (tab5_geometrie.h, ADR-0069) ──────────────────────────
static void test_sens_ecran() {
    expect(rotation_repos() == kRotationRepos, "sens : sans choix, la rotation de repos de la carte");
    const int repos[] = {0, 90, 180, 270};
    bool juste = true;
    for (int r : repos) {
        juste = juste && rotation_sens(r, false) == r && rotation_sens(r, true) == (r + 180) % 360 &&
                rotation_sens(rotation_sens(r, true), true) == r;
    }
    expect(juste, "sens : retourné = un demi-tour de plus, deux fois = le sens d'origine");
    rotation_repos_courante() = rotation_sens(kRotationRepos, true);
    expect(rotation_repos() == (kRotationRepos + 180) % 360, "sens : le choix posé est celui que tout le firmware lit");
    rotation_repos_courante() = kRotationRepos;
    expect(!rotation_tenue(), "sens : aucun jeu ne tient la rotation au démarrage");
}

// ── Découpe autour d'une carte opaque (tab5_decoupe.h, détail d'un jour) ──────
static bool dans_zone(const decoupe::Zone& z, int32_t x, int32_t y) {
    return x >= z.x1 && x <= z.x2 && y >= z.y1 && y <= z.y2;
}

// Chaque pixel de `a` est dans exactement une des zones rendues, et aucun pixel hors de `a`.
static bool partition_exacte(const decoupe::Zone& a, const decoupe::Zone& dans, const decoupe::Zone* m, int n,
                             int32_t l, int32_t h) {
    for (int32_t y = -1; y <= h; y++) {
        for (int32_t x = -1; x <= l; x++) {
            int fois = dans_zone(dans, x, y) ? 1 : 0;
            for (int i = 0; i < n; i++) fois += dans_zone(m[i], x, y) ? 1 : 0;
            if (fois != (dans_zone(a, x, y) ? 1 : 0)) return false;
        }
    }
    return true;
}

static void test_decoupe_carte() {
    using decoupe::Zone;
    // Une carte de 940 × 536 centrée sur la 7B (1024 × 600), rayon 24, arrondi 2.
    const Zone carte = {42, 32, 981, 567};
    const Zone c = decoupe::couverte(carte, 24, 2);
    expect(c == Zone{44, 58, 979, 541}, "decoupe : part couverte de la carte Musique sur la 7B");
    Zone dans;
    Zone m[4];
    expect(decoupe::couper(Zone{0, 0, 1023, 599}, c, dans, m) == 4 && dans == c,
           "decoupe : l'écran entier donne la part couverte et quatre morceaux");
    expect(m[0] == Zone{0, 0, 1023, 57} && m[1] == Zone{0, 542, 1023, 599} && m[2] == Zone{0, 58, 43, 541} &&
               m[3] == Zone{980, 58, 1023, 541},
           "decoupe : dessus, dessous, gauche, droite");
    expect(decoupe::couper(Zone{100, 100, 200, 200}, c, dans, m) == -1, "decoupe : zone déjà dans la carte, rien");
    expect(decoupe::couper(Zone{0, 0, 30, 20}, c, dans, m) == -1, "decoupe : zone hors de la carte, rien");
    expect(decoupe::couper(Zone{0, 0, 1, 599}, c, dans, m) == -1, "decoupe : bande d'arrondi de LVGL (x 0..1), rien");
    expect(decoupe::couper(Zone{5, 5, 4, 9}, c, dans, m) == -1, "decoupe : zone vide, rien");
    expect(decoupe::couverte(Zone{10, 10, 40, 40}, 0x7FFF, 1).vide(), "decoupe : cercle (rayon maximal), rien de sûr");
    expect(decoupe::couverte(Zone{-5, 10, 40, 40}, 0, 1).vide(), "decoupe : carte hors de l'écran, rien");
    expect(decoupe::couverte(Zone{10, 10, 12, 60}, 0, 4).vide(), "decoupe : carte plus étroite que l'arrondi, rien");

    // Part couverte : dans la carte, hors des coins, alignée, et la plus grande ainsi.
    bool ok = true;
    for (int32_t n = 1; n <= 8; n++) {  // 8 : draw_rounding du firmware
        for (int32_t r = 0; r <= 45; r += 3) {
            for (int32_t x1 = 0; x1 < 6; x1++) {
                for (int32_t y1 = 0; y1 < 6; y1++) {
                    const Zone k = {x1, y1, x1 + 200 + 3 * r, y1 + 120 + r};
                    const Zone z = decoupe::couverte(k, r, n);
                    if (z.vide()) {
                        ok = false;
                        continue;
                    }
                    ok = ok && z.x1 >= k.x1 + 1 && z.x2 <= k.x2 - 1 && z.y1 >= k.y1 + r + 1 && z.y2 <= k.y2 - r - 1;
                    ok = ok && z.x1 % n == 0 && z.y1 % n == 0 && (z.x2 + 1) % n == 0 && (z.y2 + 1) % n == 0;
                    ok = ok && z.x1 - (k.x1 + 1) < n && z.y1 - (k.y1 + r + 1) < n && (k.x2 - 1) - z.x2 < n &&
                         (k.y2 - r - 1) - z.y2 < n;
                }
            }
        }
    }
    expect(ok, "decoupe : part couverte dans la carte, hors des coins, alignée, au plus près");

    // Partition exacte, pixel par pixel, sur un petit écran (64 × 40) et des zones pseudo-aléatoires.
    const Zone p = {10, 8, 49, 29};
    uint32_t s = 12345;
    auto alea = [&s](int32_t borne) {
        s = s * 1103515245u + 12345u;
        return static_cast<int32_t>((s >> 16) % static_cast<uint32_t>(borne));
    };
    bool part = true;
    int coupes = 0;
    for (int i = 0; i < 2000; i++) {
        const int32_t xa = alea(64), xb = alea(64), ya = alea(40), yb = alea(40);
        const Zone a = {std::min(xa, xb), std::min(ya, yb), std::max(xa, xb), std::max(ya, yb)};
        const int n = decoupe::couper(a, p, dans, m);
        if (n < 0) {
            const Zone inter = {std::max(a.x1, p.x1), std::max(a.y1, p.y1), std::min(a.x2, p.x2), std::min(a.y2, p.y2)};
            part = part && (inter.vide() || inter == a);
            continue;
        }
        coupes++;
        part = part && n >= 1 && n <= 4 && !dans.vide() && partition_exacte(a, dans, m, n, 64, 40);
        for (int j = 0; j < n; j++) part = part && !m[j].vide();
    }
    expect(part && coupes > 500, "decoupe : morceaux disjoints, union exacte, aucun vide (2 000 zones)");
}

// ── Disposition des éléments d'une pièce (tab5_disposition.h, ADR-0066) ──────
static void test_disposition() {
    using namespace disposition;
    // La table de l'ADR-0066, n = 6 … 20 : entières, moitiés, quarts.
    static const int kEntieres[] = {4, 3, 2, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0};
    static const int kMoities[] = {1, 2, 3, 4, 5, 3, 4, 2, 3, 1, 2, 0, 1, 0, 0};
    static const int kQuarts[] = {0, 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5};
    bool table = true;
    for (int n = 6; n <= 20; n++) {
        const Compte c = compter(n);
        table = table && c.entieres == kEntieres[n - 6] && c.moities == kMoities[n - 6] && c.quarts == kQuarts[n - 6];
    }
    expect(table, "disposition : la table de l'ADR-0066, n = 6 … 20");
    bool petits = true;
    for (int n = 0; n <= 5; n++) {
        const Compte c = compter(n);
        petits = petits && c.entieres == n && c.moities == 0 && c.quarts == 0;
    }
    expect(petits, "disposition : jusqu'à cinq éléments, des tuiles entières");
    expect(compter(-3).entieres == 0 && compter(21).quarts == 5 && compter(99).entieres == 0, "disposition : n borné");

    // Une liste sans trou de n éléments : chacun posé une fois, dans l'ordre de la liste, places
    // de gauche à droite entières → moitiés → quarts, cases remplies dans l'ordre, une seule case
    // vide (la dernière, à 19).
    bool ordre = true, une_fois = true, cases_ok = true, utilisees_ok = true, vides_ok = true;
    for (int n = 0; n <= 20; n++) {
        const uint32_t presents = n == 0 ? 0u : ((1u << n) - 1u);
        const Disposition d = disposer(presents, false);
        utilisees_ok = utilisees_ok && d.n == n && d.utilisees == (n < kPlaces ? n : kPlaces) && !d.positions_fixes;
        int suivant = 0, vides = 0, rang_coupe = 0;
        for (int p = 0; p < kPlaces; p++) {
            const Place& pl = d.place[p];
            if (p >= d.utilisees) {
                cases_ok = cases_ok && pl.coupe == Coupe::VIDE;
                continue;
            }
            const int r = pl.coupe == Coupe::ENTIERE ? 0 : (pl.coupe == Coupe::MOITIES ? 1 : 2);
            ordre = ordre && pl.coupe != Coupe::VIDE && r >= rang_coupe;
            rang_coupe = r;
            for (int k = 0; k < kCasesMax; k++) {
                const int t = pl.element[k];
                if (k >= cases_de(pl.coupe)) {
                    cases_ok = cases_ok && t == -1;
                    continue;
                }
                if (t < 0) {
                    vides++;
                    continue;
                }
                ordre = ordre && t == suivant++;
                une_fois = une_fois && d.place_de[t] == p && d.case_de[t] == k;
            }
        }
        une_fois = une_fois && suivant == n;
        vides_ok = vides_ok && vides == (n == 19 ? 1 : 0);
        if (n == 19) vides_ok = vides_ok && d.place[4].element[3] == -1 && d.place[4].element[2] == 18;
        for (int t = n; t < kElementsMax; t++) une_fois = une_fois && d.place_de[t] == -1 && d.case_de[t] == -1;
    }
    expect(utilisees_ok, "disposition : n éléments, min(n, 5) places occupées");
    expect(ordre, "disposition : entières, puis moitiés, puis quarts ; éléments dans l'ordre de la liste");
    expect(une_fois, "disposition : chaque élément posé une fois, place et case relues");
    expect(cases_ok, "disposition : aucune case au-delà de la coupe ni place au-delà des occupées");
    expect(vides_ok, "disposition : aucune case vide, sauf le dernier quart à 19");

    // Exemples de l'ADR : à 6, la cinquième place en deux ; à 11, une entière, trois moitiés, un quart.
    const Disposition six = disposer(0x3Fu, false);
    expect(six.place[3].coupe == Coupe::ENTIERE && six.place[4].coupe == Coupe::MOITIES &&
               six.place[4].element[0] == 4 && six.place[4].element[1] == 5,
           "disposition : à 6, la dernière place coupée haut (4) / bas (5)");
    const Disposition onze = disposer(0x7FFu, false);
    expect(onze.place[0].coupe == Coupe::ENTIERE && onze.place[3].coupe == Coupe::MOITIES &&
               onze.place[4].coupe == Coupe::QUARTS && onze.place[4].element[0] == 7 && onze.place[4].element[3] == 10,
           "disposition : à 11, quart haut gauche 7 … bas droite 10");

    // Pièce à trous : les présents se suivent ; en positions fixes (mode météo, ≤ 5 éléments
    // d'index < 5), l'élément T reste sur la place T.
    const uint32_t espaces = (1u << 0) | (1u << 2) | (1u << 4);
    const Disposition fixe = disposer(espaces, true);
    expect(fixe.positions_fixes && fixe.place[0].element[0] == 0 && fixe.place[1].coupe == Coupe::VIDE &&
               fixe.place[2].element[0] == 2 && fixe.place[3].coupe == Coupe::VIDE && fixe.place[4].element[0] == 4,
           "disposition : positions fixes, trous gardés");
    const Disposition suivis = disposer(espaces, false);
    expect(!suivis.positions_fixes && suivis.utilisees == 3 && suivis.place[1].element[0] == 2 &&
               suivis.place[2].element[0] == 4 && suivis.place_de[4] == 2,
           "disposition : sans positions fixes, les présents se suivent");
    const uint32_t loin = (1u << 1) | (1u << 7);
    const Disposition loin_d = disposer(loin, true);
    expect(!loin_d.positions_fixes && loin_d.place[0].element[0] == 1 && loin_d.place[1].element[0] == 7,
           "disposition : un index ≥ 5 (« t07 ») défait les positions fixes, rien n'est perdu");
    const Disposition six_fixes = disposer(0x3Fu, true);
    expect(!six_fixes.positions_fixes && six_fixes.place[4].coupe == Coupe::MOITIES,
           "disposition : au-delà de cinq, la coupe même en mode météo");
    expect(disposer(0xFFF00000u, false).n == 0, "disposition : bits au-delà du vingtième ignorés");

    // Rectangles des cases (Tab5 : place de 230 × 275, 4 px d'écart).
    const Rect e = case_rect(Coupe::ENTIERE, 0, 230, 275, 4);
    expect(e.x == 0 && e.y == 0 && e.w == 230 && e.h == 275, "case : une entière couvre la place");
    const Rect haut = case_rect(Coupe::MOITIES, 0, 230, 275, 4), bas = case_rect(Coupe::MOITIES, 1, 230, 275, 4);
    expect(haut.y == 0 && haut.w == 230 && haut.h == 135 && bas.y == 140 && bas.h == 135 && bas.y + bas.h == 275,
           "case : moitiés de 230 × 135, haut et bas collés aux bords");
    const Rect q0 = case_rect(Coupe::QUARTS, 0, 230, 275, 4), q3 = case_rect(Coupe::QUARTS, 3, 230, 275, 4);
    const Rect q1 = case_rect(Coupe::QUARTS, 1, 230, 275, 4), q2 = case_rect(Coupe::QUARTS, 2, 230, 275, 4);
    expect(q0.x == 0 && q0.y == 0 && q0.w == 113 && q0.h == 135 && q1.x == 117 && q1.y == 0 && q2.x == 0 &&
               q2.y == 140 && q3.x == 117 && q3.y == 140 && q3.x + q3.w == 230,
           "case : quarts de 113 × 135 en deux colonnes");
    // Toute place, toute coupe : cases dans la place, disjointes, d'écart au moins `ecart`.
    bool dedans = true;
    for (int l = 150; l <= 260; l += 7)
        for (int h = 180; h <= 300; h += 11)
            for (Coupe c : {Coupe::MOITIES, Coupe::QUARTS})
                for (int a = 0; a < cases_de(c); a++) {
                    const Rect ra = case_rect(c, a, l, h, 4);
                    dedans = dedans && ra.x >= 0 && ra.y >= 0 && ra.x + ra.w <= l && ra.y + ra.h <= h && ra.w > 0 && ra.h > 0;
                    for (int b = a + 1; b < cases_de(c); b++) {
                        const Rect rb = case_rect(c, b, l, h, 4);
                        const bool a_gauche = ra.x + ra.w + 4 <= rb.x || rb.x + rb.w + 4 <= ra.x;
                        const bool a_dessus = ra.y + ra.h + 4 <= rb.y || rb.y + rb.h + 4 <= ra.y;
                        dedans = dedans && (a_gauche || a_dessus);
                    }
                }
    expect(dedans, "case : dans la place, disjointes, 4 px d'écart au moins (places de 150 à 260 px)");
}

// ── Flux MJPEG en morceaux (tab5_flux_mjpeg.h, ADR-0073) ────────────────────
static bool g_flux_borne = true;   // consomme et image toujours dans le tampon

// Un JPEG fictif de `n` octets : FF D8, des octets variés, FF D9.
static std::string jpeg_fictif(size_t n, uint8_t graine) {
    std::string s;
    s.push_back(static_cast<char>(0xFF));
    s.push_back(static_cast<char>(0xD8));
    for (size_t i = 0; i + 4 < n; i++) s.push_back(static_cast<char>((graine + i * 7) & 0x7F));   // jamais 0xFF
    s.push_back(static_cast<char>(0xFF));
    s.push_back(static_cast<char>(0xD9));
    return s;
}

// Une partie : « --delim\r\n<nom_longueur>: N\r\n(Content-type)\r\n\r\n<jpeg>\r\n ». Pas de ligne
// de longueur si `nom_longueur` est vide.
static std::string flux_partie(const std::string& delim, const std::string& nom_longueur, const std::string& jpeg) {
    std::string s = "--" + delim + "\r\nContent-type: image/jpeg\r\n";
    if (!nom_longueur.empty()) s += nom_longueur + ": " + std::to_string(jpeg.size()) + "\r\n";
    return s + "\r\n" + jpeg + "\r\n";
}

// Lit `flux` comme le chargeur : par morceaux de `pas` octets ajoutés à un tampon dont on retire
// ce qui est consommé. Renvoie le dernier état ; les images lues vont dans `images`.
static flux::Etat flux_lire(const std::string& flux_entier, size_t pas, size_t max, std::vector<std::string>* images) {
    std::string tampon;
    flux::Etat etat = flux::Etat::ATTENDRE;
    for (size_t i = 0; i < flux_entier.size(); i += pas) {
        tampon.append(flux_entier, i, pas);
        for (;;) {
            flux::Image img;
            size_t consomme = 0;
            etat = flux::extraire(reinterpret_cast<const uint8_t*>(tampon.data()), tampon.size(), max, &img, &consomme);
            if (consomme > tampon.size() || (etat == flux::Etat::IMAGE && img.debut + img.n > tampon.size()) ||
                (etat == flux::Etat::IMAGE && img.debut + img.n > consomme))
                g_flux_borne = false;
            if (consomme > tampon.size()) consomme = tampon.size();
            if (etat == flux::Etat::IMAGE && img.debut + img.n <= tampon.size())
                images->push_back(tampon.substr(img.debut, img.n));
            tampon.erase(0, consomme);
            if (etat != flux::Etat::IMAGE) break;
        }
        if (etat == flux::Etat::ILLISIBLE || etat == flux::Etat::TROP_GRANDE || etat == flux::Etat::FIN) break;
    }
    return etat;
}

static void test_flux_mjpeg() {
    using flux::Etat;
    const std::string a = jpeg_fictif(20, 1), b = jpeg_fictif(300, 2), c = jpeg_fictif(5000, 3);
    std::string b_piege = b;   // « \r\n-- » au milieu des données : sans importance avec Content-Length
    b_piege.replace(100, 4, "\r\n--");
    const size_t pas_liste[] = {1, 2, 3, 7, 64, 4096, 100000};

    // 1. ffmpeg : « --ffmpeg », « Content-length », une image de 5 Kio à la fin.
    {
        const std::string flux_ffmpeg = flux_partie("ffmpeg", "Content-length", a) + flux_partie("ffmpeg", "Content-length", b_piege) +
                                        flux_partie("ffmpeg", "Content-length", c);
        bool tous = true;
        for (size_t pas : pas_liste) {
            std::vector<std::string> v;
            const Etat e = flux_lire(flux_ffmpeg, pas, 1 << 20, &v);
            tous = tous && e == Etat::ATTENDRE && v.size() == 3 && v[0] == a && v[1] == b_piege && v[2] == c;
        }
        expect(tous, "flux ffmpeg : trois images, lues par morceaux de 1 à 100 000 octets");
    }
    // 2. HA (images fixes en boucle, ESPHome) : « --frameboundary », « Content-Type », « Content-Length ».
    {
        std::string ha = "--frameboundary\r\nContent-Type: image/jpeg\r\nContent-Length: " + std::to_string(a.size()) + "\r\n\r\n" + a + "\r\n";
        ha += "--frameboundary\r\nContent-Type: image/jpeg\r\nContent-Length: " + std::to_string(b.size()) + "\r\n\r\n" + b + "\r\n";
        bool tous = true;
        for (size_t pas : pas_liste) {
            std::vector<std::string> v;
            const Etat e = flux_lire(ha, pas, 1 << 20, &v);
            tous = tous && e == Etat::ATTENDRE && v.size() == 2 && v[0] == a && v[1] == b;
        }
        expect(tous, "flux HA : deux images, délimiteur « frameboundary », casse de Content-Length");
    }
    // 3. Longueur écrite autrement : casse libre, espaces, tabulation.
    {
        std::string f = "--x\r\nCONTENT-LENGTH:\t " + std::to_string(a.size()) + " \r\n\r\n" + a + "\r\n";
        std::vector<std::string> v;
        flux_lire(f, 5, 1 << 20, &v);
        expect(v.size() == 1 && v[0] == a, "flux : Content-Length en majuscules, tabulation et espaces tolérés");
    }
    // 4. Sans Content-Length (plateforme « mjpeg ») : jusqu'au « \r\n-- » précédé de FF D9. Un
    //    « \r\n-- » au milieu des données n'est pas une fin.
    {
        const std::string flux_sans = flux_partie("myboundary", "", a) + flux_partie("myboundary", "", b_piege) + "--myboundary\r\n";
        bool tous = true;
        for (size_t pas : pas_liste) {
            std::vector<std::string> v;
            flux_lire(flux_sans, pas, 1 << 20, &v);
            tous = tous && v.size() == 2 && v[0] == a && v[1] == b_piege;
        }
        expect(tous, "flux sans Content-Length : images coupées au délimiteur précédé de FF D9, pas au « \\r\\n-- » des données");
        // La dernière image n'est rendue qu'avec le délimiteur suivant.
        std::vector<std::string> v;
        const Etat e = flux_lire(flux_partie("m", "", a), 1000, 1 << 20, &v);
        expect(e == Etat::ATTENDRE && v.empty(), "flux sans Content-Length : la dernière image attend le délimiteur suivant");
    }
    // 5. Des « \r\n » avant le premier délimiteur sont jetés ; la clôture « --nom-- » finit le flux.
    {
        std::vector<std::string> v;
        const Etat e = flux_lire("\r\n\r\n" + flux_partie("ffmpeg", "Content-length", a) + "--ffmpeg--\r\n", 11, 1 << 20, &v);
        expect(e == Etat::FIN && v.size() == 1 && v[0] == a, "flux : octets de tête jetés, délimiteur de clôture = FIN");
    }
    // 6. Premiers octets : rien à jeter ne se perd, et « -- » seul attend la suite.
    {
        flux::Image img;
        size_t consomme = 99;
        const uint8_t crlf[] = {'\r', '\n', '\r', '\n'};
        expect(flux::extraire(crlf, 4, 1000, &img, &consomme) == Etat::ATTENDRE && consomme == 4,
               "flux : des « \\r\\n » seuls sont retirables");
        const uint8_t tirets[] = {'-', '-'};
        expect(flux::extraire(tirets, 2, 1000, &img, &consomme) == Etat::ATTENDRE && consomme == 0,
               "flux : « -- » seul attend la suite");
        expect(flux::extraire(tirets, 0, 1000, &img, &consomme) == Etat::ATTENDRE && consomme == 0, "flux : tampon vide");
    }
    // 7. Taille : annoncée trop grande, ou jamais terminée sans longueur.
    {
        std::vector<std::string> v;
        expect(flux_lire("--x\r\nContent-Length: 2000000000\r\n\r\n", 9, 1 << 20, &v) == Etat::TROP_GRANDE,
               "flux : 2 Go annoncés = TROP_GRANDE");
        std::vector<std::string> w;
        expect(flux_lire(flux_partie("x", "Content-Length", c), 50, 1000, &w) == Etat::TROP_GRANDE && w.empty(),
               "flux : une image de 5 Kio avec un maximum de 1 Kio = TROP_GRANDE");
        std::vector<std::string> z;
        const std::string sans_fin = "--x\r\n\r\n" + jpeg_fictif(3000, 9).substr(0, 2000);
        expect(flux_lire(sans_fin, 100, 1000, &z) == Etat::TROP_GRANDE, "flux sans longueur ni fin : TROP_GRANDE au-delà du maximum");
    }
    // 8. Ce qui n'est pas un flux d'images : abandon.
    {
        std::vector<std::string> v;
        expect(flux_lire("<html>502</html>", 4, 1000, &v) == Etat::ILLISIBLE, "flux : une page HTML est ILLISIBLE");
        std::vector<std::string> w;
        expect(flux_lire(a, 4, 1000, &w) == Etat::ILLISIBLE, "flux : un JPEG seul (pas de flux) est ILLISIBLE");
        std::vector<std::string> x;
        expect(flux_lire("--" + std::string(300, 'z'), 20, 1000, &x) == Etat::ILLISIBLE, "flux : une ligne de délimiteur trop longue");
        std::vector<std::string> y;
        expect(flux_lire("--x\r\nContent-Length: 10\r\n\r\n0123456789\r\n", 6, 1000, &y) == Etat::ILLISIBLE,
               "flux : un corps qui ne commence pas par FF D8");
        std::vector<std::string> t;
        expect(flux_lire("--x\r\nContent-Length: 2\r\n\r\n\xFF\xD8\r\n", 3, 1000, &t) == Etat::ILLISIBLE, "flux : longueur de 2 octets");
        std::vector<std::string> u;
        std::string entetes = "--x\r\n";
        for (int i = 0; i < 40; i++) entetes += "X-Bavard: 0123456789\r\n";
        expect(flux_lire(entetes + "\r\n", 16, 1000, &u) == Etat::ILLISIBLE, "flux : trop d'en-têtes");
    }
    // 9. Un flux abîmé (octets changés, coupé) ne fait jamais sortir du tampon ni boucler.
    {
        const std::string base = flux_partie("ffmpeg", "Content-length", a) + flux_partie("ffmpeg", "Content-length", b) +
                                 flux_partie("ffmpeg", "", c) + flux_partie("ffmpeg", "Content-length", a);
        uint32_t etat = 2463534242u;   // xorshift32, graine fixe
        auto alea = [&etat]() {
            etat ^= etat << 13;
            etat ^= etat >> 17;
            etat ^= etat << 5;
            return etat;
        };
        for (int tour = 0; tour < 3000; tour++) {
            std::string abime = base;
            const int changes = 1 + static_cast<int>(alea() % 6);
            for (int k = 0; k < changes; k++) abime[alea() % abime.size()] = static_cast<char>(alea() & 0xFF);
            if (alea() % 3 == 0) abime.resize(alea() % abime.size());
            std::vector<std::string> v;
            flux_lire(abime, 1 + alea() % 40, 1 << 16, &v);
        }
        expect(g_flux_borne, "flux abîmé : `consomme` et l'image restent dans le tampon (3 000 flux)");
    }
}

// ── Un ordre montré avant que Home Assistant le confirme (tab5_ordre.h) ──────
static void test_ordre() {
    // Sans réponse : l'ordre reste montré jusqu'au délai, puis le réel revient.
    Ordre<std::string> mode;
    std::string ecran = "off";
    expect(!mode.expirer(ecran, 999999) && ecran == "off", "ordre : rien donné, rien à reprendre");
    mode.donner(ecran, "heat", 1000);
    expect(ecran == "heat", "ordre : montré dès le geste");
    expect(!mode.expirer(ecran, 1000 + kOrdreMs - 1) && ecran == "heat", "ordre : encore montré juste avant le délai");
    expect(mode.expirer(ecran, 1000 + kOrdreMs) && ecran == "off", "ordre : sans confirmation, retour au réel");
    expect(!mode.expirer(ecran, 1000 + 3 * kOrdreMs), "ordre : repris une seule fois");

    // Confirmé : plus rien à reprendre.
    mode.donner(ecran, "heat", 1000);
    ecran = "heat";
    mode.recevoir(ecran, true);
    expect(!mode.expirer(ecran, 1000 + kOrdreMs) && ecran == "heat", "ordre : confirmé, il reste");
    ecran = "cool";
    mode.recevoir(ecran, false);
    expect(ecran == "cool", "ordre : sans ordre en attente, l'état reçu s'affiche tel quel");

    // − / + répétés : le réel est celui d'avant le PREMIER geste, le délai part du dernier.
    Ordre<float> consigne;
    float t = 21.0f;
    consigne.donner(t, 21.5f, 0);
    consigne.donner(t, 22.0f, 5000);
    expect(!consigne.expirer(t, kOrdreMs) && t == 22.0f, "ordre : le délai repart à chaque geste");
    // La réponse au premier geste arrive : l'écran garde le second, le réel devient 21,5.
    t = 21.5f;
    consigne.recevoir(t, false);
    expect(t == 22.0f, "ordre : une réponse intermédiaire n'efface pas le dernier geste");
    expect(consigne.expirer(t, 5000 + kOrdreMs) && t == 21.5f, "ordre : retour au dernier réel reçu, pas au premier");

    // Hors ligne : abandonné tout de suite, sur l'état reçu.
    consigne.donner(t, 23.0f, 0);
    t = NAN;
    consigne.recevoir(t, false);
    expect(consigne.abandonner(t) && std::isnan(t), "ordre : hors ligne, la consigne redevient inconnue");
    expect(!consigne.abandonner(t), "ordre : rien à abandonner");

    // Un volet vers 60 % : ses positions de passage ne remplacent pas l'ordre, et un second
    // appui en pleine course part de 60, pas de la position dépassée.
    Ordre<float> volet;
    float position = 50.0f;
    volet.donner(position, 60.0f, 0);
    expect(!volet.expirer(position, 2 * kOrdreMs, kOrdreVoletMs), "ordre : un volet qui roule garde l'ordre après 20 s");
    position = 53.0f;
    volet.recevoir(position, ordre_nombre_confirme(volet, 53.0f, 10.0f));
    expect(position == 60.0f, "ordre : la position de passage d'un volet n'efface pas l'ordre");
    expect(!volet.expirer(position, kOrdreVoletMs - 1, kOrdreVoletMs), "ordre : volet, encore montré juste avant 60 s");
    expect(volet.expirer(position, kOrdreVoletMs, kOrdreVoletMs) && position == 53.0f,
           "ordre : volet arrêté en route, retour à sa dernière position");

    // Champ que HA ne pousse pas tout de suite : le délai passé, l'ordre reste montré, et le
    // premier état reçu ensuite fait foi, même contraire.
    Ordre<std::string> eco;
    ecran = "none";
    eco.donner(ecran, "away", 0);
    eco.lacher(kOrdreMs - 1);
    ecran = "none";
    eco.recevoir(ecran, false);
    expect(ecran == "away", "ordre : avant le délai, l'état d'avant n'efface pas l'ordre");
    eco.lacher(kOrdreMs);
    expect(ecran == "away" && !eco.attend, "ordre : lâché, il reste montré");
    ecran = "none";
    eco.recevoir(ecran, false);
    expect(ecran == "none", "ordre : lâché, l'état reçu ensuite fait foi");

    // Un nombre confirme à un demi-pas près, jamais s'il est plus près de l'état d'avant.
    Ordre<float> lampe;
    float pct = 37.0f;
    lampe.donner(pct, 40.0f, 0);
    expect(!ordre_nombre_confirme(lampe, 37.0f, 10.0f), "ordre : 37 reçu après un + vers 40 est l'état d'avant");
    expect(ordre_nombre_confirme(lampe, 39.6f, 10.0f), "ordre : 39,6 confirme 40");
    expect(!ordre_nombre_confirme(lampe, 50.0f, 10.0f), "ordre : 50 ne confirme pas 40");
    expect(!ordre_nombre_confirme(lampe, NAN, 10.0f), "ordre : inconnu ne confirme rien");
    lampe.reel = NAN;
    expect(ordre_nombre_confirme(lampe, 40.0f, 10.0f), "ordre : réel inconnu, la valeur voulue confirme");

    // millis() reboucle au bout de 49,7 jours, pendant l'attente.
    t = 20.0f;
    consigne.donner(t, 21.0f, 0xFFFFFF00u);
    expect(!consigne.expirer(t, 0x00000100u) && t == 21.0f, "ordre : 512 ms après, à cheval sur la remise à zéro de millis()");
    expect(consigne.expirer(t, 0xFFFFFF00u + kOrdreMs) && t == 20.0f, "ordre : le délai tient à travers la remise à zéro");
}

// ── Un appui sur − ou + (tuile − / +, ADR-0033) ───
// Ce que fait Home Assistant (util/percentage.py, 2026.10.2) d'un ventilateur à `n` vitesses :
// il montre l'entier du dessous et prend la vitesse par excès.
static int ha_montre(int vitesse, int n) { return vitesse * 100 / n; }
static int ha_vitesse(int pct, int n) { return (pct * n + 99) / 100; }

static void test_un_appui() {
    // Tous les nombres de vitesses que le blueprint donne tels quels (pas de 5 ou plus, envoyé
    // au centième) : chaque appui change d'une vitesse, dans les deux sens, bouts compris.
    for (int n = 1; n <= 20; n++) {
        const float pas = std::round(10000.0f / static_cast<float>(n)) / 100.0f;
        bool juste = true;
        for (int k = 0; k <= n; k++) {
            const float ici = static_cast<float>(ha_montre(k, n));
            const float plus = vitesse_suivante(ici, pas, +1), moins = vitesse_suivante(ici, pas, -1);
            juste = juste && plus == std::floor(plus) && moins == std::floor(moins);  // entiers : rien à arrondir
            juste = juste && ha_vitesse(static_cast<int>(plus), n) == (k < n ? k + 1 : n);
            juste = juste && ha_vitesse(static_cast<int>(moins), n) == (k > 0 ? k - 1 : 0);
            // Ce que HA montrera ensuite est la valeur demandée : l'ordre est confirmé tel quel.
            juste = juste && ha_montre(ha_vitesse(static_cast<int>(plus), n), n) == static_cast<int>(plus);
        }
        char quoi[80];
        snprintf(quoi, sizeof(quoi), "ventilateur : %d vitesse(s), une par appui dans les deux sens", n);
        expect(juste, quoi);
    }
    expect(vitesse_suivante(33, 33.33f, +1) == 66 && vitesse_suivante(66, 33.33f, +1) == 100 &&
               vitesse_suivante(100, 33.33f, -1) == 66 && vitesse_suivante(33, 33.33f, -1) == 0,
           "ventilateur : trois vitesses, 0 33 66 100");
    // Un appareil qui arrondit au plus près (67) est sur la même vitesse ; entre deux, la voisine.
    expect(vitesse_suivante(67, 33.33f, +1) == 100 && vitesse_suivante(67, 33.33f, -1) == 33,
           "ventilateur : 67 est la deuxième sur trois");
    expect(vitesse_suivante(45, 33.33f, +1) == 66 && vitesse_suivante(45, 33.33f, -1) == 33,
           "ventilateur : entre deux vitesses, la voisine");
    // Cent vitesses (pas de 10 du blueprint), et les nombres de vitesses qui tombent juste :
    // exactement comme avant, pour chaque valeur entière.
    for (const float pas : {50.0f, 25.0f, 20.0f, 10.0f, 5.0f}) {
        bool pareil = true;
        for (int v = 0; v <= 100; v++)
            for (const int sens : {-1, +1})
                pareil = pareil && vitesse_suivante(v, pas, sens) == reglage_suivant(v, 0, 100, pas, sens);
        expect(pareil, "ventilateur : pas entier, rien ne change");
    }
    expect(vitesse_suivante(37, 0, +1) == 38 && std::isnan(vitesse_suivante(NAN, 33.33f, +1)),
           "ventilateur : pas absurde, de 1 en 1 ; valeur inconnue, inconnue");

    // Les autres appareils : la grille du pas. Humidificateur (30 à 80, pas 5), volume (pas 5),
    // consigne au demi-degré.
    expect(reglage_suivant(45, 30, 80, 5, +1) == 50 && reglage_suivant(47, 30, 80, 5, -1) == 45 &&
               reglage_suivant(80, 30, 80, 5, +1) == 80 && reglage_suivant(30, 30, 80, 5, -1) == 30,
           "humidificateur : de 5 en 5, borné");
    expect(reglage_suivant(33, 0, 100, 5, +1) == 35 && reglage_suivant(33, 0, 100, 5, -1) == 30 &&
               reglage_suivant(100, 0, 100, 5, +1) == 100,
           "volume : de 5 en 5, borné");
    expect(reglage_suivant(21.5f, 16, 30, 0.5f, +1) == 22 && reglage_suivant(0.3f, 0, 1, 0.1f, +1) == 0.4f,
           "pas décimal : arrondi au centième");
}

static void test_mesure() {
    const auto ecrit = [](float v, const char* unite) {
        char b[24];
        formater_mesure(b, sizeof(b), v, unite);
        return std::string(b);
    };
    const char* degres =
        "\xC2\xB0"
        "C";
    expect(ecrit(-0.04f, degres) == std::string("0 ") + degres, "mesure : -0,04 s'écrit 0, sans signe");
    expect(ecrit(-0.0f, "%") == "0 %" && ecrit(-0.0f, "") == "0" && ecrit(-0.04f, "") == "0", "mesure : -0 s'écrit 0");
    expect(ecrit(-0.06f, "") == "-0.1" && ecrit(-0.96f, "") == "-1" && ecrit(-0.5f, "") == "-0.5",
           "mesure : un vrai négatif garde son signe");
    expect(ecrit(0.04f, "") == "0" && ecrit(21.4f, degres) == std::string("21.4 ") + degres && ecrit(45.02f, "%") == "45 %" &&
               ecrit(1250.4f, "W") == "1250 W" && ecrit(-12.0f, "") == "-12" && ecrit(102.5f, "") == "102",
           "mesure : le reste comme avant");
}

// ── Le créneau conseillé pour charger au soleil (tab5_creneau.h, ADR-0082) ───
// La courbe de démonstration du contrat (tab5_maj_energie_soleil) : pic 2,6 kWh à 12 h, donc un seuil à
// 1,82 kWh (70 %) : 11 h 2,2 · 12 h 2,6 · 13 h 2,5 · 14 h 2,0 y sont, 10 h 1,4 et 15 h 1,3 n'y sont pas.
static const float kPrevuDemo[24] = {0, 0, 0, 0, 0, 0, 0, 0, 0.1f, 0.6f, 1.4f, 2.2f, 2.6f, 2.5f,
                                     2.0f, 1.3f, 0.8f, 0.3f, 0.05f, 0, 0, 0, 0, 0};

static void test_creneau() {
    CreneauSolaire c = creneau_solaire(kPrevuDemo, 24, 10 * 60 + 45);
    expect(c.valide() && c.debut == 11 && c.fin == 15 && !c.en_cours,
           "créneau : 10 h 45, la courbe de démonstration donne 11 h – 15 h, pas encore commencé");
    c = creneau_solaire(kPrevuDemo, 24, 12 * 60 + 10);
    expect(c.valide() && c.debut == 12 && c.fin == 15 && c.en_cours,
           "créneau : 12 h 10, l'heure courante en fait partie (moins de la moitié passée) : 12 h – 15 h en cours");
    c = creneau_solaire(kPrevuDemo, 24, 12 * 60 + 40);
    expect(c.valide() && c.debut == 13 && c.fin == 15 && !c.en_cours,
           "créneau : 12 h 40, plus de la moitié de l'heure est passée : 13 h – 15 h, pas en cours");
    c = creneau_solaire(kPrevuDemo, 24, 14 * 60 + 29);
    expect(c.valide() && c.debut == 14 && c.fin == 15 && c.en_cours,
           "créneau : 14 h 29 : la dernière heure du créneau compte encore (14 h – 15 h)");
    c = creneau_solaire(kPrevuDemo, 24, 14 * 60 + 30);
    expect(!c.valide(), "créneau : 14 h 30, il ne reste que 15 h (1,3 < 1,82) : aucun créneau");
    c = creneau_solaire(kPrevuDemo, 24, 20 * 60);
    expect(!c.valide() && c.debut == -1 && c.fin == -1 && !c.en_cours,
           "créneau : le soir, après le pic, aucun créneau (le pic reste celui du jour entier)");
    c = creneau_solaire(kPrevuDemo, 24, 0);
    expect(c.valide() && c.debut == 11 && c.fin == 15, "créneau : à minuit, le meilleur du jour : 11 h – 15 h");
    c = creneau_solaire(kPrevuDemo, 24, -1);
    expect(c.valide() && c.debut == 11 && c.fin == 15 && !c.en_cours,
           "créneau : horloge non réglée (maintenant < 0) : tout le jour compte, jamais « en cours »");
    c = creneau_solaire(kPrevuDemo, 24, 24 * 60);
    expect(!c.valide(), "créneau : une heure absurde (24 h 00 et plus) : aucun créneau plutôt qu'un faux");
    c = creneau_solaire(kPrevuDemo, 24, 99999);
    expect(!c.valide(), "créneau : une heure absurde (99 999 min) : aucun créneau");

    // Pas de prévision, ou trop faible : aucun conseil.
    expect(!creneau_solaire(nullptr, 24, 0).valide(), "créneau : pas de tableau : aucun");
    expect(!creneau_solaire(kPrevuDemo, 0, 0).valide(), "créneau : zéro valeur : aucun");
    float nan24[24];
    for (float& v : nan24) v = NAN;
    expect(!creneau_solaire(nan24, 24, 0).valide(), "créneau : vingt-quatre heures sans valeur : aucun");
    float faible[24] = {};
    faible[12] = 0.4f;
    faible[13] = 0.3f;
    expect(!creneau_solaire(faible, 24, 0).valide(), "créneau : un pic de 0,4 kWh (sous 0,5) ne vaut pas un conseil");
    faible[12] = 0.5f;
    expect(creneau_solaire(faible, 24, 0).valide(), "créneau : un pic de 0,5 kWh suffit (le minimum est inclus)");
    float nuit[24] = {};
    expect(!creneau_solaire(nuit, 24, 0).valide(), "créneau : une prévision de zéro partout : aucun");

    // Un nuage au milieu : deux suites, la plus forte l'emporte ; à somme égale, la plus tôt.
    float nuage[24] = {};
    nuage[9] = 8;
    nuage[10] = 9;
    nuage[11] = 10;   // 27
    nuage[12] = 1;    // le nuage : sous 7 (70 % de 10)
    nuage[13] = 8;
    nuage[14] = 9;
    nuage[15] = 9;    // 26
    CreneauSolaire n = creneau_solaire(nuage, 24, 0);
    expect(n.valide() && n.debut == 9 && n.fin == 12, "créneau : deux suites (27 contre 26), la plus forte : 9 h – 12 h");
    nuage[15] = 10;   // 27 aussi : à égalité la plus tôt
    n = creneau_solaire(nuage, 24, 0);
    expect(n.valide() && n.debut == 9 && n.fin == 12, "créneau : égalité (27 et 27) : la plus tôt reste");
    nuage[15] = 12;   // le pic passe à 12, seuil 8,4 : 8 n'y est plus ; 9 + 12 = 21 contre 9 + 10 = 19
    n = creneau_solaire(nuage, 24, 0);
    expect(n.valide() && n.debut == 14 && n.fin == 16,
           "créneau : le pic monte à 12 (seuil 8,4) : 8 n'y est plus, la suite de l'après-midi devient 14 h – 16 h");
    nuage[15] = 11;   // 28, pic 11, seuil 7,7 : 8 y est, 13 h – 16 h (8 + 9 + 11) contre 9 h – 12 h (8 + 9 + 10 = 27)
    n = creneau_solaire(nuage, 24, 0);
    expect(n.valide() && n.debut == 13 && n.fin == 16, "créneau : la seconde suite devient la plus forte : 13 h – 16 h");
    // La suite du matin est passée : seule reste celle de l'après-midi.
    n = creneau_solaire(nuage, 24, 12 * 60 + 40);
    expect(n.valide() && n.debut == 13 && n.fin == 16 && !n.en_cours, "créneau : à 12 h 40, la suite de l'après-midi");
    // Une heure sans valeur coupe une suite : elle n'est jamais dans un créneau.
    float trou[24] = {};
    trou[10] = 10;
    trou[11] = NAN;
    trou[12] = 10;
    trou[13] = 10;
    n = creneau_solaire(trou, 24, 0);
    expect(n.valide() && n.debut == 12 && n.fin == 14,
           "créneau : une heure sans valeur coupe la suite (10 h seule vaut 10, 12 h – 14 h vaut 20)");
    // Au-delà de vingt-quatre valeurs : ignoré.
    float trente[30] = {};
    trente[12] = 5;
    trente[25] = 50;   // hors du jour : ni pic ni créneau
    n = creneau_solaire(trente, 30, 0);
    expect(n.valide() && n.debut == 12 && n.fin == 13, "créneau : au-delà de 24 valeurs, le reste est ignoré");
    // Le seuil de 70 % : 8 sur un pic de 10 y est, 6 n'y est pas.
    float seuil[24] = {};
    seuil[8] = 6;
    seuil[9] = 8;
    seuil[10] = 10;
    seuil[11] = 8;
    seuil[12] = 6;
    n = creneau_solaire(seuil, 24, 0);
    expect(n.valide() && n.debut == 9 && n.fin == 12,
           "créneau : 70 % du pic (7) : 8 et 10 y sont, 6 n'y est pas (9 h – 12 h)");
}

// ── Les plages d'heures de charge d'une voiture (tab5_creneau.h) ─────────────
static void test_plages_charge() {
    Plage p[kPlagesMax];
    float v[24];
    for (float& x : v) x = NAN;
    expect(plages_charge(v, 24, p, kPlagesMax) == 0, "plages : aucune valeur : aucune plage");
    for (float& x : v) x = 0.0f;
    expect(plages_charge(v, 24, p, kPlagesMax) == 0, "plages : zéro partout : aucune plage");
    v[1] = 3.1f;
    v[2] = 3.2f;
    v[3] = 0.4f;    // une plage de 1 h à 4 h
    v[9] = 1.9f;
    v[10] = 2.6f;   // une seconde, 9 h à 11 h
    v[11] = 0.09f;  // sous le seuil de 0,1 : coupe
    v[12] = 0.1f;   // le seuil est inclus
    v[13] = NAN;    // l'heure à venir : coupe
    int n = plages_charge(v, 24, p, kPlagesMax);
    expect(n == 3 && p[0].debut == 1 && p[0].fin == 4 && p[1].debut == 9 && p[1].fin == 11 && p[2].debut == 12 &&
               p[2].fin == 13,
           "plages : 1 h – 4 h, 9 h – 11 h, puis 12 h – 13 h (seuil inclus), dans l'ordre du temps");
    expect(plages_charge(v, 24, p, 2) == 2 && p[1].fin == 11, "plages : `max` borne le nombre écrit");
    expect(plages_charge(v, 24, p, 0) == 0 && plages_charge(v, 24, nullptr, 3) == 0 &&
               plages_charge(nullptr, 24, p, 3) == 0,
           "plages : max nul, sortie ou tableau absents : 0, rien d'écrit");
    // Toute la journée : une seule plage, de 0 h à 24 h.
    for (float& x : v) x = 1.0f;
    n = plages_charge(v, 24, p, kPlagesMax);
    expect(n == 1 && p[0].debut == 0 && p[0].fin == 24, "plages : une charge tout le jour : 0 h – 24 h");
    // Une heure sur deux : douze plages, le plafond de kPlagesMax.
    for (int h = 0; h < 24; h++) v[h] = (h % 2 == 0) ? 1.0f : 0.0f;
    n = plages_charge(v, 24, p, kPlagesMax);
    expect(n == kPlagesMax && p[kPlagesMax - 1].debut == 22 && p[kPlagesMax - 1].fin == 23,
           "plages : une heure sur deux : douze plages, la dernière 22 h – 23 h");
    // Plus de 24 valeurs : ignoré.
    float t[30];
    for (float& x : t) x = 1.0f;
    n = plages_charge(t, 30, p, kPlagesMax);
    expect(n == 1 && p[0].fin == 24, "plages : au-delà de 24 valeurs, le reste est ignoré");
}

// ── Réduction RGB565 et détecteur de mouvement 16×9 (tab5_camera_mouvement.h) ──
static uint16_t rgb565_de(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

static void remplir_rgb565(std::vector<uint8_t>& buf, int l, int h, int x0, int y0, int x1, int y1,
                           uint8_t r, uint8_t g, uint8_t b) {
    const uint16_t v = rgb565_de(r, g, b);
    for (int y = y0; y < y1 && y < h; y++) {
        for (int x = x0; x < x1 && x < l; x++) {
            const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(l) + static_cast<size_t>(x)) * 2u;
            buf[off] = static_cast<uint8_t>(v & 0xFFu);
            buf[off + 1] = static_cast<uint8_t>(v >> 8);
        }
    }
}

static void test_camera_mouvement() {
    // 1. Taille cible homothétique et paire, sans agrandir.
    auto t = camera_local::taille_ajustee(1280, 720, 960, 540);
    expect(t.largeur == 960 && t.hauteur == 540, "camera : 1280x720 -> 960x540");
    t = camera_local::taille_ajustee(1280, 720, 480, 270);
    expect(t.largeur == 480 && t.hauteur == 270, "camera : 1280x720 -> 480x270");
    t = camera_local::taille_ajustee(1280, 720, 720, 405);
    expect(t.largeur == 720 && t.hauteur == 404, "camera : dimensions paires (720x404)");
    t = camera_local::taille_ajustee(640, 360, 960, 540);
    expect(t.largeur == 640 && t.hauteur == 360, "camera : pas d'agrandissement");
    t = camera_local::taille_ajustee(0, 720, 960, 540);
    expect(t.largeur == 0 && t.hauteur == 0, "camera : dimensions nulles -> 0x0");

    // 2. Réduction RGB565 en place (moitié gauche noire, moitié droite blanche).
    const int sl = 32, sh = 18;
    std::vector<uint8_t> img(static_cast<size_t>(sl) * static_cast<size_t>(sh) * 2u, 0);
    remplir_rgb565(img, sl, sh, sl / 2, 0, sl, sh, 255, 255, 255);
    expect(camera_local::reduire_rgb565_moyenne_en_place(img.data(), sl, sh, sl * 2, 16, 10),
           "camera : réduction en place valide");
    expect(!camera_local::reduire_rgb565_moyenne_en_place(img.data(), 16, 10, 32, 32, 10),
           "camera : agrandissement en place refusé");
    const uint16_t px_g = static_cast<uint16_t>(img[0]) | (static_cast<uint16_t>(img[1]) << 8);
    const uint16_t px_d = static_cast<uint16_t>(img[15 * 2]) | (static_cast<uint16_t>(img[15 * 2 + 1]) << 8);
    expect(px_g == 0 && px_d == 0xFFFFu, "camera : pixels gauche noir / droite blanc préservés");

    // 3. Extraction de la grille 16×9 de luminance.
    std::vector<uint8_t> scene(static_cast<size_t>(sl) * static_cast<size_t>(sh) * 2u, 0);
    remplir_rgb565(scene, sl, sh, sl / 2, 0, sl, sh, 255, 255, 255);
    uint8_t grille[camera_local::kGrilleN] = {};
    camera_local::extraire_grille_luma_rgb565(scene.data(), sl, sh, sl * 2, grille);
    expect(grille[0] == 0 && grille[15] >= 250, "camera : grille luma noir=0, blanc>=250");

    // 4. DetecteurMouvement : initialisation, scène fixe, dérive lumineuse, saut brutal.
    camera_local::DetecteurMouvement det;
    camera_local::ConfigMouvement cfg{};
    uint8_t base[camera_local::kGrilleN];
    uint8_t cadre[camera_local::kGrilleN];
    std::memset(base, 80, sizeof(base));
    auto r = det.evaluer(base, 1000, cfg);
    expect(!r.actif && !r.declenche, "mouvement : initialisation sans déclenchement");

    r = det.evaluer(base, 2000, cfg);
    expect(!r.actif && !r.declenche && r.score_pct == 0, "mouvement : scène fixe = 0");

    // Dérive uniforme d'exposition (+15 partout) : aucun faux positif.
    std::memset(cadre, 95, sizeof(cadre));
    r = det.evaluer(cadre, 3000, cfg);
    expect(!r.actif && !r.declenche, "mouvement : dérive lumineuse uniforme ignorée");

    // Saut lumineux global brutal (+60 partout) : ré-ancrage masqué, pas d'alerte.
    std::memset(cadre, 155, sizeof(cadre));
    r = det.evaluer(cadre, 4000, cfg);
    expect(!r.actif && !r.declenche && r.masque, "mouvement : saut global brutal masqué");

    // Garde obscurité : moyenne sous luma_min (12), même avec motif local contrasté.
    std::memset(cadre, 4, sizeof(cadre));
    for (int i = 0; i < 10; i++) cadre[i] = 40;
    r = det.evaluer(cadre, 5000, cfg);
    expect(!r.actif && !r.declenche && r.trop_sombre, "mouvement : obscurité ignorée");

    // Dans le noir, le détecteur ne sait pas : ni « mouvement », ni « rien ne bouge ».
    expect(!det.sait(), "mouvement : dans le noir, inconnu");
    std::memset(cadre, 13, sizeof(cadre));
    det.evaluer(cadre, 6000, cfg);  // première image après le noir : référence
    r = det.evaluer(cadre, 6500, cfg);
    expect(!r.masque && !r.trop_sombre && !det.sait(), "mouvement : juste au-dessus du seuil, encore inconnu");
    std::memset(cadre, 20, sizeof(cadre));
    det.evaluer(cadre, 7000, cfg);
    expect(det.sait(), "mouvement : lumière revenue, on sait");
    std::memset(cadre, 13, sizeof(cadre));
    det.evaluer(cadre, 8000, cfg);
    expect(det.sait(), "mouvement : juste au-dessus du seuil, on sait encore");
    det.reinitialiser();
    expect(!det.sait(), "mouvement : détection arrêtée, inconnu");
    det.evaluer(base, 1000, cfg);
    expect(!det.sait(), "mouvement : première image, rien de comparé");

    // Un mouvement, puis la lumière s'éteint : « mouvement » jusqu'à la fin du maintien.
    std::memcpy(cadre, base, sizeof(cadre));
    for (int i = 0; i < 12; i++) cadre[i] = 180;
    det.evaluer(cadre, 2000, cfg);
    std::memset(cadre, 4, sizeof(cadre));
    r = det.evaluer(cadre, 3000, cfg);
    expect(r.actif && det.sait(), "mouvement : maintenu dans le noir");
    r = det.evaluer(cadre, 17000, cfg);
    expect(!r.actif && !det.sait(), "mouvement : après le maintien dans le noir, inconnu");

    // Lampe et écran éteints ensemble : le noir l'emporte sur le masquage.
    det.reinitialiser();
    det.evaluer(base, 1000, cfg);
    det.evaluer(base, 2000, cfg);
    expect(det.sait(), "mouvement : scène fixe, on sait");
    det.ignorer_pendant(2500, 2500);
    det.evaluer(cadre, 3000, cfg);
    expect(!det.sait(), "mouvement : noir pendant un masquage, inconnu");

    // Lampe faible rallumée sur une scène contrastée : pas un mouvement.
    std::memset(cadre, 15, sizeof(cadre));
    for (int i = 0; i < 20; i++) cadre[i] = 100;
    r = det.evaluer(cadre, 6000, cfg);
    expect(!r.declenche, "mouvement : première image éclairée = référence");

    // Plus d'image (vidéo d'une autre caméra) : inconnu au bout de 10 s, reprise sans alerte.
    det.reinitialiser();
    det.evaluer(base, 1000, cfg);
    det.evaluer(base, 2000, cfg);
    det.sans_image(11999, cfg.sans_image_ms);
    expect(det.sait(), "mouvement : 9,999 s sans image, on sait encore");
    det.sans_image(12000, cfg.sans_image_ms);
    expect(!det.sait(), "mouvement : 10 s sans image, inconnu");
    std::memcpy(cadre, base, sizeof(cadre));
    for (int i = 0; i < 12; i++) cadre[i] = 180;
    r = det.evaluer(cadre, 60000, cfg);
    expect(!r.declenche, "mouvement : reprise sans fausse alerte");

    // Masquage temporaire après changement de rétroéclairage.
    det.reinitialiser();
    det.evaluer(base, 1000, cfg);
    det.ignorer_pendant(2000, 2500);  // jusqu'à 4500
    std::memcpy(cadre, base, sizeof(cadre));
    for (int i = 0; i < 12; i++) cadre[i] = 180;
    r = det.evaluer(cadre, 3000, cfg);
    expect(!r.actif && !r.declenche && r.masque, "mouvement : masquage rétroéclairage actif");
    // Ne raccourcit jamais un masquage déjà plus long.
    det.ignorer_pendant(3200, 100);
    r = det.evaluer(cadre, 4000, cfg);
    expect(!r.actif && !r.declenche && r.masque, "mouvement : masquage non raccourci");

    // Détection localisée, maintien 15 s puis extinction.
    det.reinitialiser();
    det.evaluer(base, 1000, cfg);
    std::memcpy(cadre, base, sizeof(cadre));
    for (int i = 0; i < 12; i++) cadre[i] = 180;
    r = det.evaluer(cadre, 2000, cfg);
    expect(r.declenche && r.actif && r.score_pct > 0, "mouvement : zone locale détectée");
    expect(det.tic_maintien(16999, cfg.maintien_ms), "mouvement : maintien actif avant 15 s");
    expect(!det.tic_maintien(17000, cfg.maintien_ms), "mouvement : maintien expiré à 15 s");

    // Monotonie de la sensibilité : une petite variation qui ne passe pas à 10 passe à 100.
    camera_local::DetecteurMouvement det_bas, det_haut;
    camera_local::ConfigMouvement cfg_bas{}, cfg_haut{};
    cfg_bas.sensibilite = 10;
    cfg_haut.sensibilite = 100;
    det_bas.evaluer(base, 1000, cfg_bas);
    det_haut.evaluer(base, 1000, cfg_haut);
    std::memcpy(cadre, base, sizeof(cadre));
    for (int i = 0; i < 4; i++) cadre[i] = 100;  // 4 cellules à +20
    const auto rb = det_bas.evaluer(cadre, 2000, cfg_bas);
    const auto rh = det_haut.evaluer(cadre, 2000, cfg_haut);
    expect(!rb.declenche && rh.declenche, "mouvement : sensibilité 100 plus sensible que 10");

    // Rebouclage uint32_t de millis().
    det.reinitialiser();
    det.evaluer(base, 0xFFFFFF00u, cfg);
    det.ignorer_pendant(0xFFFFFF00u, 2500);
    std::memcpy(cadre, base, sizeof(cadre));
    for (int i = 0; i < 12; i++) cadre[i] = 180;
    r = det.evaluer(cadre, 500u, cfg);
    expect(!r.declenche && r.masque, "mouvement : rebouclage millis() pendant masquage");
}

// ── Taille couvrante et réduction par moyenne de zone, en place (tab5_camera_mouvement.h) ──
// Référence HORS place, écrite à part et sans table d'inverses : la moyenne de zone telle que
// la décrit l'en-tête. La réduction en place doit rendre exactement les mêmes octets.
static std::vector<uint8_t> reduire_reference(const std::vector<uint8_t>& src, int sl, int sh, int pas, int dl,
                                              int dh) {
    std::vector<uint8_t> out(static_cast<size_t>(dl) * static_cast<size_t>(dh) * 2u, 0);
    for (int dy = 0; dy < dh; dy++) {
        const int y0 = dy * sh / dh;
        int y1 = (dy + 1) * sh / dh;
        if (y1 <= y0) y1 = y0 + 1;
        for (int dx = 0; dx < dl; dx++) {
            const int x0 = dx * sl / dl;
            int x1 = (dx + 1) * sl / dl;
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int y = y0; y < y1; y++) {
                for (int x = x0; x < x1; x++) {
                    const size_t o = static_cast<size_t>(y) * static_cast<size_t>(pas) + static_cast<size_t>(x) * 2u;
                    const uint32_t v = static_cast<uint32_t>(src[o]) | (static_cast<uint32_t>(src[o + 1]) << 8);
                    r += v >> 11;
                    g += (v >> 5) & 0x3Fu;
                    b += v & 0x1Fu;
                    n++;
                }
            }
            const uint32_t v = (((r + n / 2) / n) << 11) | (((g + n / 2) / n) << 5) | ((b + n / 2) / n);
            const size_t o = (static_cast<size_t>(dy) * static_cast<size_t>(dl) + static_cast<size_t>(dx)) * 2u;
            out[o] = static_cast<uint8_t>(v & 0xFFu);
            out[o + 1] = static_cast<uint8_t>(v >> 8);
        }
    }
    return out;
}

// Image pseudo-aléatoire (LCG, reproductible) ; le bourrage de fin de ligne aussi (il ne doit
// jamais entrer dans une moyenne).
static std::vector<uint8_t> image_aleatoire(int sl, int sh, int pas, uint32_t graine) {
    std::vector<uint8_t> img(static_cast<size_t>(pas) * static_cast<size_t>(sh), 0);
    (void) sl;
    uint32_t x = graine;
    for (auto& o : img) {
        x = x * 1664525u + 1013904223u;
        o = static_cast<uint8_t>(x >> 24);
    }
    return img;
}

// Réduit en place une copie et compare octet à octet à la référence hors place.
static bool reduction_conforme(int sl, int sh, int pas, int dl, int dh, uint32_t graine) {
    std::vector<uint8_t> src = image_aleatoire(sl, sh, pas, graine);
    const std::vector<uint8_t> attendu = reduire_reference(src, sl, sh, pas, dl, dh);
    if (!camera_local::reduire_rgb565_moyenne_en_place(src.data(), sl, sh, pas, dl, dh)) return false;
    return std::memcmp(src.data(), attendu.data(), attendu.size()) == 0;
}

// Faux verrou : compte les prises et laisse le test agir à l'entrée et à la sortie, là où
// l'autre cœur pourrait passer.
struct VerrouTemoin {
    int prises = 0, tenu = 0;
    std::function<void()> entree, sortie;
    void prendre() {
        prises++;
        tenu++;
        if (entree) entree();
    }
    void rendre() {
        if (sortie) sortie();
        tenu--;
    }
};

static void test_boite_grille() {
    constexpr int n = camera_local::kGrilleN;
    camera_local::BoiteGrille<VerrouTemoin> boite;
    uint8_t src[n], out[n];
    const auto plein = [](const uint8_t* g, uint8_t v) {
        return std::all_of(g, g + n, [v](uint8_t o) { return o == v; });
    };
    std::memset(out, 9, n);
    expect(!boite.prendre(out) && plein(out, 9), "boite grille : vide, rien n'est rendu ni touché");

    // Dépôt : la source changée à l'entrée du verrou est vue, changée à la sortie ne l'est
    // plus. Toute la copie se fait donc verrou tenu.
    std::memset(src, 1, n);
    boite.verrou.entree = [&] { std::memset(src, 2, n); };
    boite.verrou.sortie = [&] { std::memset(src, 3, n); };
    boite.deposer(src);
    // Lecture : out intact à l'entrée du verrou, complet à la sortie.
    bool intact = false, complet = false;
    boite.verrou.entree = [&] { intact = plein(out, 9); };
    boite.verrou.sortie = [&] { complet = plein(out, 2); };
    expect(boite.prendre(out) && plein(out, 2), "boite grille : dépôt copié en entier sous le verrou");
    expect(intact && complet, "boite grille : lecture copiée en entier sous le verrou");
    boite.verrou.entree = nullptr;
    boite.verrou.sortie = nullptr;
    expect(!boite.prendre(out), "boite grille : une grille n'est lue qu'une fois");

    // Deux dépôts sans lecture : seule la dernière grille compte.
    std::memset(src, 4, n);
    boite.deposer(src);
    std::memset(src, 5, n);
    boite.deposer(src);
    expect(boite.prendre(out) && plein(out, 5), "boite grille : la dernière grille l'emporte");
    expect(!boite.prendre(nullptr), "boite grille : pointeur nul refusé");

    // Le drapeau aussi change verrou tenu : l'autre cœur passe juste à la sortie du verrou.
    bool passe = false, vue = false;
    boite.deposer(src);
    boite.verrou.sortie = [&] { if (!passe) { passe = true; boite.deposer(src); } };
    boite.prendre(out);
    expect(boite.prendre(out), "boite grille : dépôt juste après une lecture, pas perdu");
    passe = false;
    boite.verrou.sortie = [&] { if (!passe) { passe = true; vue = boite.prendre(out); } };
    boite.deposer(src);
    boite.verrou.sortie = nullptr;
    expect(vue && !boite.prendre(out), "boite grille : lecture juste après un dépôt, une seule fois");
    expect(boite.verrou.prises == 14 && boite.verrou.tenu == 0, "boite grille : verrou toujours rendu");
}

static void test_camera_gain_borne() {
    // Le cas du 02/01/2027 : bleu 7,56 sur la diagonale, l'ISP refuse au-delà de 4.
    const float m[3][3] = {{1.8f, -0.5f, -0.3f}, {-0.4f, 1.6f, -0.2f}, {0.0f, -0.9f, 1.9f}};
    const float bleu = camera_local::gain_borne(m, 2, 3.98f, 3.99f);
    expect(bleu < 3.98f && m[2][2] * bleu < 4.0f && m[2][2] * bleu > 3.98f, "gain borné : juste sous la limite");
    expect(camera_local::gain_borne(m, 0, 2.0f, 3.99f) == 2.0f, "gain borné : accepté tel quel");
    const float chaud[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 4.5445f}};
    expect(4.5445f * camera_local::gain_borne(chaud, 2, 1.0f, 3.99f) < 4.0f, "gain borné : matrice seule trop forte");
    const float n[3][3] = {{0.0f, 0.0f, -3.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    expect(3.0f * camera_local::gain_borne(n, 2, 2.0f, 3.99f) < 4.0f, "gain borné : terme négatif compté");
    expect(camera_local::gain_borne(n, 0, 2.0f, 3.99f) == 2.0f, "gain borné : colonne nulle, pas de division");
}

static void test_camera_reduction() {
    // 1. Taille couvrante : plus petite homothétique avec largeur >= min ET hauteur >= min.
    auto t = camera_local::taille_couvrante(1280, 720, 480, 270);
    expect(t.largeur == 480 && t.hauteur == 270, "couvrante : 16:9 -> 480x270");
    t = camera_local::taille_couvrante(1280, 960, 480, 270);
    expect(t.largeur == 480 && t.hauteur == 360, "couvrante : 4:3 -> 480x360 (largeur commande)");
    t = camera_local::taille_couvrante(2560, 1080, 480, 270);
    expect(t.largeur == 640 && t.hauteur == 270, "couvrante : 21:9 -> 640x270 (hauteur commande)");
    t = camera_local::taille_couvrante(640, 270, 480, 270);
    expect(t.largeur == 640 && t.hauteur == 270, "couvrante : 640x270 garde sa hauteur (case 476x266 couverte)");
    expect(t.hauteur >= 266, "couvrante : 640x270 au moins aussi haute que la case (kCaseH)");
    t = camera_local::taille_couvrante(400, 600, 480, 270);
    expect(t.largeur == 400 && t.hauteur == 600, "couvrante : plus étroite que la borne -> inchangée");
    t = camera_local::taille_couvrante(320, 180, 480, 270);
    expect(t.largeur == 320 && t.hauteur == 180, "couvrante : plus petite -> jamais agrandie");
    t = camera_local::taille_couvrante(1280, 720, 360, 202);
    expect(t.largeur == 360 && t.hauteur == 204, "couvrante : 7B 1280x720 -> 360x204 (203 arrondi au pair)");
    t = camera_local::taille_couvrante(1080, 1920, 480, 270);
    expect(t.largeur == 480 && t.hauteur == 854, "couvrante : portrait 9:16 -> 480x854");
    t = camera_local::taille_couvrante(0, 720, 480, 270);
    expect(t.largeur == 0 && t.hauteur == 0, "couvrante : dimensions nulles -> 0x0");
    // Propriétés sur une grille de tailles : couvre, ne dépasse pas la source, reste homothétique.
    bool couvre = true;
    for (int l = 100; l <= 2000; l += 37) {
        for (int h = 100; h <= 1500; h += 29) {
            const auto c = camera_local::taille_couvrante(l, h, 480, 270);
            if (c.largeur > l || c.hauteur > h) couvre = false;
            if (l > 480 && h > 270) {
                if (c.largeur < 480 || c.hauteur < 270) couvre = false;
                // Homothétie : écart de rapport sous 2 px (arrondis au-dessus et au pair).
                const long ecart = static_cast<long>(c.largeur) * h - static_cast<long>(c.hauteur) * l;
                if (std::labs(ecart) > 2L * (l > h ? l : h)) couvre = false;
                // La plus petite : un côté colle à sa borne (à l'arrondi au pair près).
                if (c.largeur > 481 && c.hauteur > 271) couvre = false;
            } else if (c.largeur != l || c.hauteur != h) {
                couvre = false;
            }
        }
    }
    expect(couvre, "couvrante : couvre la borne, sans agrandir, homothétique, minimale");

    // 2. Moyenne de zone : un damier 1 px noir / blanc réduit de moitié donne un gris uniforme
    //    (le plus proche voisin rendait un pixel noir ou blanc selon la phase).
    {
        const int l = 8, h = 4;
        std::vector<uint8_t> d(static_cast<size_t>(l) * h * 2u, 0);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < l; x++)
                if (((x + y) & 1) != 0) remplir_rgb565(d, l, h, x, y, x + 1, y + 1, 255, 255, 255);
        expect(camera_local::reduire_rgb565_moyenne_en_place(d.data(), l, h, l * 2, 4, 2), "moyenne : damier réduit");
        bool gris = true;
        for (int i = 0; i < 4 * 2; i++) {
            const uint16_t v = static_cast<uint16_t>(d[i * 2]) | (static_cast<uint16_t>(d[i * 2 + 1]) << 8);
            // (31 + 1) / 2 = 16 ; (63 + 1) / 2 = 32 : moyenne arrondie au-dessus à mi-chemin.
            if (v != static_cast<uint16_t>((16u << 11) | (32u << 5) | 16u)) gris = false;
        }
        expect(gris, "moyenne : damier noir / blanc -> gris moyen");
    }
    // Blanc pur aux bornes de la somme « étalée » (32 pixels par zone) et juste après (33, 64,
    // 96 : trois canaux séparés) : aucun canal ne déborde sur son voisin.
    {
        const int tailles[][4] = {{32, 1, 1, 1}, {33, 1, 1, 1}, {8, 4, 1, 1}, {64, 32, 8, 8}, {64, 33, 8, 1}, {96, 96, 12, 12}, {96, 96, 1, 1}};
        bool blanc = true;
        for (const auto& c : tailles) {
            std::vector<uint8_t> w(static_cast<size_t>(c[0]) * c[1] * 2u, 0xFF);
            if (!camera_local::reduire_rgb565_moyenne_en_place(w.data(), c[0], c[1], c[0] * 2, c[2], c[3])) blanc = false;
            for (int i = 0; i < c[2] * c[3] * 2; i++)
                if (w[static_cast<size_t>(i)] != 0xFF) blanc = false;
        }
        expect(blanc, "moyenne : blanc pur reste blanc (zones de 8 à 9216 pixels)");
    }

    // 3. En place == hors place sur les formats réels (exactement les mêmes octets).
    expect(reduction_conforme(1280, 720, 1280 * 2, 960, 540, 1), "moyenne : 16:9 1280x720 -> 960x540 (0,75)");
    expect(reduction_conforme(1280, 720, 1280 * 2, 480, 270, 2), "moyenne : 16:9 1280x720 -> 480x270");
    expect(reduction_conforme(1280, 960, 1280 * 2, 480, 360, 3), "moyenne : 4:3 1280x960 -> 480x360");
    expect(reduction_conforme(640, 480, 640 * 2, 540, 405, 4), "moyenne : 4:3 640x480 -> 540x405");
    expect(reduction_conforme(2560, 1080, 2560 * 2, 640, 270, 5), "moyenne : 21:9 2560x1080 -> 640x270");
    expect(reduction_conforme(1279, 719, 1279 * 2, 959, 539, 6), "moyenne : largeur et hauteur impaires");
    expect(reduction_conforme(641, 360, 641 * 2, 480, 270, 7), "moyenne : largeur impaire");
    expect(reduction_conforme(640, 480, 640 * 2, 640, 360, 8), "moyenne : hauteur seule réduite");
    expect(reduction_conforme(640, 480, 640 * 2, 480, 480, 9), "moyenne : largeur seule réduite");
    expect(reduction_conforme(1280, 720, 1280 * 2 + 64, 960, 540, 10), "moyenne : pas > largeur x 2 (bourrage)");
    expect(reduction_conforme(1270, 720, 1280 * 2, 960, 540, 11), "moyenne : pas du décodeur (bloc de 16)");
    expect(reduction_conforme(320, 180, 320 * 2 + 32, 320, 180, 12), "moyenne : même taille, pas > l x 2 -> tassée");
    expect(reduction_conforme(1280, 736, 1280 * 2, 120, 69, 13), "moyenne : réduction > 8 fois (vraie division)");
    {
        // Image déjà à la taille, tassée : rien ne bouge.
        std::vector<uint8_t> src = image_aleatoire(64, 36, 128, 14);
        const std::vector<uint8_t> avant = src;
        expect(camera_local::reduire_rgb565_moyenne_en_place(src.data(), 64, 36, 128, 64, 36) && src == avant,
               "moyenne : déjà à la taille -> intacte");
    }
    // Refus : destination plus grande, pas trop petit, pointeur nul.
    {
        std::vector<uint8_t> src = image_aleatoire(16, 9, 32, 15);
        expect(!camera_local::reduire_rgb565_moyenne_en_place(src.data(), 16, 9, 30, 8, 4), "moyenne : pas < l x 2 refusé");
        expect(!camera_local::reduire_rgb565_moyenne_en_place(src.data(), 16, 9, 32, 16, 10), "moyenne : hauteur agrandie refusée");
        expect(!camera_local::reduire_rgb565_moyenne_en_place(nullptr, 16, 9, 32, 8, 4), "moyenne : pointeur nul refusé");
    }

    // 4. Toutes les tailles jusqu'à 24 x 14, toutes les destinations, pas tassé et pas bourré :
    //    la preuve par l'exemple que la lecture ne croise jamais une écriture.
    int cas = 0, ecarts = 0;
    for (int l = 1; l <= 24; l++)
        for (int h = 1; h <= 14; h++)
            for (int dl = 1; dl <= l; dl++)
                for (int dh = 1; dh <= h; dh++)
                    for (int bourrage = 0; bourrage <= 6; bourrage += 6) {
                        cas++;
                        if (!reduction_conforme(l, h, l * 2 + bourrage, dl, dh, static_cast<uint32_t>(cas)))
                            ecarts++;
                    }
    std::printf("  réduction en place : %d cas exhaustifs, %d écart(s)\n", cas, ecarts);
    expect(ecarts == 0, "moyenne : en place == hors place sur toutes les tailles <= 24x14");

    // 5. Table d'inverses : exacte pour toute somme possible (x < 64 n, n <= 64).
    bool exacte = true;
    for (uint32_t n = 1; n <= static_cast<uint32_t>(camera_local::kAireInverseMax); n++)
        for (uint32_t s = 0; s <= 63u * n; s++)
            if (camera_local::moyenne_zone(s, n) != (s + n / 2u) / n) exacte = false;
    expect(exacte, "moyenne : table d'inverses exacte (n <= 64)");
}

// palette_claire() juge le fond des cartes, pas la page : quatre thèmes de fête posent des cartes
// claires sur une page foncée. Vrai pour chaque thème en clair, faux pour chacun en sombre.
static void test_palette_claire() {
    int faux = 0, page_foncee = 0;
    for (const Theme& t : THEMES) {
        if (!palette_claire(t.clair) || palette_claire(t.sombre)) faux++;
        if (couleur_contraste(0xFFFFFF, t.clair.BG) > couleur_contraste(0x000000, t.clair.BG)) page_foncee++;
    }
    expect(faux == 0, "palette_claire : les cartes de chaque thème, claires en clair, foncées en sombre");
    expect(page_foncee == 4, "palette_claire : quatre thèmes clairs ont une page foncée");
}

// « Fond de l'horloge » éteint, l'heure est posée sur la page de chaque thème clair : elle s'y
// lit, et la date aussi, dans ses couleurs de vigilance. Avec un fond, ou en sombre, le thème
// décide seul.
static void test_horloge_lisible() {
    int heures = 0, dates = 0, du_theme = 0, changees = 0;
    for (const Theme& t : THEMES) {
        const uint32_t page = t.clair.BG;
        const Palette& p = palette_horloge(t, true, false);
        const Palette& choix = t.horloge_sombre ? t.sombre : t.clair;
        if (&palette_horloge(t, true, true) != &choix || &palette_horloge(t, false, false) != &t.sombre) du_theme++;
        if (couleur_contraste(p.TEXT_SOFT, page) < kContrasteGros) heures++;
        if (&p == &choix) continue;
        changees++;
        for (uint32_t c : {p.SUCCESS, p.ALERT_DATE_YELLOW, p.ALERT_DATE_ORANGE, p.ALERT_DATE_RED, p.TEXT_DIM})
            if (couleur_contraste(couleur_lisible_sur(c, &page, 1, kContrasteGros), page) < kContrasteGros) dates++;
    }
    expect(heures == 0, "horloge sans fond : l'heure se lit sur la page de chaque thème");
    expect(dates == 0, "horloge sans fond : la date aussi, là où la palette a changé");
    expect(du_theme == 0, "horloge avec fond, ou en sombre : le choix du thème");
    expect(changees == 7, "horloge sans fond : sept thèmes seulement changent de palette");
    const uint32_t blanc = 0xFFFFFF;
    expect(couleur_lisible_sur(0x4B0082, &blanc, 1) == 0x4B0082, "couleurs : déjà lisible, inchangée");
    const uint32_t orange = couleur_lisible_sur(0xFF8C1A, &blanc, 1);
    expect(couleur_contraste(orange, blanc) >= kContrasteTexte && (orange >> 16) > ((orange >> 8) & 0xFF) &&
               ((orange >> 8) & 0xFF) > (orange & 0xFF),
           "couleurs : un orange foncé pour être lu reste orange");
}

// Petits textes de pluie et de vent du style « Nuages » (ADR-0088) : la vraie fonction de l'écran,
// sur les fonds des cartes (page, popup, carte dans un popup), dans chaque thème, sombre et clair.
static void test_petits_textes_meteo() {
    int avant = 0, apres = 0;
    for (const Theme& t : THEMES) {
        for (const Palette* p : {&t.sombre, &t.clair}) {
            for (uint32_t f : {p->GLASS_HI_PAGE, p->GLASS_LO_PAGE, p->GLASS_HI_MODAL, p->GLASS_LO_MODAL, p->GLASS_HI, p->GLASS_LO}) {
                // Un vent faible garde la couleur du texte, telle quelle.
                if (couleur_contraste(p->TEXT_PRIMARY, f) < kContrasteTexte) apres++;
                for (uint32_t c : {p->METEO_PRECIP, p->WARNING, p->METEO_THUNDER}) {
                    if (couleur_contraste(c, f) < kContrasteTexte) avant++;
                    if (couleur_contraste(couleur_petit_texte(*p, c), f) < kContrasteTexte) apres++;
                }
            }
        }
    }
    expect(avant > 0, "petits textes de la météo : certaines couleurs ne se lisent pas telles quelles");
    expect(apres == 0, "petits textes de la météo : lisibles sur chaque carte de chaque thème");
}

// La rangée sous l'horloge et les icônes d'état sont posées sur la page. Elle est foncée en
// clair dans quatre thèmes, dont les couleurs sont faites pour des cartes claires.
static void test_page_lisible() {
    int foncees = 0, avant = 0, apres = 0, plantes = 0, eteints = 0;
    const auto ecart = [](uint32_t a, uint32_t b) {
        int e = 0;
        for (int d = 0; d < 24; d += 8) e += std::abs((int) (a >> d & 0xFF) - (int) (b >> d & 0xFF));
        return e;
    };
    for (const Theme& t : THEMES) {
        const Palette& p = t.clair;
        if (!fetes_contraste_faible(p.TEXT_SOFT, p.BG)) continue;
        foncees++;
        for (uint32_t c : {p.TEXT_PRIMARY, p.TEXT_SOFT, p.TEXT_DIM, p.SUCCESS, p.INFO, p.WARNING, p.ERROR, p.TEMP_MIN,
                           p.TEMP_MAX, p.HUMIDITY_WET, p.HUM_GRAD_14, p.HUM_GRAD_22, p.HUM_GRAD_30}) {
            if (couleur_contraste(c, p.BG) < kContrasteGros) avant++;
            if (couleur_contraste(couleur_lisible_sur(c, &p.BG, 1), p.BG) < kContrasteTexte) apres++;
            if (c != p.TEXT_DIM && couleur_contraste(couleur_icone_sur_page(p, c), p.BG) < 3.0f) apres++;
        }
        // Une plante sèche, moyenne ou humide : la couleur de l'icône est la seule information.
        const uint32_t sol[] = {couleur_icone_sur_page(p, p.ERROR), couleur_icone_sur_page(p, p.WARNING),
                                couleur_icone_sur_page(p, p.HUMIDITY_WET)};
        for (int i = 0; i < 3; i++) {
            if (ecart(sol[i], sol[(i + 1) % 3]) < 25) plantes++;  // Chalet d'hiver, une page brune : 28, des teintes pâles
        }
        // Éteint ou fermé, hors ligne : l'icône ne change pas toujours de forme, sa couleur le dit.
        const uint32_t eteint = couleur_icone_sur_page(p, p.TEXT_DIM), absent = couleur_icone_sur_page(p, p.INACTIVE);
        const float vu_eteint = couleur_contraste(eteint, p.BG), vu_absent = couleur_contraste(absent, p.BG);
        if (vu_eteint < 2.3f || vu_absent > 1.75f || vu_absent < 1.3f) eteints++;
        for (uint32_t c : {p.SUCCESS, p.INFO, p.WARNING, p.ERROR, p.HUM_GRAD_14, p.HUM_GRAD_22, p.HUM_GRAD_30}) {
            const uint32_t allume = couleur_icone_sur_page(p, c);
            if (ecart(allume, eteint) < 50 || ecart(allume, absent) < 100) eteints++;
        }
    }
    expect(foncees == 4, "page foncée en clair : quatre thèmes");
    expect(avant > 40, "page foncée en clair : leurs couleurs ne s'y lisent pas telles quelles");
    expect(apres == 0, "page foncée en clair : toutes s'y lisent une fois éclaircies");
    expect(plantes == 0, "page foncée en clair : une plante sèche ne ressemble pas à une plante humide");
    expect(eteints == 0, "page foncée en clair : ni éteint ni hors ligne ne ressemblent à une couleur d'état");
}

int main() {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);  // Europe/Paris, comme le firmware
    tzset();
    tab5_time_source = fake_time;

    test_palette_claire();
    test_horloge_lisible();
    test_page_lisible();
    test_petits_textes_meteo();
    test_champ_suivant();
    test_decouper();
    test_nombres();
    test_entiers();
    test_dates();
    test_majuscules();
    test_glyphes();
    test_noms_longs();
    test_couleurs_lisibles();
    test_hhmm();
    test_modele_ha();
    test_pieces_pages();
    test_clim_ici();
    test_chronologie();
    test_niveau_batterie();
    test_barre_demarrage();
    test_sens_ecran();
    test_decoupe_carte();
    test_disposition();
    test_flux_mjpeg();
    test_ordre();
    test_un_appui();
    test_mesure();
    test_creneau();
    test_plages_charge();
    test_camera_mouvement();
    test_boite_grille();
    test_camera_gain_borne();
    test_camera_reduction();

    std::printf("=== %s (%d OK, %d FAIL) ===\n", g_fail ? "FAILED" : "ALL PASSED", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
