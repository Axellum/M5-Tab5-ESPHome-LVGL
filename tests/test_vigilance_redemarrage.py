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
import datetime as dt
from itertools import permutations

import pytest

from tests import test_alertes_ha as alertes
from tests.test_meteo_france_integration import NOMS, PHENOMENES, VILLE, _entites_mf
from tests.test_meteo_sans_meteo_france import Etat, Etats, _config_entry_attr, _environnement, _paquet, _rendre
from tests.test_vigilance_sources_muettes import (
    ALERTE_DWD, LISTE, TOUT_VERT, _affichees, _alerte_meteoalarm, _cases, _deux_regions, _dwd, _meteoalarm)
from tests.test_vigilance_sources_muettes import SOURCES as MUETTES
from tests.test_vigilance_vigie import AUTRE_LIEU, LIEU, _attributs, _lieu

GARDES = ("options", "device_class", "unit_of_measurement", "friendly_name", "supported_features", "state_class")
AUTRE_VILLE = "autre_ville"
VOISINE = "bourg_voisin"
CHOIX_METEO, CHOIX_VIGILANCE = "input_text.tab5_meteo_previsions", "input_text.tab5_meteo_vigilance"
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
        self.titres = {}  # {ville: titre de son entrée}, une entrée par ville de Météo-France

    def __call__(self, chargees, pas_chargees=(), recalculer=False, reglage=None):
        """(niveau, cases) quand HA a `chargees` et connaît `pas_chargees` sans les avoir
        chargées. HA écrit celles-ci à la fin de son démarrage, donc après les autres.
        `reglage` = (input_text, texte) que l'on vient de changer : la liste est recalculée."""
        if reglage:
            self.reglages = [e for e in self.reglages if e.entity_id != reglage[0]] + [Etat(*reglage)]
        restaurees = [Etat(e.entity_id, "unavailable", restored=True,
                           **{k: v for k, v in e.attributes.items() if k in GARDES}) for e in pas_chargees]
        etats = Etats([*chargees, *restaurees, *self.autres, *self.reglages])
        if self.liste:
            etats.ajouter(self.liste)
        ids = [e.entity_id for e in chargees]
        entrees = dict.fromkeys(ids + [e.entity_id for e in pas_chargees], "entree")
        entrees.update({e.entity_id: "autre" for e in self.autres})
        entrees.update({e: ville for ville in self.titres for e in entrees if ville in e})
        env = _environnement(etats)
        env.globals.update(
            is_state=lambda e, valeur: etats(e) == valeur,
            integration_entities=lambda d: ids if d == self.domaine else [],
            config_entry_id=entrees.get, config_entry_attr=_config_entry_attr(
                {"entree": self.domaine, "autre": "mqtt", **dict.fromkeys(self.titres, self.domaine)}, self.titres),
            # Un appareil par lieu de Vigie, dont le nom est dans l'identifiant de ses entités.
            device_id=lambda e: next((lieu for lieu in (LIEU, AUTRE_LIEU, VILLE, AUTRE_VILLE, VOISINE) if lieu in (e or "")), None),
            device_entities=lambda d: [e for e in entrees if d and d in e],
            expand=lambda e: [etats[x] for x in ([e] if isinstance(e, str) else e) if etats[x]])
        blocs = _paquet("tab5_meteo_sources.yaml")["template"]
        if recalculer or reglage or not self.liste:
            bloc = _bloc_sources(blocs)
            env.globals["trigger"] = type("Declencheur", (), {
                "platform": "state" if reglage else "homeassistant", "entity_id": reglage[0] if reglage else None})()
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


def _deux_lieux(source):
    """(ici sans alerte, ici avec un vent orange, l'autre lieu sans alerte) d'une source qui a un
    appareil par lieu, et le nom d'ici."""
    if source == "Vigie":
        return _lieu(LIEU, *_attributs([])), _lieu(LIEU, *_attributs([("wind", "orange")])), \
            _lieu(AUTRE_LIEU, *_attributs([])), LIEU
    return _mf("fr", "green"), _mf("fr", "orange", **{PHENOMENES[0]: "Orange"}), \
        _entites_mf(NOMS["fr"], "green", ville=AUTRE_VILLE), VILLE


@pytest.mark.parametrize("choisi", [True, False], ids=["choisi", "sans choix"])
@pytest.mark.parametrize("source", ["Vigie", "Météo-France"])
def test_deux_lieux_l_autre_ne_repond_pas_a_la_place(source, choisi):
    """Le lieu lu pas chargé au démarrage, l'autre si : « unknown », pas son « Vert ». Puis le
    retour est lu tout de suite, et après un recalcul. Un recalcul pendant la coupure n'y change
    rien."""
    vide, alerte, autre, ici = _deux_lieux(source)
    maison = _Maison(source)
    if choisi:
        assert maison(vide + autre, reglage=(CHOIX_METEO, f"weather.{ici}")) == VERT
    assert maison(vide + autre) == VERT
    for _ in range(2):
        assert maison(autre, vide, recalculer=True) == INCONNU
    assert maison(autre + alerte) == ORANGE
    assert maison(autre + alerte, recalculer=True) == ORANGE
    # Supprimé de HA, l'autre prend sa place.
    assert maison(autre, recalculer=True) == VERT


@pytest.mark.parametrize("source", ["Vigie", "Météo-France"])
def test_deux_lieux_pas_charges_celui_de_la_meteo_choisie(source):
    """Aucun des deux n'est chargé, l'autre est le premier du registre, et la liste est vide."""
    vide, alerte, autre, ici = _deux_lieux(source)
    maison = _Maison(source)
    maison.reglages = [e for e in maison.reglages if e.entity_id != CHOIX_METEO] + [Etat(CHOIX_METEO, f"weather.{ici}")]
    assert maison([], autre + vide, recalculer=True) == INCONNU
    assert maison(autre + alerte) == ORANGE


@pytest.mark.parametrize("source", ["Vigie", "Météo-France"])
def test_changer_de_meteo_change_de_vigilance(source):
    """Le lieu lu avant ne compte plus dès que l'on choisit, puis que l'on efface le choix."""
    _, alerte, autre, _ = _deux_lieux(source)
    maison = _Maison(source)
    assert maison(alerte + autre) == ORANGE
    ailleurs = next(e.entity_id for e in autre if e.entity_id.startswith("weather."))
    assert maison(alerte + autre, reglage=(CHOIX_METEO, ailleurs)) == VERT
    assert maison(alerte + autre, recalculer=True) == VERT
    assert maison(alerte + autre, reglage=(CHOIX_METEO, "")) == ORANGE


@pytest.mark.parametrize("source", ["Vigie", "Météo-France", "MeteoAlarm"])
def test_une_meteo_d_une_autre_integration_ne_change_pas_de_vigilance(source):
    """Le lieu lu n'est plus le premier de la liste ; choisir la météo d'une autre intégration
    (pour MeteoAlarm : n'importe laquelle, et l'effacer) le garde."""
    if source == "MeteoAlarm":
        vide, alerte = _meteoalarm("off"), _meteoalarm("on", **_alerte_meteoalarm())
        autre = [Etat("binary_sensor.autre_region", "off", **vide[0].attributes)]
    else:
        vide, alerte, autre, _ = _deux_lieux(source)
    maison = _Maison(source)
    maison.autres = [Etat("weather.ailleurs", "sunny")]
    assert maison(vide + autre) == VERT
    assert maison(autre + alerte, recalculer=True) == ORANGE
    assert maison(autre + alerte, reglage=(CHOIX_METEO, "weather.ailleurs")) == ORANGE
    assert maison(autre + alerte, recalculer=True) == ORANGE
    if source == "MeteoAlarm":
        assert maison(autre + alerte, reglage=(CHOIX_METEO, "")) == ORANGE


# Trois villes de Météo-France : la première a le capteur de son département, la voisine est du
# même département et n'en a pas (HA n'en crée qu'un par département), l'autre est ailleurs.
TITRES = {VILLE: "Ville Test - Région Test (98) - FR", VOISINE: "Bourg Voisin - Région Test (98) - FR",
          AUTRE_VILLE: "Autre Ville - Autre Région (97) - FR"}


def _trois_villes(niveau="orange"):
    return {VILLE: _mf("fr", niveau, **({PHENOMENES[0]: "Orange"} if niveau == "orange" else {})),
            VOISINE: [Etat(f"weather.{VOISINE}", "sunny")],
            AUTRE_VILLE: _entites_mf(NOMS["fr"], "green", ville=AUTRE_VILLE)}


def _maison_trois_villes(**titres):
    maison = _Maison("Météo-France")
    maison.titres = {**TITRES, **titres}
    return maison


@pytest.mark.parametrize("ordre", list(permutations(TITRES)), ids="-".join)
def test_ville_sans_capteur_celui_de_son_departement(ordre):
    """On lit l'autre département, puis on choisit la voisine : la vigilance du sien, quel que
    soit l'ordre de chargement, et encore après un recalcul ou pendant une coupure."""
    villes = _trois_villes()
    toutes = [e for v in ordre for e in villes[v]]
    maison = _maison_trois_villes()
    assert maison(toutes, reglage=(CHOIX_METEO, f"weather.{AUTRE_VILLE}")) == VERT
    assert maison(toutes, reglage=(CHOIX_METEO, f"weather.{VOISINE}")) == ORANGE
    assert maison(toutes, recalculer=True) == ORANGE
    reste = [e for e in toutes if e not in villes[VILLE]]
    assert maison(reste, villes[VILLE], recalculer=True) == INCONNU
    assert maison(toutes) == ORANGE
    assert maison([], toutes, recalculer=True) == INCONNU
    assert maison(toutes) == ORANGE


@pytest.mark.parametrize("ordre", list(permutations(TITRES)), ids="-".join)
@pytest.mark.parametrize("titres", [{VOISINE: "Maison"}, {VILLE: "Maison"}, {VOISINE: "Bourg - Quebec - CA"},
                                    {VILLE: "Maison (1)", VOISINE: "Maison (1)"}],
                         ids=["voisine renommée", "ville renommée", "hors de France", "numéros"])
def test_ville_sans_capteur_departement_pas_sur(ordre, titres):
    """Département pas sûr : « unknown », ni l'ancienne ville, ni « Vert »."""
    villes = _trois_villes()
    toutes = [e for v in ordre for e in villes[v]]
    maison = _maison_trois_villes(**titres)
    assert maison(toutes, reglage=(CHOIX_METEO, f"weather.{AUTRE_VILLE}")) == VERT
    assert maison(toutes, reglage=(CHOIX_METEO, f"weather.{VOISINE}")) == INCONNU
    assert maison(toutes, recalculer=True) == INCONNU
    # Le capteur choisi à la main prime ; une ville qui a le sien n'a pas besoin du titre.
    capteur = next(e.entity_id for e in villes[VILLE] if e.attributes.get("options"))
    assert maison(toutes, reglage=(CHOIX_VIGILANCE, capteur)) == ORANGE
    assert maison(toutes, reglage=(CHOIX_VIGILANCE, "")) == INCONNU
    assert maison(toutes, reglage=(CHOIX_METEO, f"weather.{VILLE}")) == ORANGE


@pytest.mark.parametrize("coupure", [False, True], ids=["pas de capteur sûr", "capteur du département en panne"])
def test_la_carte_centrale_ne_garde_pas_l_alerte_de_l_ancienne_ville(coupure):
    """L'autre ville est en rouge à l'écran ; on choisit la voisine, dont le niveau est inconnu :
    l'alerte de l'autre s'en va tout de suite, sans fausse panne de la source. Celle du
    capteur lu, elle, reste pendant une coupure."""
    villes = _trois_villes()
    villes[AUTRE_VILLE] = _entites_mf(NOMS["fr"], "red", {PHENOMENES[0]: "Rouge"}, ville=AUTRE_VILLE)
    maison = _maison_trois_villes(**({} if coupure else {VOISINE: "Maison"}))
    en_panne = villes[VILLE] if coupure else []
    chargees = [e for v in villes.values() for e in v if e not in en_panne]
    assert maison(chargees, en_panne, reglage=(CHOIX_METEO, f"weather.{AUTRE_VILLE}"))[0] == "Rouge"
    m = _tick(maison, {}, 0)
    assert _affichees(m) == ["meteo:vigilance#1"]
    # Une coupure du capteur lu : l'alerte reste.
    reste = [e for e in chargees if e not in villes[AUTRE_VILLE]]
    assert maison(reste, [*en_panne, *villes[AUTRE_VILLE]], recalculer=True) == INCONNU
    m = _tick(maison, m, 1)
    assert _affichees(m) == ["meteo:vigilance#1"]
    # L'autre ville choisie, inconnue elle aussi.
    assert maison(chargees, en_panne, reglage=(CHOIX_METEO, f"weather.{VOISINE}")) == INCONNU
    for minute in range(2, 12):
        m = _tick(maison, m, minute)
        assert _affichees(m) == [], minute
    assert "meteo:vigilance" not in m["suivi"]


def test_alerte_lue_puis_la_meme_dans_une_autre_ville():
    """Vent orange dans les deux départements : lue pour l'un, l'alerte de l'autre s'affiche quand même.
    Pas pour la voisine, qui lit le même capteur."""
    villes = _trois_villes()
    villes[AUTRE_VILLE] = _entites_mf(NOMS["fr"], "orange", {PHENOMENES[0]: "Orange"}, ville=AUTRE_VILLE)
    toutes = [e for v in villes.values() for e in v]
    maison = _maison_trois_villes()
    maison(toutes, reglage=(CHOIX_METEO, f"weather.{VILLE}"))
    m = _tick(maison, {}, 0)
    m = _tick(maison, m, 1, "lue", {"alert_id": "meteo:vigilance#1"})
    assert _affichees(m) == []
    maison(toutes, reglage=(CHOIX_METEO, f"weather.{VOISINE}"))
    m = _tick(maison, m, 2)
    assert _affichees(m) == []
    maison(toutes, reglage=(CHOIX_METEO, f"weather.{AUTRE_VILLE}"))
    assert _affichees(_tick(maison, m, 3)) == ["meteo:vigilance#2"]


def test_l_inconnu_reste_inconnu_avec_la_meteo_d_une_autre_integration():
    toutes = [e for v in _trois_villes().values() for e in v]
    maison = _maison_trois_villes(**{VOISINE: "Maison"})
    maison.autres = [Etat("weather.ailleurs", "sunny")]
    assert maison(toutes, reglage=(CHOIX_METEO, f"weather.{VOISINE}")) == INCONNU
    assert maison(toutes, reglage=(CHOIX_METEO, "weather.ailleurs")) == INCONNU
    assert maison(toutes, recalculer=True) == INCONNU
    # Le choix effacé remet à plat ; l'intégration supprimée, plus de doute.
    assert maison(toutes, reglage=(CHOIX_METEO, "")) == ORANGE
    assert maison(toutes, reglage=(CHOIX_METEO, f"weather.{VOISINE}")) == INCONNU
    assert maison(toutes, reglage=(CHOIX_METEO, "weather.ailleurs")) == INCONNU
    assert maison([], recalculer=True) == VERT


def test_la_ville_sans_capteur_supprimee_de_ha():
    """Le texte du choix est resté : l'alerte de la ville restante est lue."""
    villes = _trois_villes()
    maison = _maison_trois_villes(**{VOISINE: "Maison"})
    assert maison(villes[VILLE] + villes[VOISINE], reglage=(CHOIX_METEO, f"weather.{VOISINE}")) == INCONNU
    assert maison(villes[VILLE], recalculer=True) == ORANGE


def test_le_message_sans_capteur_arrive_au_bout_d_un_quart_d_heure():
    """Ce n'est pas une panne qui passera : dit après 15 min (25/12/2026), et non 24 h ; lu, il ne
    revient pas ; la bonne ville choisie, il s'en va."""
    villes = _trois_villes()
    toutes = [e for v in villes.values() for e in v]
    maison = _maison_trois_villes(**{VOISINE: "Maison"})
    maison(toutes, reglage=(CHOIX_METEO, f"weather.{VOISINE}"))
    m = {}
    for minute in range(15):
        m = _tick(maison, m, minute)
        assert _affichees(m) == [], minute
    m = _tick(maison, m, 15)
    assert [a["t"] for a in m["affichees"]] == ["Vigilances : pas de capteur pour la ville choisie"]
    lu = _tick(maison, m, 16, "lue", {"alert_id": m["affichees"][0]["i"]})
    for minute in (17, 60, 25 * 60):
        lu = _tick(maison, lu, minute)
        assert _affichees(lu) == [], minute
    maison(toutes, reglage=(CHOIX_METEO, f"weather.{AUTRE_VILLE}"))
    assert _affichees(_tick(maison, m, 17)) == []


def test_le_message_sans_capteur_puis_une_autre_source_en_panne():
    """« Pas de capteur » lu, puis Vigie choisie alors qu'elle ne répond pas : sa panne est dite après 24 h."""
    jour = 24 * 60
    maison = _maison_trois_villes(**{VOISINE: "Maison"})
    maison([e for v in _trois_villes().values() for e in v], reglage=(CHOIX_METEO, f"weather.{VOISINE}"))
    m = _tick(maison, _tick(maison, {}, 0), jour + 1)
    m = _tick(maison, m, jour + 2, "lue", {"alert_id": m["affichees"][0]["i"]})
    vigie = _Maison("Vigie")
    assert vigie([], CAS["Vigie"][1]) == INCONNU
    m = _tick(vigie, m, jour + 3)
    assert _affichees(m) == []
    m = _tick(vigie, m, 2 * jour + 4)
    assert [a["t"].split(" depuis")[0] for a in m["affichees"]] == ["Vigilances : Vigie ne répond plus"]


def test_le_message_sans_capteur_puis_une_vraie_panne():
    """« Pas de capteur » lu, il ne cache pas la panne d'une autre ville, datée de
    son vrai début."""
    villes = _trois_villes()
    toutes = [e for v in villes.values() for e in v]
    maison = _maison_trois_villes(**{VOISINE: "Maison"})
    maison(toutes, reglage=(CHOIX_METEO, f"weather.{VOISINE}"))
    jour = 24 * 60
    m = _tick(maison, _tick(maison, {}, 0), jour + 1)
    assert [a["t"] for a in m["affichees"]] == ["Vigilances : pas de capteur pour la ville choisie"]
    m = _tick(maison, m, jour + 2, "lue", {"alert_id": m["affichees"][0]["i"]})
    assert _affichees(m) == []
    # La ville choisie a un capteur, en panne à ce moment-là : pas de message avant 24 h.
    reste = [e for e in toutes if e not in villes[VILLE]]
    maison(reste, villes[VILLE], reglage=(CHOIX_METEO, f"weather.{VILLE}"))
    for minute in (jour + 3, jour + 60):
        m = _tick(maison, m, minute)
        assert _affichees(m) == [], minute
    m = _tick(maison, m, 2 * jour + 4)
    debut = dt.datetime.fromtimestamp(alertes.T0 + 60 * (jour + 3), alertes.PARIS)
    assert [a["t"] for a in m["affichees"]] == [
        f"Vigilances : Météo-France ne répond plus depuis le {debut:%d/%m} à {debut.hour} h {debut:%M}"]


def test_ville_sans_aucun_capteur_de_vigilance():
    """Aucun capteur dans l'intégration (le seul supprimé) : « unknown » pour la ville choisie, même si un
    capteur d'une autre intégration porte un nom semblable."""
    maison = _maison_trois_villes()
    maison.autres = [Etat("sensor.jardin_weather_alert", "Vert")]
    voisine = _trois_villes()[VOISINE]
    assert maison(voisine, reglage=(CHOIX_METEO, f"weather.{VOISINE}")) == INCONNU


def test_meteoalarm_zone_choisie_puis_effacee():
    """Le capteur choisi à la main, puis le champ vidé : retour à la première zone."""
    premiere = _meteoalarm("on", **_alerte_meteoalarm())
    autre = [Etat("binary_sensor.autre_region", "off", **_meteoalarm("off")[0].attributes)]
    maison = _Maison("MeteoAlarm")
    assert maison(premiere + autre, reglage=(CHOIX_VIGILANCE, "binary_sensor.autre_region")) == VERT
    assert maison(premiere + autre, recalculer=True) == VERT
    assert maison(premiere + autre, reglage=(CHOIX_VIGILANCE, "")) == ORANGE


@pytest.mark.parametrize("langue", NOMS)
def test_la_pluie_d_une_ville_pas_chargee_ne_dit_pas_temps_sec(langue):
    """Météo-France pas chargée : la pluie n'est pas trouvée, et une autre source répond. Seule
    la vigilance garde un capteur qui se tait."""
    maison = _Maison("Météo-France")
    maison(_mf(langue, "green"))
    pluie = maison.liste.attributes["mf_pluie"]
    assert pluie
    maison([], _mf(langue, "green"), recalculer=True)
    # Les noms d'avant HA 2026.12 sont aussi trouvés par leur nom, sans l'intégration (repli).
    assert maison.liste.attributes["mf_pluie"] in (("", pluie) if pluie.endswith("_next_rain") else ("",))
    assert maison.liste.attributes["mf_vigilance"]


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
    """Une minute de « Tab5 Alerts » ; `last_updated` suit le niveau et les attributs, comme HA."""
    v = maison.vigilance
    if (v.state, v.attributes) != getattr(maison, "ecrit", None):
        maison.ecrit, maison.depuis = (v.state, v.attributes), minute
    t = alertes.T0 + 60 * minute
    depuis = dt.datetime.fromtimestamp(alertes.T0 + 60 * maison.depuis, dt.timezone.utc)
    s = alertes.sources([alertes.Etat("sensor.tab5_vigilance", v.state, v.attributes, depuis=depuis)],
                        memoire.get("suivi", {}), maintenant=t)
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
