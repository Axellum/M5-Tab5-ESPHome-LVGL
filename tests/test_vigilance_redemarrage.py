# -*- coding: utf-8 -*-
"""Home Assistant redémarré pendant que la source des vigilances ne répond pas (24/12/2026).

L'intégration n'est alors pas chargée (« nouvelle tentative de configuration ») :
integration_entities() ne voit pas ses entités, la liste de « Tab5 · weather sources » restait
sans source, et « Tab5 Weather warnings » disait « Vert ». Il le disait encore après le retour
de la source, même avec une alerte : une entité déjà au registre revient sans événement, et
rien ne recalculait la liste.

Ce que HA montre d'une intégration pas chargée, lu dans son code le 24/12/2026 (2026.8.3,
2026.9.4 et 2026.12.3, helpers/entity_registry.py, `_write_unavailable_states` et
`write_unavailable_state`) : chaque entité du registre, `unavailable`, avec `restored`, ses
capacités (options), sa classe, son unité et son nom ; ni attribution, ni autre attribut. Une
entité supprimée ou désactivée n'a pas d'état. Le capteur à déclencheurs retrouve ses attributs
d'avant (components/template/trigger_entity.py) et se recalcule quand HA a fini de démarrer.
Lieux, entités et textes inventés."""
import pytest

from tests import test_alertes_ha as alertes
from tests.test_meteo_france_integration import NOMS, PHENOMENES, _entites_mf
from tests.test_meteo_sans_meteo_france import Etat, Etats, _config_entry_attr, _environnement, _paquet, _rendre
from tests.test_vigilance_sources_muettes import (
    ALERTE_DWD, LISTE, TOUT_VERT, _affichees, _alerte_meteoalarm, _cases, _deux_regions, _dwd, _meteoalarm)
from tests.test_vigilance_sources_muettes import SOURCES as MUETTES
from tests.test_vigilance_vigie import AUTRE_LIEU, LIEU, _attributs, _lieu

GARDES = ("options", "device_class", "unit_of_measurement", "friendly_name", "supported_features", "state_class")
DOMAINES = {"MeteoAlarm": "meteoalarm", "DWD": "dwd_weather_warnings", "CAP Alerts": "cap_alerts",
            "Vigie": "vigie", "Météo-France": "meteo_france"}


def _mf(langue, niveau, **phenomenes):
    return _entites_mf(NOMS[langue], niveau, phenomenes, options=langue != "ancienne")


# Par cas : la source choisie, ses entités avec un vent orange, puis sans alerte.
CAS = {
    "MeteoAlarm": ("MeteoAlarm", MUETTES["MeteoAlarm"]["alerte"], MUETTES["MeteoAlarm"]["vide"]),
    "DWD": ("DWD", MUETTES["DWD"]["alerte"], MUETTES["DWD"]["vide"]),
    "CAP Alerts": ("CAP Alerts", MUETTES["CAP Alerts"]["alerte"], MUETTES["CAP Alerts"]["vide"]),
    "Vigie": ("Vigie", _lieu(LIEU, *_attributs([("wind", "orange")])), _lieu(LIEU, *_attributs([]))),
    **{f"Météo-France, noms « {langue} »": (
        "Météo-France", _mf(langue, "orange", **{PHENOMENES[0]: "Orange"}), _mf(langue, "green"))
       for langue in NOMS},
}


class _Maison:
    """Une intégration, ses entités et la liste des sources, qui n'est recalculée qu'à la
    demande : comme dans HA, le retour d'une entité connue ne la recalcule pas."""

    def __init__(self, source):
        self.domaine, self.liste = DOMAINES[source], None
        self.reglages = [Etat(LISTE, source), Etat("input_select.tab5_source_pluie", "Vigie"),
                         Etat("input_text.tab5_meteo_previsions", "")]
        self.autres = []

    def __call__(self, chargees, pas_chargees=(), recalculer=False):
        """(niveau, cases) quand HA a `chargees` et connaît `pas_chargees` sans les avoir
        chargées."""
        restaurees = [Etat(e.entity_id, "unavailable", restored=True,
                           **{k: v for k, v in e.attributes.items() if k in GARDES}) for e in pas_chargees]
        etats = Etats([*restaurees, *chargees, *self.autres, *self.reglages])
        if self.liste:
            etats.ajouter(self.liste)
        ids = [e.entity_id for e in chargees]
        entrees = dict.fromkeys(ids + [e.entity_id for e in pas_chargees], "entree")
        entrees.update({e.entity_id: "autre" for e in self.autres})
        env = _environnement(etats)
        env.globals.update(
            is_state=lambda e, valeur: etats(e) == valeur,
            integration_entities=lambda d: ids if d == self.domaine else [],
            config_entry_id=entrees.get, config_entry_attr=_config_entry_attr({"entree": self.domaine, "autre": "mqtt"}),
            # Un appareil par lieu de Vigie, dont le nom est dans l'identifiant de ses entités.
            device_id=lambda e: next((lieu for lieu in (LIEU, AUTRE_LIEU) if lieu in (e or "")), None),
            device_entities=lambda d: [e for e in entrees if d and d in e],
            expand=lambda e: [etats[x] for x in ([e] if isinstance(e, str) else e) if etats[x]])
        blocs = _paquet("tab5_meteo_sources.yaml")["template"]
        if recalculer or not self.liste:
            bloc = _bloc_sources(blocs)
            variables = {}
            for nom, modele in bloc["variables"].items():
                variables[nom] = _rendre(env, modele, variables)
            capteur = bloc["sensor"][0]
            self.liste = Etat("sensor.tab5_sources_meteo", _rendre(env, capteur["state"], variables),
                              **_rendre(env, capteur["attributes"], variables))
            etats.ajouter(self.liste)
        capteur = next(c for b in blocs for c in b.get("sensor", []) if c.get("unique_id") == "tab5_vigilance")
        self.vigilance = Etat("sensor.tab5_vigilance", _rendre(env, capteur["state"]), **_rendre(env, capteur["attributes"]))
        return self.vigilance.state, self.vigilance.attributes["phenomenes"]


def _bloc_sources(blocs):
    return next(b for b in blocs if any(c.get("unique_id") == "tab5_sources_meteo" for c in b.get("sensor", [])))


ORANGE = ("Orange", _cases(vent="Orange"))
INCONNU, VERT = ("unknown", TOUT_VERT), ("Vert", TOUT_VERT)


@pytest.mark.parametrize("cas", CAS)
@pytest.mark.parametrize("deja_vue", [True, False], ids=["liste gardée", "liste vide"])
def test_redemarrage_pendant_la_coupure(cas, deja_vue):
    """« unknown » pendant la coupure, et l'alerte dès le retour, sans recalcul de la liste.
    « liste vide » : premier calcul, ou liste vidée par un redémarrage avec l'ancien fichier."""
    source, alerte, vide = CAS[cas]
    maison = _Maison(source)
    if deja_vue:
        assert maison(vide) == VERT
    assert maison([], alerte, recalculer=True) == INCONNU
    assert maison(alerte) == ORANGE
    assert maison(vide) == VERT
    assert maison(alerte, recalculer=True) == ORANGE


@pytest.mark.parametrize("cas", CAS)
def test_integration_supprimee_pendant_l_arret(cas):
    """Plus d'entité au registre : la source n'existe plus, aucun doute."""
    source, alerte, _ = CAS[cas]
    maison = _Maison(source)
    assert maison(alerte) == ORANGE
    assert maison([], recalculer=True) == VERT
    assert source not in maison.liste.state


@pytest.mark.parametrize("cas", CAS)
def test_les_entites_d_une_autre_integration_ne_comptent_pas(cas):
    source, _, vide = CAS[cas]
    maison = _Maison(source)
    maison.autres = [Etat("sensor.autre_niveau", "unavailable", restored=True, options=["none", "yellow", "orange", "red"]),
                     Etat("binary_sensor.autre", "unavailable", restored=True)]
    assert maison([]) == VERT
    assert maison.liste.state == "none"
    assert maison(vide, recalculer=True) == VERT


def test_dwd_la_premiere_region_reste_la_premiere():
    """Deux régions, la première pas encore chargée au redémarrage : l'autre ne répond pas à sa
    place, et le retour de la première est lu."""
    premiere, vide = _dwd("2", "0", **ALERTE_DWD), _dwd("0", "0")
    autre = _deux_regions([], _dwd("0", "0", "_b"))
    maison = _Maison("DWD")
    assert maison(vide + autre) == VERT
    assert maison(autre, vide, recalculer=True) == INCONNU
    assert maison(autre + premiere) == ORANGE
    # HA donne maintenant la seconde région d'abord (ordre de chargement).
    assert maison(autre + premiere, recalculer=True) == ORANGE
    # La première supprimée, l'autre prend sa place.
    assert maison(autre, recalculer=True) == VERT
    assert maison.liste.attributes["dwd"] == [e.entity_id for e in autre]


def test_meteoalarm_la_zone_lue_reste_la_meme():
    premiere, vide = _meteoalarm("on", **_alerte_meteoalarm()), _meteoalarm("off")
    autre = [Etat("binary_sensor.autre_region", "off", **vide[0].attributes)]
    maison = _Maison("MeteoAlarm")
    assert maison(vide + autre) == VERT
    assert maison(autre, vide, recalculer=True) == INCONNU
    assert maison(autre + premiere, recalculer=True) == ORANGE


def test_vigie_a_deux_lieux_garde_le_lieu_de_la_meteo():
    """Le lieu lu est celui de l'entité météo choisie, chargée ou non."""
    autre = _lieu(AUTRE_LIEU, *_attributs([("wind", "red")]))
    ici = _lieu(LIEU, *_attributs([("wind", "orange")]))
    maison = _Maison("Vigie")
    maison.reglages[-1] = Etat("input_text.tab5_meteo_previsions", f"weather.{LIEU}")
    assert maison([], autre + ici, recalculer=True) == INCONNU
    assert maison(autre + ici) == ORANGE


def test_la_liste_est_aussi_recalculee_tous_les_quarts_d_heure():
    """Filet : une entité hors du registre, ou chargée bien après le démarrage, n'annonce rien."""
    bloc = _bloc_sources(_paquet("tab5_meteo_sources.yaml")["template"])
    horloges = [d for d in bloc["triggers"] if d.get("trigger") == "time_pattern"]
    assert horloges == [{"trigger": "time_pattern", "minutes": "/15"}]
    condition = bloc["conditions"][0]["value_template"]
    env = _environnement(Etats([]))
    env.globals["trigger"] = type("Declencheur", (), {"platform": "time_pattern"})()
    assert _rendre(env, condition) is True


# ─── De bout en bout, avec les alertes de la carte centrale ──────────────────────

def _tick(maison, memoire, minute, evenement="tick", data=None):
    v = maison.vigilance
    s = alertes.sources([alertes.Etat("sensor.tab5_vigilance", v.state, v.attributes)], memoire.get("suivi", {}))
    return alertes.logique(memoire, s, evenement, alertes.T0 + 60 * minute, data=data)


@pytest.mark.parametrize("cas", CAS)
def test_une_alerte_nee_pendant_l_arret_s_affiche(cas):
    """Aucune alerte, HA redémarre pendant une coupure de deux heures, la source revient avec un
    vent orange : la carte centrale l'affiche à la minute suivante."""
    source, alerte, vide = CAS[cas]
    maison = _Maison(source)
    maison(vide)
    m = _tick(maison, {}, 0)
    maison([], vide, recalculer=True)
    for minute in range(1, 120):
        m = _tick(maison, m, minute, "demarrage" if minute == 1 else "tick")
        assert _affichees(m) == [], minute
    # Une alerte de CAP Alerts est une entité de plus : son entrée au registre recalcule la liste.
    maison(alerte, recalculer=source == "CAP Alerts")
    assert _affichees(_tick(maison, m, 120)) == ["meteo:vigilance#1"]


@pytest.mark.parametrize("lue", [True, False], ids=["lue", "non lue"])
@pytest.mark.parametrize("cas", CAS)
def test_une_alerte_en_cours_traverse_le_redemarrage(cas, lue):
    """Non lue, elle reste à l'écran ; lue, elle ne revient pas."""
    source, alerte, _ = CAS[cas]
    maison = _Maison(source)
    maison(alerte)
    m = _tick(maison, {}, 0)
    if lue:
        m = _tick(maison, m, 1, "lue", {"alert_id": "meteo:vigilance#1"})
    attendu = [] if lue else ["meteo:vigilance#1"]
    maison([], alerte, recalculer=True)
    for minute in range(2, 60):
        m = _tick(maison, m, minute, "demarrage" if minute == 2 else "tick")
        assert _affichees(m) == attendu, minute
    maison(alerte)
    for minute in range(60, 70):
        m = _tick(maison, m, minute)
        assert _affichees(m) == attendu, minute
