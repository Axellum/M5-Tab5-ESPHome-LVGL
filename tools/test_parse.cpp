/**
 * Tests hôte de la lecture des payloads de Home Assistant (Tab5/socle/tab5_parse.h/.cpp,
 * lot F de l'audit du 30/09/2026), sans ESPHome ni LVGL : cas normaux, champs vides,
 * payloads tronqués, valeurs extrêmes, « nan » et « inf ».
 *
 * Extraction NEUTRE : ces tests figent le comportement de la boucle d'origine, travers
 * compris. Un cas marqué « [figé] » décrit un comportement discutable gardé tel quel
 * (atoi qui lit « 3x » comme 3, « 0x10 » lu par strtof…) : le changer est un changement
 * de contrat, dans une PR à part.
 * Un cas marqué « [corrigé] » affirme le bon comportement d'un des cinq défauts relevés
 * par le lot F et corrigés à part : phrase « @-1,0 », champs vides de la vigilance, index
 * illisible et nombres non finis des prévisions, production solaire coupée à 15 octets.
 * test_payloads_ha() garde, pour ces mêmes lecteurs, les sorties d'avant sur les payloads
 * tels que HA les envoie.
 *
 * Build & run (CI, job `python` de .github/workflows/esphome-tab5.yml) :
 *   g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
 *       -I Tab5/socle -o test_parse tools/test_parse.cpp Tab5/socle/tab5_parse.cpp \
 *       Tab5/socle/tab5_champs.cpp Tab5/socle/tab5_core.cpp Tab5/socle/tab5_i18n.cpp
 *   ./test_parse
 * Le poste de dev n'a qu'un cross-compilateur RISC-V ; vérif locale possible :
 *   riscv32-esp-elf-g++ -std=c++17 -fsyntax-only -Wall -Wextra -I Tab5/socle tools/test_parse.cpp
 */
#include "tab5_core.h"
#include "tab5_parse.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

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

// ════════════════════════════════════════════════════════════════════════════
// 1. Prévisions
// ════════════════════════════════════════════════════════════════════════════

static void vider(HourForecastData h[15]) {
    for (int i = 0; i < 15; i++) h[i] = HourForecastData{};
}

static void vider(DayForecastData d[15]) {
    for (int i = 0; i < 15; i++) d[i] = DayForecastData{};
}

static void test_previsions_heures() {
    HourForecastData h[15];
    vider(h);
    previsions_heures_lire("0|10h|sunny|21.5|0.2;1|11h|rainy|19|1.5", h);
    expect(h[0].heure_texte == "10h" && h[0].condition == "sunny" && h[0].temp == 21.5f &&
               std::fabs(h[0].pluvio - 0.2f) < 1e-6f,
           "heures : premier créneau");
    expect(h[1].heure_texte == "11h" && h[1].condition == "rainy" && h[1].temp == 19.0f && h[1].pluvio == 1.5f,
           "heures : second créneau");

    vider(h);
    previsions_heures_lire("2||cloudy|5|0", h);
    expect(h[2].heure_texte.empty() && h[2].condition == "cloudy" && h[2].temp == 5.0f,
           "heures : champ vide gardé (split_fields)");

    vider(h);
    previsions_heures_lire(";;3|a|b|1|2;;", h);
    expect(h[3].heure_texte == "a" && h[3].pluvio == 2.0f, "heures : enregistrements vides sautés");

    vider(h);
    previsions_heures_lire("4|a|b|1", h);
    expect(h[4].heure_texte.empty() && h[4].condition.empty(), "heures : moins de 5 champs ignoré");

    vider(h);
    previsions_heures_lire("5|a|b|1|2|x|y|z", h);
    expect(h[5].heure_texte == "a" && h[5].pluvio == 2.0f, "heures : champs en trop ignorés");

    // Styles météo (ADR-0088) : huit champs facultatifs. Vide, absent ou aberrant = inconnu,
    // jamais 0, sans perdre le créneau ; un vrai 0 reste 0.
    vider(h);
    int refuses = previsions_heures_lire(
        "0|10:00|rainy|15|1.2|22|41|250|95|90|80|0|310;1|11:00|sunny|16|0|12||||||;"
        "2|12:00|sunny|17|0|-3|900|400|101|nan|x|1e99|-1;3|13:00|sunny|18|0",
        h);
    expect(h[0].vent == 22.0f && h[0].rafale == 41.0f && h[0].direction == 250.0f && h[0].nuages == 95.0f &&
               h[0].nuages_bas == 90.0f && h[0].nuages_moyens == 80.0f && h[0].nuages_hauts == 0.0f &&
               h[0].lumiere == 310.0f,
           "heures : vent, nuages et lumière lus, un vrai 0 gardé");
    expect(h[1].vent == 12.0f && std::isnan(h[1].rafale) && std::isnan(h[1].nuages) && std::isnan(h[1].lumiere),
           "heures : champ facultatif vide = inconnu");
    expect(refuses == 0 && h[2].temp == 17.0f && std::isnan(h[2].vent) && std::isnan(h[2].rafale) &&
               std::isnan(h[2].direction) && std::isnan(h[2].nuages) && std::isnan(h[2].nuages_bas) &&
               std::isnan(h[2].nuages_moyens) && std::isnan(h[2].nuages_hauts) && std::isnan(h[2].lumiere),
           "heures : facultatif aberrant = inconnu, créneau gardé");
    expect(h[3].temp == 18.0f && std::isnan(h[3].vent), "heures : payload d'avant (cinq champs) = inconnu");
    // Une poussée sans ces champs efface ceux de la poussée d'avant.
    previsions_heures_lire("0|10:00|rainy|15|1.2", h);
    expect(std::isnan(h[0].vent) && std::isnan(h[0].lumiere), "heures : champs absents = oubliés");

    // Écriture en mémoire : seuls les cinq premiers champs comptent.
    expect(previsions_meme_base("0|10:00|rainy|15|1.2|22|41;1|11:00|sunny|16|0|3;",
                                "0|10:00|rainy|15|1.2|25|50|9;1|11:00|sunny|16|0;", kPrevisionHeureBase),
           "heures : vent et nuages seuls = même base");
    expect(!previsions_meme_base("0|10:00|rainy|15|1.2|22;", "0|10:00|rainy|15|1.3|22;", kPrevisionHeureBase) &&
               !previsions_meme_base("0|10:00|rainy|15|1;", "0|10:00|rainy|15|12;", kPrevisionHeureBase) &&
               !previsions_meme_base("0|10:00|rainy|15|1.2;", "0|11:00|rainy|15|1.2;", kPrevisionHeureBase),
           "heures : pluie, heure ou température = autre base");
    expect(!previsions_meme_base("0|a|b|1|2;1|a|b|1|2;", "0|a|b|1|2;", kPrevisionHeureBase) && !previsions_meme_base("", "0|a|b|1|2;", kPrevisionHeureBase) &&
               !previsions_meme_base("0|a|b|1", "0|a|b|1|", kPrevisionHeureBase) && previsions_meme_base("", "", kPrevisionHeureBase),
           "heures : créneau de plus, vide ou tronqué = autre base");

    vider(h);
    previsions_heures_lire("15|a|b|1|2;-1|a|b|1|2;99999999999|a|b|1|2", h);
    bool rien = true;
    for (int i = 0; i < 15; i++) rien = rien && h[i].heure_texte.empty();
    expect(rien, "heures : index hors de 0 à 14 ignoré");

    // Index illisible : avant le correctif, atoi le lisait comme 0 et le créneau 0 était
    // écrasé. Désormais rien n'est écrit et l'enregistrement est compté (journalisé une fois
    // par l'appelant) ; les enregistrements lisibles du même payload passent.
    vider(h);
    h[0].heure_texte = "garde";
    int ign = previsions_heures_lire("abc|zz|sunny|1|2;|yy|sunny|1|2;1|11h|rainy|3|0", h);
    expect(h[0].heure_texte == "garde" && h[0].condition.empty() && ign == 2,
           "heures [corrigé] : index illisible ou vide = enregistrement ignoré, créneau 0 intact");
    expect(h[1].heure_texte == "11h" && h[1].temp == 3.0f, "heures [corrigé] : la suite du payload est lue");

    vider(h);
    ign = previsions_heures_lire("3x|a|b|1|2; 4|c|d|5|6", h);
    expect(h[3].heure_texte == "a" && h[4].heure_texte == "c" && ign == 0,
           "heures [figé] : index lu comme atoi le lisait (« 3x » = 3, blanc de tête sauté)");

    vider(h);
    ign = previsions_heures_lire("6|a|b|abc|", h);
    expect(h[6].heure_texte == "a" && h[6].temp == 0.0f && h[6].pluvio == 0.0f && ign == 0,
           "heures [figé] : nombre illisible, ou pluie vide = 0 (atof ; HA envoie 0 pour une pluie absente)");

    // Température absente (27/12/2026) : inconnue, pas 0.
    vider(h);
    ign = previsions_heures_lire("6|14:00|cloudy||0.4", h);
    expect(std::isnan(h[6].temp) && h[6].pluvio == 0.4f && h[6].condition == "cloudy" && ign == 0,
           "heures : température vide = inconnue, le reste du créneau gardé");

    // Nombres non finis ou hors des bornes plausibles : enregistrement ignoré, le créneau
    // garde sa valeur d'avant (pas de « nan° » ni d'infini à l'écran).
    vider(h);
    previsions_heures_lire("7|10h|sunny|12|0.5;8|11h|sunny|13|0", h);
    ign = previsions_heures_lire("7|x|rainy|nan|1;8|y|rainy|2|inf", h);
    expect(h[7].heure_texte == "10h" && h[7].temp == 12.0f && h[7].pluvio == 0.5f && h[8].heure_texte == "11h" &&
               h[8].pluvio == 0.0f && ign == 2,
           "heures [corrigé] : « nan » et « inf » refusés, créneau inchangé");

    vider(h);
    ign = previsions_heures_lire("8|a|b|1e99|0;9|a|b|1|-1e99;10|a|b|-inf|0", h);
    expect(h[8].heure_texte.empty() && h[9].heure_texte.empty() && h[10].heure_texte.empty() && ign == 3,
           "heures [corrigé] : hors des float (« 1e99 ») et « -inf » refusés");

    vider(h);
    ign = previsions_heures_lire("0|a|b|-100|0;1|a|b|150|1000;2|a|b|-100.5|0;3|a|b|150.5|0;4|a|b|1|1000.5;5|a|b|1|-0.1",
                                 h);
    expect(h[0].temp == -100.0f && h[1].temp == 150.0f && h[1].pluvio == 1000.0f && h[2].heure_texte.empty() &&
               h[3].heure_texte.empty() && h[4].heure_texte.empty() && h[5].heure_texte.empty() && ign == 4,
           "heures [corrigé] : bornes -100..150 (°C ou °F) et pluie 0..1000 comprises, au-delà refusé");

    vider(h);
    expect(previsions_heures_lire("15|a|b|1|2;-1|a|b|nan|2", h) == 0,
           "heures : index hors de 0 à 14 ignoré sans être compté (comme avant)");

    vider(h);
    previsions_heures_lire("", h);
    expect(h[0].heure_texte.empty(), "heures : payload vide sans effet");

    // Plus long que le tampon (l'appelant le refuse avant) : la fin est ignorée.
    std::string long_payload(kPrevisionsMax - 4, 'x');
    long_payload += ";9|a|b|1|2";
    vider(h);
    previsions_heures_lire(long_payload.c_str(), h);
    expect(h[9].heure_texte.empty(), "heures : au-delà de kPrevisionsMax, ignoré");

    expect(previsions_premier_creneau("5|10h|a|1|2") == 5 && previsions_premier_creneau("0|x") == 0 &&
               previsions_premier_creneau("14|") == 14,
           "premier créneau : lu comme atoi le lisait");
    expect(previsions_premier_creneau("") < 0 && previsions_premier_creneau("x") < 0 &&
               previsions_premier_creneau("|10h") < 0 && previsions_premier_creneau("-3|") < 0 &&
               previsions_premier_creneau("15|") >= 15 && previsions_premier_creneau("99999999999999999999|") >= 15,
           "premier créneau [corrigé] : illisible = refusé par l'appelant (plus le bloc 0), hors bornes aussi");

    // Le soleil du jour (ADR-0091), au bout du premier bloc.
    using Cycle = SoleilJour::Cycle;
    SoleilJour s;
    vider(h);
    const char* bloc = "0|10:00|sunny|15|0;soleil|07:12|21:40|62;";
    expect(previsions_soleil_lire(bloc, s) && s.cycle == Cycle::NORMAL && s.lever == 432 && s.coucher == 1300 &&
               s.midi == 62.0f,
           "soleil : lever, coucher, hauteur à midi");
    expect(previsions_heures_lire(bloc, h) == 0 && h[0].temp == 15.0f && h[1].heure_texte.empty(),
           "soleil : ignoré par la lecture des heures, comme par un firmware d'avant");
    expect(!previsions_soleil_lire("5|10:00|sunny|15|0;", s) && !previsions_soleil_lire("", s) && s.lever == 432,
           "soleil absent (blocs suivants) : celui d'avant reste");
    expect(!previsions_soleil_lire("soleil|7h|21:40|62", s) && !previsions_soleil_lire("soleil|07:12", s) &&
               !previsions_soleil_lire("soleil|07:12|07:12|3", s) && s.lever == 432,
           "soleil illisible : rien n'est écrit");
    expect(previsions_soleil_lire("soleil|07:12|21:40|", s) && std::isnan(s.midi) &&
               previsions_soleil_lire("soleil|07:12|21:40|120", s) && std::isnan(s.midi),
           "soleil : hauteur vide ou aberrante = inconnue");
    expect(previsions_soleil_lire("soleil|jour;", s) && s.cycle == Cycle::JOUR &&
               previsions_soleil_lire("soleil|nuit", s) && s.cycle == Cycle::NUIT,
           "soleil de minuit et nuit polaire");
    expect(previsions_soleil_lire("soleil|;", s) && s.cycle == Cycle::INCONNU, "soleil vide : HA ne le sait plus");
}

static void test_previsions_jours() {
    DayForecastData d[15];
    vider(d);
    int32_t ancre = -7;
    g_now = 1790000000;  // 2026-09-21, heure réglée
    previsions_jours_lire("1|Mar|rainy|8.5|15|1|0|1|08:00-16:00", d, ancre);
    expect(d[1].nom_jour == "Mar" && d[1].condition == "rainy" && d[1].tmin == 8.5f && d[1].tmax == 15.0f,
           "jours : champs texte et nombres");
    expect(d[1].est_repos && !d[1].est_dimanche && d[1].est_passe && d[1].heures_ouverture == "08:00-16:00",
           "jours : drapeaux et heures");
    expect(ancre == -7, "jours : l'ancre ne bouge que pour le jour 0");

    previsions_jours_lire("0|Auj|sunny|1|2|0|0|0|", d, ancre);
    expect(ancre == local_day_number_today() && ancre > 20000, "jours : le jour 0 date le lot");
    expect(d[0].heures_ouverture.empty(), "jours : heures vides gardées");

    g_now = 0;  // heure pas réglée
    previsions_jours_lire("0|Auj|sunny|1|2|0|0|0|", d, ancre);
    expect(ancre == -1, "jours : heure pas réglée, ancre -1");

    vider(d);
    previsions_jours_lire("2|Mer|a|1|2||10|1x|", d, ancre);
    expect(!d[2].est_repos && d[2].est_dimanche && d[2].est_passe,
           "jours : drapeau = premier caractère « 1 » (vide = faux)");

    vider(d);
    previsions_jours_lire("3|Jeu|a|1|2|0|0|0", d, ancre);
    expect(d[3].nom_jour.empty(), "jours : moins de 9 champs ignoré");

    vider(d);
    previsions_jours_lire("4|Ven|a|1|2|0|0|0|h|x|y", d, ancre);
    expect(d[4].nom_jour == "Ven" && d[4].heures_ouverture == "h", "jours : champs en trop ignorés");

    // Style « Nuages » (ADR-0088) : huit champs facultatifs, inconnus s'ils manquent.
    vider(d);
    previsions_jours_lire("5|Sam|rainy|1|2|0|0|0|h|22|250|3.4|01239999|--------|0000000-|--012349", d, ancre);
    expect(d[5].vent == 22.0f && d[5].direction == 250.0f && d[5].pluie == 3.4f && d[5].nuages[0][3] == 3 &&
               d[5].nuages[0][7] == 9 && d[5].nuages[1][0] == -1 && d[5].nuages[2][0] == 0 && d[5].nuages[2][7] == -1,
           "jours : vent, pluie et nuages par tranche lus, « - » = inconnu, un vrai 0 gardé");
    expect(d[5].averses[1] == -1 && d[5].averses[2] == 0 && d[5].averses[6] == 4 && d[5].averses[7] == -1,
           "jours : force de la pluie de 0 à 4, au-delà inconnue");
    previsions_jours_lire("5|Sam|rainy|1|2|0|0|0|h|-1|400|x|0123|012345678|abcdefgh|", d, ancre);
    bool inconnu = std::isnan(d[5].vent) && std::isnan(d[5].direction) && std::isnan(d[5].pluie);
    for (int b = 0; b < DayForecastData::kTranches; b++)
        inconnu = inconnu && d[5].nuages[0][b] < 0 && d[5].nuages[1][b] < 0 && d[5].nuages[2][b] < 0 && d[5].averses[b] < 0;
    expect(inconnu && d[5].tmax == 2.0f, "jours : champ facultatif aberrant ou de mauvaise longueur = inconnu, jour gardé");
    previsions_jours_lire("5|Sam|rainy|1|2|0|0|0|h|22|250|3.4|01239999|01239999|01239999|00000000", d, ancre);
    previsions_jours_lire("5|Sam|rainy|1|2|0|0|0|h", d, ancre);
    expect(std::isnan(d[5].vent) && d[5].nuages[0][3] < 0 && d[5].averses[0] < 0, "jours : champs absents = oubliés");
    vider(d);
    previsions_jours_lire("6|Dim|sunny|10|20|0|0|0|h||||||||-0Fkz-------------------", d, ancre);
    expect(std::isnan(d[6].temperature_heure(0)) && d[6].temperature_heure(1) == 5.0f && d[6].temperature_heure(4) == 25.0f &&
               std::fabs(d[6].temperature_heure(2) - 10.0f) < 0.2f && std::fabs(d[6].temperature_heure(3) - 20.0f) < 0.2f &&
               std::isnan(d[6].temperature_heure(23)),
           "jours : température des heures, de 5 degrés sous la plus basse à 5 au-dessus de la plus haute");
    previsions_jours_lire("6|Dim|sunny|10|20|0|0|0|h||||||||0Fkz", d, ancre);
    expect(std::isnan(d[6].temperature_heure(0)), "jours : températures de mauvaise longueur = inconnues");
    expect(previsions_meme_base("0|a|b|1|2|0|0|0|h|22|250|1|0;1|a|b|1|2|0|0|0|;",
                                "0|a|b|1|2|0|0|0|h;1|a|b|1|2|0|0|0||9;", kPrevisionJourBase) &&
               !previsions_meme_base("0|a|b|1|2|0|0|0|h|22", "0|a|b|1|2|0|0|0|i|22", kPrevisionJourBase),
           "jours : ciel et vent seuls = même base ; heures de travail = autre base");

    vider(d);
    previsions_jours_lire("15|a|b|1|2|0|0|0|h;-1|a|b|1|2|0|0|0|h", d, ancre);
    bool rien = true;
    for (int i = 0; i < 15; i++) rien = rien && d[i].nom_jour.empty();
    expect(rien, "jours : jour hors de 0 à 14 ignoré");

    vider(d);
    d[5].nom_jour = "garde";
    d[5].tmin = 4.0f;
    int ign = previsions_jours_lire("5|Sam|a|inf|-inf|0|0|0|h;6|Dim|a|nan|3|0|1|0|;7|Lun|a|1|1e99|0|0|0|", d, ancre);
    expect(d[5].nom_jour == "garde" && d[5].tmin == 4.0f && d[6].nom_jour.empty() && d[7].nom_jour.empty() && ign == 3,
           "jours [corrigé] : « inf », « nan », « 1e99 » refusés, jour inchangé");

    vider(d);
    ancre = -7;
    g_now = 1790000000;
    ign = previsions_jours_lire("x|Auj|a|1|2|0|0|0|;0|Auj|a|nan|2|0|0|0|;2|Mer|a|-3.5|151|0|0|0|", d, ancre);
    expect(d[0].nom_jour.empty() && d[2].nom_jour.empty() && ancre == -7 && ign == 3,
           "jours [corrigé] : index illisible ignoré (plus le jour 0), jour 0 refusé sans toucher l'ancre, "
           "température au-delà de 150 refusée");

    vider(d);
    ign = previsions_jours_lire("0|Auj|sunny||2|0|0|0|;1|Lun|sunny|-3||0|0|0|", d, ancre);
    expect(std::isnan(d[0].tmin) && d[0].tmax == 2.0f && d[1].tmin == -3.0f && std::isnan(d[1].tmax) && ign == 0,
           "jours : mini ou maxi vide = inconnue, l'autre gardée");
}

static void test_temperatures_ecrites() {
    const auto ecrit = [](float t) {
        char b[8];
        prevision_degres(b, sizeof(b), t);
        return std::string(b);
    };
    expect(ecrit(-0.3f) == "0" && ecrit(-0.5f) == "-1" && ecrit(0.4f) == "0" && ecrit(-12.6f) == "-13" &&
               ecrit(150.0f) == "150",
           "température écrite : entier le plus proche, jamais « -0 »");
    expect(ecrit(NAN) == "--", "température écrite : inconnue = « -- »");

    HourForecastData h[15];
    float t[15];
    vider(h);
    for (int k = 0; k < 6; k++) h[k].temp = NAN;
    expect(temperatures_courbe(h, 6, t) == 0 && t[0] == 0.0f && t[5] == 0.0f, "courbe : rien de connu");
    h[1].temp = 10.0f;
    h[4].temp = 16.0f;
    expect(temperatures_courbe(h, 6, t) == 2 && t[0] == 10.0f && t[1] == 10.0f && t[2] == 12.0f && t[3] == 14.0f &&
               t[4] == 16.0f && t[5] == 16.0f,
           "courbe : une heure inconnue entre ses voisines, la plus proche en bout");
    expect(std::isnan(h[2].temp), "courbe : les données restent inconnues");
}

static void test_date_capteur() {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    g_now = 1798390000;  // 27 décembre 2026
    const auto ecrit = [](const char* iso) {
        char b[40] = "intact";
        const bool lu = date_ha_ecrire(b, sizeof(b), iso);
        return (lu ? std::string() : std::string("non:")) + b;
    };
    expect(ecrit("2026-12-28T05:30:00+00:00") ==
               "28 D\xC3\xA9"
               "c, 6 h 30",
           "date : UTC ramenée à l'heure locale");
    expect(ecrit("2026-12-28T23:30:00.123456Z") ==
               "29 D\xC3\xA9"
               "c, 0 h 30",
           "date : fractions, Z, jour suivant");
    expect(ecrit("2026-07-01T10:05:00-04:00") == "1 Juil, 16 h 05", "date : décalage négatif, heure d'été");
    expect(ecrit("2026-12-28 06:30:00") ==
               "28 D\xC3\xA9"
               "c, 6 h 30",
           "date : sans fuseau, déjà locale");
    expect(ecrit("2026-12-28") ==
               "28 D\xC3\xA9"
               "c",
           "date : jour seul");
    expect(ecrit("2031-05-01T10:00:00+00:00") == "1 Mai 2031", "date : lointaine, l'année");
    for (const char* t : {"", "En charge", "2026", "2026-13-01", "2026-02-30", "2026-12-28 au soir", "2026-12-28T06:3",
                          "2026-12-28T25:00:00", "2026-12-28T06:30:00+0", "+026-12-28", "12-28-2026"})
        expect(ecrit(t) == "non:intact", "date : un autre texte reste tel quel");
}

// « état|valeur|couleur[|mot] » : ce que la tuile écrit, copié comme le fait etat_lire
// (tab5_tuiles.cpp) dans les 40 octets de kTexteEtat.
static void test_tuile_etat() {
    const auto ecrit = [](const std::string& reste) {
        const TuileEtatLu lu = tuile_etat_lire(reste.data(), reste.size());
        char b[40];
        texte_glyphes_copier(b, sizeof(b), lu.texte.p, lu.texte.n);
        return std::string(b);
    };
    // Mot écrit : accents, ligature, lettres turques ; une espace insécable n'est pas une perte.
    expect(ecrit("charging|||En charge") == "En charge", "tuile : le mot de HA remplace le code");
    expect(ecrit("full|||Pr\xC3\xAAte") == "Pr\xC3\xAAte", "tuile : mot accentué");
    expect(ecrit("on|||A\xC3\xA7\xC4\xB1k") == "A\xC3\xA7\xC4\xB1k", "tuile : mot turc, dans les polices");
    expect(ecrit("low|||12\xC2\xA0%") == "12 %", "tuile : l'espace insécable du mot devient une espace");
    // Mot perdu en entier : russe, grec, chinois.
    expect(ecrit("charging|||\xD0\x97\xD0\xB0\xD1\x80\xD1\x8F\xD0\xB4") == "charging", "tuile : mot russe, le code reste");
    expect(ecrit("charging|||\xCE\xA6\xCE\xBF\xCF\x81") == "charging", "tuile : mot grec, le code reste");
    expect(ecrit("charging|||\xE5\x85\x85\xE7\x94\xB5") == "charging", "tuile : mot chinois, le code reste");
    // Mot mutilé : une seule lettre absente suffit, au début comme à la fin.
    expect(ecrit("charging|||\xC5\x81"
                 "adowanie") == "charging",
           "tuile : polonais, jamais « adowanie »");
    expect(ecrit("charging|||Nab\xC3\xADjen\xC4\x9B") == "charging", "tuile : dernière lettre absente, le code reste");
    expect(ecrit("charging|||En\xFF") == "charging", "tuile : UTF-8 invalide, le code reste");
    // Mot long : coupé, pas refusé, et jamais au milieu d'un accent (39 octets au plus).
    const std::string l38(38, 'a');
    expect(ecrit("code|||" + l38 + "bcd") == l38 + "b", "tuile : mot long coupé, pas remplacé par le code");
    expect(ecrit("code|||" + l38 + "\xC3\xA9t\xC3\xA9") == l38, "tuile : coupé avant l'accent, pas dedans");
    // Une lettre absente au-delà de la coupe compte aussi : la règle porte sur le mot entier.
    expect(ecrit("code|||" + l38 + "bcd\xC5\x81") == "code", "tuile : lettre absente après la coupe, le code reste");
    // Champ absent ou vide : fichiers HA d'avant, capteur sans traduction.
    for (const char* r : {"charging", "charging|", "charging||", "charging|||", "charging|12.5|ff8800", "charging||||En charge"})
        expect(ecrit(r) == "charging", "tuile : sans mot, le code reste");
    expect(ecrit("").empty() && ecrit("|||\xD0\x97").empty(), "tuile : ni code ni mot lisible, vide");
    expect(ecrit("charging|||En charge|suite") == "En charge", "tuile : un champ de plus est ignoré");

    // Les deux autres champs, avec et sans mot.
    TuileEtatLu lu = tuile_etat_lire("on|42.5|ff8800|Allum\xC3\xA9", 22);
    expect(lu.valeur == 42.5f && lu.a_couleur && lu.couleur == 0xFF8800, "tuile : valeur et couleur avec un mot");
    lu = tuile_etat_lire("on|nan|ff88", 11);
    expect(std::isnan(lu.valeur) && !lu.a_couleur, "tuile : « nan » inconnue, couleur trop courte refusée");
    lu = tuile_etat_lire("on||zz8800", 10);
    expect(std::isnan(lu.valeur) && !lu.a_couleur, "tuile : valeur vide inconnue, couleur illisible refusée");
}

// ════════════════════════════════════════════════════════════════════════════
// 2. Vigilance
// ════════════════════════════════════════════════════════════════════════════

static void test_vigilance() {
    VigilanceLue v;
    VigilanceActive a[kVigilanceActivesMax];
    vigilance_lire("@2,179|Jaune|Vert|Orange|Vert|Vert|Vert|Vert|Vert|Rouge|Vert|Vert|Jaune", v);
    expect(std::strcmp(v.champs[0], "@2,179") == 0 && std::strcmp(v.champs[1], "Jaune") == 0,
           "vigilance : phrase pluie et niveau global");
    int n = vigilance_actives(v, a);
    expect(n == 3 && a[0].phenomene == 1 && std::strcmp(a[0].niveau, "Orange") == 0 && a[1].phenomene == 7 &&
               std::strcmp(a[1].niveau, "Rouge") == 0 && a[2].phenomene == 10,
           "vigilance : phénomènes actifs dans l'ordre (inondation, canicule, feux de forêt)");

    vigilance_lire("p|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Jaune", v);
    expect(std::strcmp(v.champs[11], "") == 0 && std::strcmp(v.champs[12], "") == 0,
           "vigilance : 11 champs (Météo-France), les deux derniers vides");
    n = vigilance_actives(v, a);
    expect(n == 1 && a[0].phenomene == 8, "vigilance : avalanches seules");

    vigilance_lire("p|Jaune||Orange|Vert", v);
    expect(std::strcmp(v.champs[2], "") == 0 && std::strcmp(v.champs[3], "Orange") == 0 &&
               std::strcmp(v.champs[4], "Vert") == 0,
           "vigilance [corrigé] : « || » garde le champ vide, les suivants restent à leur place (R6)");
    n = vigilance_actives(v, a);
    expect(n == 1 && a[0].phenomene == 1, "vigilance [corrigé] : l'orange reste sur l'inondation, pas sur le vent");

    vigilance_lire("|Rouge|Vert", v);
    expect(std::strcmp(v.champs[0], "") == 0 && std::strcmp(v.champs[1], "Rouge") == 0 &&
               std::strcmp(v.champs[2], "Vert") == 0,
           "vigilance [corrigé] : phrase vide, rien ne remonte");

    vigilance_lire("p|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Jaune|Rouge|Rouge", v);
    expect(std::strcmp(v.champs[12], "Jaune") == 0, "vigilance : au-delà de 13 champs, le 13e s'arrête au « | »");

    vigilance_lire("p|Vert|", v);
    expect(std::strcmp(v.champs[1], "Vert") == 0 && v.champs[2][0] == '\0' && v.champs[3][0] == '\0',
           "vigilance : « | » final, champ vide puis rien");

    vigilance_lire("p|Rouge|Jaune|Jaune|Jaune|Jaune|Jaune|Jaune", v);
    n = vigilance_actives(v, a);
    expect(n == kVigilanceActivesMax && a[0].phenomene == 0 && a[3].phenomene == 3,
           "vigilance : au plus 4 phénomènes, les premiers");

    vigilance_lire("p|g|unknown|Vert|Foo|jaune", v);
    n = vigilance_actives(v, a);
    expect(n == 2 && a[0].phenomene == 2 && a[1].phenomene == 3 &&
               vigilance_niveau(a[0].niveau) == NiveauVigilance::AUTRE,
           "vigilance : « unknown » et « Vert » sautés, tout autre texte compte");

    vigilance_lire("@-1,0|unknown|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert", v);
    expect(vigilance_niveau(v.champs[1]) == NiveauVigilance::INCONNU && vigilance_actives(v, a) == 0,
           "vigilance : source muette, niveau global inconnu, aucun phénomène");
    expect(vigilance_niveau("Vert") == NiveauVigilance::AUTRE && vigilance_niveau("") == NiveauVigilance::AUTRE,
           "vigilance : « Vert » et vide ne sont pas inconnus");

    vigilance_lire("", v);
    bool vides = true;
    for (int i = 0; i < kVigilanceChamps; i++) vides = vides && v.champs[i][0] == '\0';
    expect(vides && vigilance_actives(v, a) == 0, "vigilance : payload vide");

    // Plus long que le tampon : la fin manque (l'appelant le journalise).
    std::string longue(1020, 'x');
    longue += "|Rouge|Rouge";
    vigilance_lire(longue.c_str(), v);
    expect(std::strlen(v.champs[0]) == 1020 && std::strcmp(v.champs[1], "Ro") == 0 && v.champs[2][0] == '\0',
           "vigilance : coupé à 1 023 octets");

    expect(vigilance_niveau("Jaune") == NiveauVigilance::JAUNE && vigilance_niveau("Orange") == NiveauVigilance::ORANGE &&
               vigilance_niveau("Rouge") == NiveauVigilance::ROUGE,
           "niveau : les trois couleurs");
    expect(vigilance_niveau("rouge") == NiveauVigilance::AUTRE && vigilance_niveau("Rouge ") == NiveauVigilance::AUTRE &&
               vigilance_niveau("") == NiveauVigilance::AUTRE,
           "niveau : comparaison exacte");
}

// ════════════════════════════════════════════════════════════════════════════
// 3. Alertes HA, historique, bandeau info
// ════════════════════════════════════════════════════════════════════════════

static bool alerte_vaut(const AlerteHaJeton& j, const char* id, const char* niveau, const char* texte) {
    return j.type == AlerteHaType::ALERTE && std::strcmp(j.id, id) == 0 && std::strcmp(j.niveau, niveau) == 0 &&
           std::strcmp(j.texte, texte) == 0;
}

static void test_alertes_ha() {
    {
        LecteurAlertesHa l("@n:6;u#1|Rouge|@maj:HA Core;i#2|Orange|@indispo:3");
        const AlerteHaJeton t = l.suivant();
        expect(t.type == AlerteHaType::TOTAL && t.total == 6, "bandeaux : en-tête « @n:6 »");
        expect(alerte_vaut(l.suivant(), "u#1", "Rouge", "@maj:HA Core"), "bandeaux : première alerte");
        expect(alerte_vaut(l.suivant(), "i#2", "Orange", "@indispo:3"), "bandeaux : seconde alerte");
        expect(l.suivant().type == AlerteHaType::FIN && l.suivant().type == AlerteHaType::FIN,
               "bandeaux : fin, et fin encore après");
    }
    {
        LecteurAlertesHa l(";;x;a|b;id|n|t|reste;id2||");
        expect(l.suivant().type == AlerteHaType::AUTRE, "bandeaux : « ;; » sauté, un champ = AUTRE");
        expect(l.suivant().type == AlerteHaType::AUTRE, "bandeaux : deux champs = AUTRE");
        expect(alerte_vaut(l.suivant(), "id", "n", "t"), "bandeaux : le texte s'arrête au « | » suivant");
        expect(alerte_vaut(l.suivant(), "id2", "", ""), "bandeaux : niveau et texte vides gardés");
        expect(l.suivant().type == AlerteHaType::FIN, "bandeaux : fin");
    }
    {
        // Un enregistrement vide ne décale rien (défaut 2 du lot F, faux positif ici) : chaque
        // alerte porte son id, et ses champs vides restent à leur place (split_fields).
        LecteurAlertesHa l("a|Rouge|x;;b||y");
        expect(alerte_vaut(l.suivant(), "a", "Rouge", "x") && alerte_vaut(l.suivant(), "b", "", "y") &&
                   l.suivant().type == AlerteHaType::FIN,
               "bandeaux : « ;; » et niveau vide, aucun décalage");
    }
    {
        LecteurAlertesHa l("@n:abc;@n:;@n:-2");
        const int a = l.suivant().total, b = l.suivant().total, c = l.suivant().total;
        expect(a == 0 && b == 0 && c == -2, "bandeaux [figé] : total = atoi (illisible 0, négatif gardé)");
    }
    {
        LecteurAlertesHa l("");
        expect(l.suivant().type == AlerteHaType::FIN, "bandeaux : payload vide");
    }
    {
        std::string longue = "id|n|" + std::string(kAlertesHaMax, 'x') + ";id2|n|t";
        LecteurAlertesHa l(longue.c_str());
        const AlerteHaJeton j = l.suivant();
        expect(j.type == AlerteHaType::ALERTE && std::strlen(j.texte) == kAlertesHaMax - 5 &&
                   l.suivant().type == AlerteHaType::FIN,
               "bandeaux : coupé à kAlertesHaMax octets");
    }
}

static void test_alerte_texte() {
    AlerteTexteLu t = alerte_texte_lire("@maj:Home Assistant Core");
    expect(t.code == AlerteTexteCode::MAJ && std::strcmp(t.reste, "Home Assistant Core") == 0, "libellé : @maj");
    t = alerte_texte_lire("@indispo:12");
    expect(t.code == AlerteTexteCode::INDISPO && t.nombre == 12, "libellé : @indispo");
    t = alerte_texte_lire("@indispo:x");
    expect(t.code == AlerteTexteCode::INDISPO && t.nombre == 0, "libellé [figé] : @indispo illisible = 0 (atoi)");
    t = alerte_texte_lire("@vigi:Orange");
    expect(t.code == AlerteTexteCode::VIGI && vigilance_niveau(t.reste) == NiveauVigilance::ORANGE, "libellé : @vigi");
    t = alerte_texte_lire("Capteur en panne");
    expect(t.code == AlerteTexteCode::TEXTE && std::strcmp(t.reste, "Capteur en panne") == 0, "libellé : texte libre");
    t = alerte_texte_lire("@MAJ:x");
    expect(t.code == AlerteTexteCode::TEXTE, "libellé : préfixe sensible à la casse");
    t = alerte_texte_lire("");
    expect(t.code == AlerteTexteCode::TEXTE && t.reste[0] == '\0', "libellé : vide");
}

static bool texte_vaut(const Champ& c, const char* attendu) {
    return c.n == std::strlen(attendu) && std::memcmp(c.p, attendu, c.n) == 0;
}

static void test_alertes_historique() {
    AlerteHistoriqueLue e[20];
    int ill = -1;
    int n = alertes_historique_lire(
        "1791381720|1791382200|0|Rouge|@maj:Home Assistant Core;1791370000|0|1791375400|Orange|@vigi:Orange", e, 20, ill);
    expect(n == 2 && ill == 0, "historique : deux entrées");
    expect(e[0].apparue == 1791381720u && e[0].lue == 1791382200u && e[0].terminee == 0 && e[0].gravite == 'R' &&
               texte_vaut(e[0].texte, "@maj:Home Assistant Core"),
           "historique : première entrée");
    expect(e[1].lue == 0 && e[1].terminee == 1791375400u && e[1].gravite == 'O', "historique : seconde entrée");

    n = alertes_historique_lire("1|0|0|Jaune|a;2|0|0||b;3|0|0|x|c;4|0|0|jaune|d", e, 20, ill);
    expect(n == 4 && e[0].gravite == 'J' && e[1].gravite == 'O' && e[2].gravite == 'O' && e[3].gravite == 'O',
           "historique : gravité R/J à la première lettre, sinon O");

    n = alertes_historique_lire("1|-1|4102444801|R|a;4102444800|abc||R|b", e, 20, ill);
    expect(n == 2 && e[0].lue == 0 && e[0].terminee == 0 && e[1].apparue == kAlerteEpochMax && e[1].lue == 0,
           "historique : epoch « -1 », au-delà de 2100 ou illisible = 0 ; 2100 compris");

    n = alertes_historique_lire("0|0|0|R|a;|0|0|R|b;x|0|0|R|c;1|0|0|R", e, 20, ill);
    expect(n == 0 && ill == 4, "historique : apparue 0, vide, illisible, quatre champs = illisibles");

    n = alertes_historique_lire(";;1|0|0|R|a;", e, 20, ill);
    expect(n == 1 && ill == 2, "historique : entrées vides illisibles, « ; » final sans entrée");

    n = alertes_historique_lire("1|0|0|R|a|b|c", e, 20, ill);
    expect(n == 1 && texte_vaut(e[0].texte, "a|b|c"), "historique : le libellé prend le reste");

    std::string beaucoup;
    for (int i = 1; i <= 25; i++) beaucoup += std::to_string(i) + "|0|0|R|t;";
    beaucoup = "x;" + beaucoup;
    n = alertes_historique_lire(beaucoup.c_str(), e, 20, ill);
    expect(n == 20 && e[19].apparue == 20 && ill == 1, "historique : au plus `max` entrées, la lecture s'arrête là");

    n = alertes_historique_lire("", e, 20, ill);
    expect(n == 0 && ill == 0, "historique : payload vide");
}

static void test_info_code() {
    InfoCodeLu lu;
    info_code_lire("1|Home Assistant Core|0|0|0|", lu);
    expect(lu.nb_maj == 1 && std::strcmp(lu.titre, "Home Assistant Core") == 0 && lu.nb_err == 0 &&
               lu.nb_indispo == 0 && !lu.jaune && lu.vigi[0] == '\0',
           "info : une MAJ");
    info_code_lire("2||3|4|1|rouge", lu);
    expect(lu.nb_maj == 2 && lu.titre[0] == '\0' && lu.nb_err == 3 && lu.nb_indispo == 4 && lu.jaune &&
               std::strcmp(lu.vigi, "rouge") == 0,
           "info : tous les compteurs, titre vide gardé");
    info_code_lire("", lu);
    expect(lu.nb_maj == 0 && lu.titre[0] == '\0' && lu.vigi[0] == '\0' && !lu.jaune, "info : vide");
    info_code_lire("5", lu);
    expect(lu.nb_maj == 5 && lu.nb_err == 0 && lu.vigi[0] == '\0', "info : champs absents = \"\" (0)");
    info_code_lire("1|t|0|0|0|orange|en trop", lu);
    expect(std::strcmp(lu.vigi, "orange") == 0, "info : champs en trop ignorés");
    info_code_lire("x|t|y|z|2|", lu);
    expect(lu.nb_maj == 0 && lu.nb_err == 0 && lu.jaune, "info [figé] : nombres par atoi, « 2 » = jaune");
    std::string longue = "1|" + std::string(300, 'T');
    info_code_lire(longue.c_str(), lu);
    expect(std::strlen(lu.titre) == 253, "info : copié dans 255 octets");
}

// ════════════════════════════════════════════════════════════════════════════
// 4. Pluie
// ════════════════════════════════════════════════════════════════════════════

static void test_pluie_niveau() {
    expect(pluie_niveau("0") == 0 && pluie_niveau("3") == 3 && pluie_niveau("4") == 4, "pluie : chiffres 0 à 4");
    expect(pluie_niveau("5") == 0 && pluie_niveau("-1") == 0 && pluie_niveau("12") == 0 && pluie_niveau("") == 0,
           "pluie : autre chiffre ou vide = 0");
    expect(pluie_niveau("Pluie faible") == 1 && pluie_niveau("Pluie modérée") == 2 && pluie_niveau("Pluie forte") == 3,
           "pluie : libellés Météo-France");
    expect(pluie_niveau("Pluie très forte") == 4 && pluie_niveau("Pluie trés forte") == 4,
           "pluie : « très forte », et la faute d'accent de Météo-France");
    expect(pluie_niveau("Temps sec") == 0 && pluie_niveau("pluie faible") == 0 && pluie_niveau("Pluie faible ") == 0,
           "pluie : comparaison exacte");
}

static void test_pluie_barres() {
    PluieBarre b[kPluieBarresMax];
    int n = pluie_barres_lire("0|Temps sec;1|Pluie faible;2|Pluie modérée;8|4", b);
    expect(n == 4 && b[0].idx == 0 && b[0].niveau == 0 && b[1].niveau == 1 && b[2].niveau == 2 && b[3].idx == 8 &&
               b[3].niveau == 4,
           "pluie : barres dans l'ordre");

    n = pluie_barres_lire(";;3;4|2;9|1;-1|3;x|4;5|", b);
    expect(n == 5 && b[0].idx == 4 && b[1].idx == 9 && b[2].idx == -1 && b[3].idx == 0 && b[4].idx == 5 &&
               b[4].niveau == 0,
           "pluie [figé] : sans « | » sauté, index par atoi (hors bornes rendus, « x » = 0), intensité vide = 0");

    // « ;; » sauté sans décalage (défaut 2 du lot F, faux positif ici) : chaque barre porte
    // son index, et une intensité vide reste vide.
    n = pluie_barres_lire("0|1;;1|;;2|3", b);
    expect(n == 3 && b[0].idx == 0 && b[0].niveau == 1 && b[1].idx == 1 && b[1].niveau == 0 && b[2].idx == 2 &&
               b[2].niveau == 3,
           "pluie : enregistrement ou intensité vides, aucun décalage");

    n = pluie_barres_lire("1|a|b", b);
    expect(n == 1 && b[0].niveau == 0, "pluie : intensité = tout après le premier « | »");

    n = pluie_barres_lire("", b);
    expect(n == 0, "pluie : payload vide");

    std::string plein;
    for (int i = 0; i < 128; i++) plein += (i ? ";|" : "|");
    expect(plein.size() == 255 && pluie_barres_lire(plein.c_str(), b) == kPluieBarresMax,
           "pluie : 128 enregistrements tiennent dans 255 octets");

    std::string longue(kPluieMax, ';');
    longue += "1|4";
    n = pluie_barres_lire(longue.c_str(), b);
    expect(n == 0, "pluie : au-delà de 255 octets, ignoré");
}

static void test_pluie_phrase() {
    PluiePhrase p = pluie_phrase_lire("@2,1790000000");
    expect(p.code && p.niveau == 2 && p.debut == 1790000000, "phrase : niveau et début");
    p = pluie_phrase_lire("@0,0");
    expect(p.code && p.niveau == 0 && p.debut == 0, "phrase : temps sec");
    p = pluie_phrase_lire("@-");
    expect(p.code && p.niveau == -2 && p.debut == 0, "phrase : aucune source");
    // HA envoie « @-1,0 » quand il n'a pas de données (packages/tab5_meteo_sources.yaml,
    // tab5_push.yaml, déjà ainsi dans la 3.7.0) : niveau -1, « Pas de données » à l'écran
    // (rain_phrase_render). Avant le correctif, lu comme « @- » (aucune source, phrase vide).
    p = pluie_phrase_lire("@-1,0");
    expect(p.code && p.niveau == -1 && p.debut == 0, "phrase [corrigé] : « @-1,0 » = pas de données (niveau -1)");
    p = pluie_phrase_lire("@-1");
    expect(p.code && p.niveau == -1 && p.debut == 0, "phrase [corrigé] : « @-1 » sans virgule = pas de données");
    p = pluie_phrase_lire("@-x");
    expect(p.code && p.niveau == -2, "phrase : « @- » suivi d'autre chose qu'un chiffre = aucune source");
    p = pluie_phrase_lire("@3");
    expect(p.code && p.niveau == 3 && p.debut == 0, "phrase : sans virgule, début 0");
    p = pluie_phrase_lire("@x,y");
    expect(p.code && p.niveau == 0 && p.debut == 0, "phrase [figé] : illisible = 0");
    p = pluie_phrase_lire("@1,99999999999999999999999");
    expect(p.code && p.debut == INT64_MAX, "phrase : début saturé par strtoll");
    p = pluie_phrase_lire("@");
    expect(p.code && p.niveau == 0 && p.debut == 0, "phrase : « @ » seul");
    p = pluie_phrase_lire("Averses dans 12 mn");
    expect(!p.code, "phrase : texte sans « @ »");
    p = pluie_phrase_lire("");
    expect(!p.code, "phrase : vide");
}

// ════════════════════════════════════════════════════════════════════════════
// 5. Calendrier
// ════════════════════════════════════════════════════════════════════════════

static void test_calendrier_mois() {
    int y = -1, m = -1;
    expect(calendrier_mois_lire("2026", "9", y, m) && y == 2026 && m == 9, "mois : 2026-9");
    expect(calendrier_mois_lire("2000", "01", y, m) && calendrier_mois_lire("2100", "12", y, m), "mois : bornes comprises");
    expect(!calendrier_mois_lire("1999", "5", y, m) && !calendrier_mois_lire("2101", "5", y, m) &&
               !calendrier_mois_lire("2026", "0", y, m) && !calendrier_mois_lire("2026", "13", y, m),
           "mois : hors bornes refusé");
    expect(!calendrier_mois_lire("", "", y, m) && y == 0 && m == 0, "mois : vide = 0, refusé");
    expect(calendrier_mois_lire("2026abc", "9x", y, m) && y == 2026 && m == 9, "mois [figé] : atoi ignore la fin");
}

static void test_calendrier_champ() {
    const std::string h = "08:00-16:00||14:00-22:00";
    expect(calendrier_champ(h, 0, '|') == "08:00-16:00" && calendrier_champ(h, 1, '|').empty() &&
               calendrier_champ(h, 2, '|') == "14:00-22:00",
           "champ : champs vides comptés");
    expect(calendrier_champ(h, 3, '|').empty() && calendrier_champ(h, 30, '|').empty(), "champ : au-delà = \"\"");
    expect(calendrier_champ("a~b~", 2, '~').empty() && calendrier_champ("a~b~", 1, '~') == "b", "champ : « ~ »");
    expect(calendrier_champ("", 0, '|').empty(), "champ : texte vide");
    expect(calendrier_champ("abc", -1, '|') == "abc", "champ [figé] : index négatif = premier champ");
}

static void test_calendrier_code() {
    const std::string c = "0A1fFF";
    expect(calendrier_code_jour(c, 1) == 0x0A && calendrier_code_jour(c, 2) == 0x1F && calendrier_code_jour(c, 3) == 0xFF,
           "code : hexadécimal, casse libre");
    expect(calendrier_code_jour(c, 4) == 0 && calendrier_code_jour("0", 1) == 0, "code : trop court = 0");
    expect(calendrier_code_jour("zG", 1) == 0 && calendrier_code_jour("1z", 1) == 0x10, "code : non hexadécimal = 0");
    expect(calendrier_code_jour(c, 0) == 0 && calendrier_code_jour(c, -5) == 0, "code : jour < 1 = 0");
}

static void test_calendrier_date() {
    int y = 0, m = 0, d = 0;
    expect(calendrier_date_lire("2026-09-17", y, m, d) && y == 2026 && m == 9 && d == 17, "date : ISO");
    expect(!calendrier_date_lire("", y, m, d) && !calendrier_date_lire("2026-09", y, m, d) &&
               !calendrier_date_lire("x", y, m, d),
           "date : incomplète refusée");
    expect(calendrier_date_lire("2026-13-40", y, m, d) && m == 13 && d == 40, "date [figé] : aucune borne");
    expect(calendrier_date_lire("2026-9-1T08:00", y, m, d) && d == 1, "date : la suite est ignorée");
}

static void test_calendrier_jour() {
    {
        LecteurJourCalendrier l("travail|Travail 08:00 – 16:00;rdv|Dentiste 14:30");
        CalJourLigne a = l.suivante();
        expect(a.type == CalJourType::LIGNE && std::strcmp(a.genre, "travail") == 0 &&
                   std::strcmp(a.texte, "Travail 08:00 – 16:00") == 0,
               "jour : première ligne");
        CalJourLigne b = l.suivante();
        expect(b.type == CalJourType::LIGNE && std::strcmp(b.genre, "rdv") == 0, "jour : seconde ligne");
        expect(l.suivante().type == CalJourType::FIN, "jour : fin");
    }
    {
        LecteurJourCalendrier l(";;sans;vide|;|x;a|b|c");
        expect(l.suivante().type == CalJourType::AUTRE, "jour : « ;; » sauté, sans « | » = AUTRE");
        expect(l.suivante().type == CalJourType::AUTRE, "jour : texte vide = AUTRE");
        CalJourLigne x = l.suivante();
        expect(x.type == CalJourType::LIGNE && x.genre[0] == '\0' && std::strcmp(x.texte, "x") == 0,
               "jour : genre vide gardé");
        CalJourLigne c = l.suivante();
        expect(c.type == CalJourType::LIGNE && std::strcmp(c.texte, "b|c") == 0, "jour : texte = le reste");
        expect(l.suivante().type == CalJourType::FIN, "jour : fin après");
    }
    {
        std::string longue = "rdv|" + std::string(kCalendrierJourMax, 'x');
        LecteurJourCalendrier l(longue.c_str());
        CalJourLigne a = l.suivante();
        expect(a.type == CalJourType::LIGNE && std::strlen(a.texte) == kCalendrierJourMax - 1 - 4,
               "jour : coupé à 1 023 octets");
    }
    {
        LecteurJourCalendrier l("");
        expect(l.suivante().type == CalJourType::FIN, "jour : vide");
    }
    {
        // « ;; » sauté sans décalage (défaut 2 du lot F, faux positif ici) : chaque ligne
        // porte son genre, l'écran ne compte que les LIGNE.
        LecteurJourCalendrier l("rdv|A;;ferie|B");
        CalJourLigne a = l.suivante();
        CalJourLigne b = l.suivante();
        expect(a.type == CalJourType::LIGNE && std::strcmp(a.genre, "rdv") == 0 && std::strcmp(a.texte, "A") == 0 &&
                   b.type == CalJourType::LIGNE && std::strcmp(b.genre, "ferie") == 0 && std::strcmp(b.texte, "B") == 0 &&
                   l.suivante().type == CalJourType::FIN,
               "jour : « ;; », aucun décalage");
    }
}

// ════════════════════════════════════════════════════════════════════════════
// 6. Emplacements et zones
// ════════════════════════════════════════════════════════════════════════════

static bool champ_vaut(const Champ& c, const char* s) {
    return c.n == std::strlen(s) && std::memcmp(c.p, s, c.n) == 0;
}

static void test_emplacements() {
    {
        const std::string p = "a|1;b;;c|2|3";
        size_t debut = 0;
        EmplacementLu e;
        expect(emplacement_suivant(p, debut, e) && e.a_cle && champ_vaut(e.cle, "a") && champ_vaut(e.reste, "1"),
               "emplacements : clé|reste");
        expect(emplacement_suivant(p, debut, e) && !e.a_cle && e.cle.n == 0 && e.reste.n == 0,
               "emplacements : sans « | », sans clé");
        expect(emplacement_suivant(p, debut, e) && !e.a_cle, "emplacements : « ;; » rendu vide (pas sauté)");
        expect(emplacement_suivant(p, debut, e) && champ_vaut(e.cle, "c") && champ_vaut(e.reste, "2|3"),
               "emplacements : le reste garde ses « | »");
        expect(!emplacement_suivant(p, debut, e), "emplacements : fin");
    }
    {
        const std::string p = "a;b|1";  // le « | » est dans l'enregistrement suivant
        size_t debut = 0;
        EmplacementLu e;
        expect(emplacement_suivant(p, debut, e) && !e.a_cle, "emplacements : « | » d'après ignoré");
        expect(emplacement_suivant(p, debut, e) && champ_vaut(e.cle, "b"), "emplacements : puis b");
    }
    {
        const std::string p = "a|1;";
        size_t debut = 0;
        EmplacementLu e;
        expect(emplacement_suivant(p, debut, e) && !emplacement_suivant(p, debut, e),
               "emplacements : « ; » final sans enregistrement vide");
        const std::string vide;
        debut = 0;
        expect(!emplacement_suivant(vide, debut, e), "emplacements : payload vide");
    }
    {
        const std::string p("a|x\0y;b|2", 9);  // zéro au milieu : lu sur la longueur
        size_t debut = 0;
        EmplacementLu e;
        expect(emplacement_suivant(p, debut, e) && e.reste.n == 3, "emplacements : zéro gardé dans le reste");
        expect(emplacement_suivant(p, debut, e) && champ_vaut(e.cle, "b"), "emplacements : la suite est lue");
    }
}

static void test_emplacement_etat_valeur() {
    struct Cas {
        const char* reste;
        const char* etat;
        const char* valeur;
    };
    const Cas cas[] = {
        {"on|180", "on", "180"},
        {"on", "on", ""},
        {"on|", "on", ""},
        {"on|1|2", "on", "1|2"},
        {"", "", ""},
        {"|5", "", "5"},
    };
    for (const Cas& c : cas) {
        const Champ reste{c.reste, std::strlen(c.reste)};
        Champ etat, valeur;
        emplacement_etat_valeur(reste, etat, valeur);
        char msg[96];
        std::snprintf(msg, sizeof(msg), "état|valeur : « %s »", c.reste);
        expect(champ_vaut(etat, c.etat) && champ_vaut(valeur, c.valeur), msg);
    }
}

static void test_emplacement_nombre() {
    expect(emplacement_nombre("21.5") == 21.5f, "nombre : 21.5");
    expect(emplacement_nombre("21.5 °C") == 21.5f, "nombre : la fin est ignorée");
    expect(emplacement_nombre("-3") == -3.0f, "nombre : négatif");
    expect(std::isnan(emplacement_nombre("")), "nombre : vide = NAN");
    expect(std::isnan(emplacement_nombre("unavailable")), "nombre : illisible = NAN");
    expect(std::isnan(emplacement_nombre("inf")) && std::isnan(emplacement_nombre("-inf")),
           "nombre : « inf » = NAN (lot A)");
    expect(std::isnan(emplacement_nombre("nan")), "nombre : « nan » = NAN");
    expect(std::isnan(emplacement_nombre("1e99")), "nombre : hors des float = NAN");
    expect(emplacement_nombre("0x10") == 16.0f, "nombre [figé] : l'hexadécimal de strtof est lu");
}

static void test_solaire() {
    auto lire = [](const char* s) { return solaire_pourcent(s, std::strlen(s)); };
    expect(lire("45") == 45.0f, "solaire : 45");
    expect(lire("12.5%") == 12.5f, "solaire : la fin est ignorée");
    expect(lire("150") == 100.0f && lire("-5") == 0.0f, "solaire : borné à 0..100");
    expect(std::isnan(lire("")) && std::isnan(lire("abc")), "solaire : vide ou illisible = NAN");
    expect(std::isnan(lire("inf")) && std::isnan(lire("nan")), "solaire : non fini = NAN");
    expect(solaire_pourcent("45xyz", 2) == 45.0f, "solaire : lu sur n octets, sans zéro final");
    expect(lire("000000000000000099") == 99.0f, "solaire [corrigé] : plus coupé à 15 octets (« …99 » lu)");
    expect(lire("1234567890123456789") == 100.0f, "solaire : long mais lisible = lu puis borné");
    const std::string limite = "45" + std::string(kChampNombreMax - 2, '0');  // 31 octets
    expect(lire(limite.c_str()) == 100.0f && std::isnan(lire((limite + "0").c_str())),
           "solaire [corrigé] : au-delà de 31 octets refusé (NAN), pas coupé");
}

static bool piece(const char* cle, const char* reste, PieceClimatLu& lu) {
    return piece_climat_lire(Champ{cle, std::strlen(cle)}, Champ{reste, std::strlen(reste)}, lu);
}

static void test_piece_climat() {
    {
        PieceClimatLu lu;
        expect(piece("p2", "21.5|48|1", lu) && lu.piece == 2, "pièce : clé p2");
        expect(lu.temperature && lu.t == 21.5f && lu.humidite && lu.h == 48.0f && lu.clim,
               "pièce : température, humidité, clim");
    }
    {
        PieceClimatLu lu;
        expect(piece("p0", "19||0", lu) && lu.temperature && !lu.humidite && std::isnan(lu.h) && !lu.clim,
               "pièce : humidité vide = pas de sonde, clim 0");
    }
    {
        PieceClimatLu lu;
        expect(piece("p4", "nan|abc|", lu) && lu.temperature && std::isnan(lu.t) && lu.humidite &&
                   std::isnan(lu.h) && !lu.clim,
               "pièce : « nan » ou illisible = sonde déclarée, valeur inconnue");
    }
    {
        PieceClimatLu lu;
        expect(piece("p1", "inf|-inf|1", lu) && std::isnan(lu.t) && std::isnan(lu.h) && lu.clim,
               "pièce : non fini = inconnu");
    }
    {
        PieceClimatLu lu;
        expect(piece("p3", "", lu) && !lu.temperature && !lu.humidite && !lu.clim && std::isnan(lu.t),
               "pièce : rien de déclaré (reste vide)");
        expect(piece("p3", "20", lu) && lu.temperature && !lu.humidite && !lu.clim,
               "pièce : champs absents = non déclarés");
        expect(piece("p3", "||1x", lu) && !lu.temperature && !lu.clim, "pièce : clim exactement « 1 »");
    }
    {
        // Dix pièces depuis l'ADR-0066 (lot A) : p5 à p9 lues ; « pn » (le nombre de pièces de
        // tab5_maj_tuiles) n'est pas une pièce.
        PieceClimatLu lu;
        expect(piece("p9", "20|50|1", lu) && lu.piece == 9 && lu.temperature && lu.clim, "pièce : p9, la dixième");
        expect(piece("p5", "18", lu) && lu.piece == 5, "pièce : p5, la sixième");
        lu.piece = 9;
        expect(!piece("pn", "8", lu) && lu.piece == 9, "pièce : « pn » n'est pas une pièce, rien changé");
        expect(!piece("pa", "20", lu) && !piece("p", "20", lu) && !piece("p00", "20", lu) &&
                   !piece("r0", "20", lu) && lu.piece == 9,
               "pièce : autre clé refusée");
    }
}

static ZoneGaucheLu gauche(const char* s) { return zone_gauche_lire(s, std::strlen(s)); }

static void test_zone_gauche() {
    constexpr uint8_t V = zone_gauche_bit(ZoneGauche::VOCAL);
    constexpr uint8_t G = zone_gauche_bit(ZoneGauche::GRAPHIQUE);
    constexpr uint8_t L = zone_gauche_bit(ZoneGauche::LECTEUR);
    {
        const ZoneGaucheLu z;
        expect(z.defaut == ZoneGauche::VOCAL && z.cycle == (V | G), "zone gauche : sans la clé, vocal puis graphique");
    }
    {
        const ZoneGaucheLu z = gauche("graphique|vocal|graphique");
        expect(z.defaut == ZoneGauche::GRAPHIQUE && z.cycle == (V | G), "zone gauche : graphique au départ, deux au tap");
    }
    {
        const ZoneGaucheLu z = gauche("vocal");
        expect(z.defaut == ZoneGauche::VOCAL && z.cycle == V, "zone gauche : rien au tap = le départ seul");
    }
    {
        const ZoneGaucheLu z = gauche("graphique|vocal");
        expect(z.cycle == (V | G), "zone gauche : le départ fait toujours partie du cycle");
    }
    {
        const ZoneGaucheLu z = gauche("");
        expect(z.defaut == ZoneGauche::VOCAL && z.cycle == V, "zone gauche : clé vide = le vocal seul");
    }
    {
        const ZoneGaucheLu z = gauche("radio|graphique|camera");
        expect(z.defaut == ZoneGauche::VOCAL && z.cycle == (V | G),
               "zone gauche : départ inconnu = vocal, code inconnu ignoré");
    }
    {
        const ZoneGaucheLu z = gauche("lecteur|graphique");
        expect(z.defaut == ZoneGauche::LECTEUR && z.cycle == (L | G), "zone gauche : lecteur lu et gardé (lot 2)");
    }
    {
        constexpr uint8_t C = zone_gauche_bit(ZoneGauche::CAPTEUR);
        const ZoneGaucheLu z = gauche("capteur|vocal|lecteur");
        expect(z.defaut == ZoneGauche::CAPTEUR && z.cycle == (C | V | L), "zone gauche : capteur lu et gardé (ADR-0054)");
    }
    {
        const ZoneGaucheLu z = gauche("Vocal|GRAPHIQUE| graphique|graphiques");
        expect(z.defaut == ZoneGauche::VOCAL && z.cycle == V, "zone gauche : codes exacts seulement");
    }
    {
        // Au-delà de kZoneGaucheChampsMax champs, la fin est ignorée.
        const ZoneGaucheLu z = gauche("vocal|vocal|vocal|vocal|vocal|vocal|vocal|vocal|graphique");
        expect(z.cycle == V, "zone gauche : champs au-delà du maximum ignorés");
    }
    {
        const ZoneGaucheLu z = zone_gauche_lire("graphique|vocalXYZ", 15);
        expect(z.defaut == ZoneGauche::GRAPHIQUE && z.cycle == (V | G), "zone gauche : lu sur n octets");
    }
    {
        const ZoneGaucheLu z = gauche("|||");
        expect(z.defaut == ZoneGauche::VOCAL && z.cycle == V, "zone gauche : champs vides");
    }
}

// ════════════════════════════════════════════════════════════════════════════
// 7. Clim
// ════════════════════════════════════════════════════════════════════════════

static int reglages(const char* s, ClimReglages& r, Champ& nom) {
    return clim_reglages_lire(s, std::strlen(s), r, nom);
}

static void test_clim_reglages() {
    {
        ClimReglages r;
        Champ nom;
        expect(reglages("17|31|1|°C|chdfebqsw|Salon", r, nom) == 6, "clim : six champs");
        expect(r.min == 17.0f && r.max == 31.0f && r.pas == 1.0f && !r.fahrenheit && r.recu,
               "clim : bornes, pas, °C");
        expect(std::strcmp(r.capacites, "chdfebqsw") == 0 && champ_vaut(nom, "Salon"), "clim : capacités et nom");
    }
    {
        ClimReglages r;
        std::strcpy(r.nom, "Ancien");
        Champ nom;
        expect(reglages("60|86|1|°F|cq", r, nom) == 5 && r.fahrenheit && nom.n == 0 && r.nom[0] == '\0',
               "clim : cinq champs, °F, nom vidé");
    }
    {
        ClimReglages r;
        Champ nom;
        expect(reglages("17|31|1|°C", r, nom) == 4 && !r.recu && r.min == 16.0f, "clim : moins de 5 champs, rien");
        expect(reglages("", r, nom) == 1 && !r.recu, "clim : vide, rien");
    }
    {
        ClimReglages r;
        Champ nom;
        reglages("16|30|0.5|°C|c|Salon|bis", r, nom);
        expect(champ_vaut(nom, "Salon|bis"), "clim : le nom prend tout le reste");
    }
    {
        ClimReglages r;
        Champ nom;
        reglages("-1e30|30|0.5|°C|c", r, nom);
        expect(r.min == 16.0f && r.max == 30.0f, "clim : borne hors plage ignorée (lot A)");
        reglages("30|16|0.5|°C|c", r, nom);
        expect(r.min == 16.0f && r.max == 30.0f, "clim : min ≥ max ignoré");
        reglages("nan|inf|nan|°C|c", r, nom);
        expect(r.min == 16.0f && r.max == 30.0f && r.pas == 0.5f, "clim : nan/inf = valeurs d'avant");
        reglages("-100|200|10|°C|c", r, nom);
        expect(r.min == -100.0f && r.max == 200.0f && r.pas == 10.0f, "clim : bornes et pas extrêmes acceptés");
        reglages("16|30|0|°C|c", r, nom);
        expect(r.pas == 10.0f, "clim : pas nul ignoré");
        reglages("16|30|11|°C|c", r, nom);
        expect(r.pas == 10.0f, "clim : pas > 10 ignoré");
        reglages("||||", r, nom);
        expect(r.min == 16.0f && r.max == 30.0f && r.pas == 10.0f && !r.fahrenheit && r.capacites[0] == '\0',
               "clim : champs vides = valeurs d'avant, aucune capacité");
    }
    {
        ClimReglages r;
        Champ nom;
        reglages("16|30|0.5|°C|C-h1d", r, nom);
        expect(std::strcmp(r.capacites, "hd") == 0, "clim : seules les minuscules sont gardées");
        reglages("16|30|0.5|°C|abcdefghijklmnopqrstuvwxyz", r, nom);
        expect(std::strlen(r.capacites) == 15, "clim : capacités bornées à 15 lettres");
    }
}

static void test_clim_etat() {
    auto lire = [](const char* s, ClimEtat& e) { clim_etat_lire(s, std::strlen(s), e); };
    {
        ClimEtat e;
        lire("21.5|20.8|cool|boost|auto|off", e);
        expect(e.consigne == 21.5f && e.piece == 20.8f && e.mode == "cool" && e.preset == "boost" &&
                   e.ventilation == "auto" && e.oscillation == "off",
               "clim état : six champs");
        lire("nan|x|heat", e);
        expect(std::isnan(e.consigne) && std::isnan(e.piece) && e.mode == "heat" && e.preset.empty() &&
                   e.oscillation.empty(),
               "clim état : nombres illisibles inconnus, modes absents vidés");
        lire("", e);
        expect(std::isnan(e.consigne) && e.mode.empty(), "clim état : vide");
        lire("inf|1e99", e);
        expect(std::isnan(e.consigne) && std::isnan(e.piece), "clim état : non fini = inconnu");
    }
    {
        ClimEtat e;
        lire("1|2|abcdefghijklmnopqrst|b|c|d|e", e);
        expect(e.mode.size() == kModeMax, "clim état : mode borné à 15 octets");
        expect(e.oscillation == "d|e", "clim état : le dernier champ prend le reste");
    }
}

// ════════════════════════════════════════════════════════════════════════════
// 8. Popup Température (tab5_maj_historique ; humidité : ADR-0047)
// ════════════════════════════════════════════════════════════════════════════

static Champ c_(const char* s) { return Champ{s, std::strlen(s)}; }

static Champ histo(const char* entete, const char* mesures, const char* prev, HistoriqueSerie& s) {
    return historique_lire(c_(entete), c_(mesures), c_(prev), s);
}

static void test_humidite_lire() {
    expect(humidite_lire(c_("48")) == 48 && humidite_lire(c_("47.6")) == 48 && humidite_lire(c_("0")) == 0 &&
               humidite_lire(c_("100")) == 100,
           "humidité : % arrondi");
    expect(humidite_lire(c_("")) == kHumiditeAucune && humidite_lire(c_("nan")) == kHumiditeAucune &&
               humidite_lire(c_("abc")) == kHumiditeAucune && humidite_lire(c_("inf")) == kHumiditeAucune,
           "humidité : vide, nan, illisible, non finie = aucune");
    expect(humidite_lire(c_("-1")) == kHumiditeAucune && humidite_lire(c_("100.4")) == kHumiditeAucune &&
               humidite_lire(c_("1e30")) == kHumiditeAucune,
           "humidité : hors de 0 à 100 = aucune");
}

static void test_historique() {
    static HistoriqueSerie s;  // ~2 Ko : hors de la pile
    {
        // Ce que pousse le package sans sonde d'humidité (6 champs) : l'écran d'avant.
        const Champ nom = histo("Serre|2026-06-15T07:00|60|1485|18.2|0", "17.1,16.8,17.5;16.9,16.6,17.2;;16.5,16.2,16.8",
                                "1500,19.4;1560,20.8,18.0,22.5;1620,22.1", s);
        expect(s.recue && champ_vaut(nom, "Serre") && s.nom[0] == '\0', "historique : nom rendu, pas copié");
        expect(s.debut_jour == jour_civil(2026, 6, 15) && s.debut_min == 420 && s.pas == 60 && s.maintenant == 1485 &&
                   s.actuel == 18.2f && !s.exterieur,
               "historique : en-tête");
        expect(!s.humidite && s.h_actuelle == kHumiditeAucune, "historique : 6 champs = pas d'humidité");
        expect(s.n == 4 && s.m[0].moy == 17.1f && s.m[0].mn == 16.8f && s.m[0].mx == 17.5f && std::isnan(s.m[2].moy) &&
                   std::isnan(s.m[2].mn) && s.m[3].mx == 16.8f && s.m[0].h_moy == kHumiditeAucune,
               "historique : créneaux, un vide");
        expect(s.np == 3 && s.p[0].minute == 1500 && s.p[0].moy == 19.4f && std::isnan(s.p[0].mn) &&
                   s.p[1].mn == 18.0f && s.p[1].mx == 22.5f && s.p[2].minute == 1620,
               "historique : prévision, mini et maxi d'un jour");
    }
    {
        // Avec une sonde d'humidité (ADR-0047) : 7e champ, trois champs de plus par créneau.
        histo("Bureau|2026-06-15T07:00|60|1485|22.8|0|45", "21.0,20.5,21.6,52,48,57;,,,55,50,61;19.9,19.5,20.4;", "", s);
        expect(s.humidite && s.h_actuelle == 45, "historique : humidité déclarée et actuelle");
        expect(s.n == 3 && s.m[0].h_moy == 52 && s.m[0].h_mn == 48 && s.m[0].h_mx == 57, "historique : humidité d'un créneau");
        expect(std::isnan(s.m[1].moy) && s.m[1].h_moy == 55 && s.m[1].h_mx == 61,
               "historique : humidité sans température dans un créneau");
        expect(s.m[2].moy == 19.9f && s.m[2].h_moy == kHumiditeAucune, "historique : température sans humidité");
        histo("Bureau|2026-06-15T07:00|60|1485|22.8|0|nan", "", "", s);
        expect(s.humidite && s.h_actuelle == kHumiditeAucune && s.n == 0, "historique : « nan » = déclarée, inconnue");
        histo("Bureau|2026-06-15T07:00|60|1485|22.8|0|", "", "", s);
        expect(!s.humidite, "historique : 7e champ vide = pas de sonde");
        histo("Bureau|2026-06-15T07:00|60|1485|22.8|1|150|x", "21,20,22,-5,101,abc", "", s);
        expect(s.exterieur && s.humidite && s.h_actuelle == kHumiditeAucune && s.m[0].h_moy == kHumiditeAucune &&
                   s.m[0].h_mn == kHumiditeAucune && s.m[0].h_mx == kHumiditeAucune && s.m[0].moy == 21.0f,
               "historique : humidités hors de 0 à 100 = aucune, la suite ignorée");
    }
    {
        // Bornes : date, pas, minutes, températures.
        histo("|2026-13-40T25:00|0|-5|1e30|0", "1e30,-2000,5", "", s);
        expect(s.debut_jour == jour_civil(2000, 1, 1) && s.debut_min == 0, "historique : date illisible = 2000-01-01 00:00");
        expect(s.pas == 60 && s.maintenant == 0 && std::isnan(s.actuel), "historique : pas, minute, actuel hors bornes");
        expect(std::isnan(s.m[0].moy) && std::isnan(s.m[0].mn) && s.m[0].mx == 5.0f, "historique : températures bornées");
        histo("x|2026-06-15T07:00|1441|abc|nan|0", "", "", s);
        expect(s.pas == 60 && s.maintenant == 0, "historique : pas > 1440, minute illisible");
        histo("x|2026-06-15T07:00|1440|1000000|20|0", "", "", s);
        expect(s.pas == 1440 && s.maintenant == 1000000, "historique : bornes hautes acceptées");
        histo("", "", "", s);
        expect(s.recue && s.n == 0 && s.np == 0 && s.pas == 60 && !s.humidite, "historique : tout vide");
    }
    {
        // Prévision hors de l'ordre ou illisible : sautée.
        histo("x|2026-06-15T07:00|60|10|20|0", "", "100,1;90,2;abc,3;-5,4;200,5;200,6;300", s);
        expect(s.np == 3 && s.p[0].minute == 100 && s.p[1].minute == 200 && s.p[1].moy == 5.0f && s.p[2].minute == 300 &&
                   std::isnan(s.p[2].moy),
               "historique : prévision hors de l'ordre ou illisible sautée");
    }
    {
        // Plafonds : 64 créneaux, 48 points.
        std::string m, p;
        for (int i = 0; i < 70; i++) m += "20,19,21;";
        for (int i = 0; i < 60; i++) p += std::to_string(100 + i) + ",20;";
        histo("x|2026-06-15T07:00|60|10|20|0", m.c_str(), p.c_str(), s);
        expect(s.n == kHistoriqueMesuresMax && s.np == kHistoriquePrevMax, "historique : 64 créneaux, 48 points au plus");
        // Remise à neuf : rien de la série d'avant ne reste.
        histo("y|2026-06-15T07:00|60|10|20|0", "", "", s);
        expect(s.n == 0 && s.np == 0 && std::isnan(s.m[0].moy), "historique : série remise à neuf");
    }
}

// ════════════════════════════════════════════════════════════════════════════
// 9. Lecteur de musique (ADR-0050)
// ════════════════════════════════════════════════════════════════════════════

static Champ ch(const char* s) { return Champ{s, s ? std::strlen(s) : 0}; }
static bool vaut(const Champ& c, const char* s) { return champ_est(c, s); }

static void test_lecteurs_lire() {
    LecteurListeLu l[kLecteursMax];
    int n = lecteurs_lire(ch("Salon|tv;Cuisine|speaker;Ampli|receiver;Tablette|"), l);
    expect(n == 4 && vaut(l[0].nom, "Salon") && l[0].genre == LecteurGenre::TV && l[1].genre == LecteurGenre::ENCEINTE &&
               l[2].genre == LecteurGenre::AMPLI && vaut(l[3].nom, "Tablette") && l[3].genre == LecteurGenre::AUTRE,
           "lecteurs : quatre lecteurs et leurs genres");
    n = lecteurs_lire(ch(";;A|tv;;B;"), l);
    expect(n == 2 && vaut(l[0].nom, "A") && vaut(l[1].nom, "B") && l[1].genre == LecteurGenre::AUTRE,
           "lecteurs : « ;; » sautés, genre absent = autre");
    n = lecteurs_lire(ch("a;b;c;d;e;f;g;h"), l);
    expect(n == kLecteursMax && vaut(l[5].nom, "f"), "lecteurs : kLecteursMax au plus");
    n = lecteurs_lire(ch("|tv"), l);
    expect(n == 1 && l[0].nom.n == 0 && l[0].genre == LecteurGenre::TV, "lecteurs : nom vide gardé");
    expect(lecteurs_lire(ch(""), l) == 0 && lecteurs_lire(Champ{nullptr, 0}, l) == 0, "lecteurs : vide = aucun");
    expect(lecteur_genre_lire(ch("TV")) == LecteurGenre::AUTRE, "lecteurs : genre sensible à la casse");
}

static void test_lecteur_etat() {
    LecteurEtatLu e;
    const char* p =
        "1|Salon|tv|playing|Bohemian Rhapsody|Queen|A Night at the Opera|Spotify|83.5|354|42|0|1|all|lspnvmar|"
        "/api/media_player_proxy/media_player.salon?token=abc&cache=12";
    expect(lecteur_etat_lire(ch(p), e), "état : lu");
    expect(e.actif == 1 && vaut(e.nom, "Salon") && e.genre == LecteurGenre::TV && e.etat == LecteurEtat::LECTURE,
           "état : index, nom, genre, état");
    expect(vaut(e.titre, "Bohemian Rhapsody") && vaut(e.artiste, "Queen") && vaut(e.album, "A Night at the Opera") &&
               vaut(e.app, "Spotify"),
           "état : textes");
    expect(e.position == 83.5f && e.duree == 354.0f && e.volume == 42 && e.muet == 0 && e.aleatoire == 1 &&
               e.repetition == LecteurRepetition::TOUT,
           "état : nombres et drapeaux");
    expect(e.fonctions == (LECTEUR_F_LECTURE | LECTEUR_F_POSITION | LECTEUR_F_PRECEDENT | LECTEUR_F_SUIVANT |
                           LECTEUR_F_VOLUME | LECTEUR_F_MUET | LECTEUR_F_ALEATOIRE | LECTEUR_F_REPETITION),
           "état : fonctions");
    expect(vaut(e.image, "/api/media_player_proxy/media_player.salon?token=abc&cache=12"), "état : image");

    // Image en dernier : elle prend le reste, « | » compris.
    lecteur_etat_lire(ch("0|A||paused||||||||||||http://x/a|b"), e);
    expect(e.etat == LecteurEtat::PAUSE && vaut(e.image, "http://x/a|b"), "état : image avec « | »");

    // Inconnus : « - », vides, illisibles, hors bornes, non finis.
    lecteur_etat_lire(ch("-1|T||idle|||||-|-|nan|-|-|-||"), e);
    expect(e.actif == -1 && e.etat == LecteurEtat::INACTIF && std::isnan(e.position) && std::isnan(e.duree) &&
               e.volume == -1 && e.muet == -1 && e.aleatoire == -1 && e.repetition == LecteurRepetition::INCONNUE &&
               e.fonctions == 0 && e.image.n == 0,
           "état : champs inconnus");
    lecteur_etat_lire(ch("9|T||on|||||-5|1e99|101|2|x|ONE|zz"), e);
    expect(e.actif == -1 && e.etat == LecteurEtat::INACTIF && std::isnan(e.position) && std::isnan(e.duree) &&
               e.volume == -1 && e.muet == -1 && e.aleatoire == -1 && e.repetition == LecteurRepetition::INCONNUE &&
               e.fonctions == 0,
           "état : hors bornes = inconnu");
    lecteur_etat_lire(ch("2|T||playing|||||10|0|100|1|0|one|o"), e);
    expect(e.actif == 2 && std::isnan(e.duree) && e.position == 10.0f && e.volume == 100 && e.muet == 1 &&
               e.aleatoire == 0 && e.repetition == LecteurRepetition::UNE && e.fonctions == LECTEUR_F_ALLUMER,
           "état : durée 0 = direct, bornes atteintes");
    lecteur_etat_lire(ch("0|T||playing|||||||49.6"), e);
    expect(e.volume == 50, "état : volume arrondi");

    // Payload court : moins de quatre champs, rien.
    expect(!lecteur_etat_lire(ch("0|T|tv"), e) && e.etat == LecteurEtat::AUCUN, "état : trois champs refusés");
    expect(!lecteur_etat_lire(ch(""), e) && e.etat == LecteurEtat::AUCUN, "état : vide = aucun lecteur");
    expect(lecteur_etat_lire(ch("0|T||off"), e) && e.etat == LecteurEtat::ETEINT && e.titre.n == 0 && e.image.n == 0,
           "état : quatre champs suffisent");

    // États de HA.
    expect(lecteur_etat_code(ch("buffering")) == LecteurEtat::CHARGEMENT &&
               lecteur_etat_code(ch("standby")) == LecteurEtat::VEILLE &&
               lecteur_etat_code(ch("unavailable")) == LecteurEtat::INDISPONIBLE &&
               lecteur_etat_code(ch("unknown")) == LecteurEtat::INDISPONIBLE &&
               lecteur_etat_code(ch("")) == LecteurEtat::INDISPONIBLE,
           "état : codes de HA");
    expect(lecteur_fonctions_lire(ch("llx")) == LECTEUR_F_LECTURE && lecteur_fonctions_lire(Champ{nullptr, 3}) == 0,
           "état : lettres répétées ou inconnues");
}

static void test_lecteur_position() {
    LecteurEtatLu e;
    lecteur_etat_lire(ch("0|T||playing|||||100|200"), e);
    expect(lecteur_position(e, 5.0f) == 105.0f, "position : avancée en lecture");
    expect(lecteur_position(e, 500.0f) == 200.0f, "position : jamais au-delà de la durée");
    expect(lecteur_position(e, -3.0f) == 100.0f && lecteur_position(e, NAN) == 100.0f, "position : écoulé faux ignoré");
    lecteur_etat_lire(ch("0|T||paused|||||100|200"), e);
    expect(lecteur_position(e, 5.0f) == 100.0f, "position : figée en pause");
    lecteur_etat_lire(ch("0|T||playing|||||100|"), e);
    expect(lecteur_position(e, 5.0f) == 105.0f, "position : direct, sans borne de durée");
    lecteur_etat_lire(ch("0|T||playing|||||-|200"), e);
    expect(std::isnan(lecteur_position(e, 5.0f)), "position : inconnue");
    lecteur_etat_lire(ch("0|T||playing|||||999999|"), e);
    expect(lecteur_position(e, 1e30f) == kLecteurDureeMax, "position : bornée");
}

static void test_lecteur_temps() {
    char b[16];
    expect(lecteur_temps_texte(0.0f, b, sizeof(b)) && std::strcmp(b, "0:00") == 0, "temps : 0:00");
    expect(lecteur_temps_texte(83.9f, b, sizeof(b)) && std::strcmp(b, "1:23") == 0, "temps : 1:23");
    expect(lecteur_temps_texte(3599.0f, b, sizeof(b)) && std::strcmp(b, "59:59") == 0, "temps : 59:59");
    expect(lecteur_temps_texte(3725.0f, b, sizeof(b)) && std::strcmp(b, "1:02:05") == 0, "temps : 1:02:05");
    expect(lecteur_temps_texte(NAN, b, sizeof(b)) && std::strcmp(b, "-:--") == 0, "temps : inconnu");
    expect(lecteur_temps_texte(-1.0f, b, sizeof(b)) && std::strcmp(b, "-:--") == 0, "temps : négatif");
    expect(lecteur_temps_texte(2e6f, b, sizeof(b)) && std::strcmp(b, "-:--") == 0, "temps : hors bornes");
    expect(lecteur_temps_texte(kLecteurDureeMax, b, sizeof(b)) && std::strcmp(b, "277:46:40") == 0, "temps : maximum");
    char petit[4];
    expect(!lecteur_temps_texte(83.0f, petit, sizeof(petit)) && petit[0] == '\0', "temps : tampon trop petit");
    expect(!lecteur_temps_texte(83.0f, nullptr, 0), "temps : pas de tampon");
}

static void test_ha_base_depuis_hote() {
    char b[64];
    expect(ha_base_depuis_hote("192.0.2.10", b, sizeof(b)) && std::strcmp(b, "http://192.0.2.10:8123") == 0,
           "base : IPv4");
    expect(ha_base_depuis_hote("fd00::1", b, sizeof(b)) && std::strcmp(b, "http://[fd00::1]:8123") == 0, "base : IPv6");
    expect(!ha_base_depuis_hote("", b, sizeof(b)) && b[0] == '\0', "base : adresse vide refusée");
    expect(!ha_base_depuis_hote(nullptr, b, sizeof(b)) && b[0] == '\0', "base : adresse nulle refusée");
    expect(!ha_base_depuis_hote("fe80::1%eth0", b, sizeof(b)) && b[0] == '\0', "base : zone IPv6 refusée");
    expect(!ha_base_depuis_hote("ha.local/x", b, sizeof(b)), "base : nom ou chemin refusé");
    char petit[10];
    expect(!ha_base_depuis_hote("192.0.2.10", petit, sizeof(petit)) && petit[0] == '\0', "base : tampon trop petit");
    expect(!ha_base_depuis_hote("1111:2222:3333:4444:5555:6666:7777:8888:9999:a", b, sizeof(b)),
           "base : adresse trop longue");
}

static void test_ha_image_url() {
    char u[kLecteurUrlMax];
    auto url = [&](const char* image, const char* base) { return ha_image_url(ch(image), base, u, sizeof(u)); };
    expect(url("/api/media_player_proxy/media_player.x?token=a", "http://192.0.2.10:8123") &&
               std::strcmp(u, "http://192.0.2.10:8123/api/media_player_proxy/media_player.x?token=a") == 0,
           "url : chemin relatif");
    expect(url("api/x", "http://h:8123/") && std::strcmp(u, "http://h:8123/api/x") == 0, "url : « / » ajouté et retiré");
    expect(url("https://i.scdn.co/image/ab67", nullptr) && std::strcmp(u, "https://i.scdn.co/image/ab67") == 0,
           "url : URL complète sans base");
    expect(!url("/api/x", "") && u[0] == '\0', "url : base vide refusée");
    expect(!url("/api/x", "ftp://h") && u[0] == '\0', "url : base sans http refusée");
    expect(!url("", "http://h") && !url(nullptr, "http://h"), "url : image vide refusée");
    expect(!url("/a b", "http://h") && u[0] == '\0', "url : espace refusé");
    expect(!url("/a\nb", "http://h"), "url : saut de ligne refusé");
    const std::string zero("/a\0b", 4);
    expect(!ha_image_url(Champ{zero.data(), zero.size()}, "http://h", u, sizeof(u)), "url : zéro refusé");
    char petit[12];
    expect(!ha_image_url(ch("/abcdef"), "http://h", petit, sizeof(petit)) && petit[0] == '\0',
           "url : tampon trop petit");
}

// ════════════════════════════════════════════════════════════════════════════
// 9 bis. Musique de toute la maison (ADR-0067)
// ════════════════════════════════════════════════════════════════════════════

static void test_musique_pieces() {
    MusiquePiecesLues p;
    // Le format de packages/tab5_musique.yaml : Music Assistant, le salon montré mène un
    // groupe avec la cuisine, la TV éteinte seule.
    int n = musique_pieces_lire(ch("Salon|e|j|45|0|0|vmogst|Le vent du large — Les Marées;"
                                   "Cuisine|e|j|30|1|0|vmgt|Le vent du large — Les Marées;"
                                   "TV Samsung|t|e||0|-1|o|"),
                                ch("1|0|12|Sous la pluie — Les Marées"), p);
    expect(n == 3 && p.ma && p.montre == 0 && p.file == 12 && vaut(p.suivant, "Sous la pluie — Les Marées"),
           "pièces : contexte");
    expect(p.pieces[0].index == 0 && vaut(p.pieces[0].nom, "Salon") && p.pieces[0].genre == MusiqueGenre::ENCEINTE &&
               p.pieces[0].etat == MusiqueEtat::LECTURE && p.pieces[0].volume == 45 && p.pieces[0].muet == 0 &&
               p.pieces[0].groupe == 0 && vaut(p.pieces[0].titre, "Le vent du large — Les Marées"),
           "pièces : la première");
    expect(p.pieces[0].fonctions == (MUSIQUE_F_VOLUME | MUSIQUE_F_MUET | MUSIQUE_F_MARCHE | MUSIQUE_F_GROUPE |
                                     MUSIQUE_F_SOURCE | MUSIQUE_F_TRANSFERT),
           "pièces : fonctions");
    // Lettres en double ou inconnues ignorées, majuscules comprises ; vide ou absent = aucune.
    expect(musique_fonctions_lire(ch("ttxVg")) == (MUSIQUE_F_TRANSFERT | MUSIQUE_F_GROUPE) &&
               musique_fonctions_lire(ch("")) == 0 && musique_fonctions_lire(Champ{nullptr, 3}) == 0,
           "pièces : fonctions inconnues ignorées");
    expect(p.pieces[1].muet == 1 && p.pieces[2].genre == MusiqueGenre::TV && p.pieces[2].etat == MusiqueEtat::ETEINT &&
               p.pieces[2].volume == -1 && p.pieces[2].groupe == -1 && p.pieces[2].fonctions == MUSIQUE_F_MARCHE &&
               p.pieces[2].titre.n == 0,
           "pièces : volume inconnu, seule, éteinte");
    expect(musique_membres(p, 0) == 1 && musique_membres(p, 1) == 0 && musique_membres(p, 2) == 0 &&
               musique_membres(p, 7) == 0 && musique_membres(p, -1) == 0,
           "pièces : « + 1 » pour le meneur seulement");
    expect(musique_meme_groupe(p, 0, 1) && musique_meme_groupe(p, 1, 0) && !musique_meme_groupe(p, 0, 2) &&
               !musique_meme_groupe(p, 2, 2) && !musique_meme_groupe(p, 0, 0),
           "pièces : même groupe");
    expect(musique_piece(p, 2) == &p.pieces[2] && musique_piece(p, 3) == nullptr && musique_piece(p, -1) == nullptr,
           "pièces : par index");

    // Le titre en dernier prend le reste ; les enregistrements vides gardent leur rang.
    n = musique_pieces_lire(ch("A|e|j|||||x|y;;B|g|p"), ch("0|2"), p);
    expect(n == 2 && vaut(p.pieces[0].titre, "x|y") && p.pieces[1].index == 2 && vaut(p.pieces[1].nom, "B") &&
               p.pieces[1].genre == MusiqueGenre::GROUPE && p.pieces[1].etat == MusiqueEtat::PAUSE && !p.ma &&
               p.montre == 2 && p.file == 0 && p.suivant.n == 0,
           "pièces : titre avec « | », rang gardé, contexte court");
    // Huit rangs au plus ; un meneur ou un lecteur montré qui n'existe pas vaut -1.
    n = musique_pieces_lire(ch("a;b;c;d;e;f;g;h;i;j"), ch("1|9|x|"), p);
    expect(n == kMusiquePiecesMax && vaut(p.pieces[7].nom, "h") && p.montre == -1 && p.file == 0,
           "pièces : huit au plus, index hors bornes");
    n = musique_pieces_lire(ch("A|e|r|50|0|1|v;;C|e|r|50|0|5|v"), ch("1|1"), p);
    expect(n == 2 && p.pieces[0].groupe == -1 && p.pieces[1].groupe == -1 && p.montre == -1,
           "pièces : meneur absent ou rang vide = -1");
    // Inconnus : lettres, nombres illisibles, non finis, hors bornes.
    musique_pieces_lire(ch("X|z|q|101|2|-1|xyz|;Y|TV|J|nan|1|abc|vv|;Z|e|i|49.6|0|3|v|"), ch("2|-1|-4"), p);
    expect(p.pieces[0].genre == MusiqueGenre::AUTRE && p.pieces[0].etat == MusiqueEtat::INDISPONIBLE &&
               p.pieces[0].volume == -1 && p.pieces[0].muet == -1 && p.pieces[0].groupe == -1 &&
               p.pieces[0].fonctions == 0 && p.pieces[1].genre == MusiqueGenre::AUTRE &&
               p.pieces[1].etat == MusiqueEtat::INDISPONIBLE && p.pieces[1].volume == -1 &&
               p.pieces[1].fonctions == MUSIQUE_F_VOLUME && p.pieces[2].volume == 50 && p.pieces[2].groupe == -1,
           "pièces : champs inconnus");
    expect(!p.ma && p.montre == -1 && p.file == 0, "pièces : contexte illisible");
    // Vide : aucune pièce, sans Music Assistant.
    expect(musique_pieces_lire(ch(""), ch(""), p) == 0 && !p.ma && p.montre == -1 &&
               musique_pieces_lire(Champ{nullptr, 0}, Champ{nullptr, 0}, p) == 0,
           "pièces : vide");
    expect(musique_pieces_lire(ch(";"), ch("1|-1|0|"), p) == 0 && p.ma, "pièces : aucune, Music Assistant présent");
}

static void test_musique_liste() {
    MusiqueListeLue l;
    int n = musique_liste_lire(
        ch("alb|Albums|1|1|0"),
        ch("Carnets de voyage|Les Marées|a|library://album/12|http://192.0.2.10:8095/imageproxy/ab?size=160&fmt=png;"
           "Le vent du large|Les Marées|t|library://track/7|;"
           "Radio Jazz||d|library://radio/2|https://upload.wikimedia.org/a%3Bb.png"),
        l);
    expect(n == 3 && l.vue == MusiqueVue::ALBUMS && vaut(l.titre, "Albums") && l.page == 1 && l.suite && !l.retour,
           "liste : contexte");
    expect(vaut(l.elements[0].nom, "Carnets de voyage") && vaut(l.elements[0].sous, "Les Marées") &&
               l.elements[0].genre == MusiqueElementGenre::ALBUM && vaut(l.elements[0].ref, "library://album/12") &&
               vaut(l.elements[0].image, "http://192.0.2.10:8095/imageproxy/ab?size=160&fmt=png"),
           "liste : un album");
    expect(l.elements[1].genre == MusiqueElementGenre::TITRE && l.elements[1].image.n == 0 &&
               l.elements[2].genre == MusiqueElementGenre::RADIO && l.elements[2].sous.n == 0 &&
               vaut(l.elements[2].image, "https://upload.wikimedia.org/a%3Bb.png"),
           "liste : un titre sans pochette, une radio");
    expect(!musique_element_jouable(l.elements[0]) && musique_element_conteneur(l.elements[0]) &&
               musique_element_jouable(l.elements[1]) && !musique_element_conteneur(l.elements[1]) &&
               musique_element_jouable(l.elements[2]),
           "liste : jouer ou ouvrir");

    // Image en dernier : elle prend le reste ; vides sautés ; dix au plus.
    n = musique_liste_lire(ch("det|Les Marées|0|0|1"), ch(";;A||t|library://track/1|http://x/a|b;;"), l);
    expect(n == 1 && l.vue == MusiqueVue::DETAIL && l.retour && !l.suite && vaut(l.elements[0].image, "http://x/a|b"),
           "liste : image avec « | », vides sautés");
    n = musique_liste_lire(ch("fav"), ch("a;b;c;d;e;f;g;h;i;j;k;l"), l);
    expect(n == kMusiqueElementsMax && vaut(l.elements[9].nom, "j") && l.vue == MusiqueVue::FAVORIS && l.titre.n == 0 &&
               l.page == 0 && l.elements[9].genre == MusiqueElementGenre::AUTRE && l.elements[9].ref.n == 0,
           "liste : dix au plus, contexte court");

    // Podcasts : un podcast s'ouvre, un épisode se joue.
    musique_liste_lire(ch("pod|Podcasts|0|0|0"),
                       ch("Science||o|library://podcast/3|;Épisode 12||o|library://podcast_episode/40|"), l);
    expect(musique_element_conteneur(l.elements[0]) && !musique_element_jouable(l.elements[0]) &&
               musique_element_jouable(l.elements[1]) && !musique_element_conteneur(l.elements[1]),
           "liste : podcast et épisode");
    // Sources : le rang ; ni jouer ni ouvrir (la tablette envoie « source »).
    musique_liste_lire(ch("src|Salon|0|0|1"), ch("HDMI 1||s|0|;Bluetooth||s|12|;Trop||s|1234|;Lettre||s|a|"), l);
    expect(l.vue == MusiqueVue::SOURCES && vaut(l.elements[1].ref, "12") && l.elements[2].ref.n == 0 &&
               l.elements[3].ref.n == 0 && !musique_element_jouable(l.elements[0]) &&
               !musique_element_conteneur(l.elements[0]),
           "liste : sources");
    // Erreur : la phrase dans le titre.
    n = musique_liste_lire(ch("err|Music Assistant ne répond pas|0|0|0"), ch(""), l);
    expect(n == 0 && l.vue == MusiqueVue::ERREUR && vaut(l.titre, "Music Assistant ne répond pas"), "liste : erreur");
    // Inconnus et vides.
    musique_liste_lire(ch("zz|T|-3|2|x"), ch(""), l);
    expect(l.vue == MusiqueVue::INCONNUE && l.page == 0 && !l.suite && !l.retour, "liste : contexte illisible");
    expect(musique_liste_lire(Champ{nullptr, 0}, Champ{nullptr, 0}, l) == 0 && l.vue == MusiqueVue::INCONNUE,
           "liste : vide");
}

static void test_musique_refs() {
    auto ok = [](const char* r) { return musique_ref_valide(ch(r), MusiqueElementGenre::ALBUM); };
    expect(ok("library://album/12") && ok("ytmusic://playlist/PLabc-_x") && ok("spotify_2://track/a.b%20c") &&
               ok("a://b"),
           "ref : URI de Music Assistant");
    expect(!ok("") && !ok("library:/album") && !ok("://x") && !ok("Library://x") && !ok("library://") &&
               !ok("library://a b") && !ok("library://a|b") && !ok("library://a;b") && !ok("library://a\tb") &&
               !ok("http//x"),
           "ref : refusées (la règle de HA)");
    const std::string longue = "library://" + std::string(kMusiqueRefMax, 'a');
    expect(!musique_ref_valide(Champ{longue.data(), longue.size()}, MusiqueElementGenre::TITRE) &&
               musique_ref_valide(Champ{longue.data(), kMusiqueRefMax}, MusiqueElementGenre::TITRE),
           "ref : 160 octets au plus");
    expect(musique_ref_valide(ch("0"), MusiqueElementGenre::SOURCE) &&
               musique_ref_valide(ch("999"), MusiqueElementGenre::SOURCE) &&
               !musique_ref_valide(ch("library://x"), MusiqueElementGenre::SOURCE) &&
               !musique_ref_valide(ch("-1"), MusiqueElementGenre::SOURCE),
           "ref : rang d'une source");
    expect(std::strcmp(musique_vue_code(MusiqueVue::ARTISTES), "art") == 0 &&
               musique_vue_lire(ch("rec")) == MusiqueVue::RECENTS && musique_vue_lire(ch("")) == MusiqueVue::INCONNUE &&
               musique_vue_lire(ch("plf")) == MusiqueVue::PLAYLISTS_FAVORITES &&
               std::strcmp(musique_vue_code(MusiqueVue::PLAYLISTS_FAVORITES), "plf") == 0 &&
               musique_vue_lire(ch("err")) == MusiqueVue::ERREUR,
           "vues : codes de l'événement");
}

// ════════════════════════════════════════════════════════════════════════════
// 10. Popup Caméras (tab5_maj_cameras, ADR-0049)
// ════════════════════════════════════════════════════════════════════════════

static void test_cameras_lire() {
    CameraLue c[kCamerasMax];
    auto lire = [&c](const std::string& s) { return cameras_lire(Champ{s.data(), s.size()}, c); };
    expect(lire("") == 0, "caméras : payload vide = aucune");
    const std::string deux = "Entrée|/api/camera_proxy/camera.entree?token=abc;Jardin|/api/camera_proxy/camera.jardin?token=def";
    expect(lire(deux) == 2 && champ_vaut(c[0].nom, "Entrée") &&
               champ_vaut(c[0].image, "/api/camera_proxy/camera.entree?token=abc") && champ_vaut(c[1].nom, "Jardin"),
           "caméras : deux caméras dans l'ordre");
    expect(lire(";;Garage|;|/img.jpg;Cour|/cour.jpg;") == 2 && c[0].nom.n == 0 && champ_vaut(c[0].image, "/img.jpg") &&
               champ_vaut(c[1].nom, "Cour"),
           "caméras : sans image sautée, nom vide gardé");
    expect(lire("Seule") == 0, "caméras : un nom sans image = aucune");
    expect(lire("A|/a|Salon|0|champ en trop") == 1 && champ_vaut(c[0].image, "/a") && champ_vaut(c[0].piece, "Salon") &&
               c[0].hors_ligne == 0,
           "caméras : champ en trop ignoré");
    std::string vingt;
    for (int i = 0; i < 20; i++) vingt += "C" + std::to_string(i) + "|/c" + std::to_string(i) + ";";
    expect(lire(vingt) == kCamerasMax && champ_vaut(c[kCamerasMax - 1].nom, "C15"), "caméras : 16 au plus");
}

// ADR-0057 : la pièce (area_name) et « hors ligne depuis » ; un blueprint d'avant
// (« nom|image ») reste lisible.
static void test_cameras_pieces() {
    CameraLue c[kCamerasMax];
    int np = -1;
    auto lire = [&c, &np](const std::string& s) { return cameras_lire(Champ{s.data(), s.size()}, c, &np); };
    expect(lire("") == 0 && np == 0, "pièces : aucune caméra, aucune pièce");
    expect(lire("A|/a;B|/b") == 2 && np == 1 && c[0].piece.n == 0 && c[1].piece_i == 0 && c[0].hors_ligne == 0,
           "pièces : blueprint d'avant, une seule pièce (vide)");
    expect(lire("A|/a|Jardin;B|/b|Entrée;C|/c|Jardin;D|/d") == 4 && np == 3 && c[0].piece_i == 0 &&
               c[1].piece_i == 1 && c[2].piece_i == 0 && c[3].piece_i == 2 && champ_vaut(c[1].piece, "Entrée"),
           "pièces : ordre de la première caméra, la pièce vide en dernier");
    expect(lire("D|/d|;A|/a|Jardin") == 2 && np == 2 && c[0].piece_i == 1 && c[1].piece_i == 0,
           "pièces : la pièce vide en dernier même si sa caméra est la première");
    expect(lire("A|/a|Jardin;B|/b|Jardin") == 2 && np == 1, "pièces : toutes dans la même pièce = une");
    expect(lire("A|/a|jardin;B|/b|Jardin") == 2 && np == 2, "pièces : comparées à l'octet près (casse)");
    expect(lire("Porte||Entrée|1760000000;Cour|/c|Cour|") == 2 && c[0].image.n == 0 &&
               c[0].hors_ligne == 1760000000u && c[1].hors_ligne == 0,
           "hors ligne : gardée sans image, horodatage lu ; vide = en ligne");
    expect(lire("A|/a||abc;B|/b||-5;C|/c||99999999999") == 3 && c[0].hors_ligne == 0 && c[1].hors_ligne == 0 &&
               c[2].hors_ligne == 0,
           "hors ligne : illisible, négatif ou trop grand = en ligne");
    expect(lire("A||Salon|0") == 0, "hors ligne : 0 sans image = sautée");
}

// ADR-0073 : le cinquième champ autorise la vidéo ; absent ou autre chose que « 1 » = images fixes.
static void test_cameras_video() {
    CameraLue c[kCamerasMax];
    auto lire = [&c](const std::string& s) { return cameras_lire(Champ{s.data(), s.size()}, c); };
    expect(lire("A|/a|Salon||1;B|/b|Salon||;C|/c|Salon||0;D|/d|Salon||oui;E|/e|Salon;F|/f") == 6 && c[0].video && !c[1].video &&
               !c[2].video && !c[3].video && !c[4].video && !c[5].video,
           "vidéo : seul « 1 » l'autorise, absent ou illisible = images fixes");
    expect(lire("A|/a|Salon|1760000000|1;B|/b||0|1") == 2 && c[0].hors_ligne == 1760000000u && c[0].video && c[1].video,
           "vidéo : champ lu après l'heure de mise hors ligne, pièce vide comprise");
    expect(lire("A|/a|Salon||1|en trop") == 1 && c[0].video, "vidéo : champ en trop ignoré");
}

static void test_camera_flux_url() {
    char u[kCameraUrlMax];
    auto url = [&u](const char* image, const char* base) {
        return camera_flux_url(Champ{image, image ? std::strlen(image) : 0}, base, u, sizeof(u));
    };
    expect(url("/api/camera_proxy/camera.entree?token=abc", "http://192.0.2.10:8123") &&
               std::strcmp(u, "http://192.0.2.10:8123/api/camera_proxy_stream/camera.entree?token=abc") == 0,
           "flux : le chemin du proxy devient celui du flux, jeton gardé, rien d'ajouté");
    expect(url("https://ha.example.com/api/camera_proxy/camera.x?token=t", "") &&
               std::strcmp(u, "https://ha.example.com/api/camera_proxy_stream/camera.x?token=t") == 0,
           "flux : URL complète, sans base");
    expect(url("/api/camera_proxy/camera.x", "https://ha.maison:8123/") &&
               std::strcmp(u, "https://ha.maison:8123/api/camera_proxy_stream/camera.x") == 0,
           "flux : « / » final de la base retiré, pas de jeton");
    expect(!url("/api/camera_proxy_stream/camera.x?token=t", "http://h:8123") && u[0] == '\0',
           "flux : une URL déjà de flux n'est pas refaite");
    expect(!url("/local/porte.jpg", "http://h:8123") && u[0] == '\0', "flux : une image qui n'est pas du proxy n'a pas de flux");
    expect(!url("/api/camera_proxy/camera.x?token=t&width=960&height=540", "http://h:8123") && u[0] == '\0',
           "flux : « width= » refusé (le flux l'ignore)");
    expect(!url("/api/camera_proxy/camera.x?token=t", "") && !url("", "http://h:8123") && !url(nullptr, "http://h:8123"),
           "flux : sans base pour un chemin, ou image vide, refusé");
    expect(!url("/api/camera_proxy/camera.x y", "http://h:8123"), "flux : espace refusé");
    // Le chemin s'allonge de sept caractères : à une octet près du tampon.
    const char* image = "/api/camera_proxy/camera.x?token=t";
    const std::string attendu = "http://h:8123/api/camera_proxy_stream/camera.x?token=t";
    char juste[64];
    expect(camera_flux_url(Champ{image, std::strlen(image)}, "http://h:8123", juste, attendu.size() + 1) && attendu == juste,
           "flux : tient pile dans le tampon");
    expect(!camera_flux_url(Champ{image, std::strlen(image)}, "http://h:8123", juste, attendu.size()) && juste[0] == '\0',
           "flux : un octet de moins, vidé");
}

static void test_camera_url() {
    char u[kCameraUrlMax];
    auto url = [&u](const char* image, const char* base, int l = 960, int h = 540) {
        return camera_url(Champ{image, image ? std::strlen(image) : 0}, base, l, h, u, sizeof(u));
    };
    expect(url("/api/camera_proxy/camera.entree?token=abc", "http://192.0.2.10:8123") &&
               std::strcmp(u, "http://192.0.2.10:8123/api/camera_proxy/camera.entree?token=abc&width=960&height=540") ==
                   0,
           "url : chemin du proxy, taille ajoutée avec &");
    expect(url("/api/camera_proxy/camera.x", "https://ha.maison:8123/") &&
               std::strcmp(u, "https://ha.maison:8123/api/camera_proxy/camera.x?width=960&height=540") == 0,
           "url : « / » final de la base retiré, taille ajoutée avec ?");
    expect(url("local/porte.jpg", "http://h:8123") && std::strcmp(u, "http://h:8123/local/porte.jpg") == 0,
           "url : « / » ajouté, pas de taille hors du proxy");
    expect(url("http://cam.lan/snap.jpg", "") && std::strcmp(u, "http://cam.lan/snap.jpg") == 0,
           "url : URL complète telle quelle, sans base");
    expect(url("/api/camera_proxy/camera.x?width=640&height=360", "http://h:8123") &&
               std::strcmp(u, "http://h:8123/api/camera_proxy/camera.x?width=640&height=360") == 0,
           "url : taille déjà donnée gardée");
    expect(url("/api/camera_proxy/camera.x", "http://h:8123", 0, 540) &&
               std::strcmp(u, "http://h:8123/api/camera_proxy/camera.x") == 0,
           "url : sans largeur, pas de taille");
    expect(!url("/api/camera_proxy/camera.x", "") && u[0] == '\0', "url : chemin sans base refusé");
    expect(!url("/api/camera_proxy/camera.x", nullptr), "url : base nulle refusée");
    expect(!url("/api/camera_proxy/camera.x", "ftp://h"), "url : base hors http refusée");
    expect(!url("", "http://h:8123") && !url(nullptr, "http://h:8123"), "url : image vide refusée");
    expect(!url("/a b.jpg", "http://h:8123") && u[0] == '\0', "url : espace refusé");
    expect(!url("/a.jpg\r\nX: y", "http://h:8123"), "url : saut de ligne refusé");
    const std::string zero("/a\0b", 4);
    expect(!camera_url(Champ{zero.data(), zero.size()}, "http://h:8123", 960, 540, u, sizeof(u)), "url : zéro refusé");
    std::string longue = "/";
    longue += std::string(kCameraUrlMax, 'a');
    expect(!url(longue.c_str(), "http://h:8123") && u[0] == '\0', "url : trop longue, vidée");
    char petit[8];
    expect(!camera_url(Champ{"/a", 2}, "http://h", 1, 1, petit, sizeof(petit)) && petit[0] == '\0',
           "url : tampon trop petit, vidé");
}

// ════════════════════════════════════════════════════════════════════════════
// Payloads tels que HA les envoie : mêmes sorties qu'avant les correctifs du lot F
// ════════════════════════════════════════════════════════════════════════════

static void test_payloads_ha() {
    // Heures (packages/tab5_push.yaml, section 8 ; identique dans la 3.7.0) :
    // « i|HH:00|condition|temp|pluvio; » × 5, nombres écrits par Jinja après `| float(0)`,
    // créneau sans prévision = « i|00:00|unknown|0|0; ».
    HourForecastData h[15];
    vider(h);
    const char* heures =
        "5|14:00|partlycloudy|21.5|0.0;6|15:00|rainy|-3.0|1.2;7|16:00|clear-night|0.30000000000000004|1e-05;"
        "8|00:00|unknown|0|0;9|18:00|sunny|104.0|0.0;";
    int ign = previsions_heures_lire(heures, h);
    expect(ign == 0 && previsions_premier_creneau(heures) == 5, "HA heures : rien d'ignoré, bloc 5");
    expect(h[5].heure_texte == "14:00" && h[5].condition == "partlycloudy" && h[5].temp == 21.5f && h[5].pluvio == 0.0f &&
               h[6].temp == -3.0f && h[6].pluvio == static_cast<float>(1.2) &&
               h[7].temp == static_cast<float>(0.30000000000000004) && h[7].pluvio == static_cast<float>(1e-05) &&
               h[8].heure_texte == "00:00" && h[8].condition == "unknown" && h[8].temp == 0.0f && h[9].temp == 104.0f,
           "HA heures : mêmes valeurs qu'avec atoi/atof");

    // Jours (section 5) : « i|nom|condition|tmin|tmax|repos|dimanche|passé|heures; » × 15.
    DayForecastData d[15];
    vider(d);
    int32_t ancre = -7;
    g_now = 1790000000;
    ign = previsions_jours_lire(
        "0|Auj|rainy|8.5|15.0|0|0|0|08:00-16:00;1|Mar|sunny|-2.0|4.0|1|0|0|;14|Dim|unknown|0|0|1|1|1|;", d, ancre);
    expect(ign == 0 && ancre == local_day_number_today() && d[0].nom_jour == "Auj" && d[0].tmin == 8.5f &&
               d[0].tmax == 15.0f && d[0].heures_ouverture == "08:00-16:00" && d[1].tmin == -2.0f && d[1].est_repos &&
               d[14].condition == "unknown" && d[14].est_dimanche && d[14].est_passe && d[14].tmax == 0.0f,
           "HA jours : mêmes valeurs qu'avec atoi/atof, ancre posée");

    // Vigilance (script tab5_push_alertes) : code de pluie, globale, 11 phénomènes, jamais vides.
    VigilanceLue v;
    VigilanceActive a[kVigilanceActivesMax];
    vigilance_lire("@2,1790000600|Orange|Vert|Orange|Jaune|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert", v);
    const int n = vigilance_actives(v, a);
    expect(std::strcmp(v.champs[0], "@2,1790000600") == 0 && vigilance_niveau(v.champs[1]) == NiveauVigilance::ORANGE &&
               n == 2 && a[0].phenomene == 1 && a[1].phenomene == 2 && std::strcmp(v.champs[12], "Vert") == 0,
           "HA vigilance : 13 champs à leur place");
    vigilance_lire("@-1,0|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert", v);
    expect(std::strcmp(v.champs[0], "@-1,0") == 0 && v.champs[11][0] == '\0' && vigilance_actives(v, a) == 0,
           "HA vigilance : forme Météo-France (11 champs)");

    // Codes de pluie (packages/tab5_meteo_sources.yaml) autres que « @-1,0 » : inchangés.
    PluiePhrase p = pluie_phrase_lire("@-");
    expect(p.code && p.niveau == -2 && p.debut == 0, "HA pluie : « @- » = aucune source");
    p = pluie_phrase_lire("@0,0");
    expect(p.code && p.niveau == 0 && p.debut == 0, "HA pluie : « @0,0 » = temps sec");
    p = pluie_phrase_lire("@5,1790000600");
    expect(p.code && p.niveau == 5 && p.debut == 1790000600, "HA pluie : « @5,début »");

    // Production solaire (blueprint, solaire_pourcent) : entier de 0 à 100, ou « nan ».
    auto sol = [](const char* s) { return solaire_pourcent(s, std::strlen(s)); };
    expect(sol("0") == 0.0f && sol("50") == 50.0f && sol("100") == 100.0f && std::isnan(sol("nan")),
           "HA solaire : 0, 50, 100, nan");
}

// ════════════════════════════════════════════════════════════════════════════
// 10. Suivi de capteurs (ADR-0054)
// ════════════════════════════════════════════════════════════════════════════

static void test_suivis_lire() {
    SuiviLu s[kSuivisMax];
    int n = suivis_lire(ch("Tesla|382.7|USD|2.05|p|0,10,,100;CAC 40|7803.3301|EUR|-0.95|p|50"), s);
    expect(n == 2 && vaut(s[0].nom, "Tesla") && vaut(s[0].unite, "USD") && s[0].valeur == 382.7f &&
               s[0].decimales == 1 && s[0].genre == SuiviVariation::POURCENT && s[0].variation == 2.05f,
           "suivi : nom, valeur, unité, variation du jour");
    expect(s[0].n == 4 && s[0].points[0] == 0 && s[0].points[1] == 10 && s[0].points[2] == kSuiviPointAucun &&
               s[0].points[3] == 100,
           "suivi : points, un vide = aucune mesure");
    expect(s[1].decimales == 2 && s[1].n == 1 && s[1].points[0] == 50,
           "suivi : « 7803.3301 » montré à 3 décimales sans zéro de fin (2)");
    n = suivis_lire(ch("Serre|21.4|°C|1.5|a|"), s);
    expect(n == 1 && s[0].genre == SuiviVariation::ECART && s[0].n == 0, "suivi : écart, sans courbe");
    n = suivis_lire(ch("A|unknown||nan|p|x,101,-1,50.5,7"), s);
    expect(n == 1 && std::isnan(s[0].valeur) && s[0].genre == SuiviVariation::AUCUNE && std::isnan(s[0].variation) &&
               s[0].n == 5 && s[0].points[0] == kSuiviPointAucun && s[0].points[1] == kSuiviPointAucun &&
               s[0].points[2] == kSuiviPointAucun && s[0].points[3] == kSuiviPointAucun && s[0].points[4] == 7,
           "suivi : valeur et variation illisibles, points hors de 0 à 100 = aucune mesure");
    n = suivis_lire(ch("A|1|u|3|z|1;B|1e30|u|1e30|a|"), s);
    expect(n == 2 && s[0].genre == SuiviVariation::AUCUNE && std::isnan(s[1].valeur) &&
               s[1].genre == SuiviVariation::AUCUNE,
           "suivi : genre inconnu = aucune variation, au-delà de kSuiviValeurMax = inconnue");
    n = suivis_lire(ch(";;A|1;;B;C|2|u|1|p|1|2|3"), s);
    expect(n == 2 && vaut(s[0].nom, "A") && vaut(s[1].nom, "C") && s[1].n == 1,
           "suivi : « ;; » et un seul champ sautés, le dernier champ prend le reste");
    n = suivis_lire(ch("a|1;b|1;c|1;d|1;e|1;f|1;g|1"), s);
    expect(n == kSuivisMax && vaut(s[5].nom, "f"), "suivi : kSuivisMax au plus");
    std::string points;
    for (int i = 0; i < 40; i++) points += (i ? ",9" : "9");
    const std::string long_ = "A|1||||" + points;  // nom, valeur, trois champs vides, points
    n = suivis_lire(ch(long_.c_str()), s);
    expect(n == 1 && s[0].n == kSuiviPointsMax && s[0].points[kSuiviPointsMax - 1] == 9,
           "suivi : kSuiviPointsMax points au plus");
    expect(suivis_lire(ch(""), s) == 0 && suivis_lire(Champ{nullptr, 0}, s) == 0, "suivi : vide = aucun");
    expect(suivi_decimales(ch("12")) == 0 && suivi_decimales(ch("0.125")) == 3 && suivi_decimales(ch("1.5 °C")) == 1 &&
               suivi_decimales(ch("")) == 0 && suivi_decimales(Champ{nullptr, 0}) == 0,
           "suivi : décimales écrites par HA");
}

static void test_suivi_textes() {
    char t[24];
    expect(suivi_nombre_texte(382.7f, 1, t, sizeof(t)) && std::strcmp(t, "382.7") == 0, "suivi : 382.7");
    expect(suivi_nombre_texte(7803.33f, 2, t, sizeof(t)) && std::strcmp(t, "7803.33") == 0, "suivi : 7803.33");
    expect(suivi_nombre_texte(612.0f, 0, t, sizeof(t)) && std::strcmp(t, "612") == 0, "suivi : entier");
    expect(suivi_nombre_texte(NAN, 2, t, sizeof(t)) && std::strcmp(t, "--") == 0, "suivi : inconnue = --");
    expect(suivi_nombre_texte(1.0f, 9, t, sizeof(t)) && std::strcmp(t, "1.000") == 0, "suivi : décimales bornées");
    expect(!suivi_nombre_texte(7803.33f, 2, t, 4) && t[0] == '\0', "suivi : tampon trop petit = vide");
    expect(suivi_nombre_texte(-0.0001f, 2, t, sizeof(t)) && std::strcmp(t, "0.00") == 0, "suivi : jamais -0.00");
    expect(suivi_nombre_texte(-0.4f, 0, t, sizeof(t)) && std::strcmp(t, "0") == 0, "suivi : jamais -0");
    expect(suivi_nombre_texte(-0.006f, 2, t, sizeof(t)) && std::strcmp(t, "-0.01") == 0, "suivi : -0.01 garde son signe");
    expect(suivi_nombre_texte(-12.5f, 1, t, sizeof(t)) && std::strcmp(t, "-12.5") == 0, "suivi : négatif");
    expect(suivi_nombre_texte(33554432.0f, 2, t, sizeof(t)) && std::strcmp(t, "33554432") == 0,
           "suivi : au-delà de 2^24, sans décimale");
    SuiviLu s;
    s.genre = SuiviVariation::POURCENT;
    s.variation = 2.05f;
    expect(suivi_variation_texte(s, t, sizeof(t)) && std::strcmp(t, "+2.05 %") == 0 && suivi_sens(s) == 1,
           "suivi : hausse du jour");
    s.variation = -0.95f;
    expect(suivi_variation_texte(s, t, sizeof(t)) && std::strcmp(t, "-0.95 %") == 0 && suivi_sens(s) == -1,
           "suivi : baisse du jour");
    s.variation = -0.001f;
    expect(suivi_variation_texte(s, t, sizeof(t)) && std::strcmp(t, "0.00 %") == 0 && suivi_sens(s) == 0,
           "suivi : arrondie à zéro, ni signe ni sens");
    s.genre = SuiviVariation::ECART;
    s.decimales = 1;
    s.variation = 1.25f;
    expect(suivi_variation_texte(s, t, sizeof(t)) && std::strcmp(t, "+1.3") == 0 && suivi_sens(s) == 1,
           "suivi : écart aux décimales de la valeur");
    s.genre = SuiviVariation::AUCUNE;
    expect(suivi_variation_texte(s, t, sizeof(t)) && t[0] == '\0' && suivi_sens(s) == 0, "suivi : aucune variation");
    s.genre = SuiviVariation::POURCENT;
    s.variation = 1.0e12f;
    expect(!suivi_variation_texte(s, t, 8) && t[0] == '\0', "suivi : variation trop longue = vide");
}

// ════════════════════════════════════════════════════════════════════════════
// 11. Froid : réfrigérateurs et congélateurs (ADR-0055)
// ════════════════════════════════════════════════════════════════════════════

static void test_froid_lire() {
    FroidLu a[kFroidMax];
    int n = froid_lire(ch("Frigo cuisine|f|9.1|2|porte|1791381720|2.1|9.4|0|5|3.2,3.4,,4.1,9.1|chaud|1791300000|42|8.7;"
                          "Congélateur|c|-19.5|0|ok|0|-21|-18.2||-18|-20,-19.5|||"),
                       a);
    expect(n == 2 && vaut(a[0].nom, "Frigo cuisine") && a[0].type == FroidType::FRIGO && a[0].valeur == 9.1f &&
               a[0].niveau == 2 && a[0].cause == FroidCause::PORTE && a[0].depuis == 1791381720u,
           "froid : nom, type, valeur, niveau, cause, depuis");
    expect(a[0].min == 2.1f && a[0].max == 9.4f && a[0].bas == 0.0f && a[0].haut == 5.0f, "froid : min, max, norme");
    expect(a[0].n == 5 && a[0].points[0] == 3.2f && std::isnan(a[0].points[2]) && a[0].points[4] == 9.1f,
           "froid : points en °C, un vide = heure sans mesure");
    expect(a[0].dernier.cause == FroidCause::CHAUD && a[0].dernier.debut == 1791300000u &&
               a[0].dernier.duree_min == 42 && a[0].dernier.max == 8.7f,
           "froid : dernier incident");
    expect(a[1].type == FroidType::CONGELATEUR && std::isnan(a[1].bas) && a[1].haut == -18.0f &&
               a[1].dernier.cause == FroidCause::OK && a[1].dernier.debut == 0 && std::isnan(a[1].dernier.max),
           "froid : congélateur sans limite basse ni incident");
    n = froid_lire(ch("A|f||1|indispo|1791381720|||||3.2,4.1,"), a);
    expect(n == 1 && a[0].n == 3 && a[0].points[1] == 4.1f && std::isnan(a[0].points[2]),
           "froid : « , » final = valeur actuelle sans mesure, gardée comme dernier point");
    n = froid_lire(ch("A|f|1|0|ok|0|||||,"), a);
    expect(n == 1 && a[0].n == 2 && std::isnan(a[0].points[0]) && std::isnan(a[0].points[1]),
           "froid : « , » seul = deux heures sans mesure");
    n = froid_lire(ch("A|f||1|indispo|1791381720"), a);
    expect(n == 1 && std::isnan(a[0].valeur) && a[0].cause == FroidCause::INDISPO && a[0].n == 0 &&
               std::isnan(a[0].min) && std::isnan(a[0].haut),
           "froid : capteur muet, champs absents");
    n = froid_lire(ch("A|x|1;B;;C|c|nan|7|zzz|-1|1e30|-200|abc|81|x,90,-80.5|porte|-5|99999999|nan"), a);
    expect(n == 1 && vaut(a[0].nom, "C") && std::isnan(a[0].valeur) && a[0].niveau == 2 &&
               a[0].cause == FroidCause::OK && a[0].depuis == 0 && std::isnan(a[0].min) && std::isnan(a[0].max) &&
               std::isnan(a[0].bas) && std::isnan(a[0].haut),
           "froid : type inconnu et un seul champ sautés, niveau borné à 2, valeurs hors bornes inconnues");
    expect(std::isnan(a[0].points[0]) && std::isnan(a[0].points[1]), "froid : points illisibles ou hors bornes");
    expect(a[0].n == 3 && std::isnan(a[0].points[2]) && a[0].dernier.cause == FroidCause::PORTE &&
               a[0].dernier.debut == 0 && a[0].dernier.duree_min == 0 && std::isnan(a[0].dernier.max),
           "froid : incident aux champs illisibles");
    n = froid_lire(ch("A|f|-1|-1"), a);
    expect(n == 1 && a[0].niveau == 0 && a[0].valeur == -1.0f, "froid : niveau « -1 » = 0");
    n = froid_lire(ch("a|f;b|f;c|c;d|c;e|f"), a);
    expect(n == kFroidMax && vaut(a[3].nom, "d"), "froid : kFroidMax au plus");
    std::string points;
    for (int i = 0; i < 40; i++) points += (i ? ",4" : "4");
    const std::string long_ = "A|f|4|0|ok|0|||||" + points;
    n = froid_lire(ch(long_.c_str()), a);
    expect(n == 1 && a[0].n == kFroidPointsMax && a[0].points[kFroidPointsMax - 1] == 4.0f,
           "froid : kFroidPointsMax points au plus");
    expect(froid_lire(ch(""), a) == 0 && froid_lire(Champ{nullptr, 0}, a) == 0, "froid : vide = aucun appareil");
    expect(froid_cause(ch("chaud")) == FroidCause::CHAUD && froid_cause(ch("froid")) == FroidCause::FROID &&
               froid_cause(ch("porte")) == FroidCause::PORTE && froid_cause(ch("indispo")) == FroidCause::INDISPO &&
               froid_cause(ch("ok")) == FroidCause::OK && froid_cause(ch("Porte")) == FroidCause::OK &&
               froid_cause(ch("")) == FroidCause::OK,
           "froid : causes exactes, sinon ok");
}

static void test_froid_textes() {
    char t[16];
    expect(froid_temperature_texte(9.1f, t, sizeof(t)) && std::strcmp(t, "9.1") == 0, "froid : 9.1");
    expect(froid_temperature_texte(-18.0f, t, sizeof(t)) && std::strcmp(t, "-18.0") == 0, "froid : -18.0");
    expect(froid_temperature_texte(-0.04f, t, sizeof(t)) && std::strcmp(t, "0.0") == 0, "froid : jamais -0.0");
    expect(froid_temperature_texte(4.96f, t, sizeof(t)) && std::strcmp(t, "5.0") == 0, "froid : arrondi au dixième");
    expect(froid_temperature_texte(NAN, t, sizeof(t)) && std::strcmp(t, "--") == 0, "froid : inconnue = --");
    expect(froid_temperature_texte(500.0f, t, sizeof(t)) && std::strcmp(t, "--") == 0, "froid : hors bornes = --");
    expect(!froid_temperature_texte(-18.0f, t, 4) && t[0] == '\0', "froid : tampon trop petit = vide");

    FroidLu a;
    float bas = 0, haut = 0;
    expect(!froid_echelle(a, bas, haut), "froid : rien à tracer");
    a.bas = 0.0f;
    a.haut = 5.0f;
    a.valeur = 9.0f;
    a.n = 3;
    a.points[0] = 3.0f;
    a.points[1] = NAN;
    a.points[2] = 4.0f;
    expect(froid_echelle(a, bas, haut) && bas == -1.0f && haut == 10.0f, "froid : échelle des points, valeur et norme");
    FroidLu c;
    c.haut = -18.0f;
    c.valeur = -18.5f;
    expect(froid_echelle(c, bas, haut) && haut - bas == kFroidEchelleMin && bas < -19.5f && haut > -17.0f,
           "froid : échelle de kFroidEchelleMin au moins, centrée");

    FroidLu l[3];
    l[0].niveau = 1;
    l[1].niveau = 2;
    expect(froid_niveau_max(l, 3) == 2 && froid_niveau_max(l, 1) == 1 && froid_niveau_max(l, 0) == 0 &&
               froid_niveau_max(nullptr, 2) == 0,
           "froid : niveau le plus grave");

    AlerteTexteLu lu = alerte_texte_lire("@froid:porte:1:9.1:Frigo : cuisine");
    expect(lu.code == AlerteTexteCode::FROID, "libellé : @froid");
    FroidAlerteLu f;
    expect(froid_alerte_lire(lu.reste, f) && f.cause == FroidCause::PORTE && f.niveau == 1 && f.valeur == 9.1f &&
               std::strcmp(f.nom, "Frigo : cuisine") == 0,
           "froid : libellé codé, le nom prend le reste");
    expect(froid_alerte_lire("indispo:1::Congélateur", f) && f.cause == FroidCause::INDISPO && std::isnan(f.valeur) &&
               std::strcmp(f.nom, "Congélateur") == 0,
           "froid : libellé sans valeur");
    expect(!froid_alerte_lire("chaud:2:9", f) && !froid_alerte_lire(nullptr, f) && f.nom[0] == '\0',
           "froid : libellé incomplet refusé");
}

// Télécommandes (ADR-0056) : « telecommandes|écran|nom|… », paires complètes, 4 au plus.
static int telecommandes(const char* s, TelecommandeLue t[kTelecommandesMax]) {
    return telecommandes_lire(s, std::strlen(s), t);
}

static bool nom_est(const TelecommandeLue& t, const char* mot) { return champ_est(t.nom, mot); }

static void test_telecommandes() {
    TelecommandeLue t[kTelecommandesMax];
    expect(telecommandes("", t) == 0 && telecommandes_lire(nullptr, 3, t) == 0, "télécommandes : vide = aucune");
    expect(telecommandes("tv|TV Samsung|boitier|Apple TV|boitier|Freebox Player", t) == 3 &&
               t[0].ecran == TelecommandeEcran::TV && nom_est(t[0], "TV Samsung") &&
               t[1].ecran == TelecommandeEcran::BOITIER && nom_est(t[1], "Apple TV") &&
               t[2].ecran == TelecommandeEcran::BOITIER && nom_est(t[2], "Freebox Player"),
           "télécommandes : trois, dans l'ordre");
    expect(telecommandes("boitier|A|tv|B|boitier|C|tv|D|boitier|E", t) == kTelecommandesMax && nom_est(t[3], "D"),
           "télécommandes : quatre au plus, la fin ignorée");
    expect(telecommandes("magnetoscope|X", t) == 1 && t[0].ecran == TelecommandeEcran::TV,
           "télécommandes : écran inconnu = tv");
    expect(telecommandes("boitier|A|tv", t) == 1 && telecommandes("boitier", t) == 0,
           "télécommandes : paires complètes seulement");
    expect(telecommandes("boitier|", t) == 1 && t[0].nom.n == 0, "télécommandes : nom vide gardé vide");
    expect(std::strcmp(telecommande_emplacement(0), "tv") == 0 && std::strcmp(telecommande_emplacement(1), "tv1") == 0 &&
               std::strcmp(telecommande_emplacement(3), "tv3") == 0 &&
               std::strcmp(telecommande_emplacement(4), "tv") == 0 &&
               std::strcmp(telecommande_emplacement(-1), "tv") == 0,
           "télécommandes : emplacements tv, tv1… ; hors bornes = tv");
}

// Playlists favorites (ADR-0068) : « playlists|nom|nom|… », 8 au plus, vides gardés.
static int playlists(const char* s, Champ p[kPlaylistsMax]) { return playlists_lire(s, std::strlen(s), p); }

static void test_playlists() {
    Champ p[kPlaylistsMax];
    expect(playlists("", p) == 0 && playlists_lire(nullptr, 4, p) == 0, "playlists : vide = aucune");
    expect(playlists("Rock des années 80|Jazz du dimanche", p) == 2 && champ_est(p[0], "Rock des années 80") &&
               champ_est(p[1], "Jazz du dimanche"),
           "playlists : deux, dans l'ordre");
    expect(playlists("A|B|C|D|E|F|G|H|I|J", p) == kPlaylistsMax && champ_est(p[7], "H"),
           "playlists : huit au plus, la fin ignorée");
    expect(playlists("|Jazz", p) == 2 && p[0].n == 0 && champ_est(p[1], "Jazz"),
           "playlists : un nom vide garde sa place (l'index reste celui du blueprint)");
    expect(playlists("Seule", p) == 1 && champ_est(p[0], "Seule"), "playlists : une seule");
}

// ════════════════════════════════════════════════════════════════════════════
// 14. Serveur IA (ADR-0059)
// ════════════════════════════════════════════════════════════════════════════

static void test_serveur_ia_lire() {
    ServeurIaLu s;
    expect(serveur_ia_lire(ch("PC-Fix|1|qwen2.5-coder-32b|42.7|2|3|11.2|16|70|68|1|43|285"), s) && vaut(s.nom, "PC-Fix") &&
               s.en_ligne == 1 && vaut(s.modele, "qwen2.5-coder-32b") && s.tps == 42.7f && s.en_cours == 2 &&
               s.file == 3 && s.vram == 11.2f && s.vram_total == 16.0f && s.vram_pct == 70.0f &&
               s.temperature == 68.0f && s.niveau == 1 && s.ram == 43.0f && s.puissance == 285.0f,
           "serveur IA : les treize premiers champs");
    expect(serveur_ia_lire(ch("||||||||||||"), s) && s.nom.n == 0 && s.en_ligne == -1 && s.modele.n == 0 &&
               std::isnan(s.tps) && s.en_cours == -1 && s.file == -1 && std::isnan(s.vram) && std::isnan(s.vram_total) &&
               std::isnan(s.vram_pct) && std::isnan(s.temperature) && s.niveau == kServeurIaNiveauInconnu &&
               std::isnan(s.ram) && std::isnan(s.puissance),
           "serveur IA : champs vides = inconnus, jamais zéro (niveau compris)");
    expect(serveur_ia_lire(ch("A|0"), s) && s.en_ligne == 0 && std::isnan(s.tps) && s.file == -1 &&
               s.niveau == kServeurIaNiveauInconnu,
           "serveur IA : champs absents = inconnus");
    // Treize champs : nom, état, puis sept vides (modèle à vram_pct), temp 71, niveau, ram, puissance.
    expect(serveur_ia_lire(ch("A|1||||||||71|chaud||"), s) && s.temperature == 71.0f &&
               s.niveau == kServeurIaNiveauInconnu,
           "serveur IA : niveau illisible = inconnu, pas « normale »");
    expect(serveur_ia_lire(ch("A|1||||||||71|0||"), s) && s.temperature == 71.0f && s.niveau == 0,
           "serveur IA : niveau 0 lu tel quel");
    expect(serveur_ia_lire(ch("A|oui|m|nan|-1|x|-2|1e9|101|300|7|-5|inf"), s) && s.en_ligne == -1 && std::isnan(s.tps) &&
               s.en_cours == -1 && s.file == -1 && std::isnan(s.vram) && std::isnan(s.vram_total) &&
               std::isnan(s.vram_pct) && std::isnan(s.temperature) && s.niveau == 2 && std::isnan(s.ram) &&
               std::isnan(s.puissance),
           "serveur IA : illisible, négatif ou hors bornes = inconnu, niveau borné à 2");
    expect(serveur_ia_lire(ch("A|1||0|0|0|0|0|0|-12.5|-1|0|0"), s) && s.tps == 0.0f && s.en_cours == 0 && s.file == 0 &&
               s.vram == 0.0f && s.vram_pct == 0.0f && s.temperature == -12.5f &&
               s.niveau == kServeurIaNiveauInconnu && s.ram == 0.0f && s.puissance == 0.0f,
           "serveur IA : un vrai zéro reste zéro, niveau « -1 » = inconnu");
    expect(serveur_ia_lire(ch("A|1|m|2.0|2.0|3.7"), s) && s.en_cours == 2 && s.file == 3,
           "serveur IA : requêtes écrites en flottant par HA");
    expect(serveur_ia_lire(ch(";;B|1;C|0"), s) && vaut(s.nom, "B") && s.en_ligne == 1,
           "serveur IA : le premier enregistrement non vide, les autres ignorés");
    expect(serveur_ia_lire(ch("A|1|un|deux|3|4|5|6|7|8|0|9|10|decharger|en trop"), s) && s.puissance == 10.0f &&
               s.actions == 1 && s.actives == 1,
           "serveur IA : un champ de trop est ignoré");
    expect(!serveur_ia_lire(ch(""), s) && !serveur_ia_lire(ch(";"), s) && !serveur_ia_lire(Champ{nullptr, 0}, s),
           "serveur IA : vide = aucun serveur");
}

// Actions (ADR-0060) : le quatorzième champ.
static void test_serveur_ia_actions() {
    ServeurIaLu s;
    const char* treize = "A|1|m|1|0|0|1|16|6|50|0|40|100";
    expect(serveur_ia_lire(ch(treize), s) && s.actions == 0 && s.actives == 0,
           "serveur IA : treize champs (HA d'avant l'ADR-0060) = aucun bouton");
    expect(serveur_ia_lire(ch("A|1|m|1|0|0|1|16|6|50|0|40|100|decharger,reveiller,redemarrer"), s) &&
               s.actions == 7 && s.actives == 7,
           "serveur IA : les trois actions actives");
    expect(serveur_ia_lire(ch("A|0||||||||||||-decharger,reveiller,-redemarrer"), s) && s.actions == 7 && s.actives == 2,
           "serveur IA : « -code » = bouton grisé");
    expect(serveur_ia_lire(ch("A|1||||||||||||redemarrer"), s) && s.actions == 4 && s.actives == 4,
           "serveur IA : une seule action, les autres absentes");
    expect(serveur_ia_lire(ch("A|1||||||||||||shutdown,rm -rf,,-,Decharger, reveiller,decharger "), s) &&
               s.actions == 0 && s.actives == 0,
           "serveur IA : code inconnu, vide, mal écrit ou entouré d'espaces ignoré");
    expect(serveur_ia_lire(ch("A|1||||||||||||-reveiller,reveiller,decharger,decharger,"), s) && s.actions == 3 &&
               s.actives == 3,
           "serveur IA : un code en double ne gêne pas, actif s'il l'est une fois");
    expect(std::strcmp(kServeurIaActionCodes[kServeurIaDecharger], "decharger") == 0 &&
               std::strcmp(kServeurIaActionCodes[kServeurIaReveiller], "reveiller") == 0 &&
               std::strcmp(kServeurIaActionCodes[kServeurIaRedemarrer], "redemarrer") == 0,
           "serveur IA : codes de l'événement esphome.tab5_serveur_ia_action");
}

static void test_serveur_ia_textes() {
    char t[16];
    expect(serveur_ia_nombre_texte(42.66f, 1, t, sizeof(t)) && std::strcmp(t, "42.7") == 0, "serveur IA : 42.7");
    expect(serveur_ia_nombre_texte(285.4f, 0, t, sizeof(t)) && std::strcmp(t, "285") == 0, "serveur IA : 285");
    expect(serveur_ia_nombre_texte(-0.04f, 1, t, sizeof(t)) && std::strcmp(t, "0.0") == 0, "serveur IA : jamais -0.0");
    expect(serveur_ia_nombre_texte(0.0f, 0, t, sizeof(t)) && std::strcmp(t, "0") == 0, "serveur IA : un vrai zéro");
    expect(serveur_ia_nombre_texte(NAN, 1, t, sizeof(t)) && std::strcmp(t, "—") == 0, "serveur IA : inconnu = —");
    expect(serveur_ia_nombre_texte(1.5f, 9, t, sizeof(t)) && std::strcmp(t, "1.500") == 0, "serveur IA : 3 décimales au plus");
    expect(!serveur_ia_nombre_texte(12345.0f, 1, t, 4) && t[0] == '\0', "serveur IA : tampon trop petit = vide");
    expect(!serveur_ia_nombre_texte(NAN, 0, t, 3) && t[0] == '\0', "serveur IA : « — » ne tient pas = vide");

    ServeurIaCourbe c;
    float h = 0;
    expect(!c.haut(h), "serveur IA : courbe vide");
    c.ajouter(NAN);
    expect(c.n == 1 && !c.haut(h), "serveur IA : une valeur inconnue entre, rien à tracer");
    c.ajouter(0.0f);
    expect(c.haut(h) && h == 1.0f, "serveur IA : haut de l'axe au moins 1");
    for (int i = 0; i < kServeurIaPoints + 5; i++) c.ajouter(static_cast<float>(i));
    expect(c.n == kServeurIaPoints && c.v[0] == 5.0f && c.v[kServeurIaPoints - 1] == static_cast<float>(kServeurIaPoints + 4),
           "serveur IA : kServeurIaPoints au plus, la plus ancienne sort");
    expect(c.haut(h) && std::fabs(h - 28.0f * 1.1f) < 1e-3f, "serveur IA : 10 % d'air au-dessus du plus haut");
}

// Énergie (ADR-0058) : soleil et prévision, bilan, flux de l'instantané.
static bool proche(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static void test_energie_soleil() {
    EnergieSoleilLu s;
    expect(energie_soleil_lire(ch("07:12|13:40|20:05|18.4|9.1|a|12|15|0;0;1.5;;|0;0.2;2"), s) &&
               s.lever == 7 * 60 + 12 && s.midi == 13 * 60 + 40 && s.coucher == 20 * 60 + 5 &&
               s.prevu_jour_choisi && proche(s.prevu_jour, 18.4f) && s.prevu_demain_choisi &&
               proche(s.prevu_demain, 9.1f) && s.source == EnergieSource::APPRISE && s.creneau_debut == 12 &&
               s.creneau_fin == 15,
           "soleil : payload complet");
    expect(s.n_prevu == 5 && proche(s.prevu[2], 1.5f) && std::isnan(s.prevu[3]) && std::isnan(s.prevu[4]) &&
               s.n_clair == 3 && proche(s.clair[2], 2.0f),
           "soleil : listes, champs vides comptés jusqu'au dernier");
    expect(!energie_soleil_lire(ch(""), s) && s.lever < 0 && !s.prevu_jour_choisi && s.n_prevu == 0 &&
               s.source == EnergieSource::AUCUNE && s.creneau_debut < 0,
           "soleil : vide = rien à montrer");
    expect(!energie_soleil_lire(Champ{nullptr, 3}, s), "soleil : pointeur nul");
    expect(!energie_soleil_lire(ch("20:05|13:40|07:12|||||"), s) && s.lever == -1 && s.midi == -1 && s.coucher == -1,
           "soleil : coucher avant le lever = soleil inconnu");
    expect(energie_soleil_lire(ch("07:12|21:00|20:05"), s) && s.lever > 0 && s.midi == -1,
           "soleil : midi hors du jour = inconnu seul, champs manquants vides");
    expect(!energie_soleil_lire(ch("7:12|13:40|20:05|nan||x|9|9"), s) && s.lever == -1 && s.prevu_jour_choisi &&
               std::isnan(s.prevu_jour) && !s.prevu_demain_choisi && s.source == EnergieSource::AUCUNE &&
               s.creneau_debut == -1 && s.creneau_fin == -1,
           "soleil : heure non stricte, « nan » choisi sans valeur, créneau vide refusé");
    expect(energie_soleil_lire(ch("07:12:00|13:40|20:05||||||"), s) == false && s.lever == -1,
           "soleil : « HH:MM:SS » refusé (5 octets exactement)");
    expect(energie_soleil_lire(ch("|||-2|1e99|e|25|30|-1;inf;3|"), s) && s.n_prevu == 3 && std::isnan(s.prevu[0]) &&
               std::isnan(s.prevu[1]) && proche(s.prevu[2], 3.0f) && std::isnan(s.prevu_jour) &&
               std::isnan(s.prevu_demain) && s.source == EnergieSource::EXTERNE && s.creneau_debut == -1,
           "soleil : négatifs, non finis et heures au-delà de 24 refusés");
    std::string longue;
    for (int i = 0; i < 40; i++) longue += "1;";
    const std::string p = "06:00|12:00|18:00||||||" + longue + "|" + longue;
    expect(energie_soleil_lire(ch(p.c_str()), s) && s.n_prevu == kEnergieHeures && s.n_clair == kEnergieHeures,
           "soleil : 24 valeurs au plus, la fin ignorée");
    float v[4];
    expect(energie_kwh_liste(ch("1;2"), v, 4) == 2 && energie_kwh_liste(ch(";"), v, 4) == 2 &&
               energie_kwh_liste(ch(""), v, 4) == 0 && energie_kwh_liste(ch("1;2;3;4;5"), v, 4) == 4 &&
               energie_kwh_liste(ch("1"), nullptr, 4) == 0 && energie_kwh_liste(ch("1"), v, 0) == 0,
           "énergie : liste de kWh bornée");
}

static void test_energie_bilan() {
    EnergieBilanLu b;
    expect(energie_bilan_lire(ch("€|1;0.5;|0;2;3|0.2;-0.1;"), 24, b) && champ_est(b.devise, "€") && b.vente_choisie &&
               b.achat_choisi && b.gain_choisi && b.n_vente == 3 && b.n_achat == 3 && b.n_gain == 3 &&
               proche(b.gain[1], -0.1f) && std::isnan(b.vente[2]),
           "bilan : payload complet, gain négatif gardé");
    expect(!energie_bilan_lire(ch("€|||0.2"), 24, b) && !b.vente_choisie && !b.achat_choisi && b.gain_choisi,
           "bilan : sans vente ni achat, rien à montrer");
    expect(energie_bilan_lire(ch("EUROS+++|1"), 24, b) && b.devise.n == 0 && !b.achat_choisi,
           "bilan : devise de plus de 7 octets ignorée");
    expect(energie_bilan_lire(ch("CHF|1;1;1;1;1"), 3, b) && b.n_vente == 3 && champ_est(b.devise, "CHF"),
           "bilan : coupé au nombre de créneaux de la vue");
    expect(!energie_bilan_lire(Champ{nullptr, 0}, 24, b) && energie_bilan_lire(ch("|1"), 99, b) && b.n_vente == 1,
           "bilan : pointeur nul, vue hors bornes");

    // Créneaux : production 3, vendu 1 → autoconsommé 2 ; acheté 2 → consommé 4.
    energie_bilan_lire(ch("€|1;5;|2;0;1|0.5;;"), 24, b);
    EnergieBilanCreneau c = energie_bilan_creneau(3.0f, b, 0);
    expect(proche(c.autoconsomme, 2.0f) && proche(c.consomme, 4.0f) && proche(c.vendu, 1.0f) && proche(c.gain, 0.5f),
           "bilan : autoconsommé = produit − vendu, consommé = autoconsommé + acheté");
    c = energie_bilan_creneau(3.0f, b, 1);
    expect(proche(c.autoconsomme, 0.0f) && proche(c.consomme, 0.0f), "bilan : vendu au-delà du produit = 0, jamais négatif");
    c = energie_bilan_creneau(NAN, b, 2);
    expect(std::isnan(c.autoconsomme) && proche(c.consomme, 1.0f) && std::isnan(c.vendu) && std::isnan(c.gain),
           "bilan : sans production, consommé = acheté");
    c = energie_bilan_creneau(1.0f, b, 5);
    expect(proche(c.autoconsomme, 1.0f) && std::isnan(c.achete) && proche(c.consomme, 1.0f),
           "bilan : créneau au-delà des listes : rien vendu ni acheté connu");
    c = energie_bilan_creneau(1.0f, b, 99);
    expect(std::isnan(c.produit), "bilan : créneau hors bornes");
    energie_bilan_lire(ch("|1"), 24, b);
    c = energie_bilan_creneau(2.0f, b, 0);
    expect(proche(c.autoconsomme, 1.0f) && std::isnan(c.consomme), "bilan : sans compteur d'achat, consommé inconnu");

    // ADR-0062 : prod, conso, estime ajoutés en fin.
    expect(energie_bilan_lire(ch("|0;2|1;0||3;4|2;5|1"), 31, b) && b.prod_choisie && b.conso_choisie && b.estime &&
               b.n_prod == 2 && b.n_conso == 2 && proche(b.prod[1], 4.0f) && proche(b.conso[1], 5.0f),
           "bilan : production, consommation et estimation lues");
    expect(energie_bilan_lire(ch("||||3;4|2;5|"), 31, b) && !b.vente_choisie && !b.achat_choisi && !b.estime,
           "bilan : production et consommation seules suffisent à montrer la page");
    expect(!energie_bilan_lire(ch("||||3;4||1"), 31, b) && b.prod_choisie && !b.conso_choisie,
           "bilan : production sans consommation ni compteur : rien à montrer");
    expect(energie_bilan_lire(ch("€|1|2|0.5"), 24, b) && !b.prod_choisie && !b.conso_choisie && !b.estime,
           "bilan : payload d'un HA d'avant (quatre champs) lu comme avant");
    expect(energie_bilan_lire(ch("|1||||||x|y|z"), 24, b) && !b.estime && b.n_vente == 1,
           "bilan : champs au-delà du septième ignorés, « estime » autre que 1 = mesuré");
    std::string trente_et_un;
    for (int i = 0; i < 31; i++) trente_et_un += (i ? ";" : "") + std::to_string(i);
    const std::string p31 = "|1|||" + trente_et_un + "|" + trente_et_un;
    expect(energie_bilan_lire(ch(p31.c_str()), 31, b) && b.n_prod == 31 && b.n_conso == 31 && proche(b.conso[30], 30.0f),
           "bilan : 31 jours du mois civil");

    // Consommation mesurée : net = produit − consommé ; l'autoconsommé n'en dépasse jamais.
    energie_bilan_lire(ch("|1;0;|0.5;3;||4;1;|2;3.5;5|1"), 31, b);
    c = energie_bilan_creneau(4.0f, b, 0);
    expect(proche(c.consomme, 2.0f) && proche(c.autoconsomme, 2.0f) && proche(c.net, 2.0f),
           "bilan : consommé mesuré, autoconsommé borné par lui (4 − 1 = 3 > 2)");
    c = energie_bilan_creneau(1.0f, b, 1);
    expect(proche(c.consomme, 3.5f) && proche(c.autoconsomme, 1.0f) && proche(c.net, -2.5f),
           "bilan : net négatif = déficit du créneau");
    c = energie_bilan_creneau(NAN, b, 2);
    expect(std::isnan(c.net) && proche(c.consomme, 5.0f), "bilan : production inconnue, pas de net");
    c = energie_bilan_creneau(1.0f, b, 3);
    expect(std::isnan(c.consomme) && std::isnan(c.net), "bilan : consommation choisie mais inconnue sur le créneau");
    energie_bilan_lire(ch("€|1;5;|2;0;1|0.5;;"), 24, b);
    c = energie_bilan_creneau(3.0f, b, 0);
    expect(proche(c.net, -1.0f), "bilan : sans compteur de la maison, net = produit − (autoconsommé + acheté)");
}

static void test_energie_mois() {
    int a, m, j;
    energie_jour_plus(2026, 5, 18, 14, a, m, j);
    expect(a == 2026 && m == 6 && j == 1, "jour plus : 18 mai + 14 = 1er juin");
    energie_jour_plus(2025, 12, 31, 1, a, m, j);
    expect(a == 2026 && m == 1 && j == 1, "jour plus : changement d'année");
    energie_jour_plus(2024, 2, 28, 1, a, m, j);
    expect(m == 2 && j == 29, "jour plus : 29 février d'une année bissextile");
    energie_jour_plus(2026, 6, 16, -3, a, m, j);
    expect(m == 6 && j == 16, "jour plus : k négatif ne bouge pas");

    // Cumul : heures (pas de remise à 0), jours (au 1er), mois (en janvier).
    const float net[6] = {1.0f, -2.0f, NAN, 4.0f, NAN, NAN};
    float cu[6];
    expect(energie_cumul(net, 6, EnergieVue::HEURES, 2026, 6, 16, cu) == 3 && proche(cu[0], 1.0f) &&
               proche(cu[1], -1.0f) && proche(cu[2], -1.0f) && proche(cu[3], 3.0f) && std::isnan(cu[4]) &&
               std::isnan(cu[5]),
           "cumul : un trou garde le cumul, NAN après le dernier connu");
    expect(energie_cumul(net, 6, EnergieVue::JOURS, 2026, 5, 30, cu) == 3 && proche(cu[1], -1.0f) &&
               proche(cu[2], 0.0f) && proche(cu[3], 4.0f),
           "cumul : les jours repartent de 0 au 1er du mois (30 mai + 2 = 1er juin)");
    expect(energie_cumul(net, 6, EnergieVue::MOIS, 2025, 11, 1, cu) == 3 && proche(cu[1], -1.0f) &&
               proche(cu[2], 0.0f) && proche(cu[3], 4.0f),
           "cumul : les mois repartent de 0 en janvier (novembre + 2)");
    const float vide[2] = {NAN, NAN};
    expect(energie_cumul(vide, 2, EnergieVue::JOURS, 2026, 6, 1, cu) == -1 && std::isnan(cu[0]) &&
               energie_cumul(nullptr, 2, EnergieVue::JOURS, 2026, 6, 1, cu) == -1,
           "cumul : aucun net connu");

    // Batterie réseau : juin 2026, 16 jours écoulés (le 16 pas fini), 7 jours de rythme.
    EnergieBilanCreneau c[30];
    for (int k = 0; k < 16; k++) {
        c[k].produit = 20.0f;
        c[k].consomme = k == 6 ? 25.0f : 18.0f;   // le 7 : déficit de 5
        c[k].net = c[k].produit - c[k].consomme;
        c[k].autoconsomme = 9.0f;
        c[k].gain = 1.0f;
    }
    EnergieMois r = energie_mois(c, 30, 2026, 6, 1);
    expect(r.ok && r.annee == 2026 && r.mois == 6 && r.jour == 16 && r.jours_mois == 30, "mois : le 16 juin");
    expect(proche(r.produit, 320.0f) && proche(r.consomme, 295.0f) && proche(r.net, 25.0f) &&
               proche(r.gain, 16.0f) && proche(r.couverture, 144.0f / 295.0f),
           "mois : sommes et couverture");
    // Rythme : les 7 jours avant le 16 (du 9 au 15) = +2 chacun ; fin = 25 + 2 × 14.
    expect(r.n_rythme == 7 && proche(r.rythme, 2.0f) && proche(r.fin, 53.0f), "mois : rythme sur 7 jours et projection");
    // Fenêtre glissante d'un HA d'avant (30 jours depuis le 18 mai) : seul juin compte.
    EnergieBilanCreneau g[30];
    for (int k = 0; k < 30; k++) {
        g[k].produit = 10.0f;
        g[k].consomme = 9.0f;
        g[k].net = 1.0f;
    }
    r = energie_mois(g, 30, 2026, 5, 18);
    expect(r.ok && r.mois == 6 && r.jour == 16 && proche(r.net, 16.0f) && r.n_rythme == 7 && proche(r.fin, 30.0f) &&
               std::isnan(r.couverture),
           "mois : fenêtre glissante, le mois du dernier jour seulement");
    EnergieBilanCreneau un[1];
    un[0].net = -3.0f;
    r = energie_mois(un, 1, 2026, 6, 1);
    expect(r.ok && proche(r.net, -3.0f) && r.n_rythme == 0 && std::isnan(r.fin), "mois : le 1er, pas de rythme");
    expect(!energie_mois(un, 0, 2026, 6, 1).ok && !energie_mois(nullptr, 3, 2026, 6, 1).ok &&
               !energie_mois(un, 1, 2026, 13, 1).ok,
           "mois : rien à compter");

    // Nombres ronds et échelles.
    expect(proche(energie_rond(23.4f), 25.0f) && proche(energie_rond(37.0f), 40.0f) && proche(energie_rond(5.2f), 6.0f) &&
               proche(energie_rond(0.05f), 0.1f) && proche(energie_rond(0.0f), 1.0f) && proche(energie_rond(NAN), 1.0f) &&
               proche(energie_rond(9.5f), 10.0f) && proche(energie_rond(10.0f), 10.0f) && proche(energie_rond(1234.0f), 1500.0f),
           "rond : 1, 1,5, 2, 2,5, 3, 4, 5, 6, 8 × 10^k");
    expect(proche(energie_pas(2.0f), 2.0f) && proche(energie_pas(2.1f), 2.5f) && proche(energie_pas(3.0f), 5.0f) &&
               proche(energie_pas(6.0f), 10.0f) && proche(energie_pas(0.3f), 0.5f),
           "pas : 1, 2, 2,5, 5 × 10^k");
    const float n1[4] = {5.2f, -3.4f, 4.1f, NAN};
    const float c1[4] = {5.2f, 1.8f, 5.9f, NAN};
    EnergieEchelle e = energie_echelle(n1, c1, 4, 37.0f);
    expect(proche(e.haut, 6.0f) && proche(e.bas, 4.0f) && proche(e.pas, 2.0f), "échelle : barres, déficits plus courts");
    expect(proche(e.cumul_haut, 40.0f) && proche(e.cumul_bas, 40.0f * 4.0f / 6.0f) && proche(e.cumul_pas, 10.0f),
           "échelle : cumul et projection, même rapport");
    const float n2[2] = {8.0f, -0.2f};
    e = energie_echelle(n2, nullptr, 2, NAN);
    expect(proche(e.haut, 8.0f) && proche(e.bas, 2.0f), "échelle : un déficit minuscule a au moins le quart de l'axe");
    const float n3[2] = {-6.0f, -1.0f};
    const float c3[2] = {-6.0f, -7.0f};
    e = energie_echelle(n3, c3, 2, -20.0f);
    expect(proche(e.haut, 1.5f) && proche(e.bas, 6.0f) && proche(e.cumul_bas, 20.0f) && proche(e.cumul_haut, 5.0f),
           "échelle : que des déficits, le cumul négatif décide");
    e = energie_echelle(nullptr, nullptr, 3, NAN);
    expect(proche(e.haut, 1.0f) && proche(e.bas, 0.25f) && proche(e.cumul_haut, 1.0f), "échelle : rien de connu");
}

static void test_energie_flux() {
    // 3 kW de soleil, 1 kW dans la maison, 2 kW vendus.
    EnergieFlux f = energie_flux_calculer(3000.0f, 1000.0f, -2000.0f, NAN);
    expect(proche(f.solaire_reseau, 2000.0f) && proche(f.solaire_maison, 1000.0f) && proche(f.reseau_maison, 0.0f) &&
               proche(f.maison, 1000.0f),
           "flux : le solaire va d'abord à la vente, le reste à la maison");
    f = energie_flux_calculer(500.0f, NAN, 800.0f, 400.0f);
    expect(proche(f.solaire_batterie, 400.0f) && proche(f.solaire_maison, 100.0f) && proche(f.reseau_maison, 800.0f) &&
               proche(f.reseau_batterie, 0.0f) && proche(f.maison, 900.0f),
           "flux : charge par le solaire, maison estimée sans mesure");
    f = energie_flux_calculer(0.0f, 1500.0f, 1000.0f, 600.0f);
    expect(proche(f.reseau_batterie, 600.0f) && proche(f.reseau_maison, 400.0f), "flux : charge par le réseau");
    f = energie_flux_calculer(0.0f, 700.0f, -300.0f, -1000.0f);
    expect(proche(f.batterie_reseau, 300.0f) && proche(f.batterie_maison, 700.0f), "flux : décharge vers la vente et la maison");
    f = energie_flux_calculer(NAN, NAN, NAN, NAN);
    expect(std::isnan(f.maison) && f.solaire_maison == 0.0f && f.reseau_maison == 0.0f, "flux : rien de connu");
    f = energie_flux_calculer(-50.0f, INFINITY, 1e12f, NAN);
    expect(f.solaire_maison == 0.0f && f.reseau_maison == 0.0f && proche(f.maison, 0.0f),
           "flux : solaire négatif = 0, valeurs non finies ou absurdes ignorées");
}

// Les watts de la page « Flux » : au centième de watt près (les parts sont des fractions).
static bool proche_w(float a, float b) { return std::fabs(a - b) < 0.01f; }

// Deux résultats strictement égaux, champ par champ (NAN égal à NAN) : « sans voiture, rien ne bouge ».
static bool flux_egal(const EnergieFlux& a, const EnergieFlux& b) {
    if (a.solaire_maison != b.solaire_maison || a.solaire_reseau != b.solaire_reseau ||
        a.solaire_batterie != b.solaire_batterie || a.reseau_maison != b.reseau_maison ||
        a.reseau_batterie != b.reseau_batterie || a.batterie_maison != b.batterie_maison ||
        a.batterie_reseau != b.batterie_reseau)
        return false;
    if (!(std::isnan(a.maison) ? std::isnan(b.maison) : a.maison == b.maison)) return false;
    for (int i = 0; i < kVoituresMax; i++)
        if (a.charge_voiture[i] != b.charge_voiture[i] || a.solaire_voiture[i] != b.solaire_voiture[i] ||
            a.batterie_voiture[i] != b.batterie_voiture[i] || a.reseau_voiture[i] != b.reseau_voiture[i])
            return false;
    return true;
}

static void test_energie_flux_voitures() {
    // L'esquisse du plan : 6,4 kW de soleil, 1,7 kW pris au réseau, compteur de la maison à
    // 8,1 kW, une voiture à 7,2 kW. La maison reste à 0,9 kW, toute au soleil ; la voiture
    // prend 5,5 kW de soleil et 1,7 kW de réseau.
    const float une[1] = {7200.0f};
    EnergieFlux f = energie_flux_calculer(6400.0f, 8100.0f, 1700.0f, NAN, une, 1, true);
    expect(proche_w(f.solaire_maison, 900.0f) && proche_w(f.reseau_maison, 0.0f) && proche_w(f.batterie_maison, 0.0f) &&
               proche_w(f.maison, 900.0f),
           "voiture : la maison garde 0,9 kW, tout du soleil, le compteur moins la voiture");
    expect(proche_w(f.charge_voiture[0], 7200.0f) && proche_w(f.solaire_voiture[0], 5500.0f) &&
               proche_w(f.reseau_voiture[0], 1700.0f) && proche_w(f.batterie_voiture[0], 0.0f) &&
               f.charge_voiture[1] == 0.0f && f.solaire_voiture[1] == 0.0f,
           "voiture : 5,5 kW de soleil et 1,7 kW de réseau, rien pour la seconde");
    // Le compteur de la maison ne compte pas la voiture : la mesure est montrée telle quelle.
    f = energie_flux_calculer(6400.0f, 900.0f, 1700.0f, NAN, une, 1, false);
    expect(proche_w(f.maison, 900.0f) && proche_w(f.solaire_voiture[0], 5500.0f) && proche_w(f.solaire_maison, 900.0f),
           "voiture : le compteur sans la voiture n'est pas retouché");
    f = energie_flux_calculer(6400.0f, 8100.0f, 1700.0f, NAN, une, 1, false);
    expect(proche_w(f.maison, 8100.0f), "voiture : option « le compteur ne compte pas la voiture » : mesure telle quelle");
    // Pas de mesure de la maison : la somme de ce qui lui reste (voitures retirées).
    f = energie_flux_calculer(6400.0f, NAN, 1700.0f, NAN, une, 1, true);
    expect(proche_w(f.maison, 900.0f), "voiture : maison estimée sans la voiture");

    // Deux voitures : la maison d'abord, le reste partagé au prorata de leurs puissances.
    const float deux[2] = {3000.0f, 1000.0f};
    f = energie_flux_calculer(6400.0f, 8100.0f, 1700.0f, NAN, deux, 2, true);
    expect(proche_w(f.solaire_maison, 4100.0f) && proche_w(f.reseau_maison, 0.0f) && proche_w(f.maison, 4100.0f),
           "voitures : la maison prend 4,1 kW de soleil");
    expect(proche_w(f.solaire_voiture[0], 1725.0f) && proche_w(f.reseau_voiture[0], 1275.0f) &&
               proche_w(f.solaire_voiture[1], 575.0f) && proche_w(f.reseau_voiture[1], 425.0f),
           "voitures : le reste en trois quarts / un quart");
    // Elles demandent plus que ce qui entre : plafonnées, au prorata, la maison à zéro.
    const float trop[2] = {7200.0f, 3600.0f};
    f = energie_flux_calculer(6400.0f, 8100.0f, 1700.0f, NAN, trop, 2, true);
    expect(proche_w(f.solaire_maison, 0.0f) && proche_w(f.reseau_maison, 0.0f) && proche_w(f.maison, 0.0f) &&
               proche_w(f.charge_voiture[0], 7200.0f) && proche_w(f.charge_voiture[1], 3600.0f) &&
               proche_w(f.solaire_voiture[0], 4266.6667f) && proche_w(f.reseau_voiture[0], 1133.3333f) &&
               proche_w(f.solaire_voiture[1], 2133.3333f) && proche_w(f.reseau_voiture[1], 566.6667f),
           "voitures : plafonnées à ce qui entre, la puissance lue reste celle de la voiture");

    // Batterie qui se décharge : la maison la prend avant le réseau, la voiture le reste.
    const float v2k[1] = {2000.0f};
    f = energie_flux_calculer(0.0f, 3000.0f, 0.0f, -3000.0f, v2k, 1, true);
    expect(proche_w(f.batterie_maison, 1000.0f) && proche_w(f.batterie_voiture[0], 2000.0f) && proche_w(f.maison, 1000.0f),
           "voiture : sur la batterie qui se décharge");
    // Pas de soleil : tout du réseau.
    const float v72[1] = {7200.0f};
    f = energie_flux_calculer(0.0f, 8000.0f, 7200.0f, NAN, v72, 1, true);
    expect(proche_w(f.reseau_voiture[0], 7200.0f) && proche_w(f.reseau_maison, 0.0f) && proche_w(f.maison, 800.0f),
           "voiture : sans soleil, tout du réseau");
    // Rien de connu côté maison : la voiture garde sa puissance lue, aucun flux inventé.
    const float v5k[1] = {5000.0f};
    f = energie_flux_calculer(NAN, NAN, NAN, NAN, v5k, 1, true);
    expect(proche_w(f.charge_voiture[0], 5000.0f) && f.solaire_voiture[0] == 0.0f && f.reseau_voiture[0] == 0.0f &&
               std::isnan(f.maison),
           "voiture : sans aucun flux connu, pas de part inventée");

    // Valeurs absurdes : négative, non finie, hors bornes = 0 ; au-delà de kVoituresMax, ignoré.
    const float louches[3] = {-5.0f, NAN, 4000.0f};
    f = energie_flux_calculer(6400.0f, 8100.0f, 1700.0f, NAN, louches, 3, true);
    expect(flux_egal(f, energie_flux_calculer(6400.0f, 8100.0f, 1700.0f, NAN)),
           "voitures : négative, non finie ou au-delà de deux = comme sans voiture");
    const float enorme[1] = {1e12f};
    f = energie_flux_calculer(6400.0f, 8100.0f, 1700.0f, NAN, enorme, 1, true);
    expect(flux_egal(f, energie_flux_calculer(6400.0f, 8100.0f, 1700.0f, NAN)), "voiture : puissance absurde ignorée");

    // Sans voiture, le résultat est celui d'avant, valeur pour valeur (garde-fou du plan :
    // le Flux à zéro voiture ne bouge pas).
    const float zeros[2] = {0.0f, 0.0f};
    const float entrees[][4] = {
        {3000.0f, 1000.0f, -2000.0f, NAN},
        {500.0f, NAN, 800.0f, 400.0f},
        {0.0f, 1500.0f, 1000.0f, 600.0f},
        {0.0f, 700.0f, -300.0f, -1000.0f},
        {NAN, NAN, NAN, NAN},
        {-50.0f, INFINITY, 1e12f, NAN},
        {6400.0f, 8100.0f, 1700.0f, NAN},
        {1234.5f, 777.7f, -33.3f, 41.9f},
        {2000.0f, NAN, NAN, -500.0f},
    };
    bool tout_egal = true;
    for (const auto& e : entrees) {
        const EnergieFlux avant = energie_flux_calculer(e[0], e[1], e[2], e[3]);
        tout_egal = tout_egal && flux_egal(avant, energie_flux_calculer(e[0], e[1], e[2], e[3], nullptr, 0, true)) &&
                    flux_egal(avant, energie_flux_calculer(e[0], e[1], e[2], e[3], zeros, 2, true)) &&
                    flux_egal(avant, energie_flux_calculer(e[0], e[1], e[2], e[3], zeros, 2, false)) &&
                    flux_egal(avant, energie_flux_calculer(e[0], e[1], e[2], e[3], v5k, 0, true));
    }
    expect(tout_egal, "voitures : aucune voiture (nul, zéro, 0 W, n = 0) = exactement le résultat d'avant");
}

// Page « Charges » du popup Énergie (tab5_maj_voiture_charges) : « rang|jour|heure|duree_min|kwh|part_soleil_pct »
// séparées par « ; », la sortie de `charges` du script tab5_voitures_analyse (ADR-0074).
static void test_charges_lire() {
    ChargeLue c[kChargesMax];
    // Le format exact du script : deux voitures, la plus récente d'abord.
    int n = charges_lire(ch("2|2026-11-09|09:02|103|12.4|76;1|2026-11-09|01:00|120|14.4|0;2|2026-11-08|11:15|133|15.9|74"), c);
    expect(n == 3 && c[0].rang == 2 && c[0].annee == 2026 && c[0].mois == 11 && c[0].jour == 9 && c[0].heure == 9 &&
               c[0].minute == 2 && proche(c[0].duree, 103.0f) && proche(c[0].kwh, 12.4f) && proche(c[0].soleil, 76.0f),
           "charges : une ligne, tous ses champs");
    expect(c[1].rang == 1 && c[1].heure == 1 && c[1].minute == 0 && proche(c[1].soleil, 0.0f) && c[2].jour == 8 &&
               c[2].heure == 11 && c[2].minute == 15,
           "charges : l'ordre reçu est gardé, 0 % est une part connue");
    // Vide, ou rien de lisible : aucune charge (la page disparaît).
    expect(charges_lire(ch(""), c) == 0 && charges_lire(Champ{nullptr, 5}, c) == 0 && charges_lire(ch(";;;"), c) == 0 &&
               charges_lire(ch("||||||"), c) == 0,
           "charges : vide, pointeur nul, lignes vides = aucune");
    // Part du soleil : vide (aucun capteur solaire) et « nan » (non calculable) = inconnue, jamais 0.
    expect(charges_lire(ch("1|2026-06-15|11:00|120|7.40|"), c) == 1 && std::isnan(c[0].soleil) && proche(c[0].kwh, 7.4f) &&
               charges_lire(ch("1|2026-06-15|11:00|120|7.40|nan"), c) == 1 && std::isnan(c[0].soleil) &&
               charges_lire(ch("1|2026-06-15|11:00|120|7.40"), c) == 1 && std::isnan(c[0].soleil),
           "charges : part du soleil vide, « nan » ou absente = inconnue");
    // Hors bornes ou illisible : inconnu, jamais une valeur fausse ; la ligne reste si une valeur se lit.
    expect(charges_lire(ch("1|2026-06-15|11:00|-5|-2|101"), c) == 1 && std::isnan(c[0].duree) && std::isnan(c[0].kwh) &&
               std::isnan(c[0].soleil) && c[0].heure == 11,
           "charges : durée, énergie, part hors bornes = inconnues");
    expect(charges_lire(ch("1|2026-06-15|11:00|1e99|abc|inf"), c) == 1 && std::isnan(c[0].duree) && std::isnan(c[0].kwh) &&
               std::isnan(c[0].soleil),
           "charges : non fini ou illisible = inconnu");
    expect(charges_lire(ch("1|2026-06-15|11:00|10080|1000000|100"), c) == 1 && proche(c[0].duree, 10080.0f) &&
               proche(c[0].kwh, 1000000.0f) && proche(c[0].soleil, 100.0f),
           "charges : bornes incluses");
    // Jour et heure stricts : un faux jour ou une fausse heure ne se lit pas, le reste oui.
    expect(charges_lire(ch("1|2026-02-30|11:00|60|3|50"), c) == 1 && c[0].annee == 0 && c[0].heure == 11 &&
               charges_lire(ch("1|2026-6-15|11:00|60|3|50"), c) == 1 && c[0].annee == 0 &&
               charges_lire(ch("1|2026-06-15|24:00|60|3|50"), c) == 1 && c[0].annee == 2026 && c[0].heure == -1 &&
               charges_lire(ch("1|2026-06-15|9:05|60|3|50"), c) == 1 && c[0].heure == -1 &&
               charges_lire(ch("1|1969-12-31|11:00|60|3|50"), c) == 1 && c[0].annee == 0 &&
               charges_lire(ch("1|2024-02-29|23:59|60|3|50"), c) == 1 && c[0].annee == 2024 && c[0].jour == 29 &&
               c[0].heure == 23 && c[0].minute == 59,
           "charges : jour AAAA-MM-JJ et heure HH:MM stricts (29 février d'une année bissextile compris)");
    // Une ligne sans voiture connue est ignorée ; sans aucune valeur lisible aussi.
    expect(charges_lire(ch("0|2026-06-15|11:00|60|3|50;3|2026-06-15|11:00|60|3|50;x|2026-06-15|11:00|60|3|50"), c) == 0,
           "charges : rang 0, 3 ou illisible = ligne ignorée");
    expect(charges_lire(ch("1|||||;2|x|y|z|w|v;1|2026-06-15|11:00|60|3|50"), c) == 1 && proche(c[0].kwh, 3.0f),
           "charges : une ligne sans rien de lisible est ignorée, la suivante garde sa place");
    // Moins de champs (payload court), champs de trop ignorés.
    expect(charges_lire(ch("1|2026-06-15"), c) == 1 && c[0].annee == 2026 && c[0].heure == -1 && std::isnan(c[0].duree) &&
               std::isnan(c[0].kwh) && std::isnan(c[0].soleil) &&
               charges_lire(ch("1|2026-06-15|11:00|60|3|50|trop|encore"), c) == 1 && proche(c[0].soleil, 50.0f),
           "charges : payload court = champs inconnus, champs de trop ignorés");
    // Au plus six lignes : la septième est ignorée.
    n = charges_lire(ch("1|2026-06-15|11:00|60|1|50;1|2026-06-14|11:00|60|2|50;1|2026-06-13|11:00|60|3|50;"
                        "1|2026-06-12|11:00|60|4|50;1|2026-06-11|11:00|60|5|50;1|2026-06-10|11:00|60|6|50;"
                        "1|2026-06-09|11:00|60|7|50"),
                     c);
    expect(n == kChargesMax && proche(c[5].kwh, 6.0f), "charges : six lignes au plus");
    // Total : l'énergie des lignes qui en ont une, la part du soleil pondérée par l'énergie des lignes qui en ont une.
    n = charges_lire(ch("2|2026-11-09|09:02|103|12.4|76;1|2026-11-09|01:00|120|14.4|0"), c);
    ChargesTotal t = charges_total(c, n);
    expect(proche(t.kwh, 26.8f) && std::fabs(t.soleil - 35.1642f) < 0.01f,
           "charges : total 26,8 kWh dont 35 % par le soleil (12,4 kWh à 76 % et 14,4 kWh à 0 %)");
    n = charges_lire(ch("1|2026-06-15|11:00|120|7.4|;2|2026-06-15|13:00|60|3.0|50"), c);
    t = charges_total(c, n);
    expect(proche(t.kwh, 10.4f) && proche(t.soleil, 50.0f),
           "charges : la part du soleil ne compte que les lignes où elle est connue");
    n = charges_lire(ch("1|2026-06-15|11:00|120|7.4|;2|2026-06-15|13:00|60|3.0|nan"), c);
    t = charges_total(c, n);
    expect(proche(t.kwh, 10.4f) && std::isnan(t.soleil), "charges : aucune part connue = total sans part du soleil");
    n = charges_lire(ch("1|2026-06-15|11:00|120||50"), c);
    t = charges_total(c, n);
    expect(n == 1 && std::isnan(t.kwh) && std::isnan(t.soleil), "charges : aucune énergie lisible = total inconnu");
    t = charges_total(nullptr, 3);
    expect(std::isnan(t.kwh) && std::isnan(t.soleil) && std::isnan(charges_total(c, 0).kwh), "charges : total sans charge");
    // La charge en cours : sa fin tombe de 30 minutes avant à 10 minutes après maintenant (07:45 le 16/06/2026).
    const int32_t ce_matin = jour_civil(2026, 6, 16) * 1440 + 7 * 60 + 45;
    n = charges_lire(ch("1|2026-06-16|06:02|103|12.4|76"), c);   // 06:02 + 1 h 43 = 07:45
    expect(n == 1 && charge_en_cours(c[0], ce_matin) && charge_en_cours(c[0], ce_matin + 30) &&
               charge_en_cours(c[0], ce_matin - 10) && !charge_en_cours(c[0], ce_matin + 31) &&
               !charge_en_cours(c[0], ce_matin - 11),
           "charge en cours : la fin de 10 minutes après à 30 minutes avant maintenant");
    n = charges_lire(ch("1|2026-06-15|06:02|103|12.4|76"), c);   // la même, la veille
    expect(n == 1 && !charge_en_cours(c[0], ce_matin), "charge en cours : la charge d'hier ne l'est pas");
    n = charges_lire(ch("1|2026-06-15|23:00|480|40.0|50"), c);   // finie à 07:00 aujourd'hui, 45 minutes avant
    expect(n == 1 && !charge_en_cours(c[0], ce_matin) && charge_en_cours(c[0], ce_matin - 30),
           "charge en cours : une charge de la nuit se compte d'un jour à l'autre");
    n = charges_lire(ch("1|2026-06-16|06:02|103|12.4|76"), c);
    expect(!charge_en_cours(c[0], -1) && !charge_en_cours(c[0], 0), "charge en cours : sans horloge réglée, non");
    n = charges_lire(ch("1|2026-06-16|06:02||12.4|76"), c);   // durée inconnue
    expect(n == 1 && !charge_en_cours(c[0], ce_matin), "charge en cours : sans durée lisible, non");
    n = charges_lire(ch("1|2026-06-16||103|12.4|76"), c);   // heure inconnue
    expect(n == 1 && !charge_en_cours(c[0], ce_matin), "charge en cours : sans heure lisible, non");
    n = charges_lire(ch("1||06:02|103|12.4|76"), c);   // jour inconnu
    expect(n == 1 && !charge_en_cours(c[0], ce_matin), "charge en cours : sans jour lisible, non");
}

// Consommation du jour empilée de la page « Aujourd'hui » (tab5_maj_voiture_jour, ADR-0078) : une série de
// 24 kWh par rang (0 = la maison sans les voitures, 1 et 2 = les voitures), les totaux et la part du soleil.
static void test_conso_jour() {
    ConsoJour c;
    expect(!conso_jour_voitures(c) && std::isnan(conso_jour_pile(c, 0)), "conso : rien reçu, aucune couche");
    expect(conso_jour_lire(ch("1"), ch("0.1;0.2;;3.5"), c) && c.recue[1] && !c.recue[0] && !c.recue[2] &&
               proche(c.kwh[1][0], 0.1f) && proche(c.kwh[1][1], 0.2f) && std::isnan(c.kwh[1][2]) &&
               proche(c.kwh[1][3], 3.5f) && std::isnan(c.kwh[1][4]) && std::isnan(c.kwh[1][23]),
           "conso : une série, le champ vide vaut NAN, la fin de la journée aussi");
    // Un rang qui n'est pas 0, 1 ou 2 : refusé, rien n'est écrit.
    ConsoJour v;
    const char* mauvais[] = {"3", "", "01", "a", "-1", "10", "1 "};
    bool refus = true;
    for (const char* r : mauvais) refus = refus && !conso_jour_lire(ch(r), ch("1;2;3"), v);
    refus = refus && !conso_jour_lire(Champ{nullptr, 1}, ch("1;2;3"), v);
    expect(refus && !v.recue[0] && !v.recue[1] && !v.recue[2], "conso : un rang inconnu n'écrit rien");
    // Le payload vide retire la ligne ; les autres lignes restent.
    expect(conso_jour_lire(ch("0"), ch("1;1;1"), c) && c.recue[0] && c.recue[1], "conso : la maison et la voiture 1");
    expect(conso_jour_lire(ch("1"), ch(""), c) && !c.recue[1] && c.recue[0], "conso : une série vide retire la ligne");
    expect(conso_jour_lire(ch("1"), Champ{nullptr, 0}, c) && !c.recue[1], "conso : valeurs sans pointeur = vide");
    // Valeurs fausses : illisible, négative, absurde = NAN ; au-delà de 24 valeurs, ignorées.
    expect(conso_jour_lire(ch("2"), ch("abc;-3;1e99;2.5;inf;nan"), v) && std::isnan(v.kwh[2][0]) &&
               std::isnan(v.kwh[2][1]) && std::isnan(v.kwh[2][2]) && proche(v.kwh[2][3], 2.5f) && std::isnan(v.kwh[2][4]) &&
               std::isnan(v.kwh[2][5]),
           "conso : une valeur fausse est inconnue");
    expect(conso_jour_lire(ch("2"), ch("1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;1;9;9;9"), v) && proche(v.kwh[2][23], 1.0f),
           "conso : au plus 24 valeurs");
    // Une voiture qui n'a aucune heure connue ne fait pas la couche ; des zéros, si (elle a des lignes).
    ConsoJour d;
    conso_jour_lire(ch("0"), ch("1;1;1"), d);
    conso_jour_lire(ch("1"), ch(";;;;;;;;;;;;;;;;;;;;;;;"), d);
    expect(d.recue[1] && !conso_jour_voitures(d), "conso : 24 heures vides, pas de couche");
    conso_jour_lire(ch("1"), ch("0;0;0"), d);
    expect(conso_jour_voitures(d), "conso : des zéros sont des valeurs : la couche existe");
    ConsoJour seule;
    conso_jour_lire(ch("0"), ch("1;2;3"), seule);
    expect(!conso_jour_voitures(seule), "conso : la maison seule ne fait pas la couche");

    // La pile d'une heure : la somme des lignes reçues qui y ont une valeur.
    ConsoJour p;
    conso_jour_lire(ch("0"), ch("1;2;;"), p);
    conso_jour_lire(ch("1"), ch("0.5;;;"), p);
    expect(proche(conso_jour_pile(p, 0), 1.5f) && proche(conso_jour_pile(p, 1), 2.0f) && std::isnan(conso_jour_pile(p, 2)) &&
               std::isnan(conso_jour_pile(p, 24)) && std::isnan(conso_jour_pile(p, -1)),
           "conso : pile = somme des lignes connues, NAN hors journée");

    // Totaux et part du soleil, à la main. Heures 0 à 3, maison 1 kWh partout, voiture 1 : 0, 2, 0, 0 ;
    // voiture 2 : 0, 0, 3, 0 ; production 0, 4, 2, 5. Heure 1 : disponible 4 - 1 = 3, le soleil couvre
    // min(2, 3) = 2 ; heure 2 : disponible 1, min(3, 1) = 1 ; les heures 0 et 3 ne chargent pas. Soleil 3 kWh
    // sur 5 : 60 %.
    ConsoJour a;
    conso_jour_lire(ch("0"), ch("1;1;1;1"), a);
    conso_jour_lire(ch("1"), ch("0;2;0;0"), a);
    conso_jour_lire(ch("2"), ch("0;0;3;0"), a);
    const float prod_a[4] = {0.0f, 4.0f, 2.0f, 5.0f};
    ConsoJourTotaux t = conso_jour_totaux(a, prod_a, 4);
    expect(proche_w(t.maison, 4.0f) && proche_w(t.voiture[0], 2.0f) && proche_w(t.voiture[1], 3.0f) &&
               proche_w(t.voitures, 5.0f) && proche_w(t.part, 60.0f),
           "conso : totaux du jour et part du soleil (3 kWh sur 5)");
    // Charge de nuit : aucune production, 0 %.
    ConsoJour n;
    conso_jour_lire(ch("0"), ch("1;1;1"), n);
    conso_jour_lire(ch("1"), ch("3;3;3"), n);
    const float prod_nuit[3] = {0.0f, 0.0f, 0.0f};
    t = conso_jour_totaux(n, prod_nuit, 3);
    expect(proche_w(t.part, 0.0f) && proche_w(t.voitures, 9.0f), "conso : une charge de nuit = 0 % par le soleil");
    // Deux voitures ensemble partagent le même soleil : 0,5 kWh de maison, 2 × 4 kWh, 5,2 kWh produits :
    // disponible 4,7, soleil min(8, 4,7) = 4,7 sur 8 = 58,75 % (et non 100 % : le soleil serait compté deux fois).
    ConsoJour deux;
    conso_jour_lire(ch("0"), ch("0.5"), deux);
    conso_jour_lire(ch("1"), ch("4"), deux);
    conso_jour_lire(ch("2"), ch("4"), deux);
    const float prod_deux[1] = {5.2f};
    t = conso_jour_totaux(deux, prod_deux, 1);
    expect(proche_w(t.part, 58.75f), "conso : deux voitures qui chargent ensemble ne comptent qu'une fois le soleil");
    // Plus de soleil que de besoin : bornée à 100 %. Une voiture seule, la production de l'heure énorme.
    ConsoJour beaucoup;
    conso_jour_lire(ch("0"), ch("0"), beaucoup);
    conso_jour_lire(ch("1"), ch("2"), beaucoup);
    const float prod_beaucoup[1] = {10.0f};
    t = conso_jour_totaux(beaucoup, prod_beaucoup, 1);
    expect(proche_w(t.part, 100.0f), "conso : le soleil couvre toute la charge = 100 %");
    // Sans ligne de maison, sans production ou sans charge à compter : pas de part (les totaux restent).
    ConsoJour sans_maison;
    conso_jour_lire(ch("1"), ch("2;2"), sans_maison);
    t = conso_jour_totaux(sans_maison, prod_a, 4);
    expect(std::isnan(t.part) && std::isnan(t.maison) && proche_w(t.voitures, 4.0f) && std::isnan(t.voiture[1]),
           "conso : sans maison, pas de part du soleil");
    t = conso_jour_totaux(a, nullptr, 0);
    expect(std::isnan(t.part) && proche_w(t.voitures, 5.0f), "conso : sans production, pas de part du soleil");
    t = conso_jour_totaux(a, prod_a, 0);
    expect(std::isnan(t.part), "conso : production de 0 heure, pas de part");
    ConsoJour tout_zero;
    conso_jour_lire(ch("0"), ch("1;1"), tout_zero);
    conso_jour_lire(ch("1"), ch("0;0.005"), tout_zero);
    t = conso_jour_totaux(tout_zero, prod_a, 4);
    expect(std::isnan(t.part), "conso : moins de 10 Wh de charge dans le jour, pas de part");
    // Une heure sans ligne de maison est exclue des deux sommes ; une heure sans production vaut 0.
    ConsoJour trou;
    conso_jour_lire(ch("0"), ch("1;;1"), trou);          // heure 1 : pas de maison
    conso_jour_lire(ch("1"), ch("2;2;2"), trou);
    const float prod_trou[3] = {3.0f, 3.0f, NAN};        // heure 2 : production inconnue = 0
    t = conso_jour_totaux(trou, prod_trou, 3);
    // Heure 0 : disponible 2, soleil min(2, 2) = 2 ; heure 2 : disponible 0, soleil 0 ; 2 kWh sur 4 = 50 %.
    expect(proche_w(t.part, 50.0f) && proche_w(t.voitures, 6.0f), "conso : heure sans maison exclue, heure sans production = 0");
    // Une heure au-delà de la production reçue vaut 0 aussi.
    ConsoJour loin;
    conso_jour_lire(ch("0"), ch(";;;;1"), loin);
    conso_jour_lire(ch("1"), ch(";;;;2"), loin);
    t = conso_jour_totaux(loin, prod_a, 4);
    expect(proche_w(t.part, 0.0f), "conso : une heure que la production n'a pas reçue vaut 0");
}

// Bilan du mois des voitures (tab5_maj_voiture_bilan, ADR-0080) : onze champs, cinq par voiture puis la part
// de la maison ; les totaux et ce que chaque voiture pèse dans la maison.
static void test_voiture_bilan() {
    VoitureBilanLu b;
    // La sortie `bilan` du script de HA pour deux voitures (tests/test_voitures_charges.py : « 28.4|26|246|11.6|21.0|
    // 6.0|87||||0.8|10 ») : la première roule 246 km, la seconde n'a pas d'odomètre.
    expect(voiture_bilan_lire(ch("28.4|26|246|11.6|21.0|6.0|87|||0.8|10"), b) && b.voiture[0].presente &&
               b.voiture[1].presente && proche(b.voiture[0].kwh, 28.4f) && proche(b.voiture[0].soleil, 26.0f) &&
               proche(b.voiture[0].km, 246.0f) && proche(b.voiture[0].conso, 11.6f) && proche(b.voiture[0].reseau, 21.0f) &&
               proche(b.voiture[1].kwh, 6.0f) && proche(b.voiture[1].soleil, 87.0f) && std::isnan(b.voiture[1].km) &&
               std::isnan(b.voiture[1].conso) && proche(b.voiture[1].reseau, 0.8f) && proche(b.part, 10.0f),
           "bilan voitures : deux voitures, la seconde sans odomètre");
    // Une seule voiture : les cinq champs de l'autre sont vides ; la voiture 2 seule fait de même.
    expect(voiture_bilan_lire(ch("12.5|40|||7.5||||||55"), b) && b.voiture[0].presente && !b.voiture[1].presente &&
               std::isnan(b.voiture[0].km) && proche(b.part, 55.0f),
           "bilan voitures : la voiture 1 seule");
    expect(voiture_bilan_lire(ch("|||||3.5|nan|120|18.0|2.5|"), b) && !b.voiture[0].presente && b.voiture[1].presente &&
               std::isnan(b.voiture[1].soleil) && proche(b.voiture[1].km, 120.0f) && proche(b.voiture[1].conso, 18.0f) &&
               std::isnan(b.part),
           "bilan voitures : la voiture 2 seule, la part du soleil « nan », la part de la maison vide");
    // Vide, blanc, pointeur nul, sans énergie lisible : aucune voiture (les autres champs seuls n'y font rien).
    expect(!voiture_bilan_lire(ch(""), b) && !b.voiture[0].presente && !b.voiture[1].presente, "bilan voitures : vide");
    expect(!voiture_bilan_lire(Champ{nullptr, 5}, b) && !b.voiture[0].presente, "bilan voitures : pointeur nul");
    expect(!voiture_bilan_lire(ch("||||||||||"), b) && !voiture_bilan_lire(ch("abc|50|10|10|5|||||||"), b) &&
               !voiture_bilan_lire(ch("-2|50|10|10|5||||||"), b) && !voiture_bilan_lire(ch("1e99|50||||||||"), b) &&
               !voiture_bilan_lire(ch("nan|50|10|10|5|nan|1|1|1|1|10"), b),
           "bilan voitures : sans énergie lisible (vide, illisible, négative, absurde, nan) la voiture n'existe pas");
    // Hors bornes ou illisible : inconnu, jamais une valeur fausse.
    expect(voiture_bilan_lire(ch("10|150|-5|2000|-1|5|abc|1e9|-3|x|101"), b) && std::isnan(b.voiture[0].soleil) &&
               std::isnan(b.voiture[0].km) && std::isnan(b.voiture[0].conso) && std::isnan(b.voiture[0].reseau) &&
               proche(b.voiture[1].kwh, 5.0f) && std::isnan(b.voiture[1].soleil) && std::isnan(b.voiture[1].km) &&
               std::isnan(b.voiture[1].conso) && std::isnan(b.voiture[1].reseau) && std::isnan(b.part),
           "bilan voitures : hors bornes = inconnu");
    // Un champ de trop est ignoré ; un payload court se lit « vide » à la fin.
    expect(voiture_bilan_lire(ch("10|50|100|15|5||||||20|futur|autre"), b) && proche(b.part, 20.0f),
           "bilan voitures : un champ de trop est ignoré");
    expect(voiture_bilan_lire(ch("10|50"), b) && b.voiture[0].presente && proche(b.voiture[0].soleil, 50.0f) &&
               !b.voiture[1].presente && std::isnan(b.part),
           "bilan voitures : payload court, le reste inconnu");
    // 0 kWh ce mois-ci : la voiture existe (elle n'a pas chargé), sa part n'a pas de sens.
    expect(voiture_bilan_lire(ch("0.0|nan|||0.0||||||0"), b) && b.voiture[0].presente && proche(b.voiture[0].kwh, 0.0f),
           "bilan voitures : une voiture qui n'a pas chargé existe");

    // Totaux : 28.4 kWh à 26 % + 6.0 kWh à 87 % = 34.4 kWh dont 7.384 + 5.22 = 12.604 du soleil (36.64 %),
    // réseau 21.0 + 0.8 = 21.8.
    voiture_bilan_lire(ch("28.4|26|246|11.6|21.0|6.0|87|||0.8|10"), b);
    VoitureBilanTotal t = voiture_bilan_total(b);
    expect(proche_w(t.kwh, 34.4f) && proche_w(t.soleil_kwh, 12.604f) && proche_w(t.soleil, 36.64f) &&
               proche_w(t.reseau, 21.8f),
           "bilan voitures : totaux de deux voitures");
    // Une part inconnue n'entre ni au numérateur ni au dénominateur ; sans part du tout, NAN.
    voiture_bilan_lire(ch("10|50|||5|10|nan|||5|"), b);
    t = voiture_bilan_total(b);
    expect(proche_w(t.kwh, 20.0f) && proche_w(t.soleil, 50.0f) && proche_w(t.soleil_kwh, 5.0f) && proche_w(t.reseau, 10.0f),
           "bilan voitures : la part inconnue n'est pas comptée dans la part du soleil");
    voiture_bilan_lire(ch("10|nan|||||nan||||"), b);
    t = voiture_bilan_total(b);
    expect(proche_w(t.kwh, 10.0f) && std::isnan(t.soleil) && std::isnan(t.soleil_kwh) && std::isnan(t.reseau),
           "bilan voitures : sans part ni réseau connus, NAN");
    voiture_bilan_lire(ch("0.0|50|||0.0||||||"), b);
    t = voiture_bilan_total(b);
    expect(proche_w(t.kwh, 0.0f) && std::isnan(t.soleil), "bilan voitures : 0 kWh, la part du soleil est sans objet");
    VoitureBilanLu vide;
    t = voiture_bilan_total(vide);
    expect(std::isnan(t.kwh) && std::isnan(t.soleil) && std::isnan(t.reseau), "bilan voitures : total sans voiture");

    // Ce que chaque voiture pèse dans la maison : la part répartie à l'énergie.
    float parts[kVoituresMax];
    voiture_bilan_lire(ch("30|||||10|||||40"), b);
    voiture_bilan_parts(b, parts);
    expect(proche_w(parts[0], 30.0f) && proche_w(parts[1], 10.0f), "bilan voitures : 40 % de la maison, 30 + 10");
    voiture_bilan_lire(ch("30||||||||||"), b);   // la part de la maison inconnue
    voiture_bilan_parts(b, parts);
    expect(std::isnan(parts[0]) && std::isnan(parts[1]), "bilan voitures : sans part de la maison, pas de répartition");
    voiture_bilan_lire(ch("|||||8|||||5"), b);   // la voiture 1 absente
    voiture_bilan_parts(b, parts);
    expect(std::isnan(parts[0]) && proche_w(parts[1], 5.0f), "bilan voitures : une voiture absente n'a pas de part");
    voiture_bilan_lire(ch("0.0|||||0.0|||||0"), b);   // aucune énergie : rien à répartir
    voiture_bilan_parts(b, parts);
    expect(std::isnan(parts[0]), "bilan voitures : sans énergie, rien à répartir");
}

static void test_voiture_lire() {
    VoitureLue v;
    expect(voiture_lire(ch("Model Y|78|412|km|3|7200|12.4|90|95"), v) && v.presente && champ_est(v.nom, "Model Y") &&
               proche(v.batterie, 78.0f) && proche(v.autonomie, 412.0f) && champ_est(v.unite_distance, "km") &&
               v.etat == VoitureEtat::EN_CHARGE && proche(v.puissance, 7200.0f) && proche(v.energie, 12.4f) &&
               proche(v.limite, 90.0f) && proche(v.minutes, 95.0f) && v.compteur_compte,
           "voiture : tous les champs, le compteur compte les voitures par défaut");
    expect(voiture_lire(ch("Model Y|78|412|km|3|7200|12.4|90|95|0"), v) && !v.compteur_compte,
           "voiture : « 0 » = le compteur de la maison ne compte pas les voitures");
    expect(voiture_lire(ch("Model Y|78|412|km|3|7200|12.4|90|95|1"), v) && v.compteur_compte &&
               voiture_lire(ch("Model Y|78|||3|7200|||95|oui"), v) && v.compteur_compte &&
               voiture_lire(ch("Model Y|78|||3|7200|||95|2"), v) && v.compteur_compte,
           "voiture : « 1 », illisible ou hors bornes = il les compte");
    expect(!voiture_lire(ch(""), v) && !v.presente, "voiture : vide = absente");
    expect(!voiture_lire(ch("||||||||"), v) && !v.presente, "voiture : champs tous vides = absente");
    expect(!voiture_lire(Champ{nullptr, 3}, v) && !v.presente, "voiture : pointeur nul");
    // Un ancien payload (moins de champs) : les champs manquants se lisent « vides ».
    expect(voiture_lire(ch("Model 3|55"), v) && v.presente && proche(v.batterie, 55.0f) && std::isnan(v.autonomie) &&
               v.unite_distance.n == 0 && v.etat == VoitureEtat::INCONNUE && std::isnan(v.puissance) &&
               std::isnan(v.energie) && std::isnan(v.limite) && std::isnan(v.minutes),
           "voiture : payload court, le reste inconnu");
    // Hors bornes, illisible, non fini : inconnu, jamais une valeur fausse.
    expect(voiture_lire(ch("X|150|-5|mi|9|-1|-2|101|1e99"), v) && v.presente && std::isnan(v.batterie) &&
               std::isnan(v.autonomie) && v.etat == VoitureEtat::INCONNUE && std::isnan(v.puissance) &&
               std::isnan(v.energie) && std::isnan(v.limite) && std::isnan(v.minutes),
           "voiture : hors bornes = inconnu");
    expect(voiture_lire(ch("X|abc|nan|km|x|inf||unknown|"), v) && std::isnan(v.batterie) && std::isnan(v.autonomie) &&
               v.etat == VoitureEtat::INCONNUE && std::isnan(v.puissance) && std::isnan(v.limite),
           "voiture : illisible ou non fini = inconnu");
    // Bornes incluses, états, champs de trop ignorés, nom vide mais le reste là.
    expect(voiture_lire(ch("A|0|10000|km|1|0|0|100|10080|en|trop"), v) && proche(v.batterie, 0.0f) &&
               proche(v.autonomie, 10000.0f) && v.etat == VoitureEtat::DEBRANCHEE && proche(v.puissance, 0.0f) &&
               proche(v.limite, 100.0f) && proche(v.minutes, 10080.0f),
           "voiture : bornes incluses, champs de trop ignorés");
    expect(voiture_lire(ch("B|80|||2"), v) && v.etat == VoitureEtat::BRANCHEE && std::isnan(v.autonomie),
           "voiture : branchée sans charge");
    // Débranchée = 0 W, même si le capteur de puissance garde sa dernière valeur ; branchée : la valeur lue.
    expect(voiture_lire(ch("D|60|||1|7200"), v) && v.etat == VoitureEtat::DEBRANCHEE && proche(v.puissance, 0.0f) &&
               voiture_lire(ch("P|60|||2|7200"), v) && v.etat == VoitureEtat::BRANCHEE && proche(v.puissance, 7200.0f),
           "voiture : débranchée = 0 W");
    // Des espaces seulement (un gabarit qui rend du blanc) : pas de voiture.
    expect(!voiture_lire(ch("   "), v) && !v.presente && !voiture_lire(ch(" | |\t|"), v) && !v.presente,
           "voiture : des espaces seulement = absente");
    expect(voiture_lire(ch("|80"), v) && v.presente && v.nom.n == 0 && proche(v.batterie, 80.0f),
           "voiture : nom vide, le reste est montré");
}

// Lot 7 (ADR-0081) : les onze champs de la page « État », ajoutés à la fin du payload.
static void test_voiture_etat_lire() {
    VoitureLue v;
    const char* debut = "Model Y|78|412|km|3|7200|12.4|90|95|1|";
    // Un payload d'avant (dix champs), ou court : tout ce qui est de l'état se lit « inconnu ».
    expect(voiture_lire(ch("Model Y|78|412|km|3|7200|12.4|90|95|1"), v) && v.unite_pression.n == 0 &&
               v.unite_temperature.n == 0 && std::isnan(v.temp_int) && std::isnan(v.temp_ext) &&
               v.verrouillee == VoitureOuiNon::INCONNU && v.sentinelle == VoitureOuiNon::INCONNU &&
               v.logiciel_a_jour == VoitureOuiNon::INCONNU,
           "voiture état : un payload d'avant (dix champs) lit tout l'état « inconnu »");
    bool pneus_inconnus = true;
    for (int i = 0; i < kVoiturePneus; i++) pneus_inconnus = pneus_inconnus && std::isnan(v.pneu[i]) && std::isnan(v.pneu_bar[i]);
    expect(pneus_inconnus && voiture_pneus_verdict(v.pneu_bar) == PneusVerdict::INCONNU,
           "voiture état : sans pneu, pas de verdict");
    expect(voiture_lire(ch("Model 3|55"), v) && v.verrouillee == VoitureOuiNon::INCONNU && std::isnan(v.pneu[0]),
           "voiture état : un payload court");
    // Les onze champs, dans l'ordre du contrat ; les dix premiers ne bougent pas.
    const std::string plein = std::string(debut) + "2.9|2.8|2.7|2.9|bar|19|14|°C|1|0|1";
    expect(voiture_lire(ch(plein.c_str()), v) && champ_est(v.nom, "Model Y") && proche(v.batterie, 78.0f) &&
               v.etat == VoitureEtat::EN_CHARGE && v.compteur_compte && proche(v.pneu[0], 2.9f) &&
               proche(v.pneu[1], 2.8f) && proche(v.pneu[2], 2.7f) && proche(v.pneu[3], 2.9f) &&
               proche(v.pneu_bar[2], 2.7f) && champ_est(v.unite_pression, "bar") && proche(v.temp_int, 19.0f) &&
               proche(v.temp_ext, 14.0f) && champ_est(v.unite_temperature, "°C") &&
               v.verrouillee == VoitureOuiNon::OUI && v.sentinelle == VoitureOuiNon::NON &&
               v.logiciel_a_jour == VoitureOuiNon::OUI,
           "voiture état : tous les champs, dans l'ordre");
    expect(voiture_pneus_verdict(v.pneu_bar) == PneusVerdict::CORRECTS, "voiture état : quatre pneus bons = corrects");
    // Les unités de pression : psi et kPa donnent les mêmes bar ; la casse ne compte pas ; vide = bar.
    expect(voiture_lire(ch((std::string(debut) + "42|42|42|42|psi").c_str()), v) && proche(v.pneu[0], 42.0f) &&
               std::fabs(v.pneu_bar[0] - 2.896f) < 0.01f && voiture_pneus_verdict(v.pneu_bar) == PneusVerdict::CORRECTS,
           "voiture état : 42 psi = 2,9 bar, corrects");
    expect(voiture_lire(ch((std::string(debut) + "290|290|290|290|kPa").c_str()), v) && proche(v.pneu_bar[3], 2.9f) &&
               voiture_lire(ch((std::string(debut) + "290|290|290|290|KPA").c_str()), v) && proche(v.pneu_bar[3], 2.9f),
           "voiture état : 290 kPa = 2,9 bar, sans tenir compte de la casse");
    expect(voiture_lire(ch((std::string(debut) + "2.9|2.9|2.9|2.9").c_str()), v) && proche(v.pneu_bar[0], 2.9f) &&
               v.unite_pression.n == 0,
           "voiture état : pas d'unité de pression = bar");
    expect(proche(pression_en_bar(2900.0f, ch("hPa")), 2.9f) && proche(pression_en_bar(2900.0f, ch("mbar")), 2.9f) &&
               proche(pression_en_bar(290000.0f, ch("Pa")), 2.9f) && proche(pression_en_bar(290.0f, ch("cbar")), 2.9f),
           "pression : hPa, mbar, Pa et cbar");
    expect(std::isnan(pression_en_bar(2.9f, ch("kgf"))) && std::isnan(pression_en_bar(NAN, ch("bar"))) &&
               std::isnan(pression_en_bar(INFINITY, ch("bar"))) && std::isnan(pression_en_bar(2.9f, ch("ba"))) &&
               std::isnan(pression_en_bar(2.9f, ch("bars"))),
           "pression : unité inconnue ou valeur non finie = inconnue (pas de préfixe : « ba », « bars »)");
    // Unité inconnue : les quatre inconnus (une valeur sans son unité ne se montre pas).
    expect(voiture_lire(ch((std::string(debut) + "2.9|2.9|2.9|2.9|torr").c_str()), v) && std::isnan(v.pneu[0]) &&
               std::isnan(v.pneu_bar[3]) && voiture_pneus_verdict(v.pneu_bar) == PneusVerdict::INCONNU,
           "voiture état : unité de pression inconnue, pas de pneu");
    // Hors bornes : zéro, négatif, au-delà de 10 bar, illisible, « nan » : inconnu, jamais une fausse valeur.
    expect(voiture_lire(ch((std::string(debut) + "0|-2.8|10.01|abc|bar").c_str()), v) && std::isnan(v.pneu[0]) &&
               std::isnan(v.pneu[1]) && std::isnan(v.pneu[2]) && std::isnan(v.pneu[3]),
           "voiture état : 0, négatif, plus de 10 bar, illisible = inconnu");
    expect(voiture_lire(ch((std::string(debut) + "10|nan|unknown||bar").c_str()), v) && proche(v.pneu[0], 10.0f) &&
               std::isnan(v.pneu[1]) && std::isnan(v.pneu[2]) && std::isnan(v.pneu[3]),
           "voiture état : 10 bar inclus, « nan », « unknown » et vide = inconnu");
    // Le verdict : bas dès qu'un pneu connu est sous 2,2 bar ; corrects seulement avec les quatre.
    float bons[kVoiturePneus] = {2.9f, 2.8f, 2.7f, 2.9f};
    float un_bas[kVoiturePneus] = {2.9f, 2.1f, 2.7f, 2.9f};
    float limite[kVoiturePneus] = {2.2f, 2.2f, 2.2f, 2.2f};
    float trois[kVoiturePneus] = {2.9f, NAN, 2.7f, 2.9f};
    float trois_dont_un_bas[kVoiturePneus] = {2.9f, NAN, 1.5f, 2.9f};
    float aucun[kVoiturePneus] = {NAN, NAN, NAN, NAN};
    expect(voiture_pneus_verdict(bons) == PneusVerdict::CORRECTS && voiture_pneus_verdict(un_bas) == PneusVerdict::BAS &&
               voiture_pneus_verdict(limite) == PneusVerdict::CORRECTS,
           "pneus : corrects, un bas, et le seuil lui-même est correct");
    expect(voiture_pneus_verdict(trois) == PneusVerdict::INCONNU && voiture_pneus_verdict(aucun) == PneusVerdict::INCONNU &&
               voiture_pneus_verdict(trois_dont_un_bas) == PneusVerdict::BAS,
           "pneus : trois connus = pas de verdict, sauf un bas parmi eux");
    // Températures : °C et °F tels quels, bornes de -100 à 200, hors bornes ou illisible : inconnue.
    expect(voiture_lire(ch((std::string(debut) + "||||bar|-12.5|104|°F").c_str()), v) && proche(v.temp_int, -12.5f) &&
               proche(v.temp_ext, 104.0f) && champ_est(v.unite_temperature, "°F"),
           "voiture état : températures négative et en °F");
    expect(voiture_lire(ch((std::string(debut) + "||||bar|-100|200|°C").c_str()), v) && proche(v.temp_int, -100.0f) &&
               proche(v.temp_ext, 200.0f) &&
               voiture_lire(ch((std::string(debut) + "||||bar|-100.1|200.1|°C").c_str()), v) && std::isnan(v.temp_int) &&
               std::isnan(v.temp_ext) &&
               voiture_lire(ch((std::string(debut) + "||||bar|abc|nan|").c_str()), v) && std::isnan(v.temp_int) &&
               std::isnan(v.temp_ext) && v.unite_temperature.n == 0,
           "voiture état : bornes des températures, hors bornes et illisible = inconnue");
    expect(voiture_lire(ch((std::string(debut) + "||||bar|0|0|°C").c_str()), v) && proche(v.temp_int, 0.0f) &&
               proche(v.temp_ext, 0.0f),
           "voiture état : 0 °C est une valeur, pas une absence");
    // Verrou, sentinelle, logiciel : « 1 » oui, « 0 » non, tout le reste inconnu.
    expect(voiture_lire(ch((std::string(debut) + "||||bar|||°C|0|1|0").c_str()), v) &&
               v.verrouillee == VoitureOuiNon::NON && v.sentinelle == VoitureOuiNon::OUI &&
               v.logiciel_a_jour == VoitureOuiNon::NON,
           "voiture état : « 0 » et « 1 »");
    expect(voiture_lire(ch((std::string(debut) + "||||bar|||°C|2|oui|").c_str()), v) &&
               v.verrouillee == VoitureOuiNon::INCONNU && v.sentinelle == VoitureOuiNon::INCONNU &&
               v.logiciel_a_jour == VoitureOuiNon::INCONNU &&
               voiture_lire(ch((std::string(debut) + "||||bar|||°C|11|-1|unknown").c_str()), v) &&
               v.verrouillee == VoitureOuiNon::INCONNU && v.sentinelle == VoitureOuiNon::INCONNU &&
               v.logiciel_a_jour == VoitureOuiNon::INCONNU,
           "voiture état : autre chose que « 0 » et « 1 » = inconnu");
    // Un champ de trop après les vingt et un est ignoré.
    expect(voiture_lire(ch((plein + "|trop|encore").c_str()), v) && v.logiciel_a_jour == VoitureOuiNon::OUI &&
               proche(v.pneu[0], 2.9f),
           "voiture état : champs de trop ignorés");
    // Une voiture « débranchée » garde ses pneus : l'état n'efface que la puissance.
    expect(voiture_lire(ch("D|60|||1|7200|||||2.9|2.9|2.9|2.9|bar|20|10|°C|1|0|1"), v) &&
               v.etat == VoitureEtat::DEBRANCHEE && proche(v.puissance, 0.0f) && proche(v.pneu[0], 2.9f) &&
               proche(v.temp_ext, 10.0f),
           "voiture état : débranchée, les pneus et les températures restent");
    // Un payload qui ne porte que de l'état est une voiture (un champ lisible suffit).
    expect(voiture_lire(ch("||||||||||2.9|2.9|2.9|2.9|bar"), v) && v.presente && v.nom.n == 0 &&
               voiture_pneus_verdict(v.pneu_bar) == PneusVerdict::CORRECTS,
           "voiture état : seulement l'état, la voiture est présente");
}

// Page « Trajets » du popup Voitures (tab5_maj_voiture_trajets, ADR-0083) :
// « debut|compteur_km|km_mois|kwh_100km|km_jours|kwh_jours ».
static void test_trajets_lire() {
    TrajetsLu t;
    expect(trajets_lire(ch("2026-06-10|41280|600|18.6|62;81;47;112;74;38;5|0;0;19.8;11;0;0;12.4"), t) && t.presente &&
               t.annee == 2026 && t.mois == 6 && t.jour == 10 && proche(t.compteur, 41280.0f) &&
               proche(t.km_mois, 600.0f) && proche(t.kwh_100km, 18.6f) && proche(t.km[0], 62.0f) &&
               proche(t.km[3], 112.0f) && proche(t.km[6], 5.0f) && proche(t.kwh[2], 19.8f) &&
               proche(t.kwh[3], 11.0f) && proche(t.kwh[6], 12.4f),
           "trajets : un payload complet");
    // Les sept jours : le premier, le dernier, et rien hors de la fenêtre.
    int jm = 0, js = 0;
    expect(trajets_jour(t, 0, jm, js) && jm == 10 && js == 3 && trajets_jour(t, 6, jm, js) && jm == 16 && js == 2 &&
               !trajets_jour(t, -1, jm, js) && !trajets_jour(t, kTrajetsJours, jm, js),
           "trajets : le 10 juin 2026 est un mercredi, le 16 un mardi ; hors fenêtre refusé");
    // La fenêtre traverse un mois, une année, un 29 février : jour du mois et jour de la semaine suivent.
    TrajetsLu m;
    trajets_lire(ch("2026-06-28|||||"), m);
    expect(trajets_jour(m, 3, jm, js) && jm == 1 && js == 3 && trajets_jour(m, 6, jm, js) && jm == 4 && js == 6,
           "trajets : de juin à juillet");
    trajets_lire(ch("2026-12-29|||||"), m);
    expect(trajets_jour(m, 3, jm, js) && jm == 1 && js == 5, "trajets : de décembre à janvier");
    trajets_lire(ch("2028-02-27|||||"), m);
    expect(trajets_jour(m, 2, jm, js) && jm == 29 && js == 2 && trajets_jour(m, 3, jm, js) && jm == 1 && js == 3,
           "trajets : 2028 est bissextile");

    // Rien reçu, ou rien que des blancs : pas de voiture (sa colonne disparaît).
    TrajetsLu v;
    expect(!trajets_lire(ch(""), v) && !v.presente && !trajets_lire(Champ{nullptr, 5}, v) && !v.presente &&
               !trajets_lire(ch("|||||"), v) && !trajets_lire(ch("  | \t|||| "), v) && !v.presente,
           "trajets : payload vide ou blanc = la voiture n'a pas d'odomètre");
    // Un odomètre choisi sans aucun relevé : la voiture est là, ses sept valeurs sont inconnues (jamais 0).
    expect(trajets_lire(ch("2026-06-10||||;;;;;;|;;;;;;"), v) && v.presente && std::isnan(v.compteur) &&
               std::isnan(v.km_mois) && std::isnan(v.kwh_100km) && std::isnan(v.km[0]) && std::isnan(v.km[6]) &&
               std::isnan(v.kwh[0]) && std::isnan(v.kwh[6]),
           "trajets : l'odomètre sans relevé est présent, tout est inconnu");
    // Un jour sans ligne reste vide : inconnu, ce n'est pas 0 km ; un 0 connu reste 0.
    expect(trajets_lire(ch("2026-06-10|100|0||30;;;0;12.5;0;7.2|6;0;0;0;0;0;0"), v) && proche(v.km[0], 30.0f) &&
               std::isnan(v.km[1]) && std::isnan(v.km[2]) && proche(v.km[3], 0.0f) && proche(v.km[6], 7.2f) &&
               proche(v.km_mois, 0.0f) && std::isnan(v.kwh_100km) && proche(v.kwh[0], 6.0f) && proche(v.kwh[1], 0.0f),
           "trajets : un champ vide est inconnu, un zéro est un zéro");
    // Une date illisible : la voiture est lue, mais les jours n'ont pas de nom (trajets_jour refuse).
    expect(trajets_lire(ch("2026-02-30|1|2|3|1;2;3;4;5;6;7|1;2;3;4;5;6;7"), v) && v.annee == 0 && v.presente &&
               proche(v.km[6], 7.0f) && !trajets_jour(v, 0, jm, js) &&
               trajets_lire(ch("demain|1|2|3|1;2;3;4;5;6;7|1;2;3;4;5;6;7"), v) && v.annee == 0 && !trajets_jour(v, 3, jm, js) &&
               trajets_lire(ch("2026-6-10|1|2|3|1;2;3;4;5;6;7|1;2;3;4;5;6;7"), v) && v.annee == 0,
           "trajets : une date impossible ou mal écrite = jours sans nom");
    // Chaque nombre a son plafond (inclus) ; au-delà, négatif, illisible ou non fini : inconnu.
    expect(trajets_lire(ch("2026-06-10|3000000|90000|1000|3000;3000;3000;3000;3000;3000;3000|5000;5000;5000;5000;5000;5000;5000"), v) &&
               proche(v.compteur, 3000000.0f) && proche(v.km_mois, 90000.0f) && proche(v.kwh_100km, 1000.0f) &&
               proche(v.km[0], 3000.0f) && proche(v.kwh[0], 5000.0f),
           "trajets : les plafonds sont inclus");
    expect(trajets_lire(ch("2026-06-10|3000001|90001|1001|3001;-1;abc;inf;nan;1e99;4|5001;-2;x;inf;nan;1e99;5"), v) &&
               std::isnan(v.compteur) && std::isnan(v.km_mois) && std::isnan(v.kwh_100km) && std::isnan(v.km[0]) &&
               std::isnan(v.km[1]) && std::isnan(v.km[2]) && std::isnan(v.km[3]) && std::isnan(v.km[4]) &&
               std::isnan(v.km[5]) && proche(v.km[6], 4.0f) && std::isnan(v.kwh[0]) && std::isnan(v.kwh[1]) &&
               std::isnan(v.kwh[2]) && std::isnan(v.kwh[3]) && std::isnan(v.kwh[4]) && std::isnan(v.kwh[5]) &&
               proche(v.kwh[6], 5.0f),
           "trajets : au-delà du plafond, négatif, illisible ou non fini = inconnu");
    // Moins de sept valeurs : la fin est inconnue ; plus de sept : le reste est ignoré ; un champ de trop aussi.
    expect(trajets_lire(ch("2026-06-10|1|2|3|5;6|7"), v) && proche(v.km[0], 5.0f) && proche(v.km[1], 6.0f) &&
               std::isnan(v.km[2]) && std::isnan(v.km[6]) && proche(v.kwh[0], 7.0f) && std::isnan(v.kwh[1]),
           "trajets : moins de sept valeurs, la fin est inconnue");
    expect(trajets_lire(ch("2026-06-10|1|2|3|1;2;3;4;5;6;7;8;9|1;2;3;4;5;6;7;8;9|trop|encore"), v) &&
               proche(v.km[6], 7.0f) && proche(v.kwh[6], 7.0f),
           "trajets : au plus sept valeurs, un champ de trop est ignoré");
    // Un payload court : les champs absents sont inconnus ; un payload suivant efface le précédent.
    expect(trajets_lire(ch("2026-06-10|500"), v) && proche(v.compteur, 500.0f) && std::isnan(v.km_mois) &&
               std::isnan(v.km[0]) && std::isnan(v.kwh[0]),
           "trajets : un payload court n'invente rien");
    trajets_lire(ch("2026-06-10|41280|600|18.6|1;2;3;4;5;6;7|1;2;3;4;5;6;7"), v);
    expect(trajets_lire(ch("2026-06-11|7"), v) && v.jour == 11 && proche(v.compteur, 7.0f) && std::isnan(v.km_mois) &&
               std::isnan(v.km[0]) && std::isnan(v.kwh[3]),
           "trajets : une lecture repart d'un état neuf");
}

// ─── 22. Normale du mois (page « Normale » du popup Météo, ADR-0087) ───
static void test_normale_lire() {
    // Biarritz, le 22/11/2026 : les chiffres réels du capteur « Écart à la normale » de Vigie.
    const char* biarritz =
        "above_normal|11|2.7|5.4|18.1|13.3|15.4|7.9|27.8|2020-11-01|-5.7|1988-11-23|14.7|74.6|"
        "1967-11-05|Biarritz-Pays-Basque|2.4";
    NormaleLue n;
    expect(normale_lire(ch(biarritz), n) && n.presente && n.verdict == NormaleVerdict::PLUS_DOUX && n.mois == 11 &&
               proche(n.ecart_jour, 2.7f) && proche(n.ecart_nuit, 5.4f) && proche(n.maxi, 18.1f) &&
               proche(n.mini, 13.3f) && proche(n.normale_max, 15.4f) && proche(n.normale_min, 7.9f) &&
               proche(n.record_chaud, 27.8f) && proche(n.record_froid, -5.7f) && proche(n.pluie, 14.7f) &&
               proche(n.record_pluie, 74.6f) && proche(n.distance_km, 2.4f),
           "normale : le payload complet de Biarritz");
    expect(n.date_chaud.annee == 2020 && n.date_chaud.mois == 11 && n.date_chaud.jour == 1 &&
               n.date_froid.annee == 1988 && n.date_froid.jour == 23 && n.date_pluie.annee == 1967 &&
               n.date_pluie.mois == 11 && n.date_pluie.jour == 5 && std::strcmp(n.station, "Biarritz-Pays-Basque") == 0,
           "normale : les dates des records (1967 compris) et la station");
    // Les verdicts du capteur, un inconnu ou vide = pas de jugement (la page reste, son titre dit le mois).
    const char* codes[] = {"heat_record", "cold_record", "below_normal", "near_normal", "bizarre", ""};
    const NormaleVerdict attendus[] = {NormaleVerdict::RECORD_CHALEUR, NormaleVerdict::RECORD_FROID,
                                       NormaleVerdict::PLUS_FRAIS, NormaleVerdict::NORMALE, NormaleVerdict::AUCUN,
                                       NormaleVerdict::AUCUN};
    for (int i = 0; i < 6; i++) {
        const std::string p = std::string(codes[i]) + "|7|||||22.6|14.4";
        expect(normale_lire(ch(p.c_str()), n) && n.verdict == attendus[i] && std::isnan(n.maxi) &&
                   std::isnan(n.ecart_jour) && n.date_chaud.annee == 0 && n.station[0] == '\0',
               "normale : verdict lu, le reste inconnu (jamais 0)");
    }
    // Une année seule, une date impossible, des nombres hors bornes ou illisibles : inconnus.
    expect(normale_lire(ch("|2|||1e99|nan|10|2|61|2022|-60|2026-02-30|-1|2001|1850-02-29|X|1001"), n) &&
               n.date_chaud.annee == 2022 && n.date_chaud.mois == 0 && n.date_chaud.jour == 0 &&
               n.date_froid.annee == 0 && std::isnan(n.maxi) && std::isnan(n.mini) && std::isnan(n.record_chaud) &&
               proche(n.record_froid, -60.0f) && std::isnan(n.pluie) && std::isnan(n.record_pluie) &&
               n.date_pluie.annee == 0 && std::isnan(n.distance_km),
           "normale : bornes, année seule, 30 février et 29 février 1850 refusés");
    // Sans mois ou sans l'une des deux normales, ou vide : pas de normales (la page et son onglet disparaissent).
    expect(!normale_lire(ch(""), n) && !n.presente && !normale_lire(Champ{nullptr, 3}, n) &&
               !normale_lire(ch("above_normal|0|2.7|5.4|18.1|13.3|15.4|7.9"), n) &&
               !normale_lire(ch("above_normal|13|2.7|5.4|18.1|13.3|15.4|7.9"), n) &&
               !normale_lire(ch("above_normal|11|2.7|5.4|18.1|13.3|15.4|"), n) && !n.presente && n.mois == 0 &&
               !normale_lire(ch("above_normal|11"), n),
           "normale : pas de normales sans mois ou sans les deux normales");
    // Un payload plus long (champs ajoutés plus tard) : la fin est ignorée.
    const std::string long_ = std::string(biarritz) + "|1200|nouveau";
    expect(normale_lire(ch(long_.c_str()), n) && proche(n.distance_km, 2.4f), "normale : champs en plus ignorés");
}

static void test_normale_echelle() {
    NormaleLue n;
    normale_lire(ch("above_normal|11|2.7|5.4|18.1|13.3|15.4|7.9|27.8|2020-11-01|-5.7|1988-11-23"), n);
    const NormaleEchelle e = normale_echelle(n);
    // De −5,7 à 27,8 : 33,5 °C d'écart, 2,68 de marge de chaque côté.
    expect(std::fabs(e.bas - (-8.38f)) < 0.01f && std::fabs(e.haut - 30.48f) < 0.01f && e.pas == 5,
           "échelle : bornée par les records, avec sa marge");
    normale_lire(ch("|7|||||15|14"), n);
    const NormaleEchelle s = normale_echelle(n);
    expect(proche(s.haut - s.bas, 10.0f) && proche((s.haut + s.bas) / 2.0f, 14.5f), "échelle : 10 °C au moins");
    normale_lire(ch("|1|||||-10|-20|40|1900|-50|1900"), n);
    expect(normale_echelle(n).pas == 10, "échelle : pas de 10 °C au-delà de 60 °C");
    const NormaleEchelle vide = normale_echelle(NormaleLue{});
    expect(proche(vide.bas, 0.0f) && proche(vide.haut, 10.0f) && vide.pas == 5, "échelle : rien de connu");
}

static void test_etiquettes_etaler() {
    // Trois étiquettes de 200 px qui se chevauchent au milieu d'une ligne de 1000 : poussées de part et d'autre.
    const int32_t c[3] = {500, 450, 560}, w[3] = {200, 200, 200};
    int32_t g[3] = {};
    expect(etiquettes_etaler(c, w, 3, 1000, 20, g), "étiquettes : elles tiennent");
    expect(g[1] + 200 + 20 <= g[0] && g[0] + 200 + 20 <= g[2] && g[1] >= 0 && g[2] + 200 <= 1000,
           "étiquettes : dans l'ordre des centres, sans se toucher, dans la ligne");
    // Près des bords : gardées dans la ligne.
    const int32_t c2[2] = {10, 995}, w2[2] = {100, 100};
    int32_t g2[2] = {};
    expect(etiquettes_etaler(c2, w2, 2, 1000, 10, g2) && g2[0] == 0 && g2[1] == 900, "étiquettes : bornées aux bords");
    // Trop larges ensemble : faux, chacune centrée et bornée.
    const int32_t c3[2] = {300, 320}, w3[2] = {600, 600};
    int32_t g3[2] = {};
    expect(!etiquettes_etaler(c3, w3, 2, 1000, 10, g3) && g3[0] == 0 && g3[1] == 20, "étiquettes : elles ne tiennent pas");
    expect(!etiquettes_etaler(c3, w3, 0, 1000, 10, g3) && !etiquettes_etaler(nullptr, w3, 2, 1000, 10, g3),
           "étiquettes : rien à étaler");
}

static void test_normale_textes() {
    char b[24];
    normale_nombre(b, sizeof(b), 2.7f, true);
    expect(std::strcmp(b, "+2,7") == 0, "nombre : virgule et signe plus");
    normale_nombre(b, sizeof(b), -5.7f, true);
    expect(std::strcmp(b,
                       "\xE2\x88\x92"
                       "5,7") == 0,
           "nombre : vrai signe moins");
    normale_nombre(b, sizeof(b), -0.04f, true);
    expect(std::strcmp(b, "0,0") == 0, "nombre : un zéro arrondi n'a pas de signe");
    normale_nombre(b, sizeof(b), 15.4f, false);
    expect(std::strcmp(b, "15,4") == 0, "nombre : sans signe");
    normale_nombre(b, sizeof(b), NAN, true);
    expect(b[0] == '\0', "nombre : inconnu");
    normale_nombre(b, sizeof(b), 1e7f, true);
    expect(b[0] == '\0', "nombre : hors bornes");

    expect(normale_date_texte(NormaleDate{2020, 11, 1}) == "1er novembre 2020" &&
               normale_date_texte(NormaleDate{1988, 11, 23}) == "23 novembre 1988" &&
               normale_date_texte(NormaleDate{2022, 0, 0}) == "2022" && normale_date_texte(NormaleDate{}).empty(),
           "date : « 1er », le mois en toutes lettres, l'année seule");

    NormaleLue n;
    normale_lire(ch("above_normal|11|2.7|5.4|18.1|13.3|15.4|7.9"), n);
    expect(normale_titre(n) == "Plus doux que la normale de novembre", "titre : plus doux");
    expect(normale_ecarts_texte(n) == "+2,7\xC2\xB0 le jour, +5,4\xC2\xB0 la nuit", "écarts : le jour et la nuit");
    normale_lire(ch("below_normal|4|-1.2||10||15.4|7.9"), n);
    expect(normale_titre(n) == "Plus frais que la normale d'avril", "titre : élision d'avril");
    expect(normale_ecarts_texte(n) ==
               "\xE2\x88\x92"
               "1,2\xC2\xB0 le jour",
           "écarts : le jour seul");
    normale_lire(ch("heat_record|8||0.4|||15.4|7.9"), n);
    expect(normale_titre(n) == "Record de chaleur d'août battu" && normale_ecarts_texte(n) == "+0,4\xC2\xB0 la nuit",
           "titre : record de chaleur, la nuit seule");
    normale_lire(ch("cold_record|10|||||15.4|7.9"), n);
    expect(normale_titre(n) == "Record de froid d'octobre battu" && normale_ecarts_texte(n).empty(),
           "titre : record de froid, aucun écart");
    normale_lire(ch("near_normal|6|0.3|-0.6|||22.6|14.4"), n);
    expect(normale_titre(n) == "Dans la normale de juin", "titre : dans la normale");
    normale_lire(ch("|12|||||9|3"), n);
    expect(normale_titre(n) == "Normales de décembre", "titre : sans jugement");
    expect(normale_titre(NormaleLue{}).empty() && normale_ecarts_texte(NormaleLue{}).empty(), "titre : sans normales");
}

int main() {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);  // Europe/Paris, comme le firmware
    tzset();
    tab5_time_source = fake_time;

    test_previsions_heures();
    test_previsions_jours();
    test_temperatures_ecrites();
    test_date_capteur();
    test_tuile_etat();
    test_vigilance();
    test_alertes_ha();
    test_alerte_texte();
    test_alertes_historique();
    test_info_code();
    test_pluie_niveau();
    test_pluie_barres();
    test_pluie_phrase();
    test_calendrier_mois();
    test_calendrier_champ();
    test_calendrier_code();
    test_calendrier_date();
    test_calendrier_jour();
    test_emplacements();
    test_emplacement_etat_valeur();
    test_emplacement_nombre();
    test_solaire();
    test_piece_climat();
    test_zone_gauche();
    test_clim_reglages();
    test_clim_etat();
    test_humidite_lire();
    test_historique();
    test_lecteurs_lire();
    test_lecteur_etat();
    test_lecteur_position();
    test_lecteur_temps();
    test_ha_base_depuis_hote();
    test_ha_image_url();
    test_musique_pieces();
    test_musique_liste();
    test_musique_refs();
    test_cameras_lire();
    test_cameras_pieces();
    test_camera_url();
    test_cameras_video();
    test_camera_flux_url();
    test_suivis_lire();
    test_suivi_textes();
    test_froid_lire();
    test_froid_textes();
    test_telecommandes();
    test_playlists();
    test_serveur_ia_lire();
    test_serveur_ia_actions();
    test_serveur_ia_textes();
    test_energie_soleil();
    test_energie_bilan();
    test_energie_mois();
    test_energie_flux();
    test_energie_flux_voitures();
    test_voiture_lire();
    test_voiture_etat_lire();
    test_charges_lire();
    test_conso_jour();
    test_trajets_lire();
    test_voiture_bilan();
    test_normale_lire();
    test_normale_echelle();
    test_etiquettes_etaler();
    test_normale_textes();
    test_payloads_ha();

    std::printf("=== %s (%d OK, %d FAIL) ===\n", g_fail ? "FAILED" : "ALL PASSED", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
