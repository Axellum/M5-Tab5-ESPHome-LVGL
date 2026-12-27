# -*- coding: utf-8 -*-
"""Sources de vigilances muettes (22/12/2026) : MeteoAlarm, DWD et CAP Alerts qui ne répondent
plus donnaient « Vert », comme Vigie avant la PR #693. Une vigilance en cours quittait
l'écran, puis revenait comme une nouvelle alerte.

Les vrais modèles sont rendus (« Tab5 · weather sources » puis « Tab5 Weather warnings »,
packages/tab5_meteo_sources.yaml et custom_templates/tab5_vigilance.jinja), chaque source dans
ses états : une alerte, aucune alerte, muette, et les états voisins qui doivent rester « Vert ».

Forme des entités, lue dans le code le 22/12/2026 :
- Home Assistant 2026.12.3, helpers/entity.py : une entité indisponible perd ses attributs
  d'état et ses `extra_state_attributes` ; elle garde l'attribution, la classe et son nom ;
- meteoalarm (binary_sensor.py, coordinator.py) : `off` sans alerte, indisponible dès qu'une
  lecture échoue. Avant 2026.12 (plateforme YAML), une lecture en échec n'écrivait pas d'état :
  le dernier restait ;
- dwd_weather_warnings (sensor.py) : deux capteurs par région, 0 sans alerte, `available` =
  la dernière réponse du DWD était bonne ;
- cap_alerts v0.9.1 (sensor.py) : un compteur et un « dernier changement » permanents (ce
  dernier « unknown » tant qu'il n'y a rien eu), une entité par alerte, toutes indisponibles
  quand la lecture échoue.
Lieux, entités et textes inventés."""
import datetime as dt

import pytest

from tests import test_alertes_ha as alertes
from tests.test_meteo_sans_meteo_france import MAINTENANT, Etat, Etats, _action, _environnement, _paquet, _rendre

LISTE = "input_select.tab5_source_vigilance"
CASES = ["vent", "inondation", "orages", "pluie-inondation", "neige-verglas", "grand froid",
         "vagues-submersion", "canicule", "avalanches", "brouillard", "feux de forêt"]
TOUT_VERT = "|".join(["Vert"] * 11)
DEBUT, FIN = ((MAINTENANT + dt.timedelta(hours=h)).isoformat() for h in (-1, 6))


# ─── Les entités de chaque intégration ───────────────────────────────────────────

def _meteoalarm(etat, **alerte):
    return [Etat("binary_sensor.region_test", etat, attribution="Information provided by MeteoAlarm",
                 device_class="safety", friendly_name="Région test", **alerte)]


def _dwd(actuel, anticipe="unavailable", region="", **alerte):
    """Les deux capteurs d'une région ; `alerte` : les attributs warning_1_* du premier."""
    def capteur(nom, etat, alerte):
        attributs = {"attribution": "Data provided by DWD", "friendly_name": nom}
        if etat != "unavailable":
            attributs |= {"region_name": "Test", "region_id": 999, "warning_count": 1 if alerte else 0, **alerte}
        return Etat(f"sensor.{nom}{region}", etat, **attributs)
    return [capteur("test_niveau_d_alerte_actuel", actuel, alerte), capteur("test_niveau_d_alerte_anticipee", anticipe, {})]


def _cap(compteur, change="unknown", alertes_=(), entree=""):
    """Les entités d'une entrée CAP Alerts ; `alertes_` : (nom, état, attributs)."""
    return [Etat(f"sensor.cap{entree}_alert_count", compteur, state_class="measurement"),
            Etat(f"sensor.cap{entree}_last_updated", change, device_class="timestamp"),
            *(Etat(f"sensor.cap_alert_{nom}", etat, **attributs) for nom, etat, attributs in alertes_)]


def _alerte_cap(type_="1; Wind", niveau="3; orange; Severe"):
    return {"incident_platform_version": "1.0", "provider": "meteoalarm", "phase": "new", "status": "Actual",
            "onset": DEBUT, "expires": FIN, "parameters": {"awareness_level": niveau, "awareness_type": type_}}


def _alerte_meteoalarm(type_="1; Wind", niveau="3; orange; Severe"):
    return {"awareness_level": niveau, "awareness_type": type_, "expires": FIN}


ALERTE_DWD = {"warning_1_type": 52, "warning_1_level": 2, "warning_1_start": DEBUT, "warning_1_end": FIN,
              "warning_1": {"event": "STURMBÖEN", "urgency": "immediate"}}

# Par source : un vent orange, la source qui répond sans alerte, la source muette.
SOURCES = {
    "MeteoAlarm": {"alerte": _meteoalarm("on", **_alerte_meteoalarm()), "vide": _meteoalarm("off"),
                   "muette": _meteoalarm("unavailable")},
    "DWD": {"alerte": _dwd("2", "0", **ALERTE_DWD), "vide": _dwd("0", "0"), "muette": _dwd("unavailable")},
    "CAP Alerts": {"alerte": _cap("1", DEBUT, [("vent", "severe", _alerte_cap())]), "vide": _cap("0", DEBUT),
                   "muette": _cap("unavailable", "unavailable", [("vent", "unavailable", {"device_class": "cap_alerts__incident"})])},
}


def _maison(source, entites, fantomes=()):
    """« Tab5 · weather sources » puis « Tab5 Weather warnings », dans l'ordre où HA les calcule.
    `fantomes` : des identifiants que l'intégration annonce encore, sans état."""
    etats = Etats([*entites, Etat(LISTE, source), Etat("input_select.tab5_source_pluie", "Météo-France")])
    env = _environnement(etats)
    domaines = {"dwd_weather_warnings": "sensor.test_", "cap_alerts": "sensor.cap"}
    env.globals.update(
        is_state=lambda e, valeur: etats(e) == valeur,
        integration_entities=lambda domaine: [e for e in [x.entity_id for x in entites] + list(fantomes)
                                              if domaine in domaines and e.startswith(domaines[domaine])],
        expand=lambda e: [etats[x] for x in ([e] if isinstance(e, str) else e) if etats[x]])
    blocs = _paquet("tab5_meteo_sources.yaml")["template"]
    bloc = next(b for b in blocs if any(c.get("unique_id") == "tab5_sources_meteo" for c in b.get("sensor", [])))
    variables = {}
    for nom, modele in bloc["variables"].items():
        variables[nom] = _rendre(env, modele, variables)
    capteur = bloc["sensor"][0]
    etats.ajouter(Etat("sensor.tab5_sources_meteo", _rendre(env, capteur["state"], variables),
                       **_rendre(env, capteur["attributes"], variables)))
    capteur = next(c for b in blocs for c in b.get("sensor", []) if c.get("unique_id") == "tab5_vigilance")
    rendu = Etat("sensor.tab5_vigilance", _rendre(env, capteur["state"]), **_rendre(env, capteur["attributes"]))
    etats.ajouter(rendu)
    return etats, rendu


def _niveaux(source, entites, fantomes=()):
    _, v = _maison(source, entites, fantomes)
    return v.state, v.attributes["phenomenes"]


def _cases(**niveaux):
    return "|".join(niveaux.get(nom.replace("-", "_"), "Vert") for nom in CASES)


# ─── Alerte, vide, muette ────────────────────────────────────────────────────────

@pytest.mark.parametrize("source", SOURCES)
def test_une_alerte(source):
    assert _niveaux(source, SOURCES[source]["alerte"]) == ("Orange", _cases(vent="Orange"))


@pytest.mark.parametrize("source", SOURCES)
def test_pas_d_alerte_reste_vert(source):
    assert _niveaux(source, SOURCES[source]["vide"]) == ("Vert", TOUT_VERT)


@pytest.mark.parametrize("source", SOURCES)
def test_source_muette_niveau_inconnu(source):
    """« unknown », jamais « Vert » ; la source reste trouvée, et la tablette le
    reçoit tel quel (25/12/2026)."""
    etats, v = _maison(source, SOURCES[source]["muette"])
    assert (v.state, v.attributes["phenomenes"], v.attributes["source"]) == ("unknown", TOUT_VERT, source)
    assert source in etats("sensor.tab5_sources_meteo").split(", ")
    etats.ajouter(Etat("sensor.tab5_pluie_dans_l_heure", "@0,0"))
    action = _action(_paquet("tab5_push.yaml"), "esphome.{{ tablette }}_tab5_maj_alerte_meteo_france")
    assert _rendre(_environnement(etats), action["data"]["payload"]) == "@0,0|unknown|" + TOUT_VERT


def test_sans_le_capteur_des_vigilances_la_tablette_recoit_vert():
    """HA dit aussi « unknown » d'une entité qui n'existe pas : ce n'est pas une source muette."""
    action = _action(_paquet("tab5_push.yaml"), "esphome.{{ tablette }}_tab5_maj_alerte_meteo_france")
    env = _environnement(Etats([Etat("sensor.tab5_pluie_dans_l_heure", "@0,0")]))
    assert _rendre(env, action["data"]["payload"]) == "@0,0|Vert|" + TOUT_VERT


@pytest.mark.parametrize("etat", ["unknown", "unavailable"])
def test_vigilance_indisponible_n_est_pas_verte(etat):
    """Indisponible (HA qui démarre, modèle en erreur), l'entité n'a plus d'attributs : la
    tablette recevait « Vert » (27/12/2026)."""
    action = _action(_paquet("tab5_push.yaml"), "esphome.{{ tablette }}_tab5_maj_alerte_meteo_france")
    env = _environnement(Etats([Etat("sensor.tab5_pluie_dans_l_heure", "@0,0"), Etat("sensor.tab5_vigilance", etat)]))
    assert _rendre(env, action["data"]["payload"]) == "@0,0|unknown|" + TOUT_VERT


# ─── Une autre ville, même niveau ────────────────────────────────────────────────

def _attribut_capteur(source, **sources_meteo):
    """L'attribut `capteur` de « Tab5 Weather warnings » (son vrai modèle)."""
    blocs = _paquet("tab5_meteo_sources.yaml")["template"]
    vigilance = next(c for b in blocs for c in b.get("sensor", []) if c.get("unique_id") == "tab5_vigilance")
    env = _environnement(Etats([Etat(LISTE, source), Etat("sensor.tab5_sources_meteo", "x", **sources_meteo)]))
    return str(_rendre(env, vigilance["attributes"]["capteur"]))


VILLES = {
    "Météo-France": ({"mf_vigilance": "sensor.a"}, {"mf_vigilance": "sensor.b"}),
    "Vigie": ({"vigie": "sensor.a"}, {"vigie": "sensor.b"}),
    "MeteoAlarm": ({"meteoalarm": "binary_sensor.a"}, {"meteoalarm": "binary_sensor.b"}),
    "DWD": ({"dwd": ["sensor.a", "sensor.a2"]}, {"dwd": ["sensor.b", "sensor.b2"]}),
}


@pytest.mark.parametrize("panne", [False, True])
@pytest.mark.parametrize("source", VILLES)
def test_meme_vigilance_dans_une_autre_ville_pas_deja_lue(source, panne):
    """Orange vent lu pour une ville, puis une autre ville au même niveau : une autre alerte.
    `capteur` valait le nom de la source dans les deux cas, sauf Météo-France (27/12/2026).
    `panne` : la seconde source est d'abord muette, la première ville n'est pas gardée."""
    a, b = (_attribut_capteur(source, **v) for v in VILLES[source])
    assert a and b and a != b

    def tick(memoire, minute, capteur, niveau="Orange", evenement="tick", data=None):
        v = alertes.Etat("sensor.tab5_vigilance", niveau, {
            "phenomenes": _cases(vent="Orange") if niveau == "Orange" else TOUT_VERT, "source": source, "capteur": capteur})
        return alertes.logique(memoire, alertes.sources([v], memoire.get("suivi", {})), evenement,
                               alertes.T0 + 60 * minute, data=data)
    m = tick({}, 0, a)
    assert _affichees(m) == [f"{VIGILANCE}#1"]
    m = tick(m, 1, a, evenement="lue", data={"alert_id": f"{VIGILANCE}#1"})
    assert _affichees(tick(m, 2, a)) == []
    if panne:
        m = tick(m, 3, b, "unknown")
        assert _affichees(m) == []
    assert _affichees(tick(m, 4, b)) == [f"{VIGILANCE}#2"]


def test_dwd_un_capteur_de_plus_dans_la_meme_region_reste_la_meme_ville():
    """La macro ne lit que la première région : le reste de la liste ne change pas la ville."""
    assert _attribut_capteur("DWD", dwd=["sensor.a"]) == _attribut_capteur("DWD", dwd=["sensor.a", "sensor.b"])


# ─── Ce qui ressemble à une panne et n'en est pas une ────────────────────────────

RESTE_VERT = {
    "MeteoAlarm sans entité": ("MeteoAlarm", []),
    "DWD sans entité": ("DWD", []),
    "CAP Alerts sans entité": ("CAP Alerts", []),
    "DWD : un capteur sur deux répond": ("DWD", _dwd("0", "unavailable")),
    "DWD : un seul capteur": ("DWD", _dwd("0")[:1]),
    "CAP Alerts : rien depuis l'installation": ("CAP Alerts", _cap("0", "unknown")),
    "CAP Alerts : une alerte finie, pas encore retirée": ("CAP Alerts", _cap("0", DEBUT, [("vent", "unknown", {})])),
    "CAP Alerts : une entrée sur deux répond": (
        "CAP Alerts", _cap("0", DEBUT) + _cap("unavailable", "unavailable", entree="_2")),
    "une autre source est muette": ("MeteoAlarm", _meteoalarm("off") + SOURCES["DWD"]["muette"] + SOURCES["CAP Alerts"]["muette"]),
}


@pytest.mark.parametrize("cas", RESTE_VERT)
def test_une_source_qui_repond_ou_absente_reste_verte(cas):
    """[AI-WARNING] du package : un de ces états peut durer des mois. Il garderait 24 h à l'écran
    une alerte terminée, puis dirait muette une source qui répond."""
    source, entites = RESTE_VERT[cas]
    assert _niveaux(source, entites) == ("Vert", TOUT_VERT)


# ─── DWD à deux régions, CAP Alerts sans états ────────────────────────────────────

def _deux_regions(a, b):
    """Les capteurs de deux régions, celle que lit la macro (la première) d'abord."""
    for e in b:
        e.attributes["region_id"] = 111
    return a + b


def test_dwd_deux_regions_seule_la_premiere_est_lue():
    """L'autre région ne parle pas à la place de la première : ni son « 0 » pendant une coupure
    (l'alerte en cours serait perdue), ni ses alertes."""
    def alerte(region=""):
        return _dwd("2", "0", region, **ALERTE_DWD)
    muette = _dwd("unavailable")
    assert _niveaux("DWD", _deux_regions(muette, _dwd("0", "0", "_b"))) == ("unknown", TOUT_VERT)
    assert _niveaux("DWD", _deux_regions(muette, alerte("_b"))) == ("unknown", TOUT_VERT)
    assert _niveaux("DWD", _deux_regions(_dwd("0", "0"), alerte("_b"))) == ("Vert", TOUT_VERT)
    assert _niveaux("DWD", _deux_regions(_dwd("0", "0"), _dwd("unavailable", region="_b"))) == ("Vert", TOUT_VERT)
    assert _niveaux("DWD", _deux_regions(alerte(), _dwd("unavailable", region="_b"))) == ("Orange", _cases(vent="Orange"))


def test_cap_alerts_une_entite_sans_etat_ne_repond_pas():
    """Une entité encore dans la liste et déjà sans état : states() rend « unknown », comme le
    « dernier changement » d'une source qui répond. Seule la seconde compte."""
    muettes = SOURCES["CAP Alerts"]["muette"]
    fantome = "sensor.cap_alert_finie"
    assert _niveaux("CAP Alerts", muettes, [fantome]) == ("unknown", TOUT_VERT)
    assert _niveaux("CAP Alerts", _cap("0", "unknown"), [fantome]) == ("Vert", TOUT_VERT)


# ─── De bout en bout, avec les alertes de la carte centrale ──────────────────────

def _tick(memoire, minute, source, cas, evenement="tick", data=None):
    _, v = _maison(source, SOURCES[source][cas])
    s = alertes.sources([alertes.Etat("sensor.tab5_vigilance", v.state, v.attributes)], memoire.get("suivi", {}))
    return alertes.logique(memoire, s, evenement, alertes.T0 + 60 * minute, data=data)


def _affichees(memoire):
    return [a["i"] for a in memoire["affichees"]]


VIGILANCE, MUETTE = "meteo:vigilance", "ha:vigilance_muette"


class _Carte:
    """Le capteur « Tab5 Alerts » suivi dans le temps, une minute à la fois ou d'un saut, avec
    l'heure du dernier changement de « Tab5 Weather warnings » comme HA la tient (un redémarrage
    la remet à l'heure du démarrage)."""

    def __init__(self, source="DWD", abonnement="Yellow"):
        self.source, self.abonnement, self.m = source, abonnement, {}
        self.minute, self.niveau, self.change = 0, None, 0

    def __call__(self, minute, cas, evenement="tick", data=None):
        self.minute = minute
        _, v = _maison(self.source, SOURCES[self.source][cas])
        if evenement == "demarrage" or v.state != self.niveau:
            self.niveau, self.change = v.state, minute
        t = alertes.T0 + 60 * minute
        depuis = dt.datetime.fromtimestamp(alertes.T0 + 60 * self.change, dt.timezone.utc)
        s = alertes.sources([alertes.Etat("sensor.tab5_vigilance", v.state, v.attributes, depuis=depuis),
                             alertes.Etat("input_select.tab5_alertes_vigilance", self.abonnement)],
                            self.m.get("suivi", {}), maintenant=t)
        self.m = alertes.logique(self.m, s, evenement, t, data=data)
        return _affichees(self.m)

    def texte(self):
        return next(a["t"] for a in self.m["affichees"] if a["i"].startswith(MUETTE))


JOUR = 24 * 60


@pytest.mark.parametrize("source", SOURCES)
def test_le_doute_dure_24_heures_au_plus(source):
    """Une vigilance finit d'elle-même : au bout de 24 h sans réponse, elle quitte l'écran et la
    carte centrale dit que la source ne répond plus, et depuis quand."""
    carte = _Carte(source)
    assert carte(0, "alerte") == [f"{VIGILANCE}#1"]
    assert carte(1, "muette") == [f"{VIGILANCE}#1"]
    assert carte(JOUR, "muette") == [f"{VIGILANCE}#1"]  # 23 h 59 min de doute
    assert carte(JOUR + 1, "muette") == [f"{MUETTE}#1"]
    assert carte.texte() == f"Vigilances : {source} ne répond plus depuis le 21/09 à 16 h 14"
    assert VIGILANCE not in carte.m["suivi"]
    assert [h["f"] > 0 for h in carte.m["historique"] if h["i"] == VIGILANCE] == [True]
    # Le jour suivant : le même message, pas un nouveau ; il part au retour de la source.
    assert carte(2 * JOUR + 1, "muette") == [f"{MUETTE}#1"]
    assert carte(2 * JOUR + 2, "vide") == []


def test_apres_une_longue_coupure_un_nouvel_episode_s_affiche():
    """Orange lue, trois jours de coupure, puis une vigilance au même niveau et pour les mêmes
    phénomènes : c'en est une autre. Sans limite au doute, elle passait pour déjà lue."""
    carte = _Carte()
    carte(0, "alerte")
    assert carte(1, "alerte", "lue", {"alert_id": f"{VIGILANCE}#1"}) == []
    for minute in range(2, 3 * JOUR, 60):
        carte(minute, "muette")
    assert carte(3 * JOUR, "alerte") == [f"{VIGILANCE}#1"]
    assert [h["i"] for h in carte.m["historique"]].count(VIGILANCE) == 2


@pytest.mark.parametrize("vert", [2, 6], ids=["2 min de Vert", "6 min de Vert"])
def test_vert_bref_puis_coupure_un_nouvel_episode_s_affiche(vert):
    """Orange lue, la source dit « Vert » quelques minutes puis se tait vingt heures : la vigilance
    est finie, le doute ne la garde pas. Au retour, la même vigilance en est une nouvelle."""
    carte = _Carte()
    carte(0, "alerte")
    carte(1, "alerte", "lue", {"alert_id": f"{VIGILANCE}#1"})
    for minute in range(2, 2 + vert):
        assert carte(minute, "vide") == []
    for minute in range(2 + vert, 20 * 60, 30):
        assert carte(minute, "muette") == [], minute
    assert VIGILANCE not in carte.m["suivi"]
    assert carte(20 * 60, "alerte") == [f"{VIGILANCE}#1"]


def test_le_doute_repart_de_zero_quand_la_source_repond():
    """Vingt heures muette, une réponse, vingt heures muette : jamais 24 h de suite."""
    carte = _Carte()
    carte(0, "alerte")
    for debut, cas in ((1, "muette"), (20 * 60, "alerte"), (20 * 60 + 1, "muette"), (40 * 60, "muette")):
        assert carte(debut, cas) == [f"{VIGILANCE}#1"], debut
    assert carte(44 * 60 + 1, "muette") == [f"{MUETTE}#1"]


def test_un_redemarrage_ne_remet_pas_le_doute_a_zero():
    """HA redémarre pendant la coupure : l'heure du début est dans la mémoire des alertes, celle
    de l'état repart du démarrage. Rien ne finit pendant les 15 min de grâce."""
    carte = _Carte()
    carte(0, "alerte")
    carte(1, "muette")
    carte(20 * 60, "muette", "demarrage")
    assert carte(JOUR, "muette") == [f"{VIGILANCE}#1"]
    assert carte(JOUR + 1, "muette") == [f"{MUETTE}#1"]
    assert carte.texte().endswith("depuis le 21/09 à 16 h 14")
    carte(JOUR + 2, "muette", "lue", {"alert_id": f"{MUETTE}#1"})
    # Lue, elle ne revient pas après un redémarrage de plus.
    assert carte(JOUR + 30, "muette", "demarrage") == []
    assert carte(JOUR + 50, "muette") == [] and carte(3 * JOUR, "muette") == []
    # Redémarrage plus de 24 h après le début : la source a 15 min pour répondre.
    carte = _Carte()
    carte(0, "alerte")
    carte(1, "muette")
    assert carte(2 * JOUR, "muette", "demarrage") == [f"{VIGILANCE}#1"]
    assert carte(2 * JOUR + 5, "alerte") == [f"{VIGILANCE}#1"]


def test_source_muette_sans_vigilance_en_cours():
    """Muette depuis 24 h : dit aussi quand aucune vigilance n'était à l'écran, sauf à qui n'en
    veut aucune. Une source qui répond, ou choisie sans entité, n'en dit rien."""
    carte = _Carte()
    assert carte(0, "vide") == [] and carte(1, "muette") == [] and carte(JOUR, "muette") == []
    assert carte(JOUR + 1, "muette") == [f"{MUETTE}#1"]
    sans = _Carte(abonnement="None")
    assert sans(0, "muette") == [] and sans(2 * JOUR, "muette") == []
    vide = _Carte()
    assert vide(0, "vide") == [] and vide(2 * JOUR, "vide") == []


@pytest.mark.parametrize("source", SOURCES)
def test_une_coupure_garde_l_alerte_en_cours(source):
    """Orange, dix minutes de coupure, orange : l'alerte reste, et ne revient pas comme une
    nouvelle, même lue. La source qui répond « rien » y met fin, et la suivante s'affiche."""
    m = _tick({}, 0, source, "alerte")
    assert _affichees(m) == ["meteo:vigilance#1"]
    for minute in range(1, 11):
        m = _tick(m, minute, source, "muette")
        assert _affichees(m) == ["meteo:vigilance#1"], minute
    m = _tick(m, 11, source, "alerte")
    assert _affichees(m) == ["meteo:vigilance#1"] and len(m["historique"]) == 1
    m = _tick(m, 12, source, "alerte", "lue", {"alert_id": "meteo:vigilance#1"})
    for minute in range(13, 23):
        m = _tick(m, minute, source, "muette")
    m = _tick(m, 23, source, "alerte")
    assert _affichees(m) == [] and len(m["historique"]) == 1
    for minute in range(24, 31):
        m = _tick(m, minute, source, "vide")
    assert "meteo:vigilance" not in m["suivi"] and m["historique"][0]["f"] > 0
    assert len(_affichees(_tick(m, 31, source, "alerte"))) == 1


# ─── Types de MeteoAlarm : la table du package et celle de la macro ──────────────

CASE_DU_TYPE = {1: "vent", 2: "neige-verglas", 3: "orages", 4: "brouillard", 5: "canicule", 6: "grand froid",
                7: "vagues-submersion", 8: "feux de forêt", 9: "avalanches", 10: "pluie-inondation",
                12: "inondation", 13: "pluie-inondation", 14: "vagues-submersion"}


@pytest.mark.parametrize("type_", range(21))
def test_meme_case_par_meteoalarm_et_par_cap_alerts(type_):
    """Deux tables, pour que MeteoAlarm marche sans tab5_vigilance.jinja : le type 14 (marin)
    manquait à celle du package. Un type sans case ne monte que le niveau global."""
    attendu = ["Vert"] * 11
    if type_ in CASE_DU_TYPE:
        attendu[CASES.index(CASE_DU_TYPE[type_])] = "Rouge"
    alerte = {"type_": f"{type_}; Test", "niveau": "4; red; Extreme"}
    assert _niveaux("MeteoAlarm", _meteoalarm("on", **_alerte_meteoalarm(**alerte))) == ("Rouge", "|".join(attendu))
    assert _niveaux("CAP Alerts", _cap("1", DEBUT, [("x", "extreme", _alerte_cap(**alerte))])) == ("Rouge", "|".join(attendu))
