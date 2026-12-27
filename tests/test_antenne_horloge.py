# -*- coding: utf-8 -*-
"""Ce qui doit survivre à un redémarrage (27/12/2026) : l'antenne Wi-Fi choisie et l'heure.

- « WiFi Antenna » revenait sur « Internal » à chaque démarrage : là où seule l'antenne
  externe capte, la tablette ne revenait plus en ligne et HA ne pouvait pas la remettre.
  Le choix gardé, une antenne externe absente ne doit pas couper la tablette du réseau
  pour de bon : l'essai de l'autre antenne est décidé par antenne_externe_voulue()
  (Tab5/socle/tab5_economie.h, testée sur PC par tools/test_alarm_clock.cpp).
- L'horloge RX8130 n'était réglée que par Internet (SNTP) : sans Internet, l'heure de HA
  était perdue à la coupure de courant suivante, et le réveil ne sonnait pas.

Rien ne compile le câblage YAML hors tablette : ce fichier le relit."""
import re

import yaml
from tests.commun import source, sources

DIAG = "tab5-sensors-diagnostics.yaml"


class _Chargeur(yaml.SafeLoader):
    pass


_Chargeur.add_multi_constructor("!", lambda chargeur, suffixe, noeud: chargeur.construct_scalar(noeud)
                                if isinstance(noeud, yaml.ScalarNode) else None)


def _yaml(nom):
    return yaml.load(source(nom).read_text(encoding="utf-8"), Loader=_Chargeur)


def _sans_commentaires(code):
    return re.sub(r"//[^\n]*", "", code)


def test_antenne_choisie_gardee_au_redemarrage():
    s = next(s for s in _yaml(DIAG)["select"] if s.get("id") == "wifi_antenna_select")
    assert s["options"] == ["Internal", "External"], "la tablette garde l'INDEX (ChoixAntenne)"
    assert s.get("restore_value") is True
    assert s["initial_option"] == "Internal", "jamais choisie : l'antenne interne"


def test_antenne_externe_muette_l_autre_est_essayee():
    """Le script de chaque seconde est le seul à commander l'antenne : au démarrage, l'ordre de setup() du
    select et de l'interrupteur (même priorité) ne décide donc de rien."""
    diag = _yaml(DIAG)
    antenne = next(s for s in diag["switch"] if s.get("id") == "wifi_antenna_int_ext")
    assert antenne["restore_mode"] == "ALWAYS_OFF", "avant la première décision : interne"
    s = next(s for s in diag["select"] if s.get("id") == "wifi_antenna_select")
    assert "antenne_choisie()" in str(s["on_value"]), "un choix refait repart de l'antenne demandée"
    # tests/test_batterie.py tient déjà l'interval de 1 s qui lance ce script.
    script = next(x for x in diag["script"] if x["id"] == "tab5_wifi_eco_appliquer")
    code = _sans_commentaires(script["then"][0]["lambda"])
    assert "id(wifi_antenna_select).active_index()" in code
    assert "value_or(0), wifi::global_wifi_component->is_connected(), flux, millis())" in " ".join(code.split())
    assert "if (externe) id(wifi_antenna_int_ext).turn_on();" in code, "sortie à 1 : antenne externe"
    assert "else id(wifi_antenna_int_ext).turn_off();" in code
    for chemin in sources("*.yaml"):
        texte = chemin.read_text(encoding="utf-8")
        n = len(re.findall(r"id\(wifi_antenna_int_ext\)\.turn_(?:on|off)\(\)", texte))
        n += len(re.findall(r"switch\.turn_(?:on|off):\s*wifi_antenna_int_ext\b", texte))
        assert n == (2 if chemin.name == DIAG else 0), f"{chemin.name} : {n} commande(s) de l'antenne"


def test_horloge_interne_reglee_par_home_assistant_aussi():
    """Dans la carte du Tab5 : la Waveshare 7B n'a pas de RX8130 (tests/test_carte_7b.py)."""
    sntp = next(h for h in _yaml(DIAG)["time"] if h.get("id") == "sntp_time")
    assert {"rx8130.write_time": {"id": "rtc_time"}} in sntp["on_time_sync"]["then"]
    ha = next((h for h in _yaml("carte-tab5.yaml").get("time", []) if h.get("id") == "ha_time"), None)
    assert ha, "l'heure reçue de Home Assistant n'est jamais écrite dans l'horloge RX8130"
    assert {"rx8130.write_time": {"id": "rtc_time"}} in ha["on_time_sync"]["then"]
