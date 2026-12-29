# -*- coding: utf-8 -*-
"""Exigence du mot de réveil (25/12/2026) : le select « Tab5 Exigence du mot de réveil »
(Tab5/paquets/tab5-assist.yaml) règle à chaud le seuil d'« Okay Nabu ».

Le rendu hors tablette compile la lambda avec un modèle muet, sans vérifier les seuils : ce
fichier relit le YAML.

- « Normal » est le défaut et garde le seuil du modèle : rien ne change sans choix ;
- un seuil par option, dans le même ordre (la tablette garde l'INDEX choisi), de plus en
  plus haut, et jamais 255 : la moyenne doit DÉPASSER le seuil et vaut 255 au plus,
  « Okay Nabu » ne passerait plus jamais ;
- seul `okay_nabu` est réglé : « Stop » (réveil, volet) garde le sien ;
- son id reste celui qu'ESPHome lui donnait tout seul : la tablette range sous le hash de
  cet id le mot de réveil choisi dans Home Assistant (« No wake word » compris)."""
import re

import yaml

from tests.commun import ChargeurBalisesBrutes, source

# Celui des tablettes en service (main.cpp des 21 et 27/12/2026, Tab5 et 7B).
MODELE = "micro_wake_word_wakewordmodel_id_2"
DEFAUT_DU_MODELE = f"id({MODELE}).get_default_probability_cutoff()"


def _paquet():
    return yaml.load(source("tab5-assist.yaml").read_text(encoding="utf-8"), Loader=ChargeurBalisesBrutes)


def _select():
    return next(s for s in _paquet()["select"] if s["id"] == "tab5_exigence_reveil")


def _lambda():
    return _select()["on_value"][0]["lambda"]


def test_normal_par_defaut_et_choix_garde():
    s = _select()
    assert s["options"] == ["Normal", "Strict", "Very strict"]
    assert s["initial_option"] == "Normal"
    assert s["restore_value"] is True and s["optimistic"] is True


def test_un_seuil_par_option_de_plus_en_plus_haut():
    premier, *suite = re.search(r"SEUILS\[\] = \{(.*?)\};", _lambda()).group(1).split(", ")
    assert premier == DEFAUT_DU_MODELE
    seuils = [int(v) for v in suite]
    assert len(seuils) + 1 == len(_select()["options"])
    # 247 = int(0,97 * 255), le seuil du manifeste officiel d'okay_nabu
    assert 247 < seuils[0] < seuils[1] < 255


def test_seul_okay_nabu_est_regle():
    assert set(re.findall(r"id\((\w+)\)", _lambda())) == {MODELE}
    modeles = {m["id"]: m for m in _paquet()["micro_wake_word"]["models"]}
    assert modeles[MODELE]["model"] == "okay_nabu"
    assert "probability_cutoff" not in modeles[MODELE], "« Normal » doit rester le seuil du modèle"
    assert "stop" in modeles
