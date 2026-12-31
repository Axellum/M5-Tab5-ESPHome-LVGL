/**
 * Tests hôte du moteur de réveil (Tab5/socle/alarm_clock.cpp + Tab5/socle/tab5_core.cpp),
 * sans ESPHome ni LVGL — audit du 25/09/2026, lot 8b.
 *
 * Le réveil est la seule fonction du Tab5 qui doit marcher sans Home Assistant,
 * et le seul bug grave qu'on y ait trouvé avant ce test (heure fixe à 00:01,
 * 05/08/2026) n'avait été attrapé que par un warning du compilateur. Ici on
 * rejoue les cas qui comptent avec une horloge simulée, fuseau Europe/Paris :
 * heure fixe, jours cochés, sonnerie consommée une seule fois, répétition,
 * arrêt, fenêtre de grâce au démarrage, mode embauche (délai, bornes, repos
 * minimum), calendrier daté par son jour d'ancrage (bug §2.2 de l'audit),
 * changements d'heure, horloge fausse puis corrigée, rendez-vous. Aussi les conversions des nombres reçus de HA
 * (tab5_float_vers_int : « inf » ou « 1e30 » → entier borné, lot A de l'audit du 30/09),
 * et le chargeur de la batterie (tab5_batterie.h, header seul, 08/10 : présence lue
 * chargeur coupé, sondes, limite 80 %, consommation, alerte de batterie faible),
 * puis les lignes « Batterie » et « Charge CPU » de la console système (06/10), les pages
 * des Réglages et les textes de leur page Batterie (08/10),
 * et les règles du mode économie d'énergie (tab5_economie.h, header seul, 06/10) :
 * sur batterie au courant de l'INA226, batterie basse, plafond de luminosité,
 * et l'antenne Wi-Fi externe qui ne capte rien (27/12) : l'autre est essayée.
 *
 * Build & run (CI, job `python`) :
 *   g++ -std=c++17 -O2 -Wall -Wextra -I Tab5/socle -o test_alarm_clock \
 *       tools/test_alarm_clock.cpp Tab5/socle/alarm_clock.cpp Tab5/socle/tab5_core.cpp
 *   ./test_alarm_clock
 * Le poste de dev n'a qu'un cross-compilateur RISC-V ; vérif locale possible :
 *   riscv32-esp-elf-g++ -std=c++17 -fsyntax-only -I Tab5/socle tools/test_alarm_clock.cpp
 */
#include "alarm_clock.h"
#include "tab5_core.h"
#include "tab5_batterie.h"
#include "tab5_economie.h"
#include "tab5_i18n.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <initializer_list>
#include <string>

// Globaux que le firmware définit dans tab5_custom.cpp.
DayForecastData cal_jours_data[15];
HourForecastData cal_heures_data[15];
int32_t cal_jours_anchor_day = -1;

// ── Horloge simulée ─────────────────────────────────────────────────────────
static time_t g_now = 0;
static time_t fake_time(time_t* out) {
    if (out != nullptr) *out = g_now;
    return g_now;
}

// [AI-WARNING] Comme sur la tablette : ESPHome donne le fuseau à localtime(), jamais à la
// bibliothèque C, donc son mktime() calcule en UTC. Avec le mktime() du PC, ces tests
// passaient alors que chaque réveil sonnait une heure trop tard (29/12/2026).
extern "C" time_t mktime(struct tm* t) noexcept { return timegm(t); }

// Epoch local (Europe/Paris) d'une heure murale, cherché par localtime_r().
static time_t at(int y, int mo, int d, int h, int mi, int s = 0) {
    struct tm t;
    std::memset(&t, 0, sizeof(t));
    t.tm_year = y - 1900;
    t.tm_mon = mo - 1;
    t.tm_mday = d;
    t.tm_hour = h;
    t.tm_min = mi;
    t.tm_sec = s;
    const time_t utc = timegm(&t);
    for (int avance = 2; avance >= 1; avance--) {  // heure d'été d'abord, puis d'hiver
        const time_t essai = utc - avance * 3600;
        struct tm lu;
        if (localtime_r(&essai, &lu) != nullptr && lu.tm_hour == h && lu.tm_min == mi) return essai;
    }
    return utc - 3600;  // heure qui n'existe pas (nuit de mars)
}

// Fixe « maintenant » pour le moteur ET pour les fonctions de dates.
static time_t now_is(time_t t) {
    g_now = t;
    return t;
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

static void expect_str(const std::string& got, const char* want, const char* msg) {
    if (got == want) {
        g_ok++;
    } else {
        g_fail++;
        std::printf("FAIL : %s\n       obtenu  « %s »\n       attendu « %s »\n", msg, got.c_str(), want);
    }
}

static void expect_ts(time_t got, time_t want, const char* msg) {
    if (got == want) {
        g_ok++;
        return;
    }
    g_fail++;
    char a[32] = "0", b[32] = "0";
    struct tm t;
    if (got != 0 && localtime_r(&got, &t) != nullptr) std::strftime(a, sizeof(a), "%Y-%m-%d %H:%M:%S", &t);
    if (want != 0 && localtime_r(&want, &t) != nullptr) std::strftime(b, sizeof(b), "%Y-%m-%d %H:%M:%S", &t);
    std::printf("FAIL : %s\n       obtenu  %s\n       attendu %s\n", msg, a, b);
}

// ── Remise à zéro entre deux scénarios ──────────────────────────────────────
static void reset() {
    alarm_reset_state();
    rdv_clear();
    g_alarm_cfg = AlarmCfg{};
    for (auto& d : cal_jours_data) d = DayForecastData{};
    cal_jours_anchor_day = -1;
}

static void cfg_fixe(int minute, uint8_t mask) {
    g_alarm_cfg.enabled = true;
    g_alarm_cfg.mode = AlarmMode::FIXE;
    g_alarm_cfg.fixed_min = minute;
    g_alarm_cfg.days_mask = mask;
    alarm_invalidate();
}

// Jour `idx` du calendrier poussé par HA ; heures "" = repos si repos=true.
static void cal_day(int idx, const char* heures, bool repos) {
    cal_jours_data[idx].nom_jour = "J";
    cal_jours_data[idx].heures_ouverture = heures;
    cal_jours_data[idx].est_repos = repos;
}

// Poussée HA reçue « maintenant » : la case 0 est aujourd'hui.
static void cal_anchor_today() {
    cal_jours_anchor_day = local_day_number_today();
    alarm_invalidate();
}

// ════════════════════════════════════════════════════════════════════════════

static void test_dates() {
    now_is(at(2026, 9, 25, 12, 0));
    expect(local_day_number_today() == 20721, "vendredi 25/09/2026 = jour civil 20721");
    now_is(at(2026, 9, 28, 0, 30));
    expect(local_day_number_today() == 20724, "lundi 28/09/2026 00:30 = jour civil 20724");
    now_is(0);
    expect(local_day_number_today() == -1, "horloge pas encore synchronisée : -1");
    now_is(at(2019, 6, 1, 12, 0));
    expect(local_day_number_today() == -1, "année < 2020 = SNTP pas prêt : -1");

    now_is(at(2026, 9, 25, 12, 0));
    struct tm t;
    expect(!local_day_from_offset(15, t), "J+15 hors bornes");
    expect(local_day_from_offset(3, t) && t.tm_wday == 1 && t.tm_mday == 28, "J+3 depuis vendredi = lundi 28");
    expect_str(format_short_day_label(0), "Ven 25", "titre court");
    expect_str(format_long_day_label(0), "vendredi 25 septembre", "titre long");
    expect_str(format_full_day_label(0), "Vendredi 25", "jour en entier");
    now_is(at(2026, 9, 30, 12, 0));
    expect_str(format_long_day_label(1), "jeudi 1er octobre", "« 1er » pour le premier du mois");
    expect(cal_is_early_shift("08:59-16:00") && !cal_is_early_shift("09:00-17:00"), "embauche tôt = avant 09:00");

    // Noms de jours et de mois : les seules tables du projet (lot 8d).
    expect_str(fr_day_short_utf8(0), "Dim", "jour abrégé, 0 = dimanche");
    expect_str(fr_day_short_utf8(6), "Sam", "jour abrégé, 6 = samedi");
    expect_str(fr_day_short_utf8(7), "", "jour abrégé hors bornes");
    expect_str(clock_month_short_utf8(8), "Ao\xC3\xBBt", "mois abrégé d'août (glyphe û)");
    expect_str(clock_month_short_utf8(13), "", "mois abrégé hors bornes");
    expect_str(fr_capitalized(fr_month_long_utf8(12)), "D\xC3\xA9" "cembre", "majuscule initiale d'un mois accentué");
    expect_str(fr_capitalized(fr_day_long_utf8(1)), "Lundi", "majuscule initiale d'un jour");
    expect_str(fr_capitalized(""), "", "majuscule d'une chaîne vide");

    // Case du calendrier pour J+n, recalée sur le jour du lot poussé par HA
    // (partagée par le réveil et le planning de la carte centrale).
    now_is(at(2026, 9, 25, 12, 0));
    cal_jours_anchor_day = -1;
    expect(cal_index_for_offset(0) == -1, "aucun lot daté : pas de case");
    cal_jours_anchor_day = local_day_number_today();           // lot du jour
    expect(cal_index_for_offset(0) == 0 && cal_index_for_offset(3) == 3, "lot du jour : case = décalage");
    expect(cal_index_for_offset(15) == -1 && cal_index_for_offset(-1) == -1, "hors des 15 cases : -1");
    now_is(at(2026, 9, 26, 0, 5));                              // HA muet depuis la veille
    expect(cal_index_for_offset(0) == 1 && cal_index_for_offset(13) == 14, "lot de la veille : décalé d'une case");
    expect(cal_index_for_offset(14) == -1, "lot de la veille : J+14 n'est plus couvert");
    now_is(at(2026, 10, 10, 12, 0));
    expect(cal_index_for_offset(0) == -1, "lot vieux de 15 jours : plus rien n'est couvert");
    cal_jours_anchor_day = -1;
}

static void test_heure_fixe_jours_coches() {
    reset();
    cfg_fixe(7 * 60, 0x1F);  // lundi → vendredi
    time_t now = now_is(at(2026, 9, 25, 6, 0));
    expect_ts(alarm_next_ring(now), at(2026, 9, 25, 7, 0), "vendredi 06:00 → aujourd'hui 07:00");
    expect_str(alarm_next_label(now), "Aujourd'hui 07:00", "libellé du jour même");

    now = now_is(at(2026, 9, 25, 20, 0));
    expect_ts(alarm_next_ring(now), at(2026, 9, 28, 7, 0), "vendredi soir → lundi (week-end décoché)");
    expect_str(alarm_next_label(now), "Lundi 07:00", "libellé avec le jour, majuscule initiale");

    now = now_is(at(2026, 9, 27, 22, 0));
    expect_str(alarm_next_label(now), "Demain 07:00", "dimanche soir → « Demain »");

    // « Prochain réveil » publié vers HA : en anglais quelle que soit la langue de l'écran
    // (I18nPourHa, ADR-0070), puis la langue de l'écran revient à la sortie de la garde.
    i18n_set_language(0);
    {
        const I18nPourHa en;
        expect_str(alarm_next_label(now), "Tomorrow 07:00", "état pour HA : en anglais sur un écran en français");
    }
    expect_str(alarm_next_label(now), "Demain 07:00", "garde refermée : l'écran retrouve le français");
    i18n_set_language(2);
    {
        const I18nPourHa en;
        expect(i18n_language() == 1, "garde : l'anglais, même depuis une autre langue");
    }
    expect(i18n_language() == 2, "garde refermée : la langue de l'écran revient");
    i18n_set_language(0);

    // Détail du popup : « 1er » pour le premier du mois (audit du 26/09/2026, §2.2 —
    // le détail refaisait son propre libellé et écrivait « jeudi 1 octobre »).
    now = now_is(at(2026, 9, 30, 20, 0));  // mercredi soir → jeudi 1er octobre
    expect_str(alarm_next_detail(now), "jeudi 1er octobre \xC2\xB7 en attente du calendrier",
               "détail : « 1er » pour le premier du mois");

    g_alarm_cfg.enabled = false;
    alarm_invalidate();
    expect(alarm_next_ring(now) == 0, "réveil éteint : aucune sonnerie");
    expect_str(alarm_next_label(now), "D\xC3\xA9sactiv\xC3\xA9", "libellé réveil éteint");

    g_alarm_cfg.enabled = true;
    g_alarm_cfg.days_mask = 0;
    alarm_invalidate();
    expect(alarm_next_ring(now) == 0, "aucun jour coché : aucune sonnerie");
    expect_str(alarm_next_label(now), "Aucune sonnerie pr\xC3\xA9vue", "libellé sans jour retenu");
}

static void test_sonne_une_seule_fois_puis_repetition() {
    reset();
    cfg_fixe(7 * 60, 0x7F);
    expect(!alarm_due(now_is(at(2026, 9, 25, 6, 59, 59))), "06:59:59 : pas encore");
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 0, 0))), "07:00:00 : sonne");
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 0, 1))), "07:00:01 : ne re-sonne pas");
    expect_ts(alarm_next_ring(now_is(at(2026, 9, 25, 7, 0, 2))), at(2026, 9, 26, 7, 0),
              "la sonnerie consommée, la suivante est demain");

    // Répétition (snooze) de 9 min.
    alarm_snooze(at(2026, 9, 25, 7, 0, 0), 9);
    expect(alarm_snooze_count() == 1, "une répétition comptée");
    expect_str(alarm_next_label(now_is(at(2026, 9, 25, 7, 0, 10))), "R\xC3\xA9p\xC3\xA9tition 07:09 (9 min)",
               "la répétition passe devant le prochain réveil dans le libellé");
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 8, 59))), "répétition : pas avant 07:09");
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 9, 0))), "répétition : sonne à 07:09");
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 9, 1))), "répétition consommée");

    // Arrêt pendant une répétition : plus rien aujourd'hui.
    alarm_snooze(at(2026, 9, 25, 7, 9, 1), 9);
    alarm_dismiss(at(2026, 9, 25, 7, 9, 5));
    expect(alarm_snooze_count() == 0, "arrêt : compteur de répétitions remis à zéro");
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 18, 1))), "arrêt : la répétition annulée ne sonne pas");
}

static void test_fenetre_de_grace_au_demarrage() {
    reset();
    cfg_fixe(7 * 60, 0x7F);
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 1, 0))),
           "redémarrage à 07:01 : le réveil de 07:00 est rattrapé (grâce de 120 s)");
    reset();
    cfg_fixe(7 * 60, 0x7F);
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 5, 0))), "redémarrage à 07:05 : trop tard, pas de rattrapage");
    expect_ts(alarm_next_ring(g_now), at(2026, 9, 26, 7, 0), "… et la suivante est demain");
}

// Redémarrage : le moteur repart de zéro avec ce que la mémoire permanente a gardé.
static void redemarre(uint32_t plancher, uint32_t reprise) {
    reset();
    cfg_fixe(7 * 60, 0x7F);
    alarm_set_skip_floor(plancher);
    alarm_restaurer_reprise(reprise);
}

static void test_reprise_apres_un_redemarrage() {
    reset();
    cfg_fixe(7 * 60, 0x7F);
    expect(alarm_reprise() == 0, "reprise : rien à garder avant la sonnerie");
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 0, 0))), "reprise : sonne à 07:00");
    expect_ts(alarm_reprise(), at(2026, 9, 25, 7, 0), "reprise : la sonnerie en cours est gardée");
    const uint32_t en_cours = alarm_reprise();
    alarm_snooze(at(2026, 9, 25, 7, 0, 30), 9);
    alarm_sonnerie_finie();
    expect_ts(alarm_reprise(), at(2026, 9, 25, 7, 9, 30), "reprise : la répétition armée est gardée");
    const uint32_t repetition = alarm_reprise();
    const uint32_t plancher = alarm_skip_floor();

    redemarre(plancher, repetition);
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 5, 0))), "redémarrage avant la répétition : pas encore");
    expect_str(alarm_next_label(g_now), "R\xC3\xA9p\xC3\xA9tition 07:09 (5 min)", "… et l'écran l'annonce");
    alarm_restaurer_reprise(0);  // le script de réglage repasse : sans effet
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 9, 29))), "… toujours pas à 07:09:29");
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 9, 30))), "… elle sonne à l'heure prévue");
    expect(alarm_snooze_count() == 1, "… comme une répétition, sans second briefing");

    redemarre(plancher, repetition);
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 20, 0))), "heure passée pendant le redémarrage : sonne tout de suite");
    expect_ts(alarm_reprise(), at(2026, 9, 25, 7, 9, 30), "… l'heure d'origine reste gardée");
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 20, 1))), "… une seule fois");
    alarm_dismiss(at(2026, 9, 25, 7, 20, 5));
    expect(alarm_reprise() == 0, "arrêt : plus rien à reprendre");
    redemarre(alarm_skip_floor(), 0);
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 21, 0))), "redémarrage après l'arrêt : silence");
    expect_ts(alarm_next_ring(g_now), at(2026, 9, 26, 7, 0), "… jusqu'à demain");

    redemarre(plancher, en_cours);
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 3, 0))), "redémarrage pendant la sonnerie : elle reprend");
    alarm_sonnerie_finie();
    expect(alarm_reprise() == 0, "durée maximale atteinte : plus rien à reprendre");

    redemarre(plancher, repetition);
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 39, 31))), "plus de 30 min de retard : oubliée");
    expect(alarm_reprise() == 0 && alarm_snooze_count() == 0, "… complètement");
    expect_ts(alarm_next_ring(g_now), at(2026, 9, 26, 7, 0), "… le réveil suivant est intact");

    redemarre(0, static_cast<uint32_t>(at(2031, 1, 1, 7, 0)));
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 0, 30))), "reprise absurde (heure fausse) : le réveil du jour sonne");

    // Contrat : seul le premier appel compte, même à 0. Le firmware doit donc avoir relu la
    // flash avant (setup_priority de alarm_reprise_nvs, tests/test_reveil_fiable.py).
    redemarre(plancher, 0);
    alarm_restaurer_reprise(repetition);
    expect(alarm_reprise() == 0, "restauration : un second appel ne change rien");

    redemarre(plancher, repetition);
    g_alarm_cfg.enabled = false;
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 10, 0))), "réveil éteint : pas de reprise");

    // Répétition demandée depuis « Tester » avec le réveil éteint : comme avant, elle sonne.
    reset();
    alarm_snooze(at(2026, 9, 25, 7, 0, 0), 9);
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 9, 0))), "répétition sans redémarrage, réveil éteint : sonne");
}

static void test_reglage_pose_dans_le_passe() {
    reset();
    cfg_fixe(8 * 60, 0x7F);
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 0, 30))), "07:00:30, réveil à 08:00 : rien");
    g_alarm_cfg.fixed_min = 7 * 60;  // « il est 07:00:30, je règle 07:00 »
    alarm_invalidate();
    expect(!alarm_due(now_is(at(2026, 9, 25, 7, 0, 31))), "réglage posé une minute dans le passé : ne sonne pas");
    expect_ts(alarm_next_ring(now_is(at(2026, 9, 25, 7, 0, 32))), at(2026, 9, 26, 7, 0), "… il sonnera demain");
}

static void test_mode_embauche() {
    reset();
    g_alarm_cfg.enabled = true;
    g_alarm_cfg.mode = AlarmMode::EMBAUCHE;
    g_alarm_cfg.lead_min = 90;
    g_alarm_cfg.earliest_min = 5 * 60;
    g_alarm_cfg.latest_min = 9 * 60;
    time_t now = now_is(at(2026, 9, 25, 4, 0));

    cal_day(0, "08:00-16:00", false);
    cal_anchor_today();
    expect_ts(alarm_next_ring(now), at(2026, 9, 25, 6, 30), "embauche 08:00 − 90 min = 06:30");
    expect_str(alarm_next_detail(now), "vendredi 25 septembre \xC2\xB7 Travail 08:00 \xE2\x80\x93 16:00",
               "détail : date + horaire du calendrier");

    cal_day(0, "06:00-14:00", false);
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 25, 5, 0), "04:30 relevé à la borne « au plus tôt » 05:00");

    cal_day(0, "11:30-19:00", false);
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 25, 9, 0), "10:00 ramené à la borne « au plus tard » 09:00");

    cal_day(0, "", false);  // travail confirmé, horaire inconnu (service commencé la veille)
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 25, 7, 0), "horaire inconnu : heure fixe");
}

static void test_repos_minimum_apres_fermeture() {
    reset();
    g_alarm_cfg.enabled = true;
    g_alarm_cfg.mode = AlarmMode::EMBAUCHE;
    g_alarm_cfg.lead_min = 90;
    g_alarm_cfg.earliest_min = 5 * 60;
    g_alarm_cfg.latest_min = 9 * 60;
    const time_t now = now_is(at(2026, 9, 25, 23, 0));
    cal_day(0, "13:00-22:30", false);  // vendredi : fermeture à 22:30
    cal_day(1, "07:00-15:00", false);  // samedi : embauche à 07:00
    cal_anchor_today();

    g_alarm_cfg.rest_hours = 0;
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 26, 5, 30), "sans repos minimum : 07:00 − 90 min = 05:30");

    g_alarm_cfg.rest_hours = 9;
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 26, 7, 30), "repos de 9 h après 22:30 : pas avant 07:30");

    g_alarm_cfg.rest_hours = 11;
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 26, 9, 0), "le repos ne fait jamais dépasser « au plus tard »");
}

// Bug §2.2 de l'audit du 25/09/2026 : HA muet depuis la veille, la case 0 est
// HIER. Avant le recalage par cal_jours_anchor_day, le samedi était lu dans la
// case du vendredi (travaillé) et le réveil sonnait un jour de repos.
static void test_calendrier_date_par_son_ancrage() {
    reset();
    g_alarm_cfg.enabled = true;
    g_alarm_cfg.mode = AlarmMode::TRAVAIL;
    g_alarm_cfg.rest_mode = AlarmRepos::SILENCE;
    g_alarm_cfg.fixed_min = 7 * 60;
    g_alarm_cfg.days_mask = 0x7F;

    now_is(at(2026, 9, 25, 12, 0));  // poussée HA du vendredi midi
    cal_day(0, "08:00-16:00", false);  // vendredi
    cal_day(1, "", true);              // samedi : repos
    cal_day(2, "10:00-18:00", false);  // dimanche
    cal_anchor_today();

    const time_t now = now_is(at(2026, 9, 26, 5, 0));  // samedi, HA muet depuis
    expect(alarm_calendar_ready(), "données d'hier : couvrent encore aujourd'hui");
    expect_ts(alarm_next_ring(now), at(2026, 9, 27, 7, 0), "samedi de repos sauté, dimanche travaillé retenu");
    expect_str(alarm_next_label(now), "Demain 07:00", "libellé");

    const time_t tard = now_is(at(2026, 10, 11, 5, 0));  // 16 jours sans poussée
    alarm_invalidate();
    expect(!alarm_calendar_ready(), "16 jours sans poussée : calendrier périmé");
    expect_ts(alarm_next_ring(tard), at(2026, 10, 11, 7, 0), "calendrier périmé : repli sur l'heure fixe");
    const std::string d = alarm_next_detail(tard);
    expect(d.find("en attente du calendrier") != std::string::npos, "détail : en attente du calendrier");
}

static void test_repos_selon_reglage() {
    reset();
    g_alarm_cfg.enabled = true;
    g_alarm_cfg.mode = AlarmMode::TRAVAIL;
    g_alarm_cfg.fixed_min = 6 * 60;
    g_alarm_cfg.days_mask = 0x7F;
    const time_t now = now_is(at(2026, 9, 25, 4, 0));
    cal_day(0, "", true);               // vendredi : repos
    cal_day(1, "08:00-16:00", false);   // samedi : travail
    cal_anchor_today();

    g_alarm_cfg.rest_mode = AlarmRepos::SILENCE;
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 26, 6, 0), "repos silencieux : on saute au samedi travaillé");

    g_alarm_cfg.rest_mode = AlarmRepos::FIXE;
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 25, 6, 0), "repos à heure fixe : sonne quand même le vendredi");

    g_alarm_cfg.days_mask = 0x1F & ~0x10;  // vendredi décoché
    alarm_invalidate();
    expect_ts(alarm_next_ring(now), at(2026, 9, 26, 6, 0),
              "jour de repos décoché : silence ; samedi décoché mais travaillé : sonne quand même");
}

static void test_calendrier_absent() {
    reset();
    g_alarm_cfg.enabled = true;
    g_alarm_cfg.mode = AlarmMode::TRAVAIL;
    g_alarm_cfg.fixed_min = 7 * 60;
    g_alarm_cfg.days_mask = 0x1F;
    const time_t now = now_is(at(2026, 9, 26, 5, 0));  // samedi, aucun calendrier reçu
    expect(!alarm_calendar_ready(), "rien reçu : calendrier pas prêt");
    expect_ts(alarm_next_ring(now), at(2026, 9, 28, 7, 0), "sans calendrier : heure fixe et jours cochés");
}

static void test_changements_d_heure() {
    reset();
    cfg_fixe(7 * 60, 0x7F);
    time_t now = now_is(at(2027, 3, 27, 22, 0));  // veille du passage à l'heure d'été
    time_t r = alarm_next_ring(now);
    expect_ts(r, at(2027, 3, 28, 7, 0), "nuit de mars : 07:00 à l'horloge murale");
    expect(r - now == 8 * 3600, "nuit de mars : 8 h réelles entre 22:00 et 07:00");

    reset();
    cfg_fixe(7 * 60, 0x7F);
    now = now_is(at(2026, 10, 24, 22, 0));  // veille du retour à l'heure d'hiver
    r = alarm_next_ring(now);
    expect_ts(r, at(2026, 10, 25, 7, 0), "nuit d'octobre : 07:00 à l'horloge murale");
    expect(r - now == 10 * 3600, "nuit d'octobre : 10 h réelles entre 22:00 et 07:00");
}

// Heures absolues, calculées à la main : aucun détour par le fuseau du PC.
static void test_heure_locale_en_epoch() {
    auto mur = [](int a, int mo, int j, int h, int mi) {
        struct tm t;
        std::memset(&t, 0, sizeof(t));
        t.tm_year = a - 1900;
        t.tm_mon = mo - 1;
        t.tm_mday = j;
        t.tm_hour = h;
        t.tm_min = mi;
        return epoch_local(t);
    };
    expect(mur(2026, 12, 29, 19, 55) == 1798570500, "hiver : 19:55 à Paris = 18:55 UTC");
    expect(mur(2026, 7, 14, 7, 30) == 1784007000, "été : 07:30 à Paris = 05:30 UTC");
    expect(mur(2027, 1, 1, 0, 5) == 1798758300, "premier de l'an : 00:05 = la veille 23:05 UTC");
    expect(mur(2027, 3, 28, 2, 30) == 1806197400, "02:30 n'existe pas la nuit de mars : 03:30, heure d'été");
    expect(mur(2026, 10, 25, 2, 30) == 1792888200, "02:30 existe deux fois en octobre : la première");
    expect(mur(2026, 10, 25, 7, 0) == 1792908000, "matin du retour à l'heure d'hiver");

    // Autres fuseaux : l'écart n'est ni toujours positif, ni toujours d'heures entières.
    struct {
        const char* tz;
        time_t attendu;
    } cas[] = {
        {"EST5EDT,M3.2.0,M11.1.0", 1798615800}, {"IST-5:30", 1798578000}, {"UTC0", 1798597800}, {"AEST-10AEDT,M10.1.0,M4.1.0/3", 1798558200}, {"<+1030>-10:30<+11>-11,M10.1.0,M4.1.0", 1798558200}};
    for (const auto& c : cas) {
        setenv("TZ", c.tz, 1);
        tzset();
        expect(mur(2026, 12, 30, 2, 30) == c.attendu, c.tz);
    }
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
}

// L'essai manqué du 29/12/2026 : réglé à 19:51 pour 19:55, il visait 20:55.
static void test_sonne_a_l_heure_affichee() {
    reset();
    cfg_fixe(19 * 60 + 55, 0x1F);
    now_is(1798570290);  // mardi 29/12/2026, 19:51:30 à Paris
    expect(alarm_next_ring(g_now) == 1798570500, "réveil de 19:55 : 210 s plus tard");
    time_t sonne = 0;
    for (; g_now < 1798570560 && sonne == 0; g_now++) {
        if (alarm_due(g_now)) sonne = g_now;
    }
    expect(sonne == 1798570500, "sonne à 19:55:00 pile");
}

// ── L'horloge se corrige (SNTP) : fausse d'abord, juste ensuite ─────────────
// Une nuit et une matinée vécues seconde par seconde comme le fait le tick du firmware :
// alarm_due() n'est pas appelée pendant une sonnerie, arrêtée ici au bout d'une minute.
// `ecart` = avance (+) ou retard (−) de l'horloge de la tablette, en secondes.
static int g_nb_sonneries = 0;
static time_t g_sonneries[16];  // en heure VRAIE

static void vivre(time_t de, time_t jusqua, long ecart) {
    for (time_t vrai = de; vrai < jusqua; vrai++) {
        if (!alarm_due(now_is(vrai + ecart))) continue;
        if (g_nb_sonneries < 16) g_sonneries[g_nb_sonneries] = vrai;
        g_nb_sonneries++;
        vrai += 60;
        alarm_dismiss(now_is(vrai + ecart));
    }
}

static void expect_sonneries(std::initializer_list<time_t> voulues, const char* msg) {
    bool ok = g_nb_sonneries == static_cast<int>(voulues.size());
    int i = 0;
    for (const time_t t : voulues) ok = ok && g_sonneries[i++] == t;
    expect(ok, msg);
    if (ok) return;
    for (i = 0; i < g_nb_sonneries && i < 16; i++) {
        char b[32];
        struct tm t;
        if (localtime_r(&g_sonneries[i], &t) != nullptr && std::strftime(b, sizeof(b), "%d/%m %H:%M:%S", &t) > 0)
            std::printf("       a sonné le %s (heure vraie)\n", b);
    }
}

constexpr long kHeure = 3600;
constexpr long kJour = 24 * kHeure;

static void nuit_simulee() {
    reset();
    g_nb_sonneries = 0;
    cfg_fixe(7 * 60, 0x7F);
}

static void test_horloge_en_avance_puis_corrigee() {
    const time_t v7 = at(2026, 9, 25, 7, 0), s7 = at(2026, 9, 26, 7, 0);
    const time_t fin = at(2026, 9, 26, 12, 0);

    // Constat 11 de l'analyse du 27/12/2026 : trois jours d'avance pendant une minute.
    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 6, 29), 0);
    vivre(at(2026, 9, 25, 6, 29), at(2026, 9, 25, 6, 30), 3 * kJour);
    vivre(at(2026, 9, 25, 6, 30), fin, 0);
    expect_sonneries({v7, s7}, "3 jours d'avance corrigés à 06:30 : sonne à 07:00, puis le lendemain");

    // Corrigée dans la minute qui précède le réveil : le cache d'une minute ne le cache pas.
    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 6, 59, 30), 3 * kJour);
    vivre(at(2026, 9, 25, 6, 59, 30), fin, 0);
    expect_sonneries({v7, s7}, "3 jours d'avance corrigés à 06:59:30 : sonne à 07:00");

    // Il a sonné, puis été arrêté, à la fausse heure : le plancher est dans le futur.
    nuit_simulee();
    vivre(at(2026, 9, 24, 23, 0), at(2026, 9, 25, 6, 30), 3 * kJour + 6 * kHeure);
    vivre(at(2026, 9, 25, 6, 30), at(2026, 9, 29, 12, 0), 0);
    expect_sonneries({at(2026, 9, 25, 1, 0), v7, s7, at(2026, 9, 27, 7, 0), at(2026, 9, 28, 7, 0), at(2026, 9, 29, 7, 0)},
                     "arrêté pendant la fausse heure : tous les matins suivants sonnent, une fois");

    // Éteint puis rallumé pendant la fausse heure, un jour où rien d'autre ne sonne ensuite
    // avant la fausse date : le réveil de ce jour-là, à sa vraie date, n'est pas sauté.
    nuit_simulee();
    cfg_fixe(7 * 60, 0x01);  // lundi seulement
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 6, 1), 3 * kJour + 2 * kHeure);
    alarm_dismiss(now_is(at(2026, 9, 28, 8, 1)));
    alarm_invalidate();
    g_nb_sonneries = 0;
    vivre(at(2026, 9, 25, 6, 1), at(2026, 9, 29, 12, 0), 0);
    expect_sonneries({at(2026, 9, 28, 7, 0)}, "lundi « arrêté » dès le vendredi par une fausse date : le vrai lundi sonne");

    // Le plancher de la fausse date a été écrit en flash, puis la tablette a redémarré.
    nuit_simulee();
    alarm_set_skip_floor(static_cast<uint32_t>(at(2026, 9, 28, 7, 0)));
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 28, 12, 0), 0);
    expect_sonneries({v7, s7, at(2026, 9, 27, 7, 0), at(2026, 9, 28, 7, 0)}, "plancher futur relu au démarrage : sans effet");
    nuit_simulee();
    alarm_set_skip_floor(static_cast<uint32_t>(at(2026, 9, 28, 7, 0)));
    expect_ts(alarm_next_ring(now_is(at(2026, 9, 25, 6, 0))), v7, "… et l'écran l'annonce juste dès l'allumage");

    // Finie par la durée maximale : le plancher est pile à 07:00, et le tick du firmware saute
    // parfois une seconde (ici 07:00:00).
    nuit_simulee();
    expect(alarm_due(now_is(v7)), "2 h d'avance : sonne à la fausse heure");
    alarm_sonnerie_finie();
    expect(!alarm_due(now_is(at(2026, 9, 25, 8, 40))), "… puis se tait");
    vivre(at(2026, 9, 25, 6, 40), v7, 0);  // corrigée à 06:40
    vivre(v7 + 1, fin, 0);
    expect_sonneries({v7 + 1, s7}, "seconde 07:00:00 sautée par le tick : sonne à 07:00:01");

    // Heure corrigée depuis longtemps, puis redémarrage peu avant le réveil : la flash ne
    // porte plus le plancher de la fausse heure.
    nuit_simulee();
    vivre(at(2026, 9, 25, 4, 0), at(2026, 9, 25, 5, 10), 2 * kHeure);
    vivre(at(2026, 9, 25, 5, 10), at(2026, 9, 25, 6, 40), 0);
    const uint32_t flash = alarm_skip_floor();
    nuit_simulee();
    alarm_set_skip_floor(flash);
    vivre(at(2026, 9, 25, 6, 41), fin, 0);
    expect_sonneries({v7, s7}, "2 h d'avance corrigées, redémarrage à 06:40 : sonne à 07:00");

    // Pareil quand la fausse sonnerie est la seule de la semaine, à la seconde près.
    nuit_simulee();
    cfg_fixe(7 * 60, 0x01);
    alarm_set_skip_floor(static_cast<uint32_t>(at(2026, 9, 28, 7, 0)));
    vivre(at(2026, 9, 28, 5, 0), at(2026, 9, 28, 12, 0), 0);
    expect_sonneries({at(2026, 9, 28, 7, 0)}, "plancher futur égal à la sonnerie du jour : elle sonne quand même");

    // Une heure d'avance, corrigée juste avant 07:00 ; l'écran lit le prochain réveil avant le tick.
    nuit_simulee();
    vivre(at(2026, 9, 25, 5, 30), at(2026, 9, 25, 6, 59, 30), kHeure);
    alarm_next_ring(now_is(at(2026, 9, 25, 6, 59, 30)));
    vivre(at(2026, 9, 25, 6, 59, 30), fin, 0);
    expect_sonneries({at(2026, 9, 25, 6, 0), v7, s7}, "1 h d'avance : sonne aussi à la vraie heure");

    // Trop en avance, puis en retard, puis juste cinq minutes après l'heure du réveil.
    nuit_simulee();
    vivre(at(2026, 9, 25, 4, 50), at(2026, 9, 25, 6, 45), 3 * kJour + 2 * kHeure);
    vivre(at(2026, 9, 25, 6, 45), at(2026, 9, 25, 7, 5), -2 * kHeure);
    vivre(at(2026, 9, 25, 7, 5), fin, 0);
    expect_sonneries({at(2026, 9, 25, 5, 0), at(2026, 9, 25, 7, 5), s7}, "avance, retard, puis juste à 07:05 : rattrapé");
}

static void test_petite_correction_ne_fait_pas_sonner_deux_fois() {
    const time_t v7 = at(2026, 9, 25, 7, 0), s7 = at(2026, 9, 26, 7, 0);
    const time_t fin = at(2026, 9, 26, 12, 0);

    // Dix minutes d'avance : il sonne à 06:50 vraies, on se lève, l'heure se corrige.
    nuit_simulee();
    vivre(at(2026, 9, 25, 5, 0), at(2026, 9, 25, 6, 55), 600);
    vivre(at(2026, 9, 25, 6, 55), fin, 0);
    expect_sonneries({at(2026, 9, 25, 6, 50), s7}, "10 min d'avance, déjà sonné : pas une seconde fois à 07:00");

    // La même, après une fausse date de trois jours qui avait déjà posé un plancher futur.
    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 20), at(2026, 9, 25, 6, 32), 3 * kJour + kHeure / 2);
    vivre(at(2026, 9, 25, 6, 32), at(2026, 9, 25, 6, 51), 600);
    vivre(at(2026, 9, 25, 6, 51), fin, 0);
    expect_sonneries({at(2026, 9, 25, 6, 30), at(2026, 9, 25, 6, 50), s7},
                     "3 jours puis 10 min d'avance : pas une seconde fois à 07:00");

    // Une seconde de recul juste après la sonnerie, ce que SNTP fait en marche normale.
    nuit_simulee();
    expect(!alarm_due(now_is(v7 - 1)) && alarm_due(now_is(v7)), "recul d'une seconde : sonne à 07:00");
    expect(!alarm_due(now_is(v7 - 1)) && !alarm_due(now_is(v7)) && !alarm_due(now_is(v7 + 1)),
           "… et ne re-sonne pas en repassant à 07:00");

    // L'horloge recule à tort de 3 h après la sonnerie, puis redevient juste : 07:00 est faite.
    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 7, 5), 0);
    vivre(at(2026, 9, 25, 7, 5), at(2026, 9, 25, 7, 10), -3 * kHeure);
    vivre(at(2026, 9, 25, 7, 10), fin, 0);
    expect_sonneries({v7, s7}, "recul passager de 3 h après la sonnerie : pas une seconde fois");

    // Un recul à tort, corrigé en deux fois.
    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 7, 5), 0);
    vivre(at(2026, 9, 25, 7, 5), at(2026, 9, 25, 7, 10), -kHeure);
    vivre(at(2026, 9, 25, 7, 10), at(2026, 9, 25, 7, 15), -20 * 60);
    vivre(at(2026, 9, 25, 7, 15), fin, 0);
    expect_sonneries({v7, s7}, "retard corrigé en deux fois après la sonnerie : pas une seconde fois");

    // Même chose par un redémarrage : horloge matérielle en retard de 2 h, puis SNTP.
    nuit_simulee();
    alarm_set_skip_floor(static_cast<uint32_t>(v7));
    vivre(at(2026, 9, 25, 7, 5), at(2026, 9, 25, 7, 10), -2 * kHeure);
    vivre(at(2026, 9, 25, 7, 10), fin, 0);
    expect_sonneries({s7}, "redémarrage après l'arrêt, horloge en retard puis juste : silence jusqu'à demain");
}

static void test_horloge_en_retard_puis_corrigee() {
    const time_t s7 = at(2026, 9, 26, 7, 0);
    const time_t fin = at(2026, 9, 26, 12, 0);

    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 7, 3), -600);
    vivre(at(2026, 9, 25, 7, 3), fin, 0);
    expect_sonneries({at(2026, 9, 25, 7, 3), s7}, "10 min de retard corrigées à 07:03 : sonne aussitôt, une fois");

    nuit_simulee();
    vivre(at(2026, 9, 25, 10, 0), at(2026, 9, 25, 14, 0), -8 * kHeure);
    vivre(at(2026, 9, 25, 14, 0), fin, 0);
    expect_sonneries({s7}, "8 h de retard corrigées à 14:00 : le réveil de 07:00 ne sonne pas en plein après-midi");

    // Éteint puis rallumé à 06:50 (tab5_alarm_enabled appelle alarm_dismiss) : rien n'a sonné.
    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 6, 50), -40 * 60);
    alarm_dismiss(now_is(at(2026, 9, 25, 6, 50) - 40 * 60));
    vivre(at(2026, 9, 25, 6, 50), at(2026, 9, 25, 7, 5), -40 * 60);
    vivre(at(2026, 9, 25, 7, 5), fin, 0);
    expect_sonneries({at(2026, 9, 25, 7, 5), s7}, "40 min de retard, éteint puis rallumé à 06:50 : 07:00 sonne à 07:05");

    // Un jour de retard : il a vraiment sonné, longtemps, puis l'heure se corrige.
    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 7, 0), -kJour);
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 0) - kJour)), "un jour de retard : sonne à 07:00");
    alarm_dismiss(now_is(at(2026, 9, 25, 7, 15) - kJour));
    vivre(at(2026, 9, 25, 7, 15), at(2026, 9, 25, 7, 40), -kJour);
    vivre(at(2026, 9, 25, 7, 40), fin, 0);
    expect_sonneries({s7}, "arrêté à 07:15, heure corrigée à 07:40 : pas une seconde fois");

    // De même « Arrêter » pendant l'attente d'une répétition (tab5_alarm_stop) : il l'annule, et
    // la sonnerie qui l'a précédée compte.
    nuit_simulee();
    vivre(at(2026, 9, 25, 6, 0), at(2026, 9, 25, 7, 0), -kJour);
    expect(alarm_due(now_is(at(2026, 9, 25, 7, 0) - kJour)), "un jour de retard : sonne à 07:00");
    alarm_snooze(now_is(at(2026, 9, 25, 7, 1) - kJour), 9);
    alarm_sonnerie_finie();
    alarm_dismiss(now_is(at(2026, 9, 25, 7, 5) - kJour));
    vivre(at(2026, 9, 25, 7, 5), at(2026, 9, 25, 7, 20), -kJour);
    vivre(at(2026, 9, 25, 7, 20), fin, 0);
    expect_sonneries({s7}, "répétition annulée à 07:05, heure corrigée à 07:20 : silence jusqu'à demain");
}

// Le réveil d'hier soir, minuit passé : rattrapé comme un autre, jamais deux fois.
static void test_reveil_du_soir_corrige_apres_minuit() {
    const time_t soir = at(2026, 9, 25, 23, 50), minuit5 = at(2026, 9, 26, 0, 5);
    const time_t demain = at(2026, 9, 26, 23, 50), fin = at(2026, 9, 27, 12, 0);
    const auto nuit = [](uint8_t mask) {
        nuit_simulee();
        cfg_fixe(23 * 60 + 50, mask);
    };

    nuit(0x7F);
    vivre(at(2026, 9, 25, 22, 0), minuit5, -20 * 60);
    vivre(minuit5, fin, 0);
    expect_sonneries({minuit5, demain}, "23:50, 20 min de retard corrigées à 00:05 : sonne aussitôt, une fois");

    nuit(0x7F);
    vivre(at(2026, 9, 25, 22, 0), at(2026, 9, 26, 0, 25), -kHeure);
    vivre(at(2026, 9, 26, 0, 25), fin, 0);
    expect_sonneries({demain}, "23:50, corrigé à 00:25 : trop tard, plus de 30 min");

    // Il a sonné et a été arrêté à la fausse heure, minuit passé en vrai.
    nuit(0x7F);
    vivre(at(2026, 9, 25, 22, 0), at(2026, 9, 26, 0, 12), -20 * 60);
    vivre(at(2026, 9, 26, 0, 12), fin, 0);
    expect_sonneries({at(2026, 9, 26, 0, 10), demain}, "23:50 sonné et arrêté, puis corrigé : pas deux fois");

    // Le jour coché est celui de la sonnerie : vendredi 25 seulement, puis samedi 26 seulement.
    nuit(0x10);
    vivre(at(2026, 9, 25, 22, 0), minuit5, -20 * 60);
    vivre(minuit5, fin, 0);
    expect_sonneries({minuit5}, "23:50 du vendredi, corrigé le samedi : sonne");
    nuit(0x20);
    vivre(at(2026, 9, 25, 22, 0), minuit5, -20 * 60);
    vivre(minuit5, fin, 0);
    expect_sonneries({demain}, "23:50 du samedi seulement : rien pour le vendredi");

    // Le calendrier d'hier (case 0) dit s'il fallait sonner.
    for (const bool repos : {false, true}) {
        nuit(0x7F);
        g_alarm_cfg.mode = AlarmMode::TRAVAIL;
        now_is(at(2026, 9, 25, 12, 0));
        cal_day(0, "06:45-15:30", repos);
        cal_day(1, "", true);
        cal_day(2, "", true);
        cal_anchor_today();
        vivre(at(2026, 9, 25, 22, 0), minuit5, -20 * 60);
        vivre(minuit5, fin, 0);
        if (repos) expect_sonneries({}, "23:50, repos hier : silence");
        else expect_sonneries({minuit5}, "23:50, travail hier, repos aujourd'hui : sonne");
    }

    // Redémarrage autour de minuit : la fenêtre de grâce, sauf s'il a déjà sonné.
    nuit(0x7F);
    cfg_fixe(23 * 60 + 59, 0x7F);
    expect(alarm_due(now_is(at(2026, 9, 26, 0, 0, 30))), "redémarrage à 00:00:30 : le réveil de 23:59 est rattrapé");
    alarm_dismiss(now_is(at(2026, 9, 26, 0, 0, 40)));
    const uint32_t plancher = alarm_skip_floor();
    redemarre(plancher, 0);
    cfg_fixe(23 * 60 + 59, 0x7F);
    expect(!alarm_due(now_is(at(2026, 9, 26, 0, 0, 50))), "redémarrage après l'arrêt : silence");
    redemarre(static_cast<uint32_t>(soir), 0);
    cfg_fixe(23 * 60 + 50, 0x7F);
    vivre(at(2026, 9, 25, 23, 51), fin, 0);
    expect(g_nb_sonneries == 1 && g_sonneries[0] == demain, "sonné, redémarrage, minuit : silence jusqu'à demain soir");

    // Heure réglée sur hier soir, minuit passé : rien ne sonne sur-le-champ.
    nuit(0x7F);
    cfg_fixe(7 * 60, 0x7F);
    alarm_due(now_is(at(2026, 9, 26, 0, 0, 30)));
    cfg_fixe(23 * 60 + 59, 0x7F);
    expect(!alarm_due(now_is(at(2026, 9, 26, 0, 0, 31))), "réglé sur 23:59 à 00:00:30 : attend ce soir");
    expect_ts(alarm_next_ring(g_now), at(2026, 9, 26, 23, 59), "… et l'annonce");
}

static void test_repetition_et_horloge_corrigee() {
    // Répétition demandée à la fausse heure : elle reste une affaire de minutes.
    nuit_simulee();
    alarm_due(now_is(at(2026, 9, 28, 6, 40)));
    alarm_snooze(now_is(at(2026, 9, 28, 6, 40)), 9);
    vivre(at(2026, 9, 25, 6, 41), at(2026, 9, 26, 12, 0), 0);
    expect_sonneries({at(2026, 9, 25, 6, 50), at(2026, 9, 25, 7, 0), at(2026, 9, 26, 7, 0)},
                     "répétition et 3 jours de recul : sonne 9 min plus tard, sans bloquer 07:00");

    // Un recul d'une seconde ne la déplace pas.
    nuit_simulee();
    const time_t s = at(2026, 9, 25, 12, 0);
    alarm_snooze(now_is(s), 9);
    expect(!alarm_due(now_is(s + 60)) && !alarm_due(now_is(s + 59)) && !alarm_due(now_is(s + 539)) &&
               alarm_due(now_is(s + 540)),
           "répétition et recul d'une seconde : à l'heure prévue");
}

// Toutes les avances et tous les retards, corrigés à des moments différents : une fois
// l'heure juste, chaque jour sonne une fois, à l'heure, et rien d'autre ne sonne. De même
// pour un réveil juste avant ou juste après minuit (« 07:00 » se lit alors 23:50 ou 00:05).
static void test_toute_correction_d_heure(int h, int m) {
    const time_t v7 = at(2026, 9, 25, h, m), s7 = at(2026, 9, 26, h, m);
    const long ecarts[] = {1, 59, 61, 600, 1790, 1830, kHeure, 2 * kHeure, 9 * kHeure, kJour, 3 * kJour, 40 * kJour};
    const long avant[] = {1, 30, 90, 1200, 2 * kHeure, -1, -300, -1700, -3 * kHeure};  // avant 07:00, négatif = après
    int mauvais = 0;
    for (const long e0 : ecarts) {
        for (const long e : {e0, -e0}) {
            for (const long a : avant) {
                const time_t correction = v7 - a;
                nuit_simulee();
                cfg_fixe(h * 60 + m, 0x7F);
                vivre(v7 - 4 * kHeure, correction, e);
                bool fait = false;  // une sonnerie fausse, mais juste avant 07:00, compte pour celle de 07:00
                for (int i = 0; i < g_nb_sonneries; i++) fait = fait || (g_sonneries[i] >= v7 - ALARM_REPRISE_S);
                const int deja = g_nb_sonneries;
                vivre(correction, s7 + 5 * kHeure, 0);
                int le25 = 0, le26 = 0, ailleurs = 0;
                for (int i = deja; i < g_nb_sonneries && i < 16; i++) {
                    if (g_sonneries[i] == s7) le26++;
                    else if (g_sonneries[i] == v7 || (a < 0 && g_sonneries[i] <= correction + 1)) le25++;
                    else ailleurs++;
                }
                const bool attendu25 = !fait && a >= 0;
                // L'horloge retardait et saute par-dessus 07:00 : rattrapé sous 30 min.
                const bool rattrape = !fait && a < 0 && e < 0 && -a <= ALARM_REPRISE_S;
                const bool ok = le26 == 1 && ailleurs == 0 && le25 == ((attendu25 || rattrape) ? 1 : 0);
                if (!ok && mauvais++ < 8)
                    std::printf("       réveil %02d:%02d, écart %ld s, corrigé %ld s avant : %d le 25, %d le 26, %d ailleurs\n",
                                h, m, e, a, le25, le26, ailleurs);
            }
        }
    }
    expect(mauvais == 0, "toute correction d'heure : chaque jour sonne une fois, rien d'autre");
}

// Nuits de changement d'heure et nouvel an : chaque heure de réveil sonne une fois par
// jour, y compris celle qui n'existe pas (02:30 en mars) ou existe deux fois (en octobre).
static void test_une_sonnerie_par_nuit() {
    const time_t nuits[] = {at(2026, 10, 24, 12, 30), at(2027, 3, 27, 12, 30), at(2026, 12, 31, 12, 30)};
    int mauvais = 0;
    for (const time_t debut : nuits) {
        struct tm t;
        localtime_r(&debut, &t);
        const time_t fin = at(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday + 2, 12, 30);
        for (int m = 0; m < 1440; m += (m < 240 ? 10 : 239)) {
            nuit_simulee();
            cfg_fixe(m, 0x7F);
            vivre(debut, fin, 0);
            if (g_nb_sonneries != 2 && mauvais++ < 8)
                std::printf("       nuit du %02d/%02d, réveil %02d:%02d : %d sonneries en 2 jours\n", t.tm_mday, t.tm_mon + 1,
                            m / 60, m % 60, g_nb_sonneries);
        }
    }
    expect(mauvais == 0, "changement d'heure et minuit : une sonnerie par jour, quelle que soit l'heure");
}

static void test_rendez_vous() {
    reset();
    const time_t rdv = at(2026, 9, 25, 14, 30);
    const std::string payload = std::to_string(static_cast<long long>(rdv)) + "|Dentiste~" +
                                std::to_string(static_cast<long long>(rdv + 3600)) + "|Kin\xC3\xA9";
    rdv_store(payload);
    std::string scr, spk;
    expect(!rdv_due(rdv - 15 * 60 - 1, 15, scr, spk), "15 min avant moins une seconde : rien");
    expect(rdv_due(rdv - 15 * 60, 15, scr, spk), "15 min avant : annonce");
    expect_str(scr, "14:30 \xC2\xB7 Dentiste (dans 15 min)", "bandeau");
    expect_str(spk, "Rappel : Dentiste, \xC3\xA0 14 heures 30, dans 15 minutes.", "phrase parlée");
    expect(!rdv_due(rdv - 15 * 60, 15, scr, spk), "déjà annoncé : pas deux fois");

    rdv_store(payload);  // HA repousse la même liste
    expect(!rdv_due(rdv - 10 * 60, 15, scr, spk), "nouvelle poussée : l'annonce faite reste faite (appariement sur l'heure et le titre)");
    expect_str(rdv_next_label(rdv - 60), "14:30 \xC2\xB7 Dentiste", "prochain rendez-vous");
    expect_str(rdv_next_label(rdv + 1), "15:30 \xC2\xB7 Kin\xC3\xA9", "une fois commencé, on passe au suivant");

    expect(rdv_due(rdv + 3600 - 15 * 60, 15, scr, spk), "nouvelle poussée : le rendez-vous pas encore annoncé le sera");
    expect_str(scr, "15:30 \xC2\xB7 Kin\xC3\xA9 (dans 15 min)", "… le bon");

    // Horloge en avance de 3 jours, puis corrigée : rien n'a été annoncé, rien n'est perdu.
    rdv_clear();
    rdv_store(payload);
    expect(!rdv_due(rdv + 3 * kJour, 15, scr, spk), "3 jours d'avance : un vieux rendez-vous ne s'annonce pas");
    expect(rdv_due(rdv - 15 * 60, 15, scr, spk), "… l'heure corrigée, il s'annonce à temps");

    const time_t vieux = at(2026, 9, 25, 9, 0);
    rdv_store(std::to_string(static_cast<long long>(vieux)) + "|Oubli\xC3\xA9");
    expect(!rdv_due(vieux + 5 * 60, 15, scr, spk), "découvert 5 min après son début : pas annoncé");
    rdv_store("n'importe quoi~|~0|Z\xC3\xA9ro~");
    expect_str(rdv_next_label(rdv - 60), "", "entrées illisibles ignorées");
}

// Deux rendez-vous dus ensemble : le bandeau reste 8 s à l'écran et Home Assistant refuse une
// annonce parlée tant qu'une autre joue. Chacun doit donc avoir son tour (27/12/2026).
static void test_rendez_vous_a_la_meme_heure() {
    const time_t rdv = at(2026, 9, 25, 14, 30);
    const std::string epoch = std::to_string(static_cast<long long>(rdv));
    const std::string payload = epoch + "|Dentiste~" + epoch + "|Kin\xC3\xA9";
    const time_t du = rdv - 15 * 60;
    std::string scr, spk;

    // Le tick du firmware : une question par seconde.
    reset();
    rdv_store(payload);
    int n = 0;
    time_t quand[4] = {};
    std::string textes[4];
    for (time_t s = du - 5; s < rdv + 120; s++) {
        if (!rdv_due(s, 15, scr, spk)) continue;
        if (n < 4) {
            quand[n] = s;
            textes[n] = scr;
        }
        n++;
    }
    expect(n == 2, "deux rendez-vous à la même heure : deux annonces, pas une de plus");
    expect(quand[0] == du, "… la première à l'heure");
    expect(quand[1] - quand[0] >= RDV_ECART_S, "… la seconde attend que la première ait été vue et dite");
    expect(quand[1] - quand[0] <= 30, "… sans traîner");
    expect_str(textes[0], "14:30 \xC2\xB7 Dentiste (dans 15 min)", "… le premier");
    expect_str(textes[1], "14:30 \xC2\xB7 Kin\xC3\xA9 (dans 15 min)", "… le second");

    // Home Assistant repousse la liste entre les deux annonces.
    reset();
    rdv_store(payload);
    expect(rdv_due(du, 15, scr, spk), "la première annonce");
    rdv_store(payload);
    expect(!rdv_due(du + 1, 15, scr, spk), "une poussée ne raccourcit pas l'attente");
    expect(!rdv_due(du - 1, 15, scr, spk) && !rdv_due(du, 15, scr, spk), "un recul d'une seconde (SNTP) non plus");
    expect(rdv_due(du + RDV_ECART_S, 15, scr, spk), "une poussée entre les deux ne fait pas perdre la seconde");
    expect_str(scr, "14:30 \xC2\xB7 Kin\xC3\xA9 (dans 15 min)", "… et c'est bien l'autre");
    rdv_store(payload);
    expect(!rdv_due(du + 300, 15, scr, spk), "les deux faites : plus rien");

    // L'heure recule entre les deux : la seconde n'attend pas la fausse heure.
    reset();
    rdv_store(payload);
    expect(rdv_due(du + 600, 15, scr, spk), "horloge en avance de 10 min : la première annonce");
    expect(rdv_due(du + 60, 15, scr, spk), "horloge corrigée : la seconde part sans attendre 10 min");
}

// Un redémarrage perd la liste ; Home Assistant la repousse aussitôt reconnecté. Ce qui a été
// annoncé est relu en flash (tab5_alarm_memoire).
static void test_rendez_vous_et_redemarrage() {
    const time_t rdv = at(2026, 9, 25, 14, 30);
    const std::string dentiste = std::to_string(static_cast<long long>(rdv)) + "|Dentiste";
    const std::string kine = std::to_string(static_cast<long long>(rdv + 300)) + "|Kin\xC3\xA9";
    const time_t du = rdv - 15 * 60;
    std::string scr, spk;
    uint32_t flash[ALARM_RDV_MAX] = {};

    reset();
    rdv_restaurer_annonces(flash);
    rdv_store(dentiste + "~" + kine);
    expect(!rdv_copier_annonces(flash), "rien d'annoncé : rien à écrire en flash");
    expect(rdv_due(du, 15, scr, spk), "annoncé avant le redémarrage");
    expect(rdv_copier_annonces(flash), "une annonce faite s'écrit");
    expect(!rdv_copier_annonces(flash), "… une seule fois");

    reset();
    rdv_restaurer_annonces(flash);
    rdv_store(dentiste + "~" + kine);
    expect(!rdv_due(du + 60, 15, scr, spk), "après un redémarrage, un rendez-vous annoncé ne l'est pas de nouveau");
    expect(rdv_due(du + 300, 15, scr, spk), "… et le suivant s'annonce");
    expect_str(scr, "14:35 \xC2\xB7 Kin\xC3\xA9 (dans 15 min)", "… le bon");

    // tab5_alarm_memoire repasse chaque minute : une vieille copie n'efface pas une annonce neuve.
    const uint32_t vide[ALARM_RDV_MAX] = {};
    rdv_restaurer_annonces(vide);
    expect(!rdv_due(du + 400, 15, scr, spk), "relire la flash plus tard ne fait rien ré-annoncer");

    // Le même titre un autre jour est un autre rendez-vous.
    rdv_store(std::to_string(static_cast<long long>(rdv + 86400)) + "|Dentiste");
    expect(rdv_due(du + 86400, 15, scr, spk), "le même rendez-vous le lendemain s'annonce");

    // Plus d'annonces que de places : seules les plus anciennes s'oublient.
    reset();
    time_t t = rdv;
    for (int i = 0; i < 3 * ALARM_RDV_MAX; i++, t += 3600) {
        rdv_store(std::to_string(static_cast<long long>(t)) + "|Cours");
        if (!rdv_due(t - 60, 15, scr, spk)) expect(false, "longue journée : chaque rendez-vous s'annonce");
        if (rdv_due(t - 30, 15, scr, spk)) expect(false, "longue journée : une seule fois");
    }

    // Huit annoncés d'avance, puis chacun renommé tour à tour : lui seul est annoncé de nouveau.
    reset();
    const auto liste = [rdv](int renomme) {
        std::string p;
        for (int i = 0; i < ALARM_RDV_MAX; i++) {
            p += std::to_string(static_cast<long long>(rdv + i * 60)) + "|Cours " + std::to_string(i) +
                 (i == renomme ? " (salle 2)~" : "~");
        }
        return p;
    };
    const auto annonces = [&scr, &spk](time_t debut) {
        int n = 0;
        for (time_t s = debut; s < debut + 300; s++) n += rdv_due(s, 60, scr, spk) ? 1 : 0;
        return n;
    };
    rdv_store(liste(-1));
    expect(annonces(rdv - 50 * 60) == ALARM_RDV_MAX, "huit rendez-vous, huit annonces");
    for (int i = 0; i < ALARM_RDV_MAX; i++) {
        rdv_store(liste(i));
        // Le précédent reprend son titre d'origine : oublié depuis, il est neuf lui aussi.
        expect(annonces(rdv - 40 * 60 + i * 300) == (i == 0 ? 1 : 2), "un renommé ne fait pas redire les autres");
    }

    // Des zéros devant l'heure ne font pas un autre rendez-vous.
    reset();
    rdv_store(std::to_string(static_cast<long long>(rdv)) + "|Dentiste");
    expect(rdv_due(du, 15, scr, spk), "annoncé");
    rdv_store("00" + std::to_string(static_cast<long long>(rdv)) + "|Dentiste");
    expect(!rdv_due(du + 60, 15, scr, spk), "la même heure, écrite avec des zéros");
}
static void test_prereglages_et_volume() {
    expect(alarm_days_preset_index(0x7F) == 0, "0x7F = « Tous les jours »");
    expect(alarm_days_preset_index(0x1F) == 1, "0x1F = « Lundi-Vendredi »");
    expect(alarm_days_preset_index(0x55) == ALARM_DAYS_PRESET_COUNT - 1, "masque libre = « Personnalisé »");
    expect(alarm_days_preset_mask(ALARM_DAYS_PRESET_COUNT - 1) == -1, "« Personnalisé » ne change rien");

    expect(alarm_ring_gain(0.8f, 0, false) == 0.8f, "sans crescendo : plein volume d'emblée");
    expect(std::fabs(alarm_ring_gain(0.8f, 0, true) - 0.48f) < 1e-5f, "crescendo : 60 % au premier cycle");
    expect(alarm_ring_gain(0.8f, 3, true) < 0.8f, "crescendo : pas encore plein au 4e cycle");
    expect(std::fabs(alarm_ring_gain(0.8f, 4, true) - 0.8f) < 1e-5f, "crescendo : plein volume au 5e cycle");
    expect(alarm_ring_gain(0.8f, 10, true) == 0.8f, "crescendo : plafonné au volume cible");
    expect(alarm_ring_gain(1.5f, 0, false) == 1.0f, "volume borné à 1");
    // Tab5 (ES8388) : 96 dB de course, 0 dB en haut. 7B (ES8311) : 0,5 dB par pas, sature après 75 %.
    expect(std::fabs(alarm_voice_gain(0.8f, 96.0f, 1.0f) - 0.9667f) < 1e-3f, "voix : 16 dB de plus que la mélodie");
    expect(std::fabs(alarm_voice_gain(0.3f, 96.0f, 1.0f) - 0.4667f) < 1e-3f, "voix : suit le volume du réveil");
    expect(alarm_voice_gain(1.0f, 96.0f, 1.0f) == 1.0f, "voix : pas au-dessus du codec");
    expect(alarm_voice_gain(0.8f, 127.5f, 0.75f) == 0.75f, "voix : pas de saturation sur la 7B");
    expect(alarm_voice_gain(0.0f, 96.0f, 1.0f) == 0.0f, "voix : réveil à zéro, voix à zéro");
}

// Langue de l'écran (lot 4, 27/09/2026) : les mêmes titres en anglais, puis retour au
// français — la langue source, qui rend les clés telles quelles.
static void test_langue() {
    now_is(at(2026, 9, 30, 12, 0));
    expect_str(i18n_language_name(0), "Fran\xC3\xA7" "ais", "langue 0 = français (source)");
    expect_str(i18n_language_name(1), "English", "langue 1 = anglais");
    i18n_set_language(1);
    expect_str(format_short_day_label(0), "Wed 30", "titre court en anglais");
    expect_str(format_full_day_label(0), "Wednesday 30", "jour en entier, en anglais");
    expect_str(format_long_day_label(1), "Thursday, October 1", "titre long en anglais, sans « 1er »");
    expect_str(tr("Calendrier"), "Calendar", "texte d'écran traduit");
    expect_str(tr("texte absent des tables"), "texte absent des tables", "clé inconnue rendue telle quelle");
    // Initiales des jours du réveil (« mardi|M ») retirées le 09/10/2026 (noms courts) :
    // la même lettre, deux contextes, ce sont maintenant les pièces d'échecs en notation.
    expect_str(tr_ctx("san", "D"), "Q", "contexte : D = dame (notation)");
    expect_str(tr_ctx("san", "T"), "R", "contexte : T = tour (notation)");
    expect_str(tr_ctx("nudge", "Douce"), "Low", "contexte : secousse douce du flipper");
    expect_str(tr("Douce"), "Gentle", "sans contexte : mélodie douce du réveil");
    expect_str(tr_ctx("clim", "Chaud"), "Heat", "contexte : mode chauffage de la clim");
    expect_str(tr("Chaud"), "Warm", "sans contexte : blanc chaud d'une lampe");
    expect_str(ha_day_name("Auj"), "Today", "nom de jour HA : aujourd'hui");
    expect_str(ha_day_name("Mar"), "Tue", "nom de jour HA : mardi");
    expect_str(ha_day_name("Mer 05"), "Mer 05", "nom de jour HA inconnu : inchangé");
    i18n_set_language(99);
    expect(i18n_language() == 0, "langue hors bornes : retour au français");
    expect_str(tr("Calendrier"), "Calendrier", "français : texte rendu tel quel");
    expect_str(format_long_day_label(1), "jeudi 1er octobre", "retour au français");
    expect_str(ha_day_name("Auj"), "Auj", "nom de jour HA : inchangé en français");
}

// Nombres reçus de HA (lot A, audit du 30/09/2026) : UBSan avait relevé des conversions
// float → int hors bornes (consigne de clim « inf », bornes « -1e30 », humidité, luminosité).
static void test_nombres_de_ha() {
    expect(std::isnan(tab5_fini_ou_nan(INFINITY)), "inf → NAN");
    expect(std::isnan(tab5_fini_ou_nan(-INFINITY)), "-inf → NAN");
    expect(std::isnan(tab5_fini_ou_nan(NAN)), "NAN reste NAN");
    expect(tab5_fini_ou_nan(21.5f) == 21.5f, "nombre fini inchangé");
    expect(tab5_fini_ou_nan(1e30f) == 1e30f, "grand nombre fini inchangé (borné plus tard)");
    expect(tab5_float_vers_int(21.9f, 7, 35, 0) == 21, "troncature, comme un cast");
    expect(tab5_float_vers_int(-0.5f, -10, 10, 3) == 0, "troncature vers zéro");
    expect(tab5_float_vers_int(INFINITY, 0, 255, 7) == 7, "inf → défaut");
    expect(tab5_float_vers_int(-INFINITY, 0, 255, 7) == 7, "-inf → défaut");
    expect(tab5_float_vers_int(NAN, 0, 255, 7) == 7, "NAN → défaut");
    expect(tab5_float_vers_int(1e30f, 0, 100, 0) == 100, "1e30 → borne haute");
    expect(tab5_float_vers_int(-1e30f, -100, 200, 0) == -100, "-1e30 → borne basse");
    expect(tab5_float_vers_int(2.56256e32f, 16, 30, 0) == 30, "valeur du fuzz → borne haute");
    expect(tab5_float_vers_int(255.0f, 0, 255, 0) == 255, "borne haute atteinte");
    expect(tab5_float_vers_int(0.0f, 0, 255, 9) == 0, "borne basse atteinte (pas le défaut)");
}

// Batterie et chargeur (tab5_batterie.h, 08/10/2026) : la présence se lit chargeur
// COUPÉ (sans batterie 1,9 V mesurés ; chargeur allumé il lisait 4,2 ↔ 8,39 V ou 5,71 V et
// soufflait). Chaque seconde, chargeur_tick() dit l'état de CHG_EN et s'il faut lire.
static uint32_t tic_jusqua(EtatChargeur& c, uint8_t limite, bool montee, uint32_t de, uint32_t a,
                           bool* toujours_allume, bool* toujours_coupe, int* lectures) {
    for (uint32_t ms = de; ms <= a; ms += 1000) {
        const ActionChargeur act = chargeur_tick(c, limite, montee, ms);
        if (toujours_allume != nullptr && !act.allumer) *toujours_allume = false;
        if (toujours_coupe != nullptr && act.allumer) *toujours_coupe = false;
        if (lectures != nullptr && act.lire) (*lectures)++;
    }
    return a;
}

// Une batterie qui charge : sa tension au repos monte de `pente` V par minute de charge.
struct BatterieSimulee {
    float v0;          // tension au départ (V)
    float pente;       // V gagnés par minute de charge
    int charge_s;      // secondes de charge
    float tension() const { return v0 + pente * static_cast<float>(charge_s) / 60.0f; }
};

// La tablette seconde par seconde, sondes du chargeur comprises : une lecture de l'INA226
// à chaque demande (fin du repos d'une sonde) et toutes les 60 s (update_interval).
static void simuler_charge(EtatChargeur& c, BatterieSimulee& b, uint8_t limite, uint32_t de, uint32_t a) {
    for (uint32_t ms = de; ms <= a; ms += 1000) {
        const ActionChargeur act = chargeur_tick(c, limite, false, ms);
        if (act.allumer) b.charge_s++;
        if (act.lire || ms % 60000u == 0) chargeur_lecture(c, b.tension(), ms);
    }
}

static void test_chargeur() {
    constexpr uint32_t S = 1000u;
    constexpr uint32_t MIN = 60u * S;
    using P = PresenceBatterie;
    constexpr uint8_t AUCUNE = static_cast<uint8_t>(MemoireBatterie::AUCUNE);
    constexpr uint8_t VUE = static_cast<uint8_t>(MemoireBatterie::VUE);
    constexpr uint8_t INCONNUE = static_cast<uint8_t>(MemoireBatterie::INCONNUE);
    {
        // Premier démarrage sans batterie (modèle vendu sans, mémoire vide) : depuis le
        // 16/10/2026, une sonde d'abord, CHG_EN jamais allumé.
        EtatChargeur c;
        chargeur_demarrer(c, INCONNUE, false, false, false, 0);
        expect(!c.allume && c.sonde && !c.reveil, "démarrage : CHG_EN coupé, sonde d'abord");
        int lectures = 0;
        bool coupe = true;
        tic_jusqua(c, 0, false, 0, 7 * S, nullptr, &coupe, &lectures);
        expect(coupe && lectures == 0, "repos de la sonde : coupé, pas encore de lecture");
        expect(!chargeur_lecture(c, 4.0f, 5 * S) && c.presence == P::INCONNUE,
               "lecture 5 s après la coupure : trop tôt pour décider");
        const ActionChargeur a = chargeur_tick(c, 0, false, 8 * S);
        expect(!a.allumer && a.lire, "8 s de repos : une lecture demandée");
        expect(!chargeur_tick(c, 0, false, 9 * S).lire, "une seule lecture demandée par sonde");
        expect(chargeur_en_sonde(c, 9 * S), "sonde en cours : le courant lu est ignoré");
        expect(chargeur_lecture(c, 1.9f, 9 * S) && c.presence == P::ABSENTE, "1,9 V chargeur coupé : pas de batterie");
        expect(std::isnan(c.niveau), "sans batterie : niveau inconnu");
        expect(chargeur_en_sonde(c, 10 * S) && !chargeur_en_sonde(c, 11 * S),
               "courant ignoré 2 s encore après la fin de la sonde");
        coupe = true;
        tic_jusqua(c, 0, false, 10 * S, 3 * 60 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "premier démarrage sans batterie : chargeur jamais allumé (ni réveil ni souffle)");
        expect(batterie_memoire_suivante(c, INCONNUE) == AUCUNE, "mémoire : aucune batterie");
        expect(!chargeur_lecture(c, 1.83f, 3 * 60 * MIN) && c.presence == P::ABSENTE, "lecture suivante : toujours absente");
        // Batterie glissée tablette allumée : vue à la lecture suivante, chargeur allumé.
        expect(chargeur_lecture(c, 7.4f, 3 * 60 * MIN + MIN) && c.presence == P::PRESENTE,
               "batterie glissée : présente à la lecture suivante");
        expect(chargeur_tick(c, 0, false, 3 * 60 * MIN + MIN + S).allumer, "batterie lue ≥ 5,5 V : chargeur allumé");
    }
    {
        // Démarrage avec une batterie : chargée seulement après la lecture de la sonde,
        // puis retirée pendant la charge.
        EtatChargeur c;
        chargeur_demarrer(c, VUE, false, false, false, 0);
        bool coupe = true;
        tic_jusqua(c, 0, false, 0, 8 * S, nullptr, &coupe, nullptr);
        expect(coupe, "batterie : CHG_EN coupé tant que rien n'est lu");
        expect(chargeur_lecture(c, 7.2f, 8 * S) && c.presence == P::PRESENTE, "7,2 V chargeur coupé : batterie");
        expect(std::fabs(c.niveau - 3.67f) < 0.1f, "niveau d'après la courbe mesurée (7,2 V ≈ 4 %)");
        expect(!chargeur_en_sonde(c, 8 * S + 2 * S), "fin de sonde + 2 s : le courant compte de nouveau");
        bool allume = true;
        // Fin de la sonde à 8 s : la suivante tombe à 8 s + 10 min.
        tic_jusqua(c, 0, false, 9 * S, 8 * S + 10 * MIN - S, &allume, nullptr, nullptr);
        expect(allume, "batterie, limite 100 % : chargeur allumé jusqu'à la sonde suivante");
        expect(!c.reveil, "batterie vue par la sonde : pas de réveil");
        expect(!chargeur_tick(c, 0, false, 8 * S + 10 * MIN).allumer && c.sonde, "sonde toutes les 10 min");
        chargeur_tick(c, 0, false, 8 * S + 10 * MIN + 8 * S);
        expect(!chargeur_lecture(c, 7.3f, 8 * S + 10 * MIN + 8 * S) && c.presence == P::PRESENTE, "sonde : toujours là");
        expect(chargeur_tick(c, 0, false, 8 * S + 10 * MIN + 9 * S).allumer, "après la sonde : rallumé");
        // Retirée : le chargeur lit le vide (5,71 V), sous 6 V : sonde sans attendre.
        const uint32_t t0 = 20 * MIN;
        expect(!chargeur_lecture(c, 5.71f, t0), "lecture basse chargeur allumé : rien de décidé encore");
        expect(!chargeur_tick(c, 0, false, t0 + S).allumer && c.sonde, "lecture basse : sonde tout de suite");
        chargeur_tick(c, 0, false, t0 + 9 * S);
        expect(chargeur_lecture(c, 1.9f, t0 + 9 * S) && c.presence == P::ABSENTE, "batterie retirée : absente");
        coupe = true;
        tic_jusqua(c, 0, false, t0 + 10 * S, t0 + 30 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "batterie retirée : chargeur coupé");
        expect(batterie_memoire_suivante(c, VUE) == VUE, "vue pendant ce démarrage : mémoire « vue »");
    }
    {
        // INA226 muet : la sonde est abandonnée après 30 s et le chargeur reste COUPÉ
        // (16/10/2026 : jamais allumé à l'aveugle), jusqu'à une lecture.
        EtatChargeur c;
        chargeur_demarrer(c, VUE, false, false, false, 0);
        tic_jusqua(c, 0, false, 0, 29 * S, nullptr, nullptr, nullptr);
        expect(c.sonde, "sonde sans lecture : en cours jusqu'à 30 s");
        expect(!chargeur_tick(c, 0, false, 30 * S).allumer, "présence inconnue : chargeur coupé");
        expect(!c.sonde && c.presence == P::INCONNUE && !c.reveil, "sonde abandonnée, ni présence ni réveil");
        bool coupe = true;
        tic_jusqua(c, 0, false, 31 * S, 20 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "INA226 muet : coupé tout du long");
        expect(!chargeur_lecture(c, NAN, 20 * MIN) && c.presence == P::INCONNUE, "lecture ratée : rien ne change");
        expect(chargeur_lecture(c, 7.4f, 21 * MIN) && c.presence == P::PRESENTE, "l'INA226 répond : batterie");
        expect(chargeur_tick(c, 0, false, 21 * MIN + S).allumer, "puis chargée");
    }
    {
        // Réveil de 30 s (batterie dont la protection a coupé) : seulement après une sonde
        // vide, mémoire « vue » et redémarrage normal.
        EtatChargeur c;
        chargeur_demarrer(c, VUE, false, false, false, 0);
        expect(c.reveil_apres_sonde, "mémoire « vue », démarrage normal : réveil prévu après la sonde");
        chargeur_tick(c, 0, false, 8 * S);
        expect(chargeur_lecture(c, 0.4f, 8 * S) && c.presence == P::ABSENTE, "sonde : rien vu");
        expect(chargeur_tick(c, 0, false, 9 * S).allumer && c.reveil, "puis le réveil");
        bool allume = true;
        tic_jusqua(c, 0, false, 10 * S, 38 * S, &allume, nullptr, nullptr);
        expect(allume, "réveil : allumé 30 s");
        expect(!chargeur_tick(c, 0, false, 39 * S).allumer && c.sonde, "puis une sonde");
        expect(chargeur_tick(c, 0, false, 47 * S).lire, "lecture de la sonde");
        expect(chargeur_lecture(c, 6.3f, 47 * S) && c.presence == P::PRESENTE, "batterie réveillée : présente");
        expect(chargeur_tick(c, 0, false, 48 * S).allumer, "puis chargée");
        // Pas de batterie après le réveil : coupé, et la mémoire passe à « aucune ».
        EtatChargeur d;
        chargeur_demarrer(d, VUE, false, false, false, 0);
        chargeur_tick(d, 0, false, 8 * S);
        chargeur_lecture(d, 1.9f, 8 * S);
        tic_jusqua(d, 0, false, 9 * S, 46 * S, nullptr, nullptr, nullptr);
        expect(d.sonde && chargeur_tick(d, 0, false, 47 * S).lire, "réveil vide : sonde");
        chargeur_lecture(d, 1.9f, 47 * S);
        bool coupe = true;
        tic_jusqua(d, 0, false, 48 * S, 3 * 60 * MIN, nullptr, &coupe, nullptr);
        expect(coupe && d.presence == P::ABSENTE, "réveil vide : coupé ensuite, plus de réveil");
        expect(batterie_memoire_suivante(d, VUE) == AUCUNE, "mémoire : aucune (pas de réveil au suivant)");
    }
    for (const uint8_t memoire : {AUCUNE, INCONNUE, static_cast<uint8_t>(7)}) {
        // Mémoire « aucune », vide ou illisible : une sonde vide, et c'est tout.
        EtatChargeur c;
        chargeur_demarrer(c, memoire, false, false, false, 0);
        chargeur_tick(c, 0, false, 8 * S);
        chargeur_lecture(c, 0.4f, 8 * S);
        bool coupe = true;
        tic_jusqua(c, 0, false, 9 * S, 60 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "mémoire autre que « vue » : aucun réveil au démarrage");
    }
    {
        // Redémarrage anormal (plantage, baisse de tension) : jamais de réveil, même si une
        // batterie était vue. Boucle de 20 redémarrages de 20 s : CHG_EN jamais allumé.
        bool coupe = true;
        for (int tour = 0; tour < 20; tour++) {
            EtatChargeur c;
            chargeur_demarrer(c, VUE, false, true, false, 0);
            expect(!c.reveil_apres_sonde, "redémarrage anormal : pas de réveil prévu");
            tic_jusqua(c, 0, false, 0, 7 * S, nullptr, &coupe, nullptr);
            chargeur_tick(c, 0, false, 8 * S);
            chargeur_lecture(c, 1.7f, 8 * S);
            tic_jusqua(c, 0, false, 9 * S, 20 * S, nullptr, &coupe, nullptr);
        }
        expect(coupe, "boucle de redémarrages anormaux : CHG_EN jamais allumé");
        // Boucle de redémarrages normaux : le premier tour fait le réveil, la mémoire
        // « aucune » est décidée dès la sonde (8 s) et coupe les suivants.
        EtatChargeur c;
        chargeur_demarrer(c, VUE, false, false, false, 0);
        chargeur_tick(c, 0, false, 8 * S);
        chargeur_lecture(c, 1.9f, 8 * S);
        expect(batterie_memoire_suivante(c, VUE) == AUCUNE, "sonde vide : mémoire « aucune » dès 8 s");
    }
    {
        // Batterie montée mais pas vue (protection coupée) : un réveil par heure.
        EtatChargeur c;
        chargeur_demarrer(c, AUCUNE, true, false, false, 0);
        chargeur_tick(c, 0, true, 8 * S);
        chargeur_lecture(c, 0.4f, 8 * S);
        bool coupe = true;
        tic_jusqua(c, 0, true, 9 * S, 60 * MIN - S, nullptr, &coupe, nullptr);
        expect(coupe && c.presence == P::ABSENTE, "absente : coupé pendant une heure");
        expect(chargeur_tick(c, 0, true, 60 * MIN).allumer && c.reveil, "« montée » : réveil au bout d'une heure");
        bool allume = true;
        tic_jusqua(c, 0, true, 60 * MIN + S, 60 * MIN + 29 * S, &allume, nullptr, nullptr);
        expect(allume, "réveil : allumé 30 s");
        expect(!chargeur_tick(c, 0, true, 60 * MIN + 30 * S).allumer && c.sonde, "puis une sonde");
        chargeur_tick(c, 0, true, 60 * MIN + 38 * S);
        expect(chargeur_lecture(c, 6.3f, 60 * MIN + 38 * S) && c.presence == P::PRESENTE, "batterie réveillée : présente");
        EtatChargeur d;
        chargeur_demarrer(d, AUCUNE, false, false, false, 0);
        chargeur_tick(d, 0, false, 8 * S);
        chargeur_lecture(d, 1.9f, 8 * S);
        coupe = true;
        tic_jusqua(d, 0, false, 9 * S, 5 * 60 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "interrupteur « montée » éteint : jamais de réveil (pas de souffle)");
    }
    {
        // Limite 80 % : arrêt à 80 %, reprise à 70 % après au moins 10 min d'arrêt.
        constexpr uint8_t L80 = static_cast<uint8_t>(LimiteCharge::QUATRE_VINGTS);
        EtatChargeur c;
        chargeur_demarrer(c, VUE, false, false, false, 0);
        chargeur_tick(c, L80, false, 8 * S);
        chargeur_lecture(c, 8.10f, 8 * S);  // 90 % (courbe mesurée)
        bool coupe = true;
        tic_jusqua(c, L80, false, 9 * S, 4 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "80 % : batterie à 90 % au démarrage, chargeur coupé");
        chargeur_lecture(c, 8.0f, 5 * MIN);  // 62 % (4,000 V par élément)
        expect(c.presence == P::PRESENTE && std::fabs(c.niveau - 62.0f) < 0.1f, "chargeur coupé : niveau relu");
        expect(!chargeur_tick(c, L80, false, 5 * MIN + S).allumer, "62 % après 5 min d'arrêt : pas encore (10 min)");
        expect(chargeur_tick(c, L80, false, 11 * MIN).allumer, "62 % après 10 min d'arrêt : reprise");
        // La règle seule (sans les sondes périodiques du chargeur allumé).
        EtatChargeur r;
        r.sonde = false;
        r.presence = P::PRESENTE;
        r.allume = true;
        r.niveau = batterie_niveau_pct(8.04f);  // ≈ 77 % (courbe mesurée)
        expect(chargeur_voulu(r, L80, 15 * MIN), "77 % en charge : continue");
        r.niveau = batterie_niveau_pct(8.05f);  // 81 %
        expect(!chargeur_voulu(r, L80, 20 * MIN), "80 % atteint : arrêt");
        r.allume = false;
        r.change_ms = 20 * MIN;
        r.niveau = batterie_niveau_pct(8.03f);  // ≈ 73 %
        expect(!chargeur_voulu(r, L80, 40 * MIN), "73 % : reste à l'arrêt (reprise à 70 %)");
        r.niveau = NAN;
        expect(!chargeur_voulu(r, L80, 40 * MIN), "niveau inconnu : décision gardée");
        expect(chargeur_voulu(r, 0, 40 * MIN), "limite à 100 % : charge tout de suite");
        expect(chargeur_voulu(r, 9, 40 * MIN), "index inconnu : 100 %");
        r.presence = P::INCONNUE;
        expect(!chargeur_voulu(r, 0, 40 * MIN), "présence inconnue : jamais de charge");

        // Avec les sondes périodiques (discussion #278, 20/10/2026 : « la limite de 80 %
        // arrête la charge là où est le niveau ») : une sonde n'est pas un arrêt de la limite.
        // 75 % en charge (limite 100 %, puis 80 % choisie) : la charge continue après chaque
        // sonde et s'arrête à 80 %.
        EtatChargeur e;
        BatterieSimulee b{8.035f, 0.0005f, 0};  // ≈ 75 %, 80 % après ≈ 25 min de charge
        chargeur_demarrer(e, VUE, false, false, false, 0);
        simuler_charge(e, b, 0, 0, 2 * MIN);
        expect(e.allume && e.niveau > 74.0f && e.niveau < 77.0f, "75 %, limite 100 % : en charge");
        simuler_charge(e, b, L80, 2 * MIN + S, 10 * MIN + 30 * S);
        expect(e.sonde_fin_ms > 10 * MIN && e.allume, "80 % choisie à 75 % : la charge continue après la sonde");
        simuler_charge(e, b, L80, 10 * MIN + 31 * S, 30 * MIN);
        expect(!e.allume && e.niveau >= 80.0f, "puis la charge s'arrête à 80 %");
        expect(b.charge_s > 24 * 60, "jusque-là, coupée seulement 8 s par sonde (≈ 25 min de charge)");
        const int charge_80 = b.charge_s;
        simuler_charge(e, b, L80, 30 * MIN + S, 90 * MIN);
        expect(b.charge_s == charge_80, "80 % atteint : à l'arrêt (reprise à 70 %)");
        // Sous 70 % (59 %) : 10 min d'arrêt au démarrage, puis la charge tient entre deux
        // sondes (avant le 20/10/2026 : quelques secondes toutes les 10 min).
        EtatChargeur f;
        BatterieSimulee g{7.97f, 0.0002f, 0};  // ≈ 59 %, reste sous 70 %
        chargeur_demarrer(f, VUE, false, false, false, 0);
        simuler_charge(f, g, L80, 0, 10 * MIN - S);
        expect(g.charge_s == 0, "59 %, limite 80 % : 10 min d'arrêt au démarrage");
        simuler_charge(f, g, L80, 10 * MIN, 60 * MIN);
        expect(g.charge_s > 48 * 60, "59 % : en charge au moins 48 min sur 50 (8 s de coupure par sonde)");
        // Une coupure de sécurité, elle, reste un arrêt pour la limite (comme avant).
        EtatChargeur h;
        BatterieSimulee hb{8.035f, 0.0f, 0};
        chargeur_demarrer(h, VUE, false, false, false, 0);
        simuler_charge(h, hb, 0, 0, 2 * MIN);
        chargeur_lecture(h, 8.6f, 2 * MIN + 30 * S);  // tension trop haute : sonde de sécurité
        simuler_charge(h, hb, L80, 2 * MIN + 31 * S, 20 * MIN);
        expect(h.electrique_vu && !h.allume, "80 %, coupure de sécurité à 75 % : arrêt (reprise à 70 %)");
    }
    {
        // Batterie posée tablette éteinte, après un démarrage sans : vue par la sonde.
        const uint32_t t0 = 8 * S;
        EtatChargeur c;
        chargeur_demarrer(c, AUCUNE, false, false, false, t0);
        expect(batterie_memoire_suivante(c, AUCUNE) == AUCUNE, "rien de décidé : mémoire d'avant");
        chargeur_tick(c, 0, false, t0 + 8 * S);
        expect(chargeur_lecture(c, 7.4f, t0 + 8 * S) && c.presence == P::PRESENTE,
               "batterie posée tablette éteinte : vue par la sonde de démarrage");
        expect(chargeur_tick(c, 0, false, t0 + 9 * S).allumer, "puis chargée");
        expect(batterie_memoire_suivante(c, AUCUNE) == VUE, "mémoire : batterie vue");
        // Le moyen manuel : allumer « Tab5 Batterie montée » réveille tout de suite.
        EtatChargeur m;
        chargeur_demarrer(m, AUCUNE, false, false, false, t0);
        chargeur_tick(m, 0, false, t0 + 8 * S);
        chargeur_lecture(m, 0.4f, t0 + 8 * S);  // batterie neuve, protection coupée
        expect(m.presence == P::ABSENTE, "batterie plate : vue absente");
        expect(!chargeur_tick(m, 0, false, t0 + 2 * MIN).allumer, "interrupteur éteint : coupé");
        expect(chargeur_tick(m, 0, true, t0 + 2 * MIN + S).allumer && m.reveil,
               "« montée » allumé : réveil tout de suite, sans attendre l'heure");
        bool allume = true;
        tic_jusqua(m, 0, true, t0 + 2 * MIN + 2 * S, t0 + 2 * MIN + 30 * S, &allume, nullptr, nullptr);
        expect(allume, "réveil manuel : allumé 30 s");
        expect(!chargeur_tick(m, 0, true, t0 + 2 * MIN + 31 * S).allumer && m.sonde, "puis une sonde");
        // Interrupteur déjà allumé au démarrage : pas un réveil immédiat, celui de l'heure.
        EtatChargeur d;
        chargeur_demarrer(d, AUCUNE, true, false, false, t0);
        chargeur_tick(d, 0, true, t0 + 8 * S);
        chargeur_lecture(d, 1.9f, t0 + 8 * S);
        bool coupe = true;
        tic_jusqua(d, 0, true, t0 + 9 * S, t0 + 60 * MIN - S, nullptr, &coupe, nullptr);
        expect(coupe, "« montée » restauré allumé : pas de réveil avant l'heure");
        expect(chargeur_tick(d, 0, true, t0 + 60 * MIN).allumer && d.reveil, "réveil au bout d'une heure");
        expect(AUCUNE == 1 && VUE == 2 && INCONNUE == 0, "valeurs gardées en NVS : 0 inconnue, 1 aucune, 2 vue");
    }
    {
        // millis() reboucle après 49 jours : les durées se comptent quand même.
        EtatChargeur c;
        c.sonde = false;
        c.allume = true;
        c.presence = P::PRESENTE;
        const uint32_t base = 0xFFFFFFFFu - 3 * S;
        c.sonde_fin_ms = base - 10 * MIN;
        expect(!chargeur_tick(c, 0, false, base).allumer && c.sonde, "rebouclage : sonde à l'heure");
        expect(chargeur_tick(c, 0, false, base + 8 * S).lire, "rebouclage : lecture 8 s après");
        expect(!chargeur_lecture(c, 7.4f, base + 8 * S) && !c.sonde, "rebouclage : sonde terminée");
    }
    expect(kBatterieSeuilV == 5.5f && kBatterieBasseV == 6.0f && kChargeurReposMs == 8u * S,
           "seuils : 5,5 V chargeur coupé (évite faux positif tension résiduelle), 6,0 V chargeur allumé, 8 s de repos");

    // Une batterie chargée normalement, prête pour les verrous (lue à 7,6 V, ≈ 18 %).
    const auto batterie_en_charge = [](EtatChargeur& c, uint32_t t) {
        chargeur_demarrer(c, VUE, false, false, false, t);
        chargeur_tick(c, 0, false, t + 8 * S);
        chargeur_lecture(c, 7.6f, t + 8 * S);
        chargeur_tick(c, 0, false, t + 9 * S);
    };

    // Sécurité thermique anti-surchauffe (11/10/2026, ADR-0061 ; NVS et NAN le 16/10/2026)
    {
        EtatChargeur c;
        batterie_en_charge(c, 0);
        expect(c.allume, "charge normale autorisée");

        // Montée à 55 °C : verrouillage thermique immédiat
        expect(chargeur_surveillance_thermique(c, 55.5f, 10 * S), "déclenchement verrouillage thermique à 55,5 °C");
        expect(c.verrou_thermique && chargeur_securite_posee(c), "verrou thermique actif (« Tab5 Sécurité chargeur »)");
        const SignalSecurite s = chargeur_signal_prendre(c);
        expect(s.cause == CauseSecurite::THERMIQUE && std::fabs(s.mesure - 55.5f) < 0.01f && !s.verrouille,
               "signalé à HA : thermique, 55,5 °C");
        expect(chargeur_signal_prendre(c).cause == CauseSecurite::AUCUNE, "signalé une seule fois");
        expect(!chargeur_tick(c, 0, false, 11 * S).allumer, "chargeur immédiatement coupé et verrouillé");
        expect(!chargeur_voulu(c, 0, 11 * S), "chargeur refusé tant que verrouillé");

        // 10 min après à 50 °C : toujours verrouillé (minimum 15 min ET sous 44 °C)
        expect(!chargeur_surveillance_thermique(c, 50.0f, 10 * MIN), "pas de réarmement prématuré");
        expect(!chargeur_tick(c, 0, false, 10 * MIN).allumer, "toujours coupé à 10 min");

        // 16 min après mais température à 46 °C : toujours verrouillé (doit être ≤ 44 °C)
        chargeur_surveillance_thermique(c, 46.0f, 16 * MIN);
        expect(!chargeur_tick(c, 0, false, 16 * MIN).allumer, "toujours coupé si CPU > 44 °C");

        // Température illisible : le verrou ne se lève pas (16/10/2026).
        chargeur_surveillance_thermique(c, NAN, 17 * MIN);
        bool coupe = true;
        tic_jusqua(c, 0, false, 17 * MIN, 60 * MIN, nullptr, &coupe, nullptr);
        expect(coupe && c.verrou_thermique, "température NAN : verrou gardé, chargeur coupé");

        // Température redescendue à 40 °C : réarmement
        chargeur_surveillance_thermique(c, 40.0f, 60 * MIN + 10 * S);
        expect(chargeur_tick(c, 0, false, 60 * MIN + 10 * S).allumer, "réarmement après refroidissement sous 44 °C");
        expect(!c.verrou_thermique && !chargeur_securite_posee(c), "verrou thermique levé");
    }
    {
        // Verrou thermique gardé en NVS : le démarrage suivant le retrouve posé, chargeur
        // coupé au moins 15 min puis jusqu'à une température lue saine.
        EtatChargeur c;
        chargeur_demarrer(c, VUE, false, false, true, 0);
        expect(c.verrou_thermique && chargeur_securite_posee(c), "verrou thermique restauré au démarrage");
        bool coupe = true;
        for (uint32_t t = 0; t < 15 * MIN; t += 10 * S) {
            chargeur_surveillance_thermique(c, 40.0f, t);
            if (t == 10 * S) chargeur_lecture(c, 7.6f, t);
            if (chargeur_tick(c, 0, false, t).allumer) coupe = false;
        }
        expect(coupe && c.presence == P::PRESENTE, "verrou restauré : batterie vue mais coupé 15 min");
        expect(chargeur_signal_prendre(c).cause == CauseSecurite::AUCUNE, "verrou restauré : pas de nouvel événement");
        chargeur_surveillance_thermique(c, 40.0f, 15 * MIN);
        expect(chargeur_tick(c, 0, false, 15 * MIN).allumer, "15 min et 40 °C lus : chargeur rendu");
        // Sans aucune température lue : jamais levé.
        EtatChargeur d;
        chargeur_demarrer(d, VUE, false, false, true, 0);
        chargeur_lecture(d, 7.6f, 10 * S);
        coupe = true;
        tic_jusqua(d, 0, false, 0, 3 * 60 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "verrou restauré, aucune température lue : coupé 3 h");
    }

    // Verrou électrique : la signature d'une charge dans le vide (16/10/2026).
    {
        // Tension au-dessus d'une 2S pleine, chargeur allumé : coupé, sonde immédiate.
        EtatChargeur c;
        batterie_en_charge(c, 0);
        expect(!chargeur_lecture(c, 8.45f, 1 * MIN) && c.allume, "8,45 V : pas encore au-dessus du seuil");
        chargeur_lecture(c, 8.47f, 2 * MIN);
        expect(!c.allume && c.sonde, "8,47 V chargeur allumé : coupé, sonde immédiate");
        expect(!chargeur_tick(c, 0, false, 2 * MIN + S).allumer, "pendant la sonde : coupé");
        expect(chargeur_signal_prendre(c).cause == CauseSecurite::AUCUNE, "rien de signalé avant la fin de la sonde");
        chargeur_tick(c, 0, false, 2 * MIN + 8 * S);
        chargeur_lecture(c, 7.9f, 2 * MIN + 8 * S);
        SignalSecurite s = chargeur_signal_prendre(c);
        expect(s.cause == CauseSecurite::TENSION && std::fabs(s.mesure - 8.47f) < 0.001f && !s.verrouille,
               "signalé : tension, 8,47 V, pas encore verrouillé");
        expect(chargeur_tick(c, 0, false, 2 * MIN + 9 * S).allumer && !chargeur_securite_posee(c),
               "un déclenchement : la charge reprend");
        // Deuxième dans l'heure : verrouillé jusqu'au redémarrage.
        chargeur_lecture(c, 8.50f, 40 * MIN);
        chargeur_tick(c, 0, false, 40 * MIN + 8 * S);
        chargeur_lecture(c, 7.9f, 40 * MIN + 8 * S);
        s = chargeur_signal_prendre(c);
        expect(s.cause == CauseSecurite::TENSION && s.verrouille, "deuxième dans l'heure : signalé « verrouillé »");
        expect(c.verrou_electrique && chargeur_securite_posee(c), "chargeur verrouillé (« Tab5 Sécurité chargeur »)");
        bool coupe = true;
        tic_jusqua(c, 0, true, 40 * MIN + 9 * S, 6 * 60 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "verrouillé : coupé 5 h, ni charge ni réveil");
        // Deux déclenchements à plus d'une heure d'écart : pas de verrou.
        EtatChargeur d;
        batterie_en_charge(d, 0);
        chargeur_lecture(d, 8.5f, 1 * MIN);
        chargeur_tick(d, 0, false, 1 * MIN + 8 * S);
        chargeur_lecture(d, 7.9f, 1 * MIN + 8 * S);
        chargeur_tick(d, 0, false, 1 * MIN + 9 * S);
        chargeur_lecture(d, 8.5f, 70 * MIN);
        chargeur_tick(d, 0, false, 70 * MIN + 8 * S);
        chargeur_lecture(d, 7.9f, 70 * MIN + 8 * S);
        expect(!d.verrou_electrique && chargeur_tick(d, 0, false, 70 * MIN + 9 * S).allumer,
               "deux déclenchements à 69 min d'écart : pas de verrou");
    }
    {
        // Aucun courant de charge, chargeur allumé (une fausse présence, la panne du 11/10) :
        // coupé au bout de 30 s, et la sonde tranche.
        EtatChargeur c;
        chargeur_demarrer(c, VUE, false, false, false, 0);
        chargeur_tick(c, 0, false, 8 * S);
        chargeur_lecture(c, 5.6f, 8 * S);  // fausse présence (au-dessus du seuil)
        expect(chargeur_tick(c, 0, false, 9 * S).allumer, "présence lue : chargeur allumé");
        chargeur_lecture_courant(c, -0.002f, 10 * S);
        expect(c.courant_faible && c.allume, "premier courant nul : on attend 30 s");
        expect(!chargeur_tick(c, 0, false, 39 * S).lire, "29 s : pas encore de relecture");
        expect(chargeur_tick(c, 0, false, 40 * S).lire, "30 s : relecture du courant sans attendre la minute");
        expect(!chargeur_tick(c, 0, false, 41 * S).lire, "une seule relecture");
        chargeur_lecture_courant(c, 0.001f, 41 * S);
        expect(!c.allume && c.sonde, "toujours nul : coupé, sonde immédiate");
        chargeur_tick(c, 0, false, 49 * S);
        chargeur_lecture(c, 5.6f, 49 * S);
        const SignalSecurite s = chargeur_signal_prendre(c);
        expect(s.cause == CauseSecurite::COURANT && !s.verrouille, "signalé : courant, pas encore verrouillé");
        expect(chargeur_tick(c, 0, false, 50 * S).allumer, "rallumé une fois");
        chargeur_lecture_courant(c, 0.0f, 51 * S);
        chargeur_lecture_courant(c, 0.0f, 81 * S);
        chargeur_tick(c, 0, false, 89 * S);
        chargeur_lecture(c, 5.6f, 89 * S);
        expect(c.verrou_electrique && chargeur_signal_prendre(c).verrouille,
               "deuxième courant nul dans l'heure : verrouillé jusqu'au redémarrage");
        bool coupe = true;
        tic_jusqua(c, 0, false, 90 * S, 3 * 60 * MIN, nullptr, &coupe, nullptr);
        expect(coupe, "chargeur verrouillé 3 h");
        // Vraie batterie qui charge (courant négatif) ou qui alimente la tablette : rien.
        EtatChargeur b;
        batterie_en_charge(b, 0);
        for (uint32_t t = 10 * S; t < 30 * MIN; t += MIN) chargeur_lecture_courant(b, -0.45f, t);
        chargeur_lecture_courant(b, 0.17f, 30 * MIN);
        expect(b.allume && !b.sonde && !b.courant_faible, "batterie qui charge ou alimente : aucun déclenchement");
        // Pendant le réveil (30 s, sonde ensuite de toute façon) : ignoré.
        EtatChargeur r;
        chargeur_demarrer(r, VUE, false, false, false, 0);
        chargeur_tick(r, 0, false, 8 * S);
        chargeur_lecture(r, 0.4f, 8 * S);
        chargeur_tick(r, 0, false, 9 * S);
        chargeur_lecture_courant(r, 0.0f, 10 * S);
        chargeur_lecture_courant(r, 0.0f, 38 * S);
        expect(r.reveil && !r.courant_faible, "réveil : courant nul ignoré");
        expect(chargeur_tick(r, 0, false, 39 * S).allumer == false && r.securite_sonde == CauseSecurite::AUCUNE,
               "fin du réveil : sonde ordinaire, pas de déclenchement");
    }
    {
        // Batterie pleine : la charge s'arrête, le courant est nul. La sonde lit une batterie
        // pleine (≥ 95 %) : ni événement ni compte, le détecteur se tait jusqu'à 90 %.
        EtatChargeur c;
        batterie_en_charge(c, 0);
        chargeur_lecture_courant(c, -0.004f, 1 * MIN);
        chargeur_lecture_courant(c, -0.003f, 2 * MIN);
        expect(c.sonde && !c.allume, "fin de charge : courant nul, sonde");
        chargeur_tick(c, 0, false, 2 * MIN + 8 * S);
        chargeur_lecture(c, 8.30f, 2 * MIN + 8 * S);
        expect(c.charge_terminee && chargeur_signal_prendre(c).cause == CauseSecurite::AUCUNE && !c.electrique_vu,
               "batterie pleine : charge terminée, rien de signalé, rien de compté");
        expect(chargeur_tick(c, 0, false, 2 * MIN + 9 * S).allumer, "batterie pleine : chargeur laissé allumé, comme avant");
        for (uint32_t t = 3 * MIN; t < 12 * MIN; t += MIN) chargeur_lecture_courant(c, 0.0f, t);
        expect(c.allume && !c.sonde, "charge terminée : le courant nul ne déclenche plus");
        // Sonde périodique : la batterie est redescendue à 62 % : détecteur réarmé.
        tic_jusqua(c, 0, false, 2 * MIN + 10 * S, 12 * MIN + 16 * S, nullptr, nullptr, nullptr);
        chargeur_lecture(c, 8.0f, 12 * MIN + 16 * S);
        expect(!c.charge_terminee, "niveau sous 90 % : détecteur de courant réarmé");
        // Le verrou de tension, lui, reste armé batterie pleine.
        chargeur_tick(c, 0, false, 12 * MIN + 17 * S);
        chargeur_lecture(c, 8.6f, 13 * MIN);
        expect(c.sonde && !c.allume, "tension trop haute : déclenché même batterie pleine");
    }

    // Mode de charge (09/10/2026, ADR-0045) : la charge rapide seulement chargeur allumé.
    {
        constexpr uint8_t CLASSIQUE = static_cast<uint8_t>(ModeCharge::CLASSIQUE);
        constexpr uint8_t RAPIDE = static_cast<uint8_t>(ModeCharge::RAPIDE);
        expect(!charge_rapide_voulue(CLASSIQUE, true), "mode de charge « Classique » : charge rapide arrêtée");
        expect(charge_rapide_voulue(RAPIDE, true), "mode de charge « Rapide », chargeur allumé : charge rapide");
        expect(!charge_rapide_voulue(RAPIDE, false), "« Rapide », chargeur coupé (sans batterie, sonde, 80 %) : arrêtée");
        expect(!charge_rapide_voulue(5, true), "mode de charge : index inconnu = « Classique »");
        // Avec le chargeur réel : coupé pendant la sonde du démarrage, la charge rapide
        // avec lui ; allumée seulement avec la batterie lue.
        EtatChargeur c;
        chargeur_demarrer(c, VUE, false, false, false, 0);
        const ActionChargeur sonde = chargeur_tick(c, 0, false, 0);
        expect(!sonde.allumer && !charge_rapide_voulue(RAPIDE, sonde.allumer), "sonde du démarrage : rapide coupée");
        chargeur_tick(c, 0, false, 8 * S);
        chargeur_lecture(c, 7.4f, 8 * S);
        const ActionChargeur charge = chargeur_tick(c, 0, false, 9 * S);
        expect(charge.allumer && charge_rapide_voulue(RAPIDE, charge.allumer), "batterie lue : rapide si choisie");
    }

    // Niveau (courbe mesurée, 15/10/2026 : cas détaillés dans tools/test_tab5_socle.cpp), consommation.
    expect(batterie_niveau_pct(6.6f) == 0.0f && batterie_niveau_pct(8.36f) == 100.0f, "niveau : 6,6 V = 0 %, 8,36 V = 100 %");
    expect(std::isnan(batterie_niveau_pct(NAN)), "niveau : tension inconnue");
    expect(std::fabs(batterie_puissance_w(7.4f, 0.4f, true) - 2.96f) < 0.001f, "consommation : 7,4 V × 0,4 A = 2,96 W");
    expect(std::isnan(batterie_puissance_w(7.4f, 0.4f, false)), "consommation : inconnue sur secteur");
    expect(std::isnan(batterie_puissance_w(7.4f, 0.01f, true)), "consommation : sous 20 mA, rien");
    expect(std::isnan(batterie_puissance_w(7.4f, -0.3f, true)), "consommation : batterie qui charge, rien");
    expect(std::isnan(batterie_puissance_w(NAN, 0.4f, true)), "consommation : tension inconnue");

    // Alerte de batterie faible : une fois par seuil, réarmée sur secteur ou à 30 %.
    EtatAlerteBatterie al;
    expect(batterie_alerte_lue(al, 25.0f, true) == 0, "alerte : 25 %, rien");
    expect(batterie_alerte_lue(al, 19.0f, true) == 20, "alerte : sous 20 %");
    expect(batterie_alerte_lue(al, 18.0f, true) == 0, "alerte : une seule fois");
    expect(batterie_alerte_lue(al, NAN, true) == 0, "alerte : niveau inconnu, rien");
    expect(batterie_alerte_lue(al, 10.0f, true) == 10, "alerte : 10 %, presque vide");
    expect(batterie_alerte_lue(al, 5.0f, true) == 0, "alerte : 10 % une seule fois");
    expect(batterie_alerte_lue(al, 22.0f, true) == 0, "alerte : remontée à 22 %, pas réarmée");
    expect(batterie_alerte_lue(al, 19.0f, true) == 0, "alerte : sous 20 % de nouveau, déjà envoyée");
    expect(batterie_alerte_lue(al, 19.0f, false) == 0, "alerte : sur secteur, rien et réarmée");
    expect(batterie_alerte_lue(al, 19.0f, true) == 20, "alerte : débranchée à 19 %, de nouveau");
    expect(batterie_alerte_lue(al, 31.0f, true) == 0 && batterie_alerte_lue(al, 20.0f, true) == 20,
           "alerte : réarmée à 30 %");
    EtatAlerteBatterie al2;
    expect(batterie_alerte_lue(al2, 8.0f, true) == 10 && batterie_alerte_lue(al2, 7.0f, true) == 0,
           "alerte : 8 % d'emblée, seulement « presque vide »");
}

// Console système, lignes « Batterie » et « Charge CPU » (discussion #278, 06/10/2026).
// La règle qui compte : jamais de pourcentage sans batterie détectée (le 8,39 V du
// chargeur ferait 100 %), quel que soit le niveau reçu. Sur batterie, la consommation
// remplace la tension (08/10/2026).
static void test_console_batterie_et_cpu() {
    using P = PresenceBatterie;
    char b[48];
    batterie_texte_console(b, sizeof(b), false, P::PRESENTE, 78.0f, 7.62f, NAN);
    expect_str(b, "Non mont\xC3\xA9" "e", "interrupteur éteint : « Non montée », même batterie détectée");
    batterie_texte_console(b, sizeof(b), true, P::ABSENTE, NAN, 1.9f, NAN);
    expect_str(b, "Sur USB", "sans batterie (1,9 V chargeur coupé) : « Sur USB »");
    batterie_texte_console(b, sizeof(b), true, P::ABSENTE, 100.0f, 8.39f, NAN);
    expect_str(b, "Sur USB", "sans batterie, niveau 100 % reçu quand même : pas de pourcentage");
    batterie_texte_console(b, sizeof(b), true, P::ABSENTE, 0.0f, 4.2f, 3.0f);
    expect_str(b, "Sur USB", "sans batterie, niveau et puissance reçus quand même : rien");
    batterie_texte_console(b, sizeof(b), true, P::INCONNUE, 50.0f, 7.4f, 2.5f);
    expect_str(b, "--", "avant la première décision : « -- », ni niveau ni tension");
    batterie_texte_console(b, sizeof(b), true, P::PRESENTE, 78.4f, 7.623f, NAN);
    expect_str(b, "78% \xC2\xB7 7.62 V", "batterie sur secteur : niveau puis tension");
    batterie_texte_console(b, sizeof(b), true, P::PRESENTE, 78.4f, 7.623f, 3.14f);
    expect_str(b, "78% \xC2\xB7 3.1 W", "sur batterie : niveau puis consommation");
    batterie_texte_console(b, sizeof(b), true, P::PRESENTE, NAN, 7.4f, 2.96f);
    expect_str(b, "-- \xC2\xB7 3.0 W", "sur batterie, niveau pas encore publié : la consommation seule");
    batterie_texte_console(b, sizeof(b), true, P::PRESENTE, NAN, 7.2f, NAN);
    expect_str(b, "-- \xC2\xB7 7.20 V", "batterie, niveau pas encore publié : la tension seule");
    batterie_texte_console(b, sizeof(b), true, P::PRESENTE, 100.0f, NAN, NAN);
    expect_str(b, "100%", "batterie, tension inconnue : le niveau seul");
    batterie_texte_console(b, 4, true, P::PRESENTE, 78.0f, 7.62f, NAN);
    expect(std::strlen(b) == 3, "tampon court : texte coupé, terminé");
    i18n_set_language(1);
    batterie_texte_console(b, sizeof(b), false, P::INCONNUE, NAN, NAN, NAN);
    expect_str(b, "Not fitted", "« Non montée » traduit en anglais");
    batterie_texte_console(b, sizeof(b), true, P::ABSENTE, NAN, NAN, NAN);
    expect_str(b, "On USB", "« Sur USB » traduit en anglais");
    i18n_set_language(0);

    // Charge d'un cœur : part de la fenêtre passée hors de la tâche inactive.
    expect(cpu_charge_pct(1000, 1000 + 2000000, 2000000) == 0, "cœur au repos toute la fenêtre : 0 %");
    expect(cpu_charge_pct(1000, 1000, 2000000) == 100, "tâche inactive jamais servie : 100 %");
    expect(cpu_charge_pct(0, 1500000, 2000000) == 25, "1,5 s de repos sur 2 s : 25 %");
    expect(cpu_charge_pct(0, 1990000, 2000000) == 1, "0,5 % arrondi à 1 %");
    expect(cpu_charge_pct(0, 2100000, 2000000) == 0, "repos compté un peu au-delà de la fenêtre : 0 %, pas négatif");
    expect(cpu_charge_pct(0xFFFFFF00u, 0x00000100u, 1000) == 49, "compteur 32 bits rebouclé : la différence compte");
    expect(cpu_charge_pct(0, 0, 0) == -1, "durée nulle : pas de mesure");
}

// Réglages en quatre pages (08/10/2026) : le geste boucle aux deux bouts ; page Batterie,
// jamais de valeur ni d'état « batterie » sans batterie détectée.
static void test_reglages_pages_et_batterie() {
    expect(reglages_page_voisine(0, 4, true) == 1, "Écran, geste vers la gauche : Apparence");
    expect(reglages_page_voisine(2, 4, true) == 3, "Batterie, vers la gauche : Système");
    expect(reglages_page_voisine(3, 4, true) == 0, "Système, vers la gauche : retour à Écran (boucle)");
    expect(reglages_page_voisine(0, 4, false) == 3, "Écran, vers la droite : Système (boucle)");
    expect(reglages_page_voisine(3, 4, false) == 2, "Système, vers la droite : Batterie");
    expect(reglages_page_voisine(7, 4, true) == 0 && reglages_page_voisine(-1, 4, false) == 0,
           "page hors bornes : la première");
    expect(reglages_page_voisine(0, 0, true) == 0, "aucune page : 0");
    expect(reglages_page_voisine(4, 5, true) == 0 && reglages_page_voisine(0, 5, false) == 4,
           "Réveil (5 pages) : Annonces → Heure et Heure → Annonces, en boucle");
    // Rouleau des pièces du mode HA (18/10/2026, tuiles_swipe_ha) : cinq gestes dans le même
    // sens passent par les cinq pièces, dans l'ordre, et reviennent à la première.
    int gauche = 0, droite = 0;
    char vues_g[6] = {}, vues_d[6] = {};
    for (int i = 0; i < 5; i++) {
        gauche = reglages_page_voisine(gauche, 5, true);
        droite = reglages_page_voisine(droite, 5, false);
        vues_g[i] = static_cast<char>('1' + gauche);
        vues_d[i] = static_cast<char>('1' + droite);
    }
    expect(std::strcmp(vues_g, "23451") == 0, "pièces, vers la gauche : 2, 3, 4, 5 puis la 1");
    expect(std::strcmp(vues_d, "54321") == 0, "pièces, vers la droite : 5, 4, 3, 2 puis la 1");

    using P = PresenceBatterie;
    expect_str(batterie_etat_texte(P::INCONNUE, true, true), "Mesure en cours", "avant la première décision");
    expect_str(batterie_etat_texte(P::ABSENTE, true, false), "Pas de batterie d\xC3\xA9tect\xC3\xA9" "e",
               "sans batterie, CHG_STAT dit « en charge » : ignoré");
    expect_str(batterie_etat_texte(P::PRESENTE, true, true), "Sur batterie", "courant de décharge : sur batterie");
    expect_str(batterie_etat_texte(P::PRESENTE, true, false), "En charge", "batterie et CHG_STAT : en charge");
    expect_str(batterie_etat_texte(P::PRESENTE, false, false), "Sur USB", "batterie pleine ou en pause : sur USB");

    char b[16];
    batterie_valeur_texte(b, sizeof(b), P::PRESENTE, 78.4f, MesureBatterie::NIVEAU);
    expect_str(b, "78 %", "niveau arrondi, espace avant %");
    batterie_valeur_texte(b, sizeof(b), P::PRESENTE, 7.623f, MesureBatterie::TENSION);
    expect_str(b, "7.62 V", "tension, comme la console");
    batterie_valeur_texte(b, sizeof(b), P::PRESENTE, 3.14f, MesureBatterie::CONSOMMATION);
    expect_str(b, "3.1 W", "consommation, comme la console");
    batterie_valeur_texte(b, sizeof(b), P::ABSENTE, 8.39f, MesureBatterie::TENSION);
    expect_str(b, "--", "sans batterie : la tension du chargeur n'est pas montrée");
    batterie_valeur_texte(b, sizeof(b), P::INCONNUE, 100.0f, MesureBatterie::NIVEAU);
    expect_str(b, "--", "avant la première décision : pas de niveau");
    batterie_valeur_texte(b, sizeof(b), P::PRESENTE, NAN, MesureBatterie::CONSOMMATION);
    expect_str(b, "--", "consommation inconnue (sur secteur) : « -- »");
    i18n_set_language(1);
    expect_str(batterie_etat_texte(P::ABSENTE, false, false), "No battery detected", "traduit en anglais");
    i18n_set_language(0);
}

// Mode économie d'énergie (06/10/2026) : sur batterie d'après le courant de l'INA226
// (+ = décharge), batterie basse à 35 % (retour à 60 % depuis le 14/10/2026), et la
// décision appliquée.
static void test_economie() {
    {
        EtatEconomie e;
        expect(!economie_courant_lu(e, 0.30f, false, false) && !e.sur_batterie,
               "éco : pas de batterie détectée, jamais sur batterie");
        expect(!economie_courant_lu(e, 0.30f, true, true) && !e.sur_batterie,
               "éco : en charge, jamais sur batterie (même avec du courant)");
        expect(economie_courant_lu(e, 0.30f, true, false) && e.sur_batterie, "éco : 300 mA de décharge → sur batterie");
        expect(!economie_courant_lu(e, 0.035f, true, false) && e.sur_batterie, "éco : 35 mA, entre les seuils, reste");
        expect(!economie_courant_lu(e, NAN, true, false) && e.sur_batterie, "éco : lecture ratée, rien ne change");
        expect(economie_courant_lu(e, 0.010f, true, false) && !e.sur_batterie, "éco : 10 mA → secteur");
        expect(!economie_courant_lu(e, 0.035f, true, false) && !e.sur_batterie, "éco : 35 mA depuis le secteur, reste");
        expect(!economie_courant_lu(e, -0.80f, true, false) && !e.sur_batterie, "éco : courant de charge (−), secteur");
        expect(economie_courant_lu(e, 0.050f, true, false) && e.sur_batterie, "éco : 50 mA pile, sur batterie");
        expect(economie_en_charge(e, true) && !e.sur_batterie, "éco : la charge reprend, secteur tout de suite");
        expect(!economie_en_charge(e, true), "éco : déjà sur secteur, rien ne change");
    }
    {
        EtatEconomie e;
        expect(!economie_niveau_lu(e, 20.0f) && !e.batterie_basse, "éco : 20 % sur secteur, pas basse");
        expect(economie_courant_lu(e, 0.30f, true, false) && e.batterie_basse,
               "éco : débranchée à 20 %, basse dès qu'elle se sait sur batterie");
        economie_en_charge(e, true);
        expect(!e.batterie_basse, "éco : rebranchée, plus basse");
        economie_courant_lu(e, 0.30f, true, false);
        expect(!economie_niveau_lu(e, 30.0f) && e.batterie_basse, "éco : 30 %, basse");
        expect(!economie_niveau_lu(e, 38.0f) && e.batterie_basse, "éco : 38 %, reste basse (retour à 60 %)");
        expect(!economie_niveau_lu(e, NAN) && e.batterie_basse, "éco : niveau inconnu, décision gardée");
        expect(!economie_niveau_lu(e, 40.0f) && e.batterie_basse, "éco : 40 % (l'ancien retour), reste basse");
        expect(!economie_niveau_lu(e, 59.0f) && e.batterie_basse, "éco : 59 %, reste basse");
        expect(economie_niveau_lu(e, 60.0f) && !e.batterie_basse, "éco : 60 % pile, plus basse");
        expect(!economie_niveau_lu(e, 36.0f) && !e.batterie_basse, "éco : 36 % en descendant, pas encore basse");
        expect(economie_niveau_lu(e, 35.0f) && e.batterie_basse, "éco : 35 % pile, basse");
    }
    {
        // L'écart en TENSION entre basse et retour, sur la courbe (mesurée le 15/10/2026) : au
        // moins les 111,5 mV de l'ancienne droite (2,23 V × 5 %). Première tension (au mV)
        // qui donne chaque seuil.
        auto tension_mv = [](float pct) {
            for (int mv = 6000; mv <= 8600; mv++)
                if (batterie_niveau_pct(mv / 1000.0f) >= pct) return mv;
            return -1;
        };
        const int bas = tension_mv(kEcoNiveauBas);
        const int retour = tension_mv(kEcoNiveauRetour);
        expect(std::abs(bas - 7723) <= 1 && std::abs(retour - 7980) <= 1, "éco : basse à 7,723 V, retour à 7,980 V lus");
        expect(retour - bas >= 112, "éco : au moins 0,11 V entre basse et retour (14 mV avec un retour à 40 %)");
        expect(tension_mv(40.0f) - bas < 112, "éco : un retour à 40 % serait trop près (contre-épreuve)");
    }
    {
        EntreesEconomie in;
        in.ecran_allume = true;
        in.veille_permise = true;
        in.inactif_ms = 0;
        in.choix = static_cast<uint8_t>(ChoixEconomie::JAMAIS);
        in.sur_batterie = true;
        in.batterie_basse = true;
        DecisionEconomie d = economie_decider(in);
        expect(!d.active && d.plafond == 1.0f && d.periode_ms == kEcoPeriodeNormaleMs &&
                   d.animations == ChoixAnimations::COMPLETES,
               "éco « Jamais » : rien ne change, même sur batterie basse");
        in.choix = static_cast<uint8_t>(ChoixEconomie::SUR_BATTERIE);
        in.sur_batterie = false;
        in.batterie_basse = false;
        d = economie_decider(in);
        expect(!d.active && d.plafond == 1.0f, "éco « Sur batterie » sur secteur : inactif");
        in.sur_batterie = true;
        d = economie_decider(in);
        expect(d.active && d.plafond == kEcoPlafond && d.periode_ms == kEcoPeriodeMs &&
                   d.animations == ChoixAnimations::AUCUNE,
               "éco « Sur batterie » sur batterie : plafond 50 %, 30 images/s, sans animation");
        in.batterie_basse = true;
        d = economie_decider(in);
        expect(d.plafond == kEcoPlancher && !d.assombri, "éco : batterie basse, au plus bas");
        in.batterie_basse = false;
        in.choix = static_cast<uint8_t>(ChoixEconomie::TOUJOURS);
        in.sur_batterie = false;
        in.inactif_ms = kEcoAssombrirMs - 1;
        d = economie_decider(in);
        expect(d.active && !d.assombri && d.plafond == kEcoPlafond, "éco « Toujours » : 29,999 s sans toucher, pas encore");
        in.inactif_ms = kEcoAssombrirMs;
        d = economie_decider(in);
        expect(d.assombri && d.plafond == kEcoPlancher, "éco : 30 s sans toucher, au plus bas");
        in.veille_permise = false;
        d = economie_decider(in);
        expect(!d.assombri && d.plafond == kEcoPlafond, "éco : réveil, voix ou jeu, jamais assombri");
        in.veille_permise = true;
        in.ecran_allume = false;
        d = economie_decider(in);
        expect(!d.assombri, "éco : écran éteint, pas « assombri »");
        in.ecran_allume = true;
        in.jeu_ouvert = true;
        d = economie_decider(in);
        expect(d.periode_ms == kEcoPeriodeNormaleMs && d.animations == ChoixAnimations::AUCUNE,
               "éco : un jeu garde ses 60 images/s");
        in.choix = 7;
        d = economie_decider(in);
        expect(!d.active, "éco : index inconnu = Jamais");
    }
    expect(kEcoPlancher == 0.10f && kEcoPlafond == 0.50f && kEcoNiveauBas == 35.0f && kEcoAssombrirMs == 30000u,
           "éco : plancher 10 % (minimum du curseur), plafond 50 %, basse à 35 %, 30 s");

    // Animations (09/10/2026, ADR-0045) : un seul point de décision, le mode économie
    // actif impose « Aucune ».
    {
        using A = ChoixAnimations;
        constexpr uint8_t COMPLETES = 0, ESSENTIELLES = 1, AUCUNE = 2;
        expect(animations_effectives(COMPLETES, false) == A::COMPLETES, "animations : « Complètes » choisi");
        expect(animations_effectives(ESSENTIELLES, false) == A::ESSENTIELLES, "animations : « Essentielles » choisi");
        expect(animations_effectives(AUCUNE, false) == A::AUCUNE, "animations : « Aucune » choisi");
        expect(animations_effectives(9, false) == A::COMPLETES, "animations : index inconnu = « Complètes »");
        expect(animations_effectives(COMPLETES, true) == A::AUCUNE && animations_effectives(ESSENTIELLES, true) == A::AUCUNE,
               "animations : mode économie actif, « Aucune » quel que soit le choix");
        EntreesEconomie in;
        in.animations = ESSENTIELLES;
        in.choix = static_cast<uint8_t>(ChoixEconomie::SUR_BATTERIE);
        in.sur_batterie = false;
        expect(economie_decider(in).animations == A::ESSENTIELLES, "animations : éco inactive, le choix passe");
        in.sur_batterie = true;
        expect(economie_decider(in).animations == A::AUCUNE, "animations : éco active (sur batterie), « Aucune »");
        in.choix = static_cast<uint8_t>(ChoixEconomie::JAMAIS);
        expect(economie_decider(in).animations == A::ESSENTIELLES, "animations : éco « Jamais », le choix passe");
    }

    // Wi-Fi éco (09/10/2026, ADR-0045) : mêmes options que le mode économie, jamais
    // pendant un flux (voix, son, OTA).
    {
        constexpr uint8_t JAMAIS = 0, SUR_BATTERIE = 1, TOUJOURS = 2;
        expect(!wifi_eco_voulu(JAMAIS, true, false), "Wi-Fi éco « Jamais » : jamais, même sur batterie");
        expect(!wifi_eco_voulu(SUR_BATTERIE, false, false), "Wi-Fi éco « Sur batterie » sur secteur : non");
        expect(wifi_eco_voulu(SUR_BATTERIE, true, false), "Wi-Fi éco « Sur batterie » sur batterie : oui");
        expect(wifi_eco_voulu(TOUJOURS, false, false), "Wi-Fi éco « Toujours » : oui, sur secteur aussi");
        expect(!wifi_eco_voulu(TOUJOURS, true, true), "Wi-Fi éco : jamais pendant la voix, un son ou une OTA");
        expect(!wifi_eco_voulu(7, true, false), "Wi-Fi éco : index inconnu = « Jamais »");
    }
}

// Antenne Wi-Fi (27/12/2026) : le choix « External » gardé d'un démarrage à l'autre ne doit
// pas isoler une tablette sans antenne externe ; « Internal » n'essaie jamais l'autre.
static void test_antenne() {
    constexpr uint8_t INTERNE = 0, EXTERNE = 1;
    constexpr uint32_t E = kAntenneEssaiMs;
    {
        EtatAntenne a;
        bool toujours_interne = true;
        for (uint32_t t = 0; t < 10 * E; t += 1000) toujours_interne &= !antenne_externe_voulue(a, INTERNE, false, false, t);
        expect(toujours_interne, "antenne « Internal » : jamais l'externe, même sans Wi-Fi");
        expect(!antenne_externe_voulue(a, 7, false, false, 11 * E), "antenne : index inconnu = interne");
    }
    {
        EtatAntenne a;
        expect(antenne_externe_voulue(a, EXTERNE, false, false, 5000), "antenne externe gardée : dès le premier passage");
        expect(antenne_externe_voulue(a, EXTERNE, false, false, 5000 + E - 1), "antenne externe : deux minutes pour se connecter");
        expect(!antenne_externe_voulue(a, EXTERNE, false, false, 5000 + E), "antenne externe muette : l'interne est essayée");
        antenne_reprendre(a);
        expect(antenne_externe_voulue(a, EXTERNE, false, false, 6000 + E), "choix refait : l'externe est retentée");
        expect(!antenne_externe_voulue(a, INTERNE, true, false, 7000 + E), "retour à « Internal » : tout de suite");
    }
    // Suit la tablette seconde par seconde. Box : absente de `off` à `on` (s) ; chaque
    // antenne se connecte 10 s après son retour ou la bascule, si elle capte.
    struct Bilan {
        int externe = 0, bascules = 0, connectee = 0;
        bool fin_externe = false;
    };
    const auto jouer = [](int duree, int off, int on, bool externe_capte) {
        EtatAntenne a;
        Bilan b;
        bool ext = antenne_externe_voulue(a, EXTERNE, false, false, 0);
        int pret = 0;
        for (int t = 1; t <= duree; t++) {
            const bool portee = (t < off || t >= on) && (!ext || externe_capte);
            pret = portee ? pret + 1 : 0;
            const bool connecte = pret > 10;
            b.connectee += connecte;
            const bool voulue = antenne_externe_voulue(a, EXTERNE, connecte, false, static_cast<uint32_t>(t) * 1000u);
            if (voulue != ext) {
                b.bascules++;
                pret = 0;
            }
            ext = voulue;
            b.externe += ext;
        }
        b.fin_externe = ext;
        return b;
    };
    bool revient = true;
    for (int minutes = 1; minutes <= 14; minutes++) revient &= jouer(7200, 3600, 3600 + 60 * minutes, true).fin_externe;
    expect(revient, "box éteinte 1 à 14 min : retour sur l'externe qui marche");
    {
        const Bilan b = jouer(86400, 0, 0, false);
        expect(!b.fin_externe && b.bascules == 3, "sans antenne externe : une seule seconde chance par démarrage");
        expect(b.connectee > 86400 - 300, "sans antenne externe : moins de 5 min hors ligne en 24 h");
        expect(jouer(86400, 0, 0, true).bascules == 0, "antenne externe qui marche : aucune bascule");
    }
    {   // Un contact de 2 s toutes les 100 s ne retient pas la bascule.
        EtatAntenne a;
        int interne = 0;
        for (int t = 0; t < 1000; t++)
            interne += !antenne_externe_voulue(a, EXTERNE, t % 100 >= 50 && t % 100 < 52, false, static_cast<uint32_t>(t) * 1000u);
        expect(interne > 300, "antenne externe qui accroche 2 s par moments : l'interne est essayée");
    }
    // Connectée par l'interne de secours : l'instant du rappel, puis ce qui se passe ensuite.
    const auto sur_interne = [](EtatAntenne& a) {  // rend l'instant de la connexion
        antenne_externe_voulue(a, EXTERNE, false, false, 0);
        antenne_externe_voulue(a, EXTERNE, false, false, E);
        antenne_externe_voulue(a, EXTERNE, true, false, E + 1000);
        return E + 1000;
    };
    {
        EtatAntenne a;
        const uint32_t t = sur_interne(a) + kAntenneRappelMs;
        expect(kAntenneRappelMs == 600000u && kAntenneTenueMs == 60000u, "antenne : rappel à 10 min, tenue d'1 min");
        expect(!antenne_externe_voulue(a, EXTERNE, true, false, t - 1000), "rappel : pas avant 10 min");
        expect(!antenne_externe_voulue(a, EXTERNE, true, true, t), "rappel : jamais pendant la voix, un son ou une OTA");
        expect(antenne_externe_voulue(a, EXTERNE, true, false, t + 1000), "rappel : dès la fin du flux");
        // La liaison d'avant paraît encore connectée 5 s : ce n'est pas l'externe qui tient.
        antenne_externe_voulue(a, EXTERNE, true, false, t + 2000);
        antenne_externe_voulue(a, EXTERNE, true, false, t + 6000);
        expect(a.externe && a.rappelee, "rappel : l'ancienne liaison ne compte pas pour l'externe");
        expect(!antenne_externe_voulue(a, EXTERNE, false, false, t + 1000 + E), "rappel sans antenne : interne après 2 min");
    }
    // L'externe tient `tenue` secondes puis lâche, sans cesse ; l'interne capte parfaitement.
    const auto lache = [](int tenue) {
        EtatAntenne a;
        bool ext = antenne_externe_voulue(a, EXTERNE, false, false, 0);
        int depuis = 0, bascules = 0;
        for (int t = 1; t <= 86400; t++, depuis++) {
            const bool connecte = depuis > 10 && (!ext || depuis <= 10 + tenue);
            const bool voulue = antenne_externe_voulue(a, EXTERNE, connecte, false, static_cast<uint32_t>(t) * 1000u);
            if (voulue != ext) {
                bascules++;
                depuis = 0;
            }
            ext = voulue;
        }
        return bascules;
    };
    expect(lache(58) == 3 && lache(65) == 3 && lache(300) == 3, "externe qui lâche : pas d'oscillation, l'interne reste");
    expect(lache(3700) > 3, "externe qui a tenu une heure : elle garde sa seconde chance");
    {   // Box éteinte longtemps : les deux antennes tour à tour, jamais bloquée sur une seule.
        EtatAntenne a;
        int externe = 0, interne = 0;
        for (uint32_t t = 0; t < 8 * E; t += 1000) (antenne_externe_voulue(a, EXTERNE, false, false, t) ? externe : interne)++;
        expect(externe == interne, "box éteinte : autant d'essais sur chaque antenne");
    }
    {   // millis() repasse par zéro au bout de 49,7 jours.
        EtatAntenne a;
        const uint32_t t0 = UINT32_MAX - 30000u;
        antenne_externe_voulue(a, EXTERNE, false, false, t0);
        expect(antenne_externe_voulue(a, EXTERNE, false, false, t0 + 60000u), "retour à zéro de millis() : pas de bascule");
        expect(!antenne_externe_voulue(a, EXTERNE, false, false, t0 + E), "retour à zéro de millis() : bascule à l'heure");
    }
}

// Rouleaux du popup Réveil (09/10/2026) : une valeur hors pas venue de HA est montrée
// telle quelle (insérée à sa place), jamais arrondie en silence ; index ↔ valeur
// réciproques, bornes tenues.
static void test_rouleaux() {
    // Minutes de 5 en 5 : 00, 05 … 55 (12 options).
    expect(rouleau_extra(0, 59, 5, 15) == -1, "minute sur le pas : pas d'extra");
    expect(rouleau_extra(0, 59, 5, 3) == 3 && rouleau_extra(0, 59, 5, 57) == 57, "minute hors pas : extra");
    expect(rouleau_extra(0, 59, 5, 75) == -1 && rouleau_extra(0, 59, 5, -2) == -1, "hors bornes : pas d'extra");
    expect(rouleau_nombre(0, 59, 5, -1) == 12, "minutes : 12 options");
    expect(rouleau_nombre(0, 59, 5, 3) == 13, "minutes avec 03 : 13 options");
    expect(rouleau_valeur(0, 59, 5, -1, 0) == 0 && rouleau_valeur(0, 59, 5, -1, 11) == 55, "première et dernière");
    expect(rouleau_valeur(0, 59, 5, -1, 12) == -1 && rouleau_valeur(0, 59, 5, -1, -1) == -1, "index hors bornes");
    expect(rouleau_valeur(0, 59, 5, 3, 1) == 3 && rouleau_valeur(0, 59, 5, 3, 2) == 5, "03 entre 00 et 05");
    expect(rouleau_valeur(0, 59, 5, 57, 12) == 57 && rouleau_valeur(0, 59, 5, 57, 11) == 55, "57 après 55");
    expect(rouleau_index(0, 59, 5, 3, 3) == 1 && rouleau_index(0, 59, 5, 3, 5) == 2, "index autour de l'extra");
    expect(rouleau_index(0, 59, 5, -1, 58) == 11, "58 sans extra : 55, le pas le plus proche dans les bornes");
    expect(rouleau_index(0, 59, 5, -1, 7) == 1, "7 sans extra : 05");
    // Réciprocité sur tous les rouleaux du popup (bornes et pas de tab5-alarm.yaml).
    const int r[][3] = {{0, 23, 1}, {0, 59, 5}, {0, 1439, 15}, {0, 240, 5}, {0, 14, 1}, {1, 30, 1}, {1, 60, 1}, {0, 120, 5}};
    for (const auto& d : r) {
        for (int extra : {-1, d[0] + 1}) {
            const int e = rouleau_extra(d[0], d[1], d[2], extra);
            const int n = rouleau_nombre(d[0], d[1], d[2], e);
            bool ok = n >= 1;
            for (int i = 0; i < n && ok; i++) ok = rouleau_index(d[0], d[1], d[2], e, rouleau_valeur(d[0], d[1], d[2], e, i)) == i;
            expect(ok, "rouleau : index → valeur → index identique");
        }
    }
    expect(rouleau_index(1, 30, 1, -1, 0) == 0 && rouleau_index(1, 30, 1, -1, 99) == 29, "valeur ramenée dans les bornes");
    expect(rouleau_valeur(0, 1439, 15, -1, 95) == 1425, "pas avant / après : 23:45 en dernier");
    expect(rouleau_nombre(0, 10, 0, -1) == 11, "pas nul compté comme 1");
}

// L'ampli s'allume et s'éteint pendant ces silences : 250 ms avant, 700 ms après la dernière note.
static void test_passage_entre_deux_silences() {
    expect(alarm_melody_passage(0) == "Douce:d=8,o=6,b=92:8p,c,e,g,c7,p,g,e,c,2p", "Gentle : son silence de fin suffit");
    expect(alarm_melody_passage(1) == "Reveil:d=16,o=6,b=140:4p,c7,c7,p,c7,c7,4p,c7,c7,p,c7,c7,4p,4p", "Classic : silence de fin allongé");
    expect(alarm_melody_passage(2) == "Urgence:d=32,o=7,b=180:4p,c,c,c,c,8p,c,c,c,c,8p,c,c,c,c,4p,2p", "Insistent");
    expect(alarm_melody_passage(3) == "Carillon:d=4,o=5,b=90:8p,e,c,d,1g4,2p,g4,d,e,1c,2p", "Chime : finissait sur une note");
    // Classic : ronde 1714 ms ; 428 (4p) + 5 x 107 + 428 + 5 x 107.
    expect(alarm_melody_passage_notes_ms(1) == 428 + 5 * 107 + 428 + 5 * 107, "Classic : fin de la dernière note");
    // Chime : ronde 2666 ms ; 333 (8p) + 3 x 666 + 2666 + 1333 + 3 x 666 + 2666.
    expect(alarm_melody_passage_notes_ms(3) == 333 + 6 * 666 + 2 * 2666 + 1333, "Chime : fin de la dernière note");
}

int main() {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);  // Europe/Paris, comme le firmware
    tzset();
    tab5_time_source = fake_time;

    test_dates();
    test_heure_fixe_jours_coches();
    test_sonne_une_seule_fois_puis_repetition();
    test_fenetre_de_grace_au_demarrage();
    test_reprise_apres_un_redemarrage();
    test_reglage_pose_dans_le_passe();
    test_mode_embauche();
    test_repos_minimum_apres_fermeture();
    test_calendrier_date_par_son_ancrage();
    test_repos_selon_reglage();
    test_calendrier_absent();
    test_changements_d_heure();
    test_heure_locale_en_epoch();
    test_sonne_a_l_heure_affichee();
    test_horloge_en_avance_puis_corrigee();
    test_petite_correction_ne_fait_pas_sonner_deux_fois();
    test_horloge_en_retard_puis_corrigee();
    test_reveil_du_soir_corrige_apres_minuit();
    test_repetition_et_horloge_corrigee();
    test_toute_correction_d_heure(7, 0);
    test_toute_correction_d_heure(23, 50);
    test_toute_correction_d_heure(0, 5);
    test_une_sonnerie_par_nuit();
    test_rendez_vous();
    test_rendez_vous_a_la_meme_heure();
    test_rendez_vous_et_redemarrage();
    test_prereglages_et_volume();
    test_passage_entre_deux_silences();
    test_langue();
    test_nombres_de_ha();
    test_chargeur();
    test_console_batterie_et_cpu();
    test_reglages_pages_et_batterie();
    test_rouleaux();
    test_economie();
    test_antenne();

    std::printf("=== %s (%d OK, %d FAIL) ===\n", g_fail ? "FAILED" : "ALL PASSED", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
