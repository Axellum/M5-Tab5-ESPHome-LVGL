/**
 * [AI-CONTEXT]
 * @file tab5_ciel.cpp
 * @role Implémentation de tab5_ciel.h : composition du ciel et peinture d'une colonne. Logique
 *       pure, compilée à l'identique dans le firmware et dans tools/test_ciel.cpp.
 * @ai_instruction L'ordre de ciel_peindre() est celui où l'on empile (fond, étoiles, lueur,
 *       lumière, arc, eau, nappes, gouttes, éclair, courbe) : le changer change l'image.
 */
#include "tab5_ciel.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kAube = 42.0f;            // demi-durée de l'aube et du crépuscule, minutes
constexpr float kNappeMin = 0.05f;        // en dessous : pas de nappe
constexpr float kNappeOpa[3] = {0.42f, 0.60f, 0.88f};
constexpr float kNappePhase[3] = {0.0f, 2.1f, 4.3f};

struct Rvb {
    float r, v, b;
};
constexpr Rvb rvb(uint32_t c) {
    return {static_cast<float>((c >> 16) & 0xFF), static_cast<float>((c >> 8) & 0xFF), static_cast<float>(c & 0xFF)};
}
Rvb entre(const Rvb& a, const Rvb& b, float t) {
    return {a.r + (b.r - a.r) * t, a.v + (b.v - a.v) * t, a.b + (b.b - a.b) * t};
}
float borne(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float modulo_jour(float m) {
    m = std::fmod(m, 1440.0f);
    return m < 0.0f ? m + 1440.0f : m;
}

// La colonne en cours, et de quoi poser une couleur dessus.
struct Colonne {
    float* const r;
    float* const v;
    float* const b;
    explicit Colonne(CielColonne& c) : r(c.r), v(c.v), b(c.b) {}
    void poser(int y, const Rvb& c, float a) const {
        r[y] += (c.r - r[y]) * a;
        v[y] += (c.v - v[y]) * a;
        b[y] += (c.b - b[y]) * a;
    }
};

// Le bruit des étoiles et des gouttes : même clé, même place.
uint32_t hachage(uint32_t k) {
    k ^= k >> 16;
    k *= 0x7FEB352DU;
    k ^= k >> 15;
    k *= 0x846CA68BU;
    k ^= k >> 16;
    return k;
}

// Entre les milieux de deux heures voisines, adouci : le bord d'une nappe n'a pas d'angle.
struct Entre {
    int i0, i1;
    float f;
    float de(const float* v) const { return v[i0] + (v[i1] - v[i0]) * f; }
};
Entre entre_heures(int n, float h) {
    const float u = h - 0.5f;
    if (u <= 0.0f) return {0, 0, 0.0f};
    const int i = static_cast<int>(u);
    if (i >= n - 1) return {n - 1, n - 1, 0.0f};
    const float f = u - static_cast<float>(i);
    return {i, i + 1, f * f * (3.0f - 2.0f * f)};
}
// Une valeur inconnue (NAN) d'un côté : l'heure connue tient sa moitié.
float entre_connues(const float* v, const Entre& e) {
    const bool a = std::isfinite(v[e.i0]), b = std::isfinite(v[e.i1]);
    if (a && b) return e.de(v);
    if (a && e.f < 0.5f) return v[e.i0];
    if (b && e.f >= 0.5f) return v[e.i1];
    return NAN;
}

// Trait d'une courbe de fonction : sa coupe verticale s'allonge avec la pente.
void trait(const Colonne& c, float y, float pente, float epaisseur, const Rvb& couleur, float opa, int bas) {
    const float demi = epaisseur * std::sqrt(1.0f + std::min(pente * pente, 200.0f)) * 0.5f;
    const int y1 = std::min(bas - 1, static_cast<int>(y + demi + 1.0f));
    for (int j = std::max(0, static_cast<int>(y - demi - 1.0f)); j <= y1; j++) {
        const float a = borne(demi + 0.5f - std::fabs(static_cast<float>(j) + 0.5f - y));
        if (a > 0.0f) c.poser(j, couleur, a * opa);
    }
}

// Distance d'un point à un segment.
float distance_segment(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay;
    const float t = borne(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy));
    const float ex = px - ax - t * dx, ey = py - ay - t * dy;
    return std::sqrt(ex * ex + ey * ey);
}

// L'éclair (l'icône de l'esquisse, boîte de 24) : dedans / dehors par parité.
constexpr float kEclair[][2] = {{13, 2}, {4, 14}, {11, 14}, {10, 22}, {20, 9}, {13, 9}};
constexpr int kEclairN = 6;
bool dans_eclair(float x, float y) {
    bool dedans = false;
    for (int i = 0, j = kEclairN - 1; i < kEclairN; j = i++) {
        const float yi = kEclair[i][1], yj = kEclair[j][1];
        if ((yi > y) != (yj > y) && x < (kEclair[j][0] - kEclair[i][0]) * (y - yi) / (yj - yi) + kEclair[i][0])
            dedans = !dedans;
    }
    return dedans;
}

int gouttes_nombre(float mm) { return mm < 0.05f ? 0 : (mm < 1.0f ? 4 : (mm < 4.0f ? 8 : 14)); }

// Le même semis sur un créneau étroit : la part entière, puis un créneau sur plusieurs pour le reste.
int gouttes_dans(float mm, float unite, int k) {
    const int nb = gouttes_nombre(mm);
    if (nb == 0 || unite <= 1.5f) return nb;
    const float pas = static_cast<float>(nb) / unite;
    return static_cast<int>(static_cast<float>(k + 1) * pas) - static_cast<int>(static_cast<float>(k) * pas);
}

bool contient(const std::string& s, const char* mot) { return s.find(mot) != std::string::npos; }

// Couverture que laisse deviner la condition de HA quand aucun nuage n'est connu.
float couverture_condition(const std::string& c) {
    if (contient(c, "partly")) return 0.45f;
    if (contient(c, "windy-variant")) return 0.6f;  // « vent et nuages »
    if (contient(c, "cloudy") || contient(c, "fog")) return 0.9f;
    if (contient(c, "rain") || contient(c, "pour") || contient(c, "snow") || contient(c, "hail") ||
        contient(c, "light") || contient(c, "thunder"))
        return 1.0f;
    return 0.0f;
}

// Jour (1) ou nuit (0) d'une heure sans lever ni coucher connus. Home Assistant n'a de variante de
// nuit que pour « beau » et « peu nuageux » : sous un ciel couvert, la lumière tranche, et sans
// elle l'heure de la montre (7 h à 19 h), au lieu de peindre 2 h du matin en plein jour.
float jour_sans_soleil(const HourForecastData& h, float milieu) {
    if (contient(h.condition, "night")) return 0.0f;
    if (std::isfinite(h.lumiere)) return h.lumiere > 0.0f ? 1.0f : 0.0f;
    if (contient(h.condition, "sunny") || contient(h.condition, "partly")) return 1.0f;
    const float m = modulo_jour(milieu);
    return m >= 420.0f && m < 1140.0f ? 1.0f : 0.0f;
}

// Sinus de la hauteur du soleil ; ≤ 0 couché. `midi` connu.
float sinus_soleil(const SoleilJour& s, float m) {
    const float duree = modulo_jour(static_cast<float>(s.coucher - s.lever));
    const float a = modulo_jour(m - static_cast<float>(s.lever)) - duree * 0.5f;
    const float c0 = std::cos(kPi * duree / 1440.0f);
    const float c = std::cos(2.0f * kPi * a / 1440.0f);
    return std::sin(s.midi * kPi / 180.0f) * (c - c0) / std::fmax(1.0f - c0, 0.001f);
}

}  // namespace

float ciel_soleil(const SoleilJour& s, float m) {
    if (s.cycle != SoleilJour::Cycle::NORMAL) return 0.0f;
    if (std::isfinite(s.midi)) {
        const float v = sinus_soleil(s, m);
        return v <= 0.0f ? 0.0f : std::asin(std::fmin(v, 1.0f)) * 180.0f / kPi / kCielSoleilRef;
    }
    const float duree = modulo_jour(static_cast<float>(s.coucher - s.lever));
    const float a = modulo_jour(m - static_cast<float>(s.lever));
    if (a >= duree || duree <= 0.0f) return 0.0f;
    const float x = a / duree;
    return 3.2f * x * (1.0f - x);  // parabole : l'image d'un soleil, sans sa hauteur vraie
}

float ciel_jour(const SoleilJour& s, float m) {
    if (s.cycle == SoleilJour::Cycle::JOUR) return 1.0f;
    if (s.cycle == SoleilJour::Cycle::NUIT) return 0.0f;
    if (s.cycle != SoleilJour::Cycle::NORMAL) return NAN;
    const float duree = modulo_jour(static_cast<float>(s.coucher - s.lever));
    const float a = modulo_jour(m - static_cast<float>(s.lever));
    const float d = a <= duree ? std::fmin(a, duree - a) : -std::fmin(a - duree, 1440.0f - a);
    return borne((d + kAube) / (2.0f * kAube));
}

float ciel_clair_wm2(const SoleilJour& s, float m) {
    if (s.cycle != SoleilJour::Cycle::NORMAL || !std::isfinite(s.midi)) return NAN;
    const float v = sinus_soleil(s, m);
    return v <= 0.0f ? 0.0f : 1098.0f * v * std::exp(-0.057f / v);  // Haurwitz, comme Méridien
}

namespace {
// Minute du milieu d'un créneau.
float milieu(const CielScene& s, int k) { return static_cast<float>(s.debut[k] + s.debut[k + 1]) * 0.5f; }
// Débuts des créneaux : le pas est lu entre deux heures voisines ; illisible ou nul, une heure.
// Le dernier dure autant que celui d'avant.
void debuts_lire(const HourForecastData* heures, int n, int debut, CielScene& s) {
    s.debut[0] = debut;
    int pas = 60;
    for (int k = 1; k < n; k++) {
        const int m = hhmm_minutes(heures[k].heure_texte);
        pas = m >= 0 ? (m - s.debut[k - 1] % 1440 + 1440) % 1440 : 60;
        if (pas == 0) pas = 60;
        s.debut[k] = s.debut[k - 1] + pas;
    }
    s.debut[n] = s.debut[n - 1] + pas;
}
uint32_t hexa(const Rvb& c) {
    return (static_cast<uint32_t>(c.r) << 16) | (static_cast<uint32_t>(c.v) << 8) | static_cast<uint32_t>(c.b);
}
}  // namespace

uint32_t ciel_couleur_vent(float kmh) {
    if (!std::isfinite(kmh)) return kCielPalette.vent_inconnu;
    if (kmh < 20.0f) return kCielPalette.vent_calme;
    return kmh < 30.0f ? kCielPalette.vent_frais : kCielPalette.vent_fort;
}

uint32_t ciel_couleur_temperature(float t) {
    static constexpr float kDegres[5] = {-12.0f, 0.0f, 14.0f, 24.0f, 35.0f};
    if (!std::isfinite(t)) return kCielPalette.texte;
    if (t <= kDegres[0]) return kCielPalette.degres[0];
    for (int i = 1; i < 5; i++) {
        if (t > kDegres[i]) continue;
        return hexa(entre(rvb(kCielPalette.degres[i - 1]), rvb(kCielPalette.degres[i]),
                          (t - kDegres[i - 1]) / (kDegres[i] - kDegres[i - 1])));
    }
    return kCielPalette.degres[4];
}

uint32_t ciel_couleur_heure(const CielScene& s, int k) {
    const float j = ciel_jour(s.soleil, milieu(s, k));
    const float t = borne(s.part[k] * 1.15f) * (std::isfinite(j) ? j : s.jour[k]);
    return hexa(entre(rvb(kCielPalette.heure_nuit), rvb(kCielPalette.heure_soleil), t));
}

namespace {
const CielScene kCielVide{};  // 4 Ko : jamais sur la pile de la boucle

// Tout ce qu'un créneau montre, sauf le jour et la nuit. Le début et la fin sont posés avant.
void creneau_lire(const HourForecastData& h, CielScene& s, int k) {
    const float m = milieu(s, k);
    // Des hauts seuls ne disent pas si le ciel est couvert : la couverture totale, si elle est là.
    const bool etages = (std::isfinite(h.nuages_moyens) && std::isfinite(h.nuages_bas)) ||
                        (!std::isfinite(h.nuages) && (std::isfinite(h.nuages_hauts) || std::isfinite(h.nuages_moyens) ||
                                                      std::isfinite(h.nuages_bas)));
    float couverture = 0.0f;  // ce qui cache le soleil : les moyens et les bas, à peine les hauts
    if (etages) {
        const float v[3] = {h.nuages_hauts, h.nuages_moyens, h.nuages_bas};
        for (int e = 0; e < 3; e++) s.nappe[e][k] = std::isfinite(v[e]) ? v[e] / 100.0f : 0.0f;
        couverture = std::max(s.nappe[1][k], s.nappe[2][k]);
    } else {
        couverture = std::isfinite(h.nuages) ? h.nuages / 100.0f : couverture_condition(h.condition);
        s.nappe[1][k] = couverture;
    }
    s.lumiere[k] = NAN;
    const float clair = ciel_clair_wm2(s.soleil, m);
    if (std::isfinite(h.lumiere) && std::isfinite(clair)) {
        s.lumiere[k] = clair >= 20.0f ? borne(h.lumiere / clair) : 0.0f;
    } else if (std::isfinite(h.lumiere) && s.soleil.cycle == SoleilJour::Cycle::INCONNU) {
        s.lumiere[k] = borne(h.lumiere / kCielLumiereRef);
    }
    // Au ras de l'horizon, le rapport de deux petits nombres ne dit rien : les nuages.
    // Sans soleil connu, `clair` est inconnu : les nuages aussi.
    s.part[k] = std::isfinite(s.lumiere[k]) && clair >= 60.0f ? s.lumiere[k] : 1.0f - 0.85f * couverture;
    s.pluie[k] = std::isfinite(h.pluvio) && h.pluvio >= 0.05f ? h.pluvio : 0.0f;
    s.pluie_max = std::fmax(s.pluie_max, s.pluie[k]);
    s.vent[k] = ciel_couleur_vent(h.vent);
    s.neige[k] = contient(h.condition, "snow");
    s.orage[k] = contient(h.condition, "lightning") || contient(h.condition, "thunder");
    s.brume[k] = contient(h.condition, "fog") ? 1.0f : 0.0f;
}
}  // namespace

bool ciel_composer(const HourForecastData* heures, int n, const SoleilJour& soleil, CielScene& s) {
    s = kCielVide;
    n = std::min(n, kCielHeures);
    if (n <= 0) return false;
    const int debut = hhmm_minutes(heures[0].heure_texte);
    if (debut < 0) return false;
    s.n = n;
    debuts_lire(heures, n, debut, s);
    s.soleil = soleil;
    for (int k = 0; k < n; k++) {
        creneau_lire(heures[k], s, k);
        s.jour[k] = jour_sans_soleil(heures[k], milieu(s, k));
    }
    return true;
}

bool ciel_composer_jours(const DayForecastData* jours, int n, const SoleilJour& soleil, CielScene& s) {
    constexpr int kT = DayForecastData::kTranches;
    s = kCielVide;
    n = std::min(n, kCielJours);
    if (n <= 0) return false;
    s.n = n * kT;
    s.soleil = soleil;
    for (int k = 0; k <= s.n; k++) s.debut[k] = k * 1440 / kT;
    HourForecastData h;
    for (int j = 0; j < n; j++) {
        const DayForecastData& d = jours[j];
        int force[kT];
        float mm[kT];
        jour_forces_pluie(d, force);
        jour_pluie_tranches(d, mm);
        h.condition = d.est_passe ? "" : d.condition;
        h.vent = d.vent;
        const bool orage = contient(h.condition, "lightning") || contient(h.condition, "thunder");
        const int fort = jour_tranche_forte(force);
        for (int b = 0; b < kT; b++) {
            const int k = j * kT + b;
            const auto pct = [&](int e) { return d.nuages[e][b] < 0 ? NAN : static_cast<float>(d.nuages[e][b]) * 100.0f / 9.0f; };
            h.nuages_hauts = pct(0);
            h.nuages_moyens = pct(1);
            h.nuages_bas = pct(2);
            h.pluvio = mm[b] * static_cast<float>(kT) / 24.0f;
            creneau_lire(h, s, k);
            s.orage[k] = orage && b == fort;
            const float m = modulo_jour(milieu(s, k));
            s.jour[k] = m >= 420.0f && m < 1140.0f ? 1.0f : 0.0f;
        }
    }
    return true;
}

void jour_forces_pluie(const DayForecastData& d, int (&force)[DayForecastData::kTranches]) {
    bool connue = false;
    for (int b = 0; b < DayForecastData::kTranches; b++) {
        connue |= d.averses[b] >= 0;
        force[b] = std::max<int>(d.averses[b], 0);
    }
    if (connue) return;
    const std::string& c = d.condition;
    int signe = c == "rainy" || c == "lightning-rainy" || c == "hail" || c.rfind("snowy", 0) == 0 ? 1 : 0;
    if (c == "pouring") signe = 2;
    for (int b = 1; b < DayForecastData::kTranches; b += 2) force[b] = signe;
}

void jour_pluie_tranches(const DayForecastData& d, float (&mm)[DayForecastData::kTranches]) {
    // Le milieu de chaque force (seuils 0,1, 1, 3 et 6 mm en 3 h).
    constexpr float kMilieu[5] = {0.0f, 0.5f, 2.0f, 4.5f, 8.0f};
    int force[DayForecastData::kTranches];
    jour_forces_pluie(d, force);
    bool connue = false;
    for (int8_t v : d.averses) connue |= v >= 0;
    const bool total = std::isfinite(d.pluie);
    // Il pleut, on ne sait pas quand : toute la journée pareil, aucune heure inventée.
    const int signe = *std::max_element(force, force + DayForecastData::kTranches);
    float somme = 0.0f;
    for (int b = 0; b < DayForecastData::kTranches; b++) {
        mm[b] = connue ? kMilieu[std::min(force[b], 4)] : (total ? 1.0f : kMilieu[std::min(signe, 4)]);
        somme += mm[b];
    }
    if (!total || somme <= 0.0f) return;
    for (float& v : mm) v *= d.pluie / somme;
}

int jour_tranche_forte(const int (&force)[DayForecastData::kTranches]) {
    constexpr int kApresMidi = 4;  // 12 h à 15 h
    int fort = kApresMidi;
    for (int b = 0; b < DayForecastData::kTranches; b++)
        if (force[b] > force[fort] || (force[b] == force[fort] && std::abs(b - kApresMidi) < std::abs(fort - kApresMidi)))
            fort = b;
    return fort;
}

void ciel_peindre(const CielScene& s, const CielGeometrie& g, const CielCourbe& courbe, CielColonne& travail,
                  uint16_t* px, int pas, int x0, int x1) {
    if (s.n <= 0 || px == nullptr || g.largeur <= 0 || g.horizon <= 0 || g.horizon > kCielHauteurMax) return;
    static constexpr uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const CielPalette& p = kCielPalette;
    const int H = g.horizon;
    const float Hf = static_cast<float>(H);
    const float par_px = static_cast<float>(s.n) / static_cast<float>(g.largeur);  // heures par pixel
    const float px_h = 1.0f / par_px;                                              // pixels par heure
    const bool cycle = s.soleil.cycle == SoleilJour::Cycle::NORMAL;
    const bool sans_soleil = s.soleil.cycle == SoleilJour::Cycle::INCONNU;
    const auto minute = [&](float x) {
        const float u = std::fmax(x * par_px, 0.0f);
        const int i = std::min(static_cast<int>(u), s.n - 1);
        return static_cast<float>(s.debut[i]) + (u - static_cast<float>(i)) * static_cast<float>(s.debut[i + 1] - s.debut[i]);
    };
    const auto arc = [&](float x) { return ciel_soleil(s.soleil, minute(x)) * static_cast<float>(g.soleil_h); };
    const auto lumiere = [&](float x) {
        const float v = entre_connues(s.lumiere, entre_heures(s.n, x * par_px));
        if (!std::isfinite(v)) return 0.0f;
        return v * (sans_soleil ? static_cast<float>(g.soleil_h) : arc(x));
    };
    const auto eau = [&](float x) {
        return entre_heures(s.n, x * par_px).de(s.pluie) / s.pluie_max * static_cast<float>(g.pluie_h);
    };
    const bool etroit = g.unite > 1.5f;
    const int voisins = etroit ? static_cast<int>(std::ceil(20.0f * g.echelle / px_h)) : 0;  // un dessin plus large que son créneau
    const Colonne c(travail);
    for (int x = std::max(0, x0); x < std::min(x1, g.largeur); x++) {
        const float xf = static_cast<float>(x) + 0.5f;
        const float h = xf * par_px;
        const float m = minute(xf);
        const Entre e = entre_heures(s.n, h);
        const int k = std::min(static_cast<int>(h), s.n - 1);

        // 1. Le fond : nuit, jour gris ou bleu selon le soleil qui passe, puis deux voiles.
        float jour = ciel_jour(s.soleil, m);
        if (!std::isfinite(jour)) jour = e.de(s.jour);
        const Rvb fond = entre(rvb(p.nuit), entre(rvb(p.jour_gris), rvb(p.jour_bleu), borne(e.de(s.part))), jour);
        for (int y = 0; y < H; y++) {
            const float f = (static_cast<float>(y) + 0.5f) / Hf;
            c.r[y] = fond.r;
            c.v[y] = fond.v;
            c.b[y] = fond.b;
            if (f < 0.55f) c.poser(y, rvb(p.ombre), 0.45f * (0.55f - f) / 0.55f);
            else c.poser(y, rvb(p.voile), 0.16f * (f - 0.55f) / 0.45f * jour);
        }

        // 2. Les étoiles de la nuit, voilées par les nuages : quatre par heure, toujours les mêmes.
        const float couvert = std::max(e.de(s.nappe[1]), e.de(s.nappe[2]));
        if (jour < 0.05f && couvert < 0.9f) {
            for (int i = std::max(0, k - 1); i <= std::min(s.n - 1, k + 1); i++) {
                // Sur les jours, une par créneau, et chaque nuit a les siennes.
                const uint32_t nuit = etroit ? static_cast<uint32_t>(s.debut[i] / 1440) * 1021U : 0U;
                const uint32_t heure = static_cast<uint32_t>(s.debut[i] / 60 % 24);
                for (uint32_t q = 0; q < (etroit ? 1U : 4U); q++) {
                    const uint32_t z = hachage((heure + nuit) * 16U + q + 1U);
                    const float sx = (static_cast<float>(i) + static_cast<float>(z & 255U) / 255.0f) * px_h;
                    const float rayon = (0.9f + static_cast<float>((z >> 8) & 255U) / 255.0f) * g.echelle;
                    const float dx = std::fabs(sx - xf);
                    if (dx > rayon + 0.5f) continue;
                    const float sy = 6.0f + static_cast<float>((z >> 16) & 255U) / 255.0f * Hf * 0.8f;
                    for (int y = std::max(0, static_cast<int>(sy) - 3); y <= std::min(H - 1, static_cast<int>(sy) + 3); y++) {
                        const float dy = static_cast<float>(y) + 0.5f - sy;
                        const float a = borne(rayon + 0.5f - std::sqrt(dx * dx + dy * dy));
                        if (a > 0.0f) c.poser(y, rvb(p.etoile), a * 0.8f * (1.0f - couvert));
                    }
                }
            }
        }

        // 3. La lueur de l'aube et du crépuscule, posée sur l'horizon.
        if (cycle) {
            for (const int ev : {s.soleil.lever, s.soleil.coucher}) {
                float d = modulo_jour(m - static_cast<float>(ev));
                if (d > 720.0f) d -= 1440.0f;
                const float u = std::fabs(d) / 150.0f;
                if (u >= 1.0f) continue;
                const float ry = Hf * 0.62f;
                const float force = 0.55f * (1.0f - 0.8f * couvert);
                for (int y = H - static_cast<int>(ry); y < H; y++) {
                    const float v = (Hf - static_cast<float>(y) - 0.5f) / ry;
                    const float rho = std::sqrt(u * u + v * v);
                    if (rho < 1.0f) c.poser(y, rvb(p.lueur), (1.0f - rho) * force);
                }
            }
        }

        // 4. La lumière prévue, une aire dorée sous l'arc du soleil (pleine au grand soleil),
        //    puis l'arc lui-même, en pointillé.
        const float y_lum = Hf - lumiere(xf);
        if (y_lum < Hf - 0.5f) {
            for (int y = std::max(0, static_cast<int>(y_lum)); y < H; y++) {
                const float a = borne(static_cast<float>(y + 1) - y_lum);
                const float bas = (static_cast<float>(y) - Hf + static_cast<float>(g.soleil_h)) / static_cast<float>(g.soleil_h);
                c.poser(y, rvb(p.soleil), a * (0.62f - 0.24f * borne(bas)));
            }
        }
        const float haut = arc(xf);
        const float periode = 12.0f * g.echelle;
        if (haut > 1.0f && std::fmod(xf, periode) < periode * 0.5f)
            trait(c, Hf - haut, arc(xf + 0.5f) - arc(xf - 0.5f), 2.4f * g.echelle, rvb(p.soleil), 0.9f, H);

        // 5. L'eau tombée, au pied du ciel, bordée d'un trait clair.
        const float he = eau(xf);
        if (he > 0.4f) {
            for (int y = std::max(0, static_cast<int>(Hf - he)); y < H; y++) {
                const float a = borne(static_cast<float>(y + 1) - Hf + he);
                const float t = (static_cast<float>(y) - Hf + he) / he;
                c.poser(y, entre(rvb(p.pluie_haut), rvb(p.pluie_bas), borne(t)), a * 0.85f);
            }
            trait(c, Hf - he, eau(xf + 0.5f) - eau(xf - 0.5f), 2.0f * g.echelle, rvb(p.pluie_trait), 0.95f, H);
        }

        // 6. Les trois nappes de nuages : l'épaisseur est la couverture ; les bords ondulent
        //    avec l'heure du jour, la même forme quand la fenêtre glisse.
        //    (Compté en créneaux : au pas de 3 h, l'onde garde sa largeur à l'écran.)
        const float t = static_cast<float>(s.debut[0]) / 60.0f + h / g.unite;
        for (int q = 0; q < 3; q++) {
            const float v = e.de(s.nappe[q]);
            if (v <= kNappeMin) continue;
            const float demi = (v - kNappeMin * 0.5f) * static_cast<float>(g.epaisseur[q]) * 0.5f;
            const float ph = kNappePhase[q];
            const float haut_n = static_cast<float>(g.centre[q]) -
                                 demi * (1.0f + 0.28f * std::sin(t * 5.3f + ph) + 0.16f * std::sin(t * 11.7f + ph));
            const float bas_n = static_cast<float>(g.centre[q]) +
                                demi * (1.0f + 0.22f * std::sin(t * 4.1f + ph + 1.0f) + 0.14f * std::sin(t * 13.1f + ph));
            for (int y = std::max(0, static_cast<int>(haut_n)); y <= std::min(H - 1, static_cast<int>(bas_n)); y++) {
                const float yf = static_cast<float>(y);
                const float a = borne(std::fmin(bas_n, yf + 1.0f) - std::fmax(haut_n, yf));
                const Rvb clair = entre(rvb(p.nuage_haut), rvb(p.nuage_bas), borne((yf - haut_n) / (bas_n - haut_n)));
                c.poser(y, entre(rvb(p.nuage_nuit), clair, 0.12f + 0.88f * jour), a * kNappeOpa[q]);
            }
        }

        // 7. Le brouillard : un voile qui s'épaissit vers le sol.
        const float brume = e.de(s.brume);
        if (brume > 0.01f) {
            const Rvb teinte = entre(rvb(p.nuage_nuit), rvb(p.brume), 0.2f + 0.8f * jour);
            for (int y = H / 4; y < H; y++)
                c.poser(y, teinte, 0.75f * brume * (static_cast<float>(y - H / 4) / (Hf * 0.75f)));
        }

        // 8. Les gouttes (ou les flocons) sous le nuage bas, dans leur heure.
        for (int i = std::max(0, k - voisins); i <= std::min(s.n - 1, k + voisins); i++) {
            const float x_heure = static_cast<float>(i) * px_h;
            const int nb = gouttes_dans(s.pluie[i], g.unite, i);
            for (int q = 0; q < nb; q++) {
                const float marge = etroit ? 0.0f : 7.0f * g.echelle;
                const float gx = x_heure + marge + (px_h - 2.0f * marge) * (static_cast<float>(q) + 0.5f) / static_cast<float>(nb);
                const float gy = static_cast<float>(g.gouttes_y) +
                                 static_cast<float>((q * 7 + i * 3) % 5) / 4.0f * static_cast<float>(g.gouttes_h);
                if (std::fabs(gx - xf) > 6.0f * g.echelle) continue;
                const float long_g = 9.0f * g.echelle;
                for (int y = std::max(0, static_cast<int>(gy) - 4); y <= std::min(H - 1, static_cast<int>(gy + long_g) + 3); y++) {
                    const float yf = static_cast<float>(y) + 0.5f;
                    const float d = s.neige[i] ? std::sqrt((xf - gx) * (xf - gx) + (yf - gy) * (yf - gy)) - 1.2f * g.echelle
                                               : distance_segment(xf, yf, gx, gy, gx - 3.0f * g.echelle, gy + long_g);
                    const float a = borne(1.4f * g.echelle + 0.5f - d);
                    if (a > 0.0f) c.poser(y, rvb(s.neige[i] ? p.flocon : p.goutte), a * 0.95f);
                }
            }
        }

        // 9. L'éclair d'une heure d'orage, à cheval sur le nuage bas ; bords lissés (3 × 3).
        for (int i = std::max(0, k - voisins); i <= std::min(s.n - 1, k + voisins); i++) {
            if (!s.orage[i]) continue;
            const float x_heure = static_cast<float>(i) * px_h;
            const float taille = 32.0f * g.echelle, u = taille / 24.0f;
            const float ex = x_heure + (px_h - taille) * 0.5f;
            const float ey = static_cast<float>(g.centre[2] + g.epaisseur[2] / 2) - taille * 0.35f;
            if (xf > ex - 2.0f && xf < ex + taille + 2.0f) {
                for (int y = std::max(0, static_cast<int>(ey)); y < std::min(H, static_cast<int>(ey + taille) + 1); y++) {
                    int dedans = 0, bord = 0;
                    for (int r = 0; r < 9; r++) {
                        const float sx = (static_cast<float>(x) + (static_cast<float>(r % 3) + 0.5f) / 3.0f - ex) / u;
                        const float sy = (static_cast<float>(y) + (static_cast<float>(r / 3) + 0.5f) / 3.0f - ey) / u;
                        dedans += dans_eclair(sx, sy);
                        bord += dans_eclair(sx - 0.9f, sy - 0.9f) || dans_eclair(sx + 0.9f, sy + 0.9f) ||
                                dans_eclair(sx - 0.9f, sy + 0.9f) || dans_eclair(sx + 0.9f, sy - 0.9f);
                    }
                    if (bord > 0) c.poser(y, rvb(p.encre), static_cast<float>(bord) / 9.0f * 0.6f);
                    if (dedans > 0) c.poser(y, rvb(p.eclair), static_cast<float>(dedans) / 9.0f);
                }
            }
        }

        // 10. La courbe des températures sous son liseré.
        if (courbe.y != nullptr && courbe.y[x] >= 0.0f) {
            const float yc = courbe.y[x];
            const float avant = x > 0 && courbe.y[x - 1] >= 0.0f ? courbe.y[x - 1] : yc;
            const float apres = x + 1 < g.largeur && courbe.y[x + 1] >= 0.0f ? courbe.y[x + 1] : yc;
            const float pente = (apres - avant) * 0.5f;
            const Rvb couleur = entre(rvb(courbe.couleur[e.i0]), rvb(courbe.couleur[e.i1]), e.f);
            const float opa = courbe.opacite != nullptr ? courbe.opacite[x] : 1.0f;
            trait(c, yc, pente, 9.0f * g.echelle, rvb(p.encre), 0.55f * opa, H);
            trait(c, yc, pente, 4.5f * g.echelle, couleur, opa, H);
        }

        // 11. Le tampon : RGB565, tramage ordonné (sans lui, la nuit se lit en bandes).
        uint16_t* dst = px + x;
        for (int y = 0; y < H; y++, dst += pas) {
            const int d = kBayer[y & 3][x & 3];
            const int r = std::min(255, static_cast<int>(c.r[y]) + (d >> 1));
            const int v = std::min(255, static_cast<int>(c.v[y]) + (d >> 2));
            const int b = std::min(255, static_cast<int>(c.b[y]) + (d >> 1));
            *dst = static_cast<uint16_t>(((r >> 3) << 11) | ((v >> 2) << 5) | (b >> 3));
        }
        // 12. Sous l'horizon, la bande du vent, unie dans chaque heure.
        const uint32_t vent = s.vent[k];
        const uint16_t bande = static_cast<uint16_t>(((vent >> 8) & 0xF800) | ((vent >> 5) & 0x07E0) | ((vent >> 3) & 0x001F));
        for (int y = H; y < g.hauteur; y++, dst += pas) *dst = bande;
    }
}
