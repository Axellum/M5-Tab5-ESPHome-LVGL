# -*- coding: utf-8 -*-
"""Date des prévisions : l'horloge de la tablette en retard sur HA à minuit (27/12/2026).

À minuit, HA envoie les quinze jours décalés et la tablette les date avec sa propre horloge.
En retard d'une seconde, elle les datait de la veille ; les envois suivants, identiques,
étaient ignorés par `push_unchanged()` et le réveil calé sur le travail gardait l'horaire du
lendemain toute la journée. Même cause pour un envoi reçu avant que l'heure soit connue : il
restait sans date, donc sans horaire de travail.

Le vrai moteur du réveil, le vrai lecteur des prévisions et la vraie garde (extraite de
tab5_services.cpp, qui dépend de LVGL) tournent sur PC, dans l'ordre de la lambda
`tab5_maj_previsions_jours_bulk` (tab5-api-logic.yaml).
"""
import re
import shutil
import subprocess

import pytest

from tests.commun import lire, source

ESSAI = r"""
#include "alarm_clock.h"
#include "tab5_core.h"
#include "tab5_parse.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

DayForecastData cal_jours_data[15];
HourForecastData cal_heures_data[15];
int32_t cal_jours_anchor_day = -1;

@GARDE@

static time_t g = 0;
static time_t fausse_heure(time_t* o) { if (o) *o = g; return g; }
static time_t le(int j, int h, int mi, int s = 0) {  // janvier 2027
    struct tm t {};
    t.tm_year = 127; t.tm_mon = 0; t.tm_mday = j;
    t.tm_hour = h; t.tm_min = mi; t.tm_sec = s; t.tm_isdst = -1;
    return mktime(&t);
}
static int lus = 0;
static void pousser(const char* p) {
    if (push_unchanged(PushChannel::JOURS, p, strlen(p))) return;
    lus++;
    previsions_jours_lire(p, cal_jours_data, cal_jours_anchor_day);
    alarm_invalidate();
}
static int ko = 0;
static void verifier(const char* quoi, long vu, long attendu) {
    if (vu == attendu) return;
    printf("%s : %ld au lieu de %ld\n", quoi, vu, attendu);
    ko++;
}
static void sonnerie(const char* quoi, int j, int h, int mi) {
    const time_t vu = alarm_next_ring(g), attendu = le(j, h, mi);
    if (vu == attendu) return;
    char a[32] = "aucune", b[32];
    if (vu > 0) strftime(a, sizeof a, "%d/%m %H:%M", localtime(&vu));
    strftime(b, sizeof b, "%d/%m %H:%M", localtime(&attendu));
    printf("%s : sonnerie %s au lieu de %s\n", quoi, a, b);
    ko++;
}

int main(int, char** argv) {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    tab5_time_source = fausse_heure;
    g_alarm_cfg = AlarmCfg{};
    g_alarm_cfg.enabled = true;
    g_alarm_cfg.mode = AlarmMode::EMBAUCHE;
    g_alarm_cfg.fixed_min = 7 * 60;
    g_alarm_cfg.lead_min = 60;
    alarm_reset_state();
    // Mardi 5 : travail à 6 h 30, donc sonnerie à 5 h 30. Mercredi 6 : 9 h. Jeudi 7 : repos.
    const char* mardi = "0|Auj|sunny|1|5|0|0|0|06:30-14:00;1|Mer|sunny|1|5|0|0|0|09:00-17:00;"
                        "2|Jeu|sunny|1|5|1|0|0|;3|Ven|sunny|1|5|1|0|0|;";
    const std::string cas = argv[1];
    if (cas == "a_l_heure") {
        g = le(5, 0, 0, 1); pousser(mardi);
        g = le(5, 0, 10); pousser(mardi);
        g = le(5, 4, 0); pousser(mardi);
        sonnerie("4 h", 5, 5, 30);
        verifier("lots relus dans la même journée", lus, 1);
    } else if (cas == "en_retard") {
        g = le(4, 23, 59, 59); pousser(mardi);
        g = le(5, 0, 10); pousser(mardi);
        sonnerie("0 h 10", 5, 5, 30);
        g = le(5, 0, 20); pousser(mardi);
        verifier("lots relus", lus, 2);
    } else if (cas == "sans_heure") {
        g = 40; pousser(mardi);
        g = 640; pousser(mardi);
        verifier("lots relus sans heure", lus, 1);
        g = le(5, 0, 20); pousser(mardi);
        sonnerie("0 h 20", 5, 5, 30);
    } else if (cas == "heure_perdue") {
        g = le(5, 0, 0, 1); pousser(mardi);
        const int32_t date = cal_jours_anchor_day;
        g = 40; pousser(mardi);
        verifier("date gardée sans heure", cal_jours_anchor_day, date);
    } else {
        return 2;
    }
    return ko;
}
"""


@pytest.fixture(scope="module")
def essai(tmp_path_factory):
    gpp = shutil.which("g++")
    if gpp is None:
        pytest.skip("g++ absent (le job python de la CI l'a)")
    services = source("tab5_services.cpp").read_text(encoding="utf-8")
    garde = services[services.index("static uint32_t fnv1a_32("):services.index("bool push_unchanged(PushChannel ch, const std::string& payload)")]
    enum = re.search(r"enum class PushChannel : uint8_t \{.*?\};", source("tab5_services.h").read_text(encoding="utf-8"), re.S)
    dossier = tmp_path_factory.mktemp("ancre")
    src = dossier / "essai.cpp"
    src.write_text(ESSAI.replace("@GARDE@", enum.group(0) + "\n" + garde), encoding="utf-8")
    exe = dossier / "essai"
    socle = source("tab5_core.cpp").parent
    unites = [str(socle / f) for f in ("alarm_clock.cpp", "tab5_core.cpp", "tab5_parse.cpp", "tab5_champs.cpp", "tab5_i18n.cpp")
              if (socle / f).exists()]
    r = subprocess.run([gpp, "-std=c++17", "-I", str(socle), str(src), *unites, "-o", str(exe)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return exe


@pytest.mark.parametrize("cas", ["a_l_heure", "en_retard", "sans_heure", "heure_perdue"])
def test_le_reveil_suit_le_travail_du_bon_jour(essai, cas):
    r = subprocess.run([str(essai), cas], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout


def test_l_essai_rejoue_la_lambda_du_firmware():
    api = lire("Tab5", "paquets", "tab5-api-logic.yaml")
    bloc = api[api.index("- service: tab5_maj_previsions_jours_bulk"):api.index("- service: tab5_maj_volet_etat")]
    ordre = [bloc.index(t) for t in ("push_unchanged(PushChannel::JOURS,", "parse_and_update_jours_bulk(payload);",
                                     "alarm_invalidate();")]
    assert ordre == sorted(ordre)
    lecteur = source("tab5_forecast.cpp").read_text(encoding="utf-8")
    assert "previsions_jours_lire(payload.c_str(), cal_jours_data, cal_jours_anchor_day)" in lecteur
