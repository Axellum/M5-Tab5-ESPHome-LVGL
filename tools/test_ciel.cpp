// Test hôte du ciel peint (Tab5/socle/tab5_ciel.*, style « Ciel dessiné », ADR-0091).
//   g++ -std=c++17 -I Tab5/socle -o test_ciel tools/test_ciel.cpp Tab5/socle/tab5_ciel.cpp
//       Tab5/socle/tab5_core.cpp Tab5/socle/tab5_i18n.cpp
// Joué par la CI sous ASan et UBSan : le peintre écrit dans un tampon brut.
#include "tab5_ciel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// Globaux que le firmware définit dans tab5_custom.cpp (tab5_core.cpp s'en sert).
DayForecastData cal_jours_data[15];
HourForecastData cal_heures_data[15];
int32_t cal_jours_anchor_day = -1;

static int g_echecs = 0;
static void expect(bool ok, const char* quoi) {
    printf("%s  %s\n", ok ? "ok  " : "FAIL", quoi);
    if (!ok) g_echecs++;
}

static constexpr int kL = 300, kH = 130, kHorizon = 110;

static CielGeometrie geometrie() {
    CielGeometrie g;
    g.largeur = kL;
    g.hauteur = kH;
    g.horizon = kHorizon;
    const int centre[3] = {10, 20, 32}, epais[3] = {8, 10, 14};
    for (int e = 0; e < 3; e++) {
        g.centre[e] = centre[e];
        g.epaisseur[e] = epais[e];
    }
    g.soleil_h = 40;
    g.pluie_h = 24;
    g.gouttes_y = 44;
    g.gouttes_h = 8;
    return g;
}

static void journee(HourForecastData h[15], int depart, const char* condition) {
    for (int i = 0; i < 15; i++) {
        h[i] = HourForecastData{};
        char t[8];
        snprintf(t, sizeof(t), "%02d:00", (depart + i) % 24);
        h[i].heure_texte = t;
        h[i].condition = condition;
        h[i].temp = 15.0f;
        h[i].pluvio = 0.0f;
    }
}

static SoleilJour soleil(int lever, int coucher, float midi) {
    SoleilJour s;
    s.cycle = SoleilJour::Cycle::NORMAL;
    s.lever = lever;
    s.coucher = coucher;
    s.midi = midi;
    return s;
}

static std::vector<uint16_t> peindre(const CielScene& s, int tranche = kL) {
    std::vector<uint16_t> px(static_cast<size_t>(kL * kH), 0x1234);
    const CielCourbe c;
    static CielColonne travail;
    for (int x = 0; x < kL; x += tranche) ciel_peindre(s, geometrie(), c, travail, px.data(), kL, x, x + tranche < kL ? x + tranche : kL);
    return px;
}

// Clarté moyenne (0 à 63, le vert) d'une heure, dans une bande de lignes.
static float clarte(const std::vector<uint16_t>& px, int heure, int y0, int y1) {
    float somme = 0.0f;
    int n = 0;
    for (int y = y0; y < y1; y++)
        for (int x = heure * kL / 15; x < (heure + 1) * kL / 15; x++, n++)
            somme += static_cast<float>((px[static_cast<size_t>(y * kL + x)] >> 5) & 63);
    return somme / static_cast<float>(n);
}

int main() {
    HourForecastData h[15];
    CielScene s;

    // Rien à peindre.
    journee(h, 7, "sunny");
    expect(!ciel_composer(h, 0, SoleilJour{}, s) && s.n == 0, "aucune heure : rien");
    h[0].heure_texte = "";
    expect(!ciel_composer(h, 15, SoleilJour{}, s) && s.n == 0, "première heure illisible : rien");
    const std::vector<uint16_t> vierge = peindre(s);
    bool intact = true;
    for (uint16_t p : vierge) intact = intact && p == 0x1234;
    expect(intact, "scène vide : le tampon n'est pas touché");

    // Le soleil.
    const SoleilJour ete = soleil(6 * 60, 22 * 60, 69.0f);
    expect(ciel_soleil(ete, 14 * 60) > 0.9f && ciel_soleil(ete, 5 * 60) == 0.0f && ciel_soleil(ete, 23 * 60) == 0.0f,
           "soleil : haut au milieu du jour, couché la nuit");
    expect(ciel_jour(ete, 14 * 60) == 1.0f && ciel_jour(ete, 2 * 60) == 0.0f, "jour et nuit");
    expect(std::fabs(ciel_jour(ete, 6 * 60) - 0.5f) < 0.1f, "au lever, entre les deux");
    expect(std::isnan(ciel_jour(SoleilJour{}, 600.0f)), "sans lever ni coucher : inconnu, jamais 0");
    expect(ciel_clair_wm2(ete, 14 * 60) > 700.0f && std::isnan(ciel_clair_wm2(soleil(360, 1320, NAN), 840.0f)),
           "lumière d'un ciel clair : inconnue sans la hauteur du soleil");
    SoleilJour polaire;
    polaire.cycle = SoleilJour::Cycle::NUIT;
    expect(ciel_jour(polaire, 720.0f) == 0.0f, "nuit polaire à midi");
    polaire.cycle = SoleilJour::Cycle::JOUR;
    expect(ciel_jour(polaire, 0.0f) == 1.0f, "soleil de minuit");

    // Lever et coucher, y compris une fenêtre qui passe minuit.
    journee(h, 12, "sunny");
    expect(ciel_composer(h, 15, ete, s) && s.n == 15, "quinze heures composées");
    std::vector<uint16_t> px = peindre(s);
    expect(clarte(px, 1, 40, 100) > clarte(px, 13, 40, 100) + 10.0f, "13 h claire, 1 h du matin sombre");

    // Sans lever ni coucher : la nuit vient des conditions de HA.
    journee(h, 7, "sunny");
    h[14].condition = "clear-night";
    ciel_composer(h, 15, SoleilJour{}, s);
    px = peindre(s);
    expect(clarte(px, 5, 40, 100) > clarte(px, 14, 40, 100) + 10.0f, "sans soleil : clear-night est sombre");

    // Nuages : par étage, puis total seul, puis la condition.
    journee(h, 7, "cloudy");
    for (auto& x : h) x.nuages = 80.0f;
    h[3].nuages_bas = 90.0f;
    h[3].nuages_moyens = 20.0f;
    h[5].nuages_hauts = 10.0f;
    ciel_composer(h, 15, ete, s);
    expect(s.nappe[2][3] > 0.85f, "étages connus : la nappe basse");
    expect(s.nappe[1][5] > 0.75f && s.nappe[0][5] == 0.0f, "hauts seuls : la couverture totale, pas un ciel dégagé");
    journee(h, 7, "cloudy");
    for (auto& x : h) x.nuages = 80.0f;
    ciel_composer(h, 15, ete, s);
    expect(s.nappe[1][3] > 0.75f && s.nappe[0][3] == 0.0f && s.nappe[2][3] == 0.0f, "total seul : une nappe, au milieu");
    journee(h, 7, "sunny");
    h[4].condition = "pouring";
    h[4].pluvio = 5.0f;
    ciel_composer(h, 15, ete, s);
    expect(s.nappe[1][4] > 0.5f && s.nappe[1][10] < 0.2f, "sans nuages connus : la condition");
    expect(s.pluie[4] == 5.0f && !s.neige[4], "pluie gardée");
    px = peindre(s);
    std::vector<uint16_t> sec;
    h[4].pluvio = 0.0f;
    ciel_composer(h, 15, ete, s);
    sec = peindre(s);
    expect(px != sec, "la pluie se voit");

    // Étages connus pour une partie des heures : les autres gardent leur couverture totale.
    journee(h, 7, "cloudy");
    for (int i = 0; i < 15; i++) {
        h[i].nuages = 80.0f;
        if (i < 6) h[i].nuages_bas = 70.0f, h[i].nuages_moyens = 0.0f;
    }
    ciel_composer(h, 15, ete, s);
    expect(s.nappe[2][2] > 0.65f && s.nappe[1][2] == 0.0f && s.nappe[1][10] > 0.75f, "étages d'une partie des heures : heure par heure");

    // Un créneau toutes les 3 h : l'heure peinte est celle du créneau, pas son rang.
    journee(h, 7, "sunny");
    for (int i = 0; i < 15; i++) {
        char t[8];
        snprintf(t, sizeof(t), "%02d:00", (7 + 3 * i) % 24);
        h[i].heure_texte = t;
    }
    ciel_composer(h, 15, ete, s);
    expect(s.debut[1] == 600 && s.debut[6] == 25 * 60 && s.debut[15] == (7 + 45) * 60, "pas de 3 h : débuts lus, minuit passé");
    px = peindre(s);
    expect(clarte(px, 2, 40, 100) > clarte(px, 6, 40, 100) + 10.0f && clarte(px, 9, 40, 100) > clarte(px, 6, 40, 100) + 10.0f,
           "pas de 3 h : 13 h claire, 1 h sombre, 10 h le lendemain claire");
    h[4].heure_texte = "?";
    ciel_composer(h, 15, ete, s);
    expect(s.debut[4] == s.debut[3] + 60 && s.debut[5] % 1440 == 22 * 60, "heure illisible au milieu : une heure, puis on se recale");

    // Lumière sans lever ni coucher : une aire, et la nuit où elle est nulle.
    journee(h, 7, "cloudy");
    for (int i = 0; i < 15; i++) h[i].lumiere = i < 10 ? 500.0f : 0.0f;
    ciel_composer(h, 15, SoleilJour{}, s);
    expect(std::fabs(s.lumiere[3] - 0.5f) < 0.01f && s.lumiere[12] == 0.0f, "lumière sans soleil connu : part de la référence");
    px = peindre(s);
    expect(clarte(px, 3, 40, 80) > clarte(px, 13, 40, 80) + 10.0f, "lumière nulle : nuit, même sous « cloudy »");
    journee(h, 7, "sunny");
    ciel_composer(h, 15, ete, s);

    // Ni soleil ni lumière : 2 h du matin sous « cloudy » reste la nuit.
    journee(h, 17, "cloudy");
    ciel_composer(h, 15, SoleilJour{}, s);
    expect(s.jour[0] == 1.0f && s.jour[9] == 0.0f && s.jour[14] == 1.0f, "sans rien : la nuit vient de l'heure");
    journee(h, 7, "sunny");
    ciel_composer(h, 15, ete, s);

    // Lumière inconnue : pas d'aire dorée.
    expect(std::isnan(s.lumiere[5]), "lumière absente : inconnue, jamais 0");

    // Bande du vent : unie, sa couleur suit la force ; vent inconnu : la couleur du calme.
    journee(h, 7, "sunny");
    h[2].vent = 5.0f;
    h[3].vent = 45.0f;
    ciel_composer(h, 15, ete, s);
    px = peindre(s);
    const auto pixel = [&](int heure, int y) { return px[static_cast<size_t>(y * kL + heure * kL / 15 + 8)]; };
    expect(pixel(2, kHorizon) == pixel(2, kH - 1) && pixel(2, kH - 1) != pixel(3, kH - 1), "bande du vent selon la force");
    expect(ciel_couleur_vent(NAN) == kCielPalette.vent_inconnu && ciel_couleur_vent(0.0f) == kCielPalette.vent_calme,
           "vent inconnu : ni calme ni alerte");

    // Le même ciel, quel que soit le découpage en tranches.
    journee(h, 17, "lightning-rainy");
    for (int i = 0; i < 15; i++) {
        h[i].pluvio = static_cast<float>(i % 4);
        h[i].nuages = h[i].nuages_bas = static_cast<float>(i * 7);
        h[i].nuages_moyens = h[i].nuages_hauts = 60.0f;
        h[i].lumiere = 200.0f;
    }
    h[6].condition = "snowy";
    h[7].condition = "fog";
    ciel_composer(h, 15, ete, s);
    expect(s.neige[6] && !s.neige[5] && s.brume[7] > 0.0f && s.orage[0], "neige, brouillard, orage");
    const std::vector<uint16_t> entier = peindre(s);
    expect(entier == peindre(s, 8) && entier == peindre(s, 1) && entier == peindre(s, 37), "même image par tranches");

    expect(ciel_couleur_temperature(14.0f) == 0xFFFFFF && ciel_couleur_temperature(-40.0f) == kCielPalette.degres[0] &&
               ciel_couleur_temperature(60.0f) == kCielPalette.degres[4] && ciel_couleur_temperature(NAN) == kCielPalette.texte,
           "couleurs des températures, bornées");

    // Données aberrantes et fenêtres courtes : les sanitizers veillent.
    for (int n = 1; n <= 15; n++) {
        ciel_composer(h, n, soleil(0, 1439, 90.0f), s);
        peindre(s);
    }
    for (auto& x : h) {
        x.pluvio = 1000.0f;
        x.temp = -100.0f;
        x.nuages_bas = 100.0f;
        x.vent = 500.0f;
    }
    ciel_composer(h, 15, soleil(1430, 5, 0.5f), s);
    peindre(s);
    expect(true, "bornes : pas de débordement");

    // ─── Les jours, par tranche de 3 h ───
    {
        DayForecastData j[kCielJours + 1];
        for (DayForecastData& d : j) d.condition = "sunny";
        const SoleilJour ete = soleil(360, 1260, 60.0f);
        CielScene s;
        expect(!ciel_composer_jours(j, 0, ete, s) && s.n == 0, "aucun jour : rien");
        expect(ciel_composer_jours(j, kCielJours + 1, ete, s) && s.n == kCielCreneaux, "quatorze jours au plus");
        expect(s.debut[8] == 1440 && s.debut[s.n] == kCielJours * 1440, "huit tranches par jour");
        float mm[8];
        // Total connu, heures inconnues : étalé, aucune heure inventée.
        j[0].condition = "rainy";
        j[0].pluie = 16.0f;
        jour_pluie_tranches(j[0], mm);
        bool plat = true;
        for (float v : mm) plat &= std::fabs(v - 2.0f) < 1e-4f;
        expect(plat, "pluie sans heure : étalée sur la journée");
        // Ni total ni heures : la même pluie partout, pas une tranche sur deux.
        j[0].pluie = NAN;
        jour_pluie_tranches(j[0], mm);
        plat = mm[0] > 0.0f;
        for (float v : mm) plat &= v == mm[0];
        expect(plat, "pluie annoncée sans quantité : étalée");
        // Heures connues : le total, à la bonne place.
        for (int b = 0; b < 8; b++) j[0].averses[b] = b == 6 ? 3 : 0;
        j[0].pluie = 5.0f;
        j[0].condition = "lightning-rainy";
        jour_pluie_tranches(j[0], mm);
        expect(std::fabs(mm[6] - 5.0f) < 1e-4f && mm[5] == 0.0f, "pluie à son heure, total gardé");
        ciel_composer_jours(j, 2, ete, s);
        int eclairs = 0;
        for (int k = 0; k < s.n; k++) eclairs += s.orage[k];
        expect(eclairs == 1 && s.orage[6], "un seul éclair, à la tranche la plus arrosée");
        for (int e = 0; e < 3; e++)
            for (int b = 0; b < 8; b++) j[1].nuages[e][b] = 9;
        ciel_composer_jours(j, 2, ete, s);
        expect(s.nappe[2][8] == 1.0f, "nuages par étage du deuxième jour");
        // Même image, quel que soit le découpage en tranches de colonnes, orage et pluie compris.
        CielGeometrie g = geometrie();
        g.unite = 16.0f / 12.0f * 5.0f;
        const auto image = [&](int tranche) {
            std::vector<uint16_t> px(static_cast<size_t>(kL * kH), 0x1234);
            const CielCourbe c;
            static CielColonne travail;
            for (int x = 0; x < kL; x += tranche) ciel_peindre(s, g, c, travail, px.data(), kL, x, std::min(x + tranche, kL));
            return px;
        };
        expect(image(kL) == image(2), "jours : même image par tranches de deux colonnes");
        for (const char* c : {"snowy", "fog", "pouring", "cloudy", ""}) {
            for (DayForecastData& d : j) d = DayForecastData{}, d.condition = c;
            ciel_composer_jours(j, kCielJours, SoleilJour{}, s);
            image(kL);  // ASan et UBSan
        }
        expect(s.jour[0] == 0.0f && s.jour[4] == 1.0f, "sans soleil connu : la nuit vient de l'heure");
    }

    printf(g_echecs == 0 ? "\nCiel : tout est bon.\n" : "\nCiel : %d échec(s).\n", g_echecs);
    return g_echecs == 0 ? 0 : 1;
}
