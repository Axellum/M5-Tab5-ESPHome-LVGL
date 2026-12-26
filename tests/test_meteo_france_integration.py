# -*- coding: utf-8 -*-
"""L'intégration officielle Météo-France de Home Assistant, avant et depuis HA 2026.12
(22/12/2026). Deux changements de HA 2026.12, lus dans son code (2026.12.3) :

- home-assistant/core#190917 : l'état du capteur de vigilance vaut `green`, `yellow`,
  `orange` ou `red` (et ses options le disent), plus `Vert`, `Jaune`, `Orange`, `Rouge`.
  Les attributs par phénomène restent en français (bibliothèque meteofrance-api 1.5.0) ;
- home-assistant/core#190721 : sur une installation NEUVE, les identifiants suivent la
  langue de HA et de nouveaux noms (« UV index », « Indice UV »…). Une installation
  d'avant garde ses identifiants après la mise à jour.

Les vrais modèles de packages/tab5_meteo_sources.yaml sont rendus ici (même imitation du
Jinja de HA que test_vigilance_vigie.py) : « Tab5 · weather sources » trouve les capteurs,
« Tab5 Weather warnings » en tire le niveau et les cases, et la poussée d'alerte
(packages/tab5_push.yaml) compose ce que reçoit la tablette. Ville et département
inventés ; attributs de la forme de sensor.py de l'intégration."""
import pytest

from tests.test_meteo_sans_meteo_france import Etat, Etats, _action, _environnement, _paquet, _rendre
from tests.test_vigilance_vigie import OPTIONS as OPTIONS_VIGIE

COULEURS = {"green": "Vert", "yellow": "Jaune", "orange": "Orange", "red": "Rouge"}
PHENOMENES = ["Vent violent", "Inondation", "Orages", "Pluie-inondation", "Neige-verglas", "Grand-froid",
              "Vagues-submersion", "Canicule", "Avalanches"]
TOUT_VERT = "|".join(["Vert"] * 11)
VILLE, AUTRE_VILLE = "ville_test", "autre_ville"

# Fin d'identifiant de chaque capteur : avant HA 2026.12 (toujours en anglais), puis sur une
# installation neuve de HA 2026.12 selon sa langue (traductions de l'intégration, 2026.12.3).
NOMS = {
    "ancienne": {"pluie": "next_rain", "vigilance": "weather_alert", "uv": "uv", "gel": "freeze_chance",
                 "neige": "snow_chance", "risque_pluie": "rain_chance", "nuages": "cloud_cover"},
    "en": {"pluie": "next_rain", "vigilance": "weather_alert", "uv": "uv_index", "gel": "frost_probability",
           "neige": "snow_probability", "risque_pluie": "rain_probability", "nuages": "cloud_cover"},
    "fr": {"pluie": "prochaine_pluie", "vigilance": "alerte_meteo", "uv": "indice_uv", "gel": "risque_de_gel",
           "neige": "risque_de_neige", "risque_pluie": "risque_de_pluie", "nuages": "couverture_nuageuse"},
    "de": {"pluie": "nachster_regen", "vigilance": "wetterwarnung", "uv": "uv_index", "gel": "frostwahrscheinlichkeit",
           "neige": "schneewahrscheinlichkeit", "risque_pluie": "regenwahrscheinlichkeit", "nuages": "bewolkung"},
}
CLES = {"pluie": "mf_pluie", "vigilance": "mf_vigilance", "uv": "mf_uv", "gel": "mf_gel", "neige": "mf_neige"}


def _entites_mf(noms, niveau="green", phenomenes=None, options=True, ville=VILLE, disponible=True, avec_vigilance=True):
    """Les entités d'une ville (un appareil), dans l'ordre de l'intégration : météo, UV,
    nuages, pluie, vigilance, probabilités. Indisponible, une entité ne garde que ses
    capacités (options), son unité et sa classe."""
    def etat(cle, valeur, attributs, **gardes):
        prefixe = f"sensor.{ville}_"
        if cle == "vigilance" and noms is NOMS["ancienne"]:
            prefixe = "sensor.99_"  # avant 2026.12 : le numéro du département
        return Etat(prefixe + noms[cle], valeur if disponible else "unavailable",
                    **(attributs if disponible else {}), **gardes)

    detail = dict.fromkeys(PHENOMENES, "Vert")
    detail.update(phenomenes or {})
    vigilance = etat("vigilance", niveau, detail, **({"options": list(COULEURS), "device_class": "enum"} if options else {}))
    return [
        Etat(f"weather.{ville}", "sunny" if disponible else "unavailable", temperature=12.0, humidity=70,
             supported_features=3),
        etat("uv", "4", {}, unit_of_measurement="UV index"),
        etat("nuages", "35", {}, unit_of_measurement="%"),
        etat("pluie", "unknown", {"forecast_time_ref": "2026-12-22T09:00:00+00:00",
                                  "1_hour_forecast": {"0 min": "Temps sec", "5 min": "Pluie faible"}},
             device_class="timestamp"),
        *([vigilance] if avec_vigilance else []),
        etat("risque_pluie", "60", {}, unit_of_measurement="%"),
        etat("neige", "20", {}, unit_of_measurement="%"),
        etat("gel", "10", {}, unit_of_measurement="%"),
    ]


# L'intégration Vigie à côté (HA en français) : elle a des capteurs au format EXACT de
# Météo-France (son ADR 0046, pour les cartes des autres) et deux autres aux mêmes options
# (« Vigilance aujourd'hui », « Vigilance demain »). Aucun n'est de l'intégration Météo-France.
PLUIE_VIGIE = {"forecast_time_ref": "2026-12-22T09:00:00+00:00", "1_hour_forecast": {"0 min": "Pluie forte"}}
VIGIE = [
    Etat("weather.vigie_lieu_test", "sunny", temperature=11.0, humidity=60, supported_features=3),
    Etat("sensor.vigie_lieu_test_vigilance_demain", "red", options=list(COULEURS), device_class="enum"),
    Etat("sensor.vigie_lieu_test_vigilance_meteo", "red", options=list(COULEURS), device_class="enum",
         **{"Vent violent": "Rouge"}),
    Etat("sensor.vigie_lieu_test_niveau_maximal", "red", options=OPTIONS_VIGIE, by_phenomenon={"wind": "red"},
         by_family={"wind": "red"}, device_class="enum"),
    Etat("sensor.vigie_lieu_test_prochaine_pluie", "unknown", device_class="timestamp", **PLUIE_VIGIE),
]


def _maison(entites, autres=(), choix="", listes=None):
    """« Tab5 · weather sources » puis « Tab5 Weather warnings », dans l'ordre où HA les
    calcule. `entites` : l'intégration Météo-France ; `autres` : le reste de la maison."""
    entites, autres = list(entites), list(autres)
    etats = Etats(autres + entites + [
        Etat("input_text.tab5_meteo_previsions", choix),
        Etat("input_select.tab5_source_pluie", "Météo-France"),
        Etat("input_select.tab5_source_vigilance", "Météo-France"),
        *[Etat(nom, valeur) for nom, valeur in (listes or {}).items()],
    ])
    env = _environnement(etats)
    mf = [e.entity_id for e in entites]
    vigie = [e.entity_id for e in autres if "vigie_" in e.entity_id]

    def appareil(e):
        if e in mf:
            # Le capteur du département est sur l'appareil de sa ville.
            return AUTRE_VILLE if AUTRE_VILLE in e else VILLE
        return "vigie" if e in vigie else None

    env.globals.update(
        integration_entities=lambda domaine: {"meteo_france": mf, "vigie": vigie}.get(domaine, []),
        device_id=appareil,
        # Une entrée par ville, dont le titre dit le département (le même).
        config_entry_id=lambda e: appareil(e) if e in mf else None,
        config_entry_attr=lambda entree, nom: {"domain": "meteo_france", "title": f"{entree} - Région Test (98) - FR"}[nom],
        device_entities=lambda d: [e for e in mf + vigie if d and appareil(e) == d],
    )
    blocs = _paquet("tab5_meteo_sources.yaml")["template"]
    bloc = next(b for b in blocs if any(c.get("unique_id") == "tab5_sources_meteo" for c in b.get("sensor", [])))
    variables = {}
    for nom, modele in bloc["variables"].items():
        variables[nom] = _rendre(env, modele, variables)
    capteur = bloc["sensor"][0]
    etats.ajouter(Etat("sensor.tab5_sources_meteo", _rendre(env, capteur["state"], variables),
                       **_rendre(env, capteur["attributes"], variables)))
    capteur = next(c for b in blocs for c in b.get("sensor", []) if c.get("unique_id") == "tab5_vigilance")
    vigilance = Etat("sensor.tab5_vigilance", _rendre(env, capteur["state"]), **_rendre(env, capteur["attributes"]))
    etats.ajouter(vigilance)
    return etats, env, vigilance


def _trouves(etats):
    return {cle: etats.attr("sensor.tab5_sources_meteo", attribut) for cle, attribut in CLES.items()}


def _attendus(langue, ville=VILLE):
    attendus = {cle: f"sensor.{ville}_{NOMS[langue][cle]}" for cle in CLES}
    if langue == "ancienne":
        attendus["vigilance"] = "sensor.99_weather_alert"
    return attendus


def _cases(**niveaux):
    noms = [p.replace("-", "_").replace(" ", "_") for p in PHENOMENES] + ["Brouillard", "Feux"]
    return "|".join(niveaux.get(n, "Vert") for n in noms)


# ─────────────────────────────────────────────────────────────────────────────
# 1. Le niveau : les quatre couleurs, dans les deux langues
# ─────────────────────────────────────────────────────────────────────────────

@pytest.mark.parametrize("mot, attendu", [*COULEURS.items(), *[(c, c) for c in COULEURS.values()]])
def test_les_quatre_couleurs_dans_les_deux_langues(mot, attendu):
    """`red` et `yellow` (HA 2026.12) donnaient « Vert » ; `Rouge` et `Jaune` (avant) restent lus."""
    anglais = mot in COULEURS
    entites = _entites_mf(NOMS["ancienne"], mot, {"Orages": attendu}, options=anglais)
    _, _, v = _maison(entites)
    assert (v.state, v.attributes["phenomenes"]) == (attendu, _cases(Orages=attendu))


def test_les_phenomenes_dans_les_deux_langues():
    """Les attributs sont en français aujourd'hui ; en anglais, la tablette recevrait un mot
    qu'elle peint en jaune quel que soit le niveau (vigilance_actives, tab5_parse.cpp)."""
    _, _, v = _maison(_entites_mf(NOMS["en"], "red", {"Vent violent": "red", "Canicule": "Orange", "Avalanches": None}))
    assert (v.state, v.attributes["phenomenes"]) == ("Rouge", _cases(Vent_violent="Rouge", Canicule="Orange"))


# ─────────────────────────────────────────────────────────────────────────────
# 2. Un niveau inconnu n'est pas un vrai « Vert »
# ─────────────────────────────────────────────────────────────────────────────

@pytest.mark.parametrize("langue", ["ancienne", "fr", "en"])
def test_capteur_indisponible_niveau_inconnu(langue):
    """Indisponible : « unknown » (les alertes gardent alors une vigilance en cours « dans le
    doute », tests/test_alertes_ha.py), le capteur reste trouvé, et la tablette reçoit
    toujours un payload de son contrat, qui n'a pas de niveau inconnu."""
    etats, env, v = _maison(_entites_mf(NOMS[langue], disponible=False))
    assert _trouves(etats) == _attendus(langue)
    assert (v.state, v.attributes["phenomenes"]) == ("unknown", TOUT_VERT)
    etats.ajouter(Etat("sensor.tab5_pluie_dans_l_heure", "@0,0"))
    action = _action(_paquet("tab5_push.yaml"), "esphome.{{ tablette }}_tab5_maj_alerte_meteo_france")
    assert _rendre(env, action["data"]["payload"]) == "@0,0|Vert|" + TOUT_VERT


@pytest.mark.parametrize("niveau", ["unknown", "purple"])
def test_niveau_illisible_le_pire_des_phenomenes(niveau):
    """État illisible mais phénomènes connus : le plus fort d'entre eux."""
    _, _, v = _maison(_entites_mf(NOMS["fr"], niveau, {"Orages": "Jaune", "Inondation": "Orange"}))
    assert (v.state, v.attributes["phenomenes"]) == ("Orange", _cases(Orages="Jaune", Inondation="Orange"))
    _, _, v = _maison(_entites_mf(NOMS["fr"], niveau))
    assert v.state == "Vert"


def test_sans_l_integration_toujours_vert():
    """Météo-France est le premier choix de la liste : sans l'intégration, pas de vigilance
    et rien d'inconnu à signaler (comme « None »), même avec Vigie à côté."""
    for autres in ([], VIGIE):
        etats, _, v = _maison([], autres)
        assert set(_trouves(etats).values()) == {""}
        assert (v.state, v.attributes["phenomenes"]) == ("Vert", TOUT_VERT)


def test_sans_l_integration_un_capteur_au_meme_format_garde_le_bon_niveau():
    """Repli d'avant, gardé : sans l'intégration, un `*_weather_alert` au format de Météo-France
    (modèle fait à la main, ou « Weather alert » de Vigie quand HA est en anglais) est lu ;
    ses cases s'affichaient déjà, son niveau (`red`) donnait « Vert »."""
    alerte = Etat("sensor.vigie_home_weather_alert", "red", options=list(COULEURS), **{"Vent violent": "Rouge"})
    demain = Etat("sensor.vigie_home_vigilance_tomorrow", "yellow", options=list(COULEURS))
    etats, _, v = _maison([], [demain, alerte])
    assert _trouves(etats)["vigilance"] == "sensor.vigie_home_weather_alert"
    assert (v.state, v.attributes["phenomenes"]) == ("Rouge", _cases(Vent_violent="Rouge"))


# ─────────────────────────────────────────────────────────────────────────────
# 3. Les capteurs sont trouvés, quels que soient l'âge et la langue de l'installation
# ─────────────────────────────────────────────────────────────────────────────

@pytest.mark.parametrize("autres", [[], VIGIE], ids=["seule", "avec Vigie"])
@pytest.mark.parametrize("langue, options", [("ancienne", False), ("ancienne", True), ("fr", True), ("en", True)],
                         ids=["HA 2026.11", "mise à jour vers 2026.12", "neuve en français", "neuve en anglais"])
def test_capteurs_trouves(langue, options, autres):
    etats, _, v = _maison(_entites_mf(NOMS[langue], "yellow" if options else "Jaune", options=options), autres,
                          choix=f"weather.{VILLE}")
    assert _trouves(etats) == _attendus(langue)
    assert etats("sensor.tab5_sources_meteo").startswith("Météo-France")
    assert v.state == "Jaune"


def test_autre_langue_au_contenu():
    """HA dans une autre langue : pluie, vigilance et UV se reconnaissent à leur contenu, même
    au démarrage (indisponibles) ; gel et neige, deux pourcentages sans autre signe, se
    choisissent dans le blueprint."""
    for disponible in (True, False):
        etats, _, _ = _maison(_entites_mf(NOMS["de"], disponible=disponible))
        assert _trouves(etats) == dict(_attendus("de"), gel="", neige=""), disponible


def test_capteur_renomme_par_l_utilisateur():
    noms = dict(NOMS["fr"], pluie="averse", vigilance="danger", uv="soleil")
    etats, _, v = _maison(_entites_mf(noms, "red"))
    assert (_trouves(etats)["pluie"], _trouves(etats)["vigilance"], _trouves(etats)["uv"]) == (
        f"sensor.{VILLE}_averse", f"sensor.{VILLE}_danger", f"sensor.{VILLE}_soleil")
    assert v.state == "Rouge"


@pytest.mark.parametrize("langue", ["ancienne", "fr", "en"])
def test_deux_villes_celle_de_la_meteo_choisie(langue):
    """La ville choisie d'abord ; le capteur de vigilance d'un département partagé, posé sur
    l'appareil de l'autre ville, est trouvé quand même. UV, gel et neige jamais d'une autre
    ville que la sienne."""
    entites = (_entites_mf(NOMS[langue], "red")
               + _entites_mf(NOMS[langue], ville=AUTRE_VILLE, avec_vigilance=False))
    etats, _, v = _maison(entites, choix=f"weather.{AUTRE_VILLE}")
    assert _trouves(etats) == dict(_attendus(langue, AUTRE_VILLE), vigilance=_attendus(langue)["vigilance"])
    assert v.state == "Rouge"
    sans_uv = [e for e in entites if e.entity_id != f"sensor.{AUTRE_VILLE}_{NOMS[langue]['uv']}"]
    etats, _, _ = _maison(sans_uv, choix=f"weather.{AUTRE_VILLE}")
    assert _trouves(etats)["uv"] == ""


def test_capteurs_choisis_a_la_main_priment():
    """Un capteur de vigilance choisi, aux couleurs de Météo-France, est lu comme le sien."""
    listes = {"input_text.tab5_meteo_uv": "sensor.mon_uv",
              "input_text.tab5_meteo_vigilance": "sensor.vigie_lieu_test_vigilance_demain"}
    etats, _, v = _maison(_entites_mf(NOMS["fr"]), VIGIE + [Etat("sensor.mon_uv", "9")],
                          choix=f"weather.{VILLE}", listes=listes)
    assert _trouves(etats) == dict(_attendus("fr"), uv="sensor.mon_uv",
                                   vigilance="sensor.vigie_lieu_test_vigilance_demain")
    assert v.state == "Rouge"
