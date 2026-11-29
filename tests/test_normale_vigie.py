# -*- coding: utf-8 -*-
"""Page « Normale » du popup Météo (ADR-0087, 29/11/2026) : le capteur « Écart à la normale »
de l'intégration Vigie (dépôt Axellum/vigie-api, custom_components/vigie, PR #201 :
VigieNormalGapSensor de sensor.py, attributs de normal_gap.py) ramené au payload de
tab5_maj_normale.

Les vrais modèles sont rendus ici (même imitation du Jinja de HA que
test_meteo_sans_meteo_france.py) : « Tab5 · weather sources » trouve le capteur
(packages/tab5_meteo_sources.yaml, attribut `vigie_normale`), puis « Tab5 · normal » en tire
son état (le verdict) et son payload, que script.tab5_push_meteo pousse.

Les attributs ont la forme de NormalGap.attributes (normal_gap.py, relu le 29/11/2026) :
toujours toutes les clés, `None` pour l'inconnu ; un dictionnaire vide hors de France (pas de
normales). Chiffres réels de Biarritz le 22/11/2026 ; lieux et entités inventés."""
import re

import pytest

from tests.test_meteo_sans_meteo_france import Etat, Etats, _environnement, _paquet, _rendre

LIEU, AUTRE_LIEU = "vigie_lieu_test", "vigie_autre_lieu"
BIARRITZ = "above_normal|11|2.7|5.4|18.1|13.3|15.4|7.9|27.8|2020-11-01|-5.7|1988-11-23|14.7|74.6|1967-11-05|" \
           "Biarritz-Pays-Basque|2.4"


def _attributs(**changes):
    """NormalGap.attributes de Biarritz le 22/11/2026, `changes` appliqués."""
    a = {
        "verdict": "above_normal", "month": 11, "forecast_max_c": 18.1, "forecast_min_c": 13.3,
        "normal_max_c": 15.4, "normal_min_c": 7.9, "min_gap_c": 5.4, "mean_gap_c": 4.1,
        "heat_record_c": 27.8, "heat_record_date": "2020-11-01", "cold_record_c": -5.7,
        "cold_record_date": "1988-11-23", "forecast_rain_mm": 14.7, "rain_record_mm": 74.6,
        "rain_record_date": "1967-11-05", "station": "BIARRITZ-PAYS-BASQUE (64)", "station_distance_km": 2.4,
        "station_altitude_m": 69, "station_active": True, "sheet_edited": "2024-03-12",
    }
    a.update(changes)
    return a


def _capteur(lieu, etat="2.7", attributs=None):
    """VigieNormalGapSensor d'un lieu : classe temperature_delta, °C ; son identifiant suit la
    langue de HA (ici le français)."""
    return Etat(f"sensor.{lieu}_ecart_a_la_normale", etat, device_class="temperature_delta",
                unit_of_measurement="°C", state_class="measurement",
                friendly_name=f"Vigie {lieu} Écart à la normale",
                **(_attributs() if attributs is None else attributs))


def _lieu(lieu, capteur):
    """Les entités d'un lieu surveillé (un appareil) ; le capteur cherché n'est PAS le premier."""
    return [
        Etat(f"sensor.{lieu}_niveau_maximal", "none", options=["none", "yellow", "orange", "red"], device_class="enum"),
        Etat(f"sensor.{lieu}_temperature", "16.2", device_class="temperature", unit_of_measurement="°C"),
        capteur,
        Etat(f"weather.{lieu}", "rainy", temperature=16.2, humidity=90, supported_features=3),
    ]


def _maison(capteur=None, autre=None, integration=True, choix=f"weather.{LIEU}"):
    """La maison, « Tab5 · weather sources » puis « Tab5 · normal » rendus dans l'ordre où HA
    les calcule. Rend (états, capteur « Tab5 · normal » rendu)."""
    entites = _lieu(LIEU, capteur if capteur is not None else _capteur(LIEU))
    if autre is not None:
        entites += _lieu(AUTRE_LIEU, autre)
    etats = Etats(entites + [
        Etat("input_text.tab5_meteo_previsions", choix),
        Etat("input_select.tab5_source_pluie", "Météo-France"),
        Etat("input_select.tab5_source_vigilance", "Vigie"),
    ])
    env = _environnement(etats)
    par_integration = [e.entity_id for e in entites if "vigie_" in e.entity_id]
    env.globals.update(
        integration_entities=lambda domaine: par_integration if domaine == "vigie" and integration else [],
        device_id=lambda e: next((lieu for lieu in (AUTRE_LIEU, LIEU) if lieu in (e or "")), None),
        device_entities=lambda d: [e for e in par_integration if d and d in e],
    )
    env.filters["regex_replace"] = lambda v, motif="", remplacement="": re.sub(motif, remplacement, str(v))
    blocs = _paquet("tab5_meteo_sources.yaml")["template"]
    bloc = next(b for b in blocs if any(c.get("unique_id") == "tab5_sources_meteo" for c in b.get("sensor", [])))
    variables = {}
    for nom, modele in bloc["variables"].items():
        variables[nom] = _rendre(env, modele, variables)
    sources = bloc["sensor"][0]
    etats.ajouter(Etat("sensor.tab5_sources_meteo", _rendre(env, sources["state"], variables),
                       **_rendre(env, sources["attributes"], variables)))
    capteur = next(c for b in blocs for c in b.get("sensor", []) if c.get("unique_id") == "tab5_normale")
    rendu = Etat("sensor.tab5_normale", _rendre(env, capteur["state"]), **_rendre(env, capteur["attributes"]))
    etats.ajouter(rendu)
    return etats, rendu


def test_biarritz_le_payload_complet():
    etats, n = _maison()
    assert etats.attr("sensor.tab5_sources_meteo", "vigie_normale") == f"sensor.{LIEU}_ecart_a_la_normale"
    assert n.state == "above_normal"
    assert n.attributes["payload"] == BIARRITZ


def test_le_lieu_de_la_meteo_choisie_d_abord():
    """Deux lieux surveillés : celui de l'entité météo choisie, pas le premier venu."""
    autre = _capteur(AUTRE_LIEU, "-3.0", _attributs(verdict="below_normal", month=11, station="BREST-GUIPAVAS (29)"))
    etats, n = _maison(autre=autre, choix=f"weather.{AUTRE_LIEU}")
    assert etats.attr("sensor.tab5_sources_meteo", "vigie_normale") == f"sensor.{AUTRE_LIEU}_ecart_a_la_normale"
    assert n.state == "below_normal" and n.attributes["payload"].startswith("below_normal|11|-3.0|")
    assert "|Brest-Guipavas|" in n.attributes["payload"]


def test_hors_de_france_pas_de_normales():
    """Hors de France (attributs vides, état inconnu) : trouvé à sa classe, rien à montrer ;
    la tablette retire la page et son onglet."""
    etats, n = _maison(capteur=_capteur(LIEU, "unknown", {}))
    assert etats.attr("sensor.tab5_sources_meteo", "vigie_normale") == f"sensor.{LIEU}_ecart_a_la_normale"
    assert (n.state, n.attributes["payload"]) == ("none", "")


def test_sans_vigie_payload_vide():
    etats, n = _maison(capteur=Etat(f"sensor.{LIEU}_autre", "1"), integration=False)
    assert etats.attr("sensor.tab5_sources_meteo", "vigie_normale") == ""
    assert (n.state, n.attributes["payload"]) == ("none", "")


def test_sans_integration_reconnu_a_ses_attributs():
    """Données de test du CI (« HA neuf ») : pas d'integration_entities(), le capteur reconnu à
    `verdict` et `normal_max_c`, jamais à son identifiant."""
    _, n = _maison(integration=False)
    assert n.attributes["payload"] == BIARRITZ


def test_le_jour_ou_le_mois_change():
    """Les normales du mois d'avant gardées, la prévision pas encore du même mois : pas de
    jugement ni de journée, les normales et les records restent (champs vides, jamais 0)."""
    a = _attributs(verdict=None, forecast_max_c=None, forecast_min_c=None, min_gap_c=None, mean_gap_c=None,
                   forecast_rain_mm=None)
    _, n = _maison(capteur=_capteur(LIEU, "unknown", a))
    assert n.state == "none"
    assert n.attributes["payload"] == ("|11|||||15.4|7.9|27.8|2020-11-01|-5.7|1988-11-23||74.6|1967-11-05|"
                                       "Biarritz-Pays-Basque|2.4")


@pytest.mark.parametrize("verdict", ["heat_record", "cold_record", "below_normal", "near_normal"])
def test_chaque_verdict(verdict):
    _, n = _maison(capteur=_capteur(LIEU, "2.7", _attributs(verdict=verdict)))
    assert n.state == verdict and n.attributes["payload"].startswith(verdict + "|11|")


def test_valeurs_bizarres_vides():
    """Un verdict inconnu, une date longue, une station sans département et un « | » : rien
    qui casse les 17 champs."""
    a = _attributs(verdict="hot", heat_record_date="2020-11-01T00:00:00", station="LE | PORT",
                   station_distance_km=True, rain_record_mm="74.6")
    _, n = _maison(capteur=_capteur(LIEU, "2.7", a))
    champs = n.attributes["payload"].split("|")
    assert len(champs) == 17
    assert (champs[0], champs[9], champs[13], champs[15], champs[16]) == ("", "2020-11-01", "", "Le / Port", "")
