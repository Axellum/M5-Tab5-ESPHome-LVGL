# -*- coding: utf-8 -*-
"""Météo choisie dans le blueprint « Tab5 — emplacements » (discussion #278, 03/10/2026 :
« I think user can be able to choose forecast easily via blueprint implementation like
room entities »).

La section « Météo » du blueprint (météo des prévisions, source de la pluie dans l'heure,
source des vigilances) ne remplace pas les listes « Tab5 · … » de
packages/tab5_meteo_sources.yaml : remplie, elle ÉCRIT son choix dans ces listes, qui
restent la seule source lue par les capteurs et les poussées. Ce fichier le prouve en
rendant les VRAIS modèles (même imitation du Jinja de HA que test_tuiles_blueprint.py et
test_meteo_sans_meteo_france.py) :

- champ vide : rien n'est écrit, à aucun déclencheur, et le passage s'arrête aux
  conditions ; la poussée lit le choix de la liste, comme avant ;
- champ rempli : à l'enregistrement et au démarrage de HA, le blueprint écrit son choix
  dans la liste ; la chaîne du package (sources météo → Tab5 Weather → poussée complète,
  pluie, vigilances) suit ce choix sans autre réglage ;
- une liste changée à la main revient au choix du blueprint (avec une notification) ;
  changée par une automatisation, elle n'est pas reprise : jamais de ping-pong.

Le job « Installation dans un HA neuf » refait le parcours dans un vrai Home Assistant
(verifier_meteo_du_blueprint dans tools/installation_ha/verifier_installation.py)."""
import yaml

from tests.test_meteo_sans_meteo_france import Etat as EtatPaquet
from tests.test_meteo_sans_meteo_france import Etats as EtatsPaquet
from tests.test_meteo_sans_meteo_france import _environnement as _env_paquet
from tests.test_meteo_sans_meteo_france import _paquet, _parcourir, _poussee
from tests.test_meteo_sans_meteo_france import _rendre as _rendre_paquet
from tests.test_tuiles_blueprint import Etat, Passage, _blueprint, _chercher, _entrees, _evenement, _maison

# Deux météos inventées : la liste est réglée sur la première, le blueprint choisit la seconde.
VILLE = "weather.ville_test"
AUTRE = "weather.autre_test"
LISTE_METEO = "input_text.tab5_meteo_previsions"
LISTE_PLUIE = "input_select.tab5_source_pluie"
LISTE_VIGILANCE = "input_select.tab5_source_vigilance"
LISTE_SEUIL = "input_select.tab5_alertes_vigilance"
# Capteurs choisis à la main (30/11/2026) : champ du blueprint → input_text du package.
CAPTEURS = {
    "meteo_pluie_capteur": "input_text.tab5_meteo_pluie_mf",
    "meteo_pluie_zone": "input_text.tab5_meteo_zone",
    "meteo_vigilance_capteur": "input_text.tab5_meteo_vigilance",
    "meteo_uv": "input_text.tab5_meteo_uv",
    "meteo_gel": "input_text.tab5_meteo_gel",
    "meteo_neige": "input_text.tab5_meteo_neige",
    "meteo_normale": "input_text.tab5_meteo_normale",
}


def _options(nom):
    fichier = "tab5_alerts.yaml" if nom == "tab5_alertes_vigilance" else "tab5_meteo_sources.yaml"
    return _paquet(fichier)["input_select"][nom]["options"]


class _Contexte:
    """Contexte d'un état de HA : user_id pour une personne (interface, API), parent_id
    pour une automatisation ou un script lancé par elle."""

    def __init__(self, user_id=None, parent_id=None):
        self.user_id = user_id
        self.parent_id = parent_id
        self.id = "ctx"


def _etat(entite, etat, contexte=None, **attributs):
    e = Etat(entite, etat, **attributs)
    e.context = contexte or _Contexte()
    return e


def _maison_meteo(meteo=VILLE, pluie="Météo-France", vigilance="Météo-France"):
    """La maison de test_tuiles_blueprint.py, deux météos et les listes du package."""
    return _maison() + [
        _etat(VILLE, "sunny", friendly_name="Ville", temperature=21.0, humidity=40, supported_features=3),
        _etat(AUTRE, "rainy", friendly_name="Autre", temperature=12.5, humidity=88, supported_features=1),
        _etat(LISTE_METEO, meteo),
        _etat(LISTE_PLUIE, pluie, options=_options("tab5_source_pluie")),
        _etat(LISTE_VIGILANCE, vigilance, options=_options("tab5_source_vigilance")),
        _etat(LISTE_SEUIL, "Yellow", options=_options("tab5_alertes_vigilance")),
    ] + [_etat(liste, "") for liste in CAPTEURS.values()]


def _liste_changee(entite, avant, apres, par_une_personne):
    contexte = _Contexte(user_id="u1") if par_une_personne else _Contexte(parent_id="p1")
    return {"id": "meteo_liste", "platform": "state", "entity_id": entite,
            "from_state": _etat(entite, avant), "to_state": _etat(entite, apres, contexte)}


RECHARGEMENT = {"id": "meteo_rechargement", "platform": "event", "event": {"data": {}}}
DEMARRAGE = {"id": "meteo_demarrage", "platform": "homeassistant", "event": "start"}
REMPLI = {"meteo_previsions": AUTRE, "meteo_pluie": "Open-Meteo", "meteo_vigilance": "Aucune"}


def _branche(p):
    """Alias de la branche du choose principal que prend ce passage (None : default)."""
    choose = _chercher(p.corps["actions"], lambda d: any(
        (b.get("alias") or "").startswith("Météo choisie dans le blueprint") for b in d.get("choose", [])))
    for b in choose["choose"]:
        if p.modele(b["conditions"]):
            return b["alias"]
    return None


def _ecrire(p):
    """Ce que ferait la branche météo : chaque écriture appliquée à l'état de la liste."""
    for e in p["meteo_a_ecrire"]:
        p.etats.d[e["entite"]].state = e["valeur"]
    return p.etats


def _chaine(etats_bp):
    """La chaîne du package rendue sur ces états : « Tab5 · weather sources », « Tab5 Weather »,
    la source effective de la pluie et celle des vigilances, puis les variables de la
    poussée complète (packages/tab5_push.yaml)."""
    etats = EtatsPaquet([EtatPaquet(e.entity_id, e.state, **e.attributes) for e in etats_bp.d.values()
                         if e.entity_id.split(".")[0] in ("weather", "input_text", "input_select",
                                                          "sensor", "binary_sensor", "zone")])
    env = _env_paquet(etats)
    blocs = _paquet("tab5_meteo_sources.yaml")["template"]

    def bloc_de(unique_id):
        return next(b for b in blocs if any(c.get("unique_id") == unique_id for c in b.get("sensor", [])))

    bloc = bloc_de("tab5_sources_meteo")
    variables = {}
    for nom, modele in bloc["variables"].items():
        variables[nom] = _rendre_paquet(env, modele, variables)
    capteur = bloc["sensor"][0]
    etats.ajouter(EtatPaquet("sensor.tab5_sources_meteo", _rendre_paquet(env, capteur["state"], variables),
                             **_rendre_paquet(env, capteur["attributes"], variables)))
    capteur = next(c for c in bloc_de("tab5_meteo")["sensor"] if c.get("unique_id") == "tab5_meteo")
    etats.ajouter(EtatPaquet("sensor.tab5_meteo", _rendre_paquet(env, capteur["state"]),
                             **_rendre_paquet(env, capteur["attributes"])))
    pluie = _rendre_paquet(env, bloc_de("tab5_pluie_dans_l_heure")["variables"]["source"],
                           {"mf_pluie": etats.attr("sensor.tab5_sources_meteo", "mf_pluie") or ""})
    vigilance = next(c for c in bloc_de("tab5_vigilance")["sensor"] if c.get("unique_id") == "tab5_vigilance")
    vigilance = _rendre_paquet(env, vigilance["attributes"]["source"])
    variables_pluie = bloc_de("tab5_pluie_dans_l_heure")["variables"]
    lieu = (_rendre_paquet(env, variables_pluie["lat"]), _rendre_paquet(env, variables_pluie["lon"]))
    auto, contexte = _poussee(etats, env)
    cibles = [_rendre_paquet(env, n["target"]["entity_id"], contexte) for n in _parcourir(auto["actions"])
              if n.get("action") == "weather.get_forecasts"]
    actuelle = next(n for n in _parcourir(_paquet("tab5_push.yaml"))
                    if n.get("action") == "esphome.{{ tablette }}_tab5_maj_meteo_actuelle")
    return {"meteo": contexte["meteo"], "cibles": cibles, "actuelle": _rendre_paquet(env, actuelle["data"]),
            "pluie": pluie, "vigilance": vigilance, "lieu": lieu,
            "sources": etats["sensor.tab5_sources_meteo"].attributes,
            "probabilites": {k: etats.attr("sensor.tab5_meteo", k) for k in ("uv", "gel", "neige")}}


# ─────────────────────────────────────────────────────────────────────────────
# Les entrées
# ─────────────────────────────────────────────────────────────────────────────

def test_section_meteo_et_options_egales_aux_listes_du_package():
    bp = _blueprint()
    section = bp["blueprint"]["input"]["meteo"]
    assert set(section["input"]) == {"meteo_previsions", "meteo_pluie", "meteo_vigilance",
                                     "meteo_vigilance_seuil"} | set(CAPTEURS)
    # « français · english », et la description en deux paragraphes, comme les autres.
    assert " · " in section["name"] and "\n\nOptional." in section["description"]
    previsions = section["input"]["meteo_previsions"]
    assert previsions["default"] == []
    assert previsions["selector"]["entity"]["filter"] == [{"domain": "weather"}]
    for entree, liste in (("meteo_pluie", "tab5_source_pluie"), ("meteo_vigilance", "tab5_source_vigilance"),
                          ("meteo_vigilance_seuil", "tab5_alertes_vigilance")):
        e = section["input"][entree]
        assert " · " in e["name"], entree
        options = e["selector"]["select"]["options"]
        # « Aucune » reste la valeur de l'entrée (automatisations déjà enregistrées) : le
        # blueprint l'écrit « None » dans la liste, aux options anglaises depuis le 24/10/2026.
        assert [{"Aucune": "None"}.get(o["value"], o["value"]) for o in options] == ["liste"] + _options(liste), entree
        assert e["default"] == "liste", entree
        # « Celle de la liste » nomme la liste du package qu'elle laisse décider.
        fichier = "tab5_alerts.yaml" if liste == "tab5_alertes_vigilance" else "tab5_meteo_sources.yaml"
        assert _paquet(fichier)["input_select"][liste]["name"].split(" · ")[1] in options[0]["label"]
    # Les capteurs : un sélecteur d'entité vide par défaut, et l'input_text où il est écrit
    # existe dans le package, sans `initial` (HA garde le choix au redémarrage).
    textes = _paquet("tab5_meteo_sources.yaml")["input_text"]
    cles = {"meteo_pluie_capteur": "pluie_mf", "meteo_pluie_zone": "zone", "meteo_vigilance_capteur": "vigilance_capteur"}
    assert bp["variables"]["meteo_entites"] == {"previsions": LISTE_METEO, **{
        cles.get(entree, entree.removeprefix("meteo_")): liste for entree, liste in CAPTEURS.items()}}
    for entree, liste in CAPTEURS.items():
        e = section["input"][entree]
        assert " · " in e["name"] and "\n\n" in e["description"], entree
        assert e["default"] == [] and "entity" in e["selector"], entree
        cle = liste.split(".")[1]
        assert cle in textes and "initial" not in textes[cle], cle
        assert textes[cle]["name"].startswith("Tab5 · chosen "), cle
    assert section["input"]["meteo_pluie_zone"]["selector"]["entity"]["filter"] == [{"domain": "zone"}]
    assert set(section["input"]) <= set(_entrees(bp))


def test_declencheurs_de_la_meteo():
    bp = _blueprint()
    meteo = [t for t in bp["triggers"] if t["id"].startswith("meteo_")]
    assert [t["id"] for t in meteo] == bp["variables"]["meteo_declencheurs"]
    par_id = {t["id"]: t for t in meteo}
    assert par_id["meteo_rechargement"] == {"trigger": "event", "event_type": "automation_reloaded",
                                            "id": "meteo_rechargement"}
    assert par_id["meteo_demarrage"] == {"trigger": "homeassistant", "event": "start", "id": "meteo_demarrage"}
    # L'état seulement (`to: ~`), des trois listes que lisent les capteurs du package.
    assert par_id["meteo_liste"]["to"] is None
    assert par_id["meteo_liste"]["entity_id"] == [LISTE_METEO, LISTE_PLUIE, LISTE_VIGILANCE, LISTE_SEUIL,
                                                  *CAPTEURS.values()]
    lues = yaml.safe_dump(_paquet("tab5_meteo_sources.yaml")) + yaml.safe_dump(_paquet("tab5_alerts.yaml"))
    for liste in par_id["meteo_liste"]["entity_id"]:
        assert liste in lues, liste


# ─────────────────────────────────────────────────────────────────────────────
# Champ vide : comportement inchangé
# ─────────────────────────────────────────────────────────────────────────────

def test_champ_vide_rien_n_est_ecrit():
    for declencheur in (RECHARGEMENT, DEMARRAGE, _liste_changee(LISTE_METEO, VILLE, AUTRE, True),
                        _liste_changee(LISTE_PLUIE, "Météo-France", "DWD", True)):
        p = Passage({}, _maison_meteo(), declencheur)
        assert p["meteo_a_ecrire"] == [], declencheur["id"]
        assert not p.conditions(), f"{declencheur['id']} : le passage devait s'arrêter aux conditions"
    # « liste » explicite = vide.
    p = Passage({"meteo_pluie": "liste", "meteo_vigilance": "liste", "meteo_previsions": []},
                _maison_meteo(), RECHARGEMENT)
    assert p["meteo_a_ecrire"] == []


def test_champ_vide_la_poussee_lit_la_liste():
    p = Passage({}, _maison_meteo(meteo=VILLE, pluie="DWD", vigilance="CAP Alerts"), RECHARGEMENT)
    chaine = _chaine(_ecrire(p))
    assert chaine["meteo"] == VILLE
    assert chaine["cibles"] and set(chaine["cibles"]) == {VILLE}
    assert chaine["actuelle"]["condition"] == "sunny"
    assert (chaine["pluie"], chaine["vigilance"]) == ("DWD", "CAP Alerts")


def test_les_autres_declencheurs_n_ecrivent_jamais():
    """Connexion, mesures, demande des zones : la météo n'y est pas écrite, même remplie."""
    for declencheur in (_evenement("connexion"), {"id": "mesures", "platform": "time_pattern"},
                        {"id": "demarrage_ha", "platform": "homeassistant", "event": "start"}):
        p = Passage(REMPLI, _maison_meteo(), declencheur)
        assert p["meteo_a_ecrire"] == [], declencheur["id"]
        assert _branche(p) != "Météo choisie dans le blueprint : l'écrire dans les listes « Tab5 · … »"


# ─────────────────────────────────────────────────────────────────────────────
# Champ rempli : écrit dans la liste, et la poussée suit
# ─────────────────────────────────────────────────────────────────────────────

def test_champ_rempli_ecrit_a_l_enregistrement_et_au_demarrage():
    for declencheur in (RECHARGEMENT, DEMARRAGE):
        p = Passage(REMPLI, _maison_meteo(), declencheur)
        assert p["meteo_a_ecrire"] == [{"entite": LISTE_METEO, "valeur": AUTRE},
                                       {"entite": LISTE_PLUIE, "valeur": "Open-Meteo"},
                                       {"entite": LISTE_VIGILANCE, "valeur": "None"}], declencheur["id"]
        assert p.conditions(), declencheur["id"]
        assert _branche(p) == "Météo choisie dans le blueprint : l'écrire dans les listes « Tab5 · … »"


def test_champ_rempli_meme_sans_tablette_connectee():
    """Les listes suivent le blueprint même tablette éteinte (les autres déclencheurs de HA
    s'arrêtent alors à la garde « tablette connectée »)."""
    from tests.test_tuiles_blueprint import _tablette

    hors_ligne = _tablette("3.2.0 (ESPHome 2026.9.0)", connectee=False)
    assert Passage(REMPLI, _maison_meteo(), RECHARGEMENT, hors_ligne).conditions()
    assert not Passage(REMPLI, _maison_meteo(), {"id": "rechargement", "platform": "event",
                                                 "event": {"data": {}}}, hors_ligne).conditions()


def test_champ_rempli_la_poussee_suit_le_choix():
    avant = _chaine(Passage({}, _maison_meteo(), RECHARGEMENT).etats)
    assert avant["meteo"] == VILLE
    p = Passage(REMPLI, _maison_meteo(), RECHARGEMENT)
    chaine = _chaine(_ecrire(p))
    assert chaine["meteo"] == AUTRE
    assert chaine["cibles"] and set(chaine["cibles"]) == {AUTRE}
    assert chaine["actuelle"] == {"condition": "rainy", "temperature": 12.5, "humidite": 88.0}
    # « none » : l'attribut ne rend jamais « None », que HA relirait comme le None de Python.
    assert (chaine["pluie"], chaine["vigilance"]) == ("Open-Meteo", "none")


def test_deja_a_jour_rien_a_ecrire():
    p = Passage(REMPLI, _maison_meteo(meteo=AUTRE, pluie="Open-Meteo", vigilance="None"), RECHARGEMENT)
    assert p["meteo_a_ecrire"] == []
    assert not p.conditions()


def test_seulement_les_champs_remplis():
    p = Passage({"meteo_vigilance": "DWD"}, _maison_meteo(), DEMARRAGE)
    assert p["meteo_a_ecrire"] == [{"entite": LISTE_VIGILANCE, "valeur": "DWD"}]


def test_aucune_du_blueprint_suit_les_options_de_la_liste():
    """L'entrée garde « Aucune » ; la liste dit « None » depuis le 24/10/2026, « Aucune »
    avant : le blueprint écrit l'option que la liste a."""
    p = Passage({"meteo_vigilance": "Aucune"}, _maison_meteo(), DEMARRAGE)
    assert p["meteo_a_ecrire"] == [{"entite": LISTE_VIGILANCE, "valeur": "None"}]
    etats = _maison_meteo()
    ancienne = next(e for e in etats if e.entity_id == LISTE_VIGILANCE)
    ancienne.attributes["options"] = ["Météo-France", "MeteoAlarm", "DWD", "CAP Alerts", "Aucune"]
    p = Passage({"meteo_vigilance": "Aucune"}, etats, DEMARRAGE)
    assert p["meteo_a_ecrire"] == [{"entite": LISTE_VIGILANCE, "valeur": "Aucune"}]


def test_meteo_absente_ou_package_absent_rien_d_ecrit():
    # Météo choisie qui n'existe pas (encore) : la liste et son repli restent.
    p = Passage({"meteo_previsions": "weather.disparue"}, _maison_meteo(), RECHARGEMENT)
    assert p["meteo_a_ecrire"] == []
    # Sans le package : aucune liste, rien à écrire (et pas d'action vers une entité absente).
    sans = [e for e in _maison_meteo() if not e.entity_id.startswith(("input_text.tab5_", "input_select.tab5_"))]
    p = Passage(REMPLI, sans, RECHARGEMENT)
    assert p["meteo_a_ecrire"] == []
    # Option que la liste n'a pas (package plus ancien) : rien.
    etats = _maison_meteo()
    next(e for e in etats if e.entity_id == LISTE_PLUIE).attributes["options"] = ["Météo-France", "Aucune"]
    p = Passage({"meteo_pluie": "Open-Meteo"}, etats, RECHARGEMENT)
    assert p["meteo_a_ecrire"] == []


# ─────────────────────────────────────────────────────────────────────────────
# Qui prime : le blueprint rempli ; une liste changée à la main y revient
# ─────────────────────────────────────────────────────────────────────────────

def test_liste_changee_a_la_main_revient_au_blueprint_avec_une_notification():
    declencheur = _liste_changee(LISTE_METEO, AUTRE, VILLE, par_une_personne=True)
    p = Passage(REMPLI, _maison_meteo(meteo=VILLE, pluie="Open-Meteo", vigilance="None"), declencheur)
    assert p["meteo_a_ecrire"] == [{"entite": LISTE_METEO, "valeur": AUTRE}]
    assert p.conditions()
    assert _branche(p) == "Météo choisie dans le blueprint : l'écrire dans les listes « Tab5 · … »"
    branche = _chercher(p.corps["actions"], lambda d: (d.get("alias") or "").startswith("Météo choisie"))
    notification = next(n for n in branche["sequence"] if "if" in n)
    assert p.modele(notification["if"]) is True
    assert notification["then"][0]["action"] == "persistent_notification.create"
    assert notification["then"][0]["data"]["notification_id"] == "tab5_meteo_blueprint"


def test_pas_de_notification_a_l_enregistrement():
    p = Passage(REMPLI, _maison_meteo(), RECHARGEMENT)
    branche = _chercher(p.corps["actions"], lambda d: (d.get("alias") or "").startswith("Météo choisie"))
    notification = next(n for n in branche["sequence"] if "if" in n)
    assert p.modele(notification["if"]) is False


def test_pas_de_ping_pong_entre_deux_automatisations():
    """L'écriture d'une automatisation (celle-ci, ou celle d'une autre tablette réglée
    autrement) n'a pas de user_id : elle n'est jamais reprise."""
    declencheur = _liste_changee(LISTE_METEO, AUTRE, VILLE, par_une_personne=False)
    p = Passage(REMPLI, _maison_meteo(meteo=VILLE, pluie="Open-Meteo", vigilance="None"), declencheur)
    assert p["meteo_a_ecrire"] == []
    assert not p.conditions()
    # Sa propre écriture, relue : déjà à jour, rien non plus.
    declencheur = _liste_changee(LISTE_METEO, VILLE, AUTRE, par_une_personne=True)
    p = Passage(REMPLI, _maison_meteo(meteo=AUTRE, pluie="Open-Meteo", vigilance="None"), declencheur)
    assert p["meteo_a_ecrire"] == []


def test_liste_supprimee_rien():
    declencheur = _liste_changee(LISTE_METEO, VILLE, AUTRE, par_une_personne=True)
    declencheur["to_state"] = None
    p = Passage(REMPLI, _maison_meteo(), declencheur)
    assert p["meteo_a_ecrire"] == []


def test_none_ecrit_par_select_last():
    """« None », dernière option des deux listes : écrit par input_select.select_last, jamais
    par un « option: {{ … }} » que HA relirait comme le None de Python (HA 2026.10,
    Template._parse_result ; l'action refuserait l'option)."""
    for liste in ("tab5_source_pluie", "tab5_source_vigilance"):
        assert _options(liste)[-1] == "None", liste
    bp = _blueprint()
    branche = _chercher(bp["actions"], lambda d: (d.get("alias") or "").startswith("Météo choisie"))
    ecrire = branche["sequence"][0]["repeat"]["sequence"][0]["else"][0]
    assert ecrire["if"] == "{{ repeat.item.valeur == 'None' }}"
    assert [a["action"] for a in ecrire["then"]] == ["input_select.select_last"]
    assert ecrire["else"][0]["action"] == "input_select.select_option"



# ─────────────────────────────────────────────────────────────────────────────
# Seuil des alertes et capteurs choisis à la main (30/11/2026)
# ─────────────────────────────────────────────────────────────────────────────

UV = "sensor.indice_uv_test"
GEL = "sensor.gel_test"
NEIGE = "sensor.neige_test"
NORMALE = "sensor.lieu_test_ecart_normale"
VIGIE_NIVEAU = "sensor.lieu_test_niveau"
# Un second lieu Vigie : la détection prend le premier, le blueprint choisit celui-ci.
NORMALE_AUTRE = "sensor.autre_lieu_ecart_normale"
VIGIE_AUTRE = "sensor.autre_lieu_niveau"
ZONE = "zone.chalet_test"


def _maison_capteurs():
    return _maison_meteo(vigilance="Vigie") + [
        _etat(UV, "6"), _etat(GEL, "40"), _etat(NEIGE, "70"),
        _etat(NORMALE, "2.5", verdict="above_normal", normal_max_c=9.0),
        _etat(VIGIE_NIVEAU, "orange", options=["none", "yellow", "orange", "red"]),
        _etat(NORMALE_AUTRE, "-1.0", verdict="below_normal", normal_max_c=4.0),
        _etat(VIGIE_AUTRE, "yellow", options=["none", "yellow", "orange", "red"]),
        _etat(ZONE, "0", latitude=45.92, longitude=6.87),
        _etat("zone.home", "1", latitude=48.85, longitude=2.35),
    ]


CAPTEURS_REMPLIS = {"meteo_uv": UV, "meteo_gel": GEL, "meteo_neige": NEIGE, "meteo_normale": NORMALE_AUTRE,
                    "meteo_vigilance_capteur": VIGIE_AUTRE, "meteo_pluie_zone": ZONE}


def test_seuil_ecrit_dans_la_liste_des_alertes():
    p = Passage({"meteo_vigilance_seuil": "Orange"}, _maison_meteo(), RECHARGEMENT)
    assert p["meteo_a_ecrire"] == [{"entite": LISTE_SEUIL, "valeur": "Orange"}]
    # « Aucune » (jamais d'alerte) : l'option « None » de la liste, écrite par select_last.
    p = Passage({"meteo_vigilance_seuil": "Aucune"}, _maison_meteo(), RECHARGEMENT)
    assert p["meteo_a_ecrire"] == [{"entite": LISTE_SEUIL, "valeur": "None"}]
    assert _options("tab5_alertes_vigilance")[-1] == "None"
    # Déjà réglé : rien.
    p = Passage({"meteo_vigilance_seuil": "Yellow"}, _maison_meteo(), RECHARGEMENT)
    assert p["meteo_a_ecrire"] == []


def test_capteurs_ecrits_dans_leurs_listes():
    p = Passage(CAPTEURS_REMPLIS, _maison_capteurs(), DEMARRAGE)
    assert {e["entite"]: e["valeur"] for e in p["meteo_a_ecrire"]} == {
        "input_text.tab5_meteo_uv": UV, "input_text.tab5_meteo_gel": GEL, "input_text.tab5_meteo_neige": NEIGE,
        "input_text.tab5_meteo_normale": NORMALE_AUTRE, "input_text.tab5_meteo_vigilance": VIGIE_AUTRE,
        "input_text.tab5_meteo_zone": ZONE}
    assert p.conditions()
    # Capteur choisi qui n'existe pas : rien d'écrit, la détection reste.
    p = Passage({"meteo_uv": "sensor.disparu"}, _maison_capteurs(), DEMARRAGE)
    assert p["meteo_a_ecrire"] == []
    # Package plus ancien, sans ces listes : rien non plus.
    sans = [e for e in _maison_capteurs() if e.entity_id not in CAPTEURS.values()]
    assert Passage(CAPTEURS_REMPLIS, sans, DEMARRAGE)["meteo_a_ecrire"] == []


def test_capteurs_vides_la_detection_reste():
    chaine = _chaine(Passage({}, _maison_capteurs(), RECHARGEMENT).etats)
    sources = chaine["sources"]
    assert (sources["mf_uv"], sources["mf_gel"], sources["mf_neige"]) == ("", "", "")
    # Le premier lieu Vigie, reconnu à ses attributs (sans l'intégration, le niveau
    # maximal ne l'est qu'à by_phenomenon et by_family, absents ici : « »).
    assert (sources["vigie_normale"], sources["vigie"]) == (NORMALE, "")
    assert sources["zone"] == "zone.home"
    assert chaine["lieu"] == (48.85, 2.35)
    # Aucun capteur : inconnu, jamais un 0 inventé (24/12/2026).
    assert chaine["probabilites"] == {"uv": None, "gel": None, "neige": None}


def test_capteurs_choisis_la_chaine_les_lit():
    p = Passage(CAPTEURS_REMPLIS, _maison_capteurs(), RECHARGEMENT)
    chaine = _chaine(_ecrire(p))
    sources = chaine["sources"]
    assert (sources["mf_uv"], sources["mf_gel"], sources["mf_neige"]) == (UV, GEL, NEIGE)
    assert sources["vigie_normale"] == NORMALE_AUTRE
    # Un capteur « niveau maximal » de Vigie : il vaut pour la source Vigie seulement.
    assert sources["vigie"] == VIGIE_AUTRE and sources["mf_vigilance"] == "" and sources["meteoalarm"] == ""
    # La pluie part aux coordonnées de la zone choisie.
    assert sources["zone"] == ZONE and chaine["lieu"] == (45.92, 6.87)
    assert chaine["probabilites"] == {"uv": 6, "gel": 40, "neige": 70}


def test_capteur_de_vigilance_selon_sa_forme():
    """Le capteur choisi va à la source qui lui ressemble : binary_sensor → MeteoAlarm,
    autre capteur → Météo-France (« Weather alert »)."""
    alerte, dept = "binary_sensor.alerte_test", "sensor.dept_test_weather_alert"
    etats = _maison_capteurs() + [_etat(alerte, "off"), _etat(dept, "Jaune", Orages="Jaune")]
    for capteur, attendu in ((alerte, "meteoalarm"), (dept, "mf_vigilance")):
        p = Passage({"meteo_vigilance_capteur": capteur}, list(etats), RECHARGEMENT)
        sources = _chaine(_ecrire(p))["sources"]
        assert sources[attendu] == capteur, capteur
        assert [k for k in ("meteoalarm", "mf_vigilance", "vigie") if sources[k] == capteur] == [attendu]


def test_liste_tapee_a_la_main_qui_n_est_pas_une_entite():
    etats = _maison_capteurs()
    for e in etats:
        if e.entity_id == "input_text.tab5_meteo_uv":
            e.state = "sensor"          # sans point : pas une entité
        if e.entity_id == "input_text.tab5_meteo_zone":
            e.state = "zone.inconnue"   # zone absente
    sources = _chaine(Passage({}, etats, RECHARGEMENT).etats)["sources"]
    assert sources["mf_uv"] == "" and sources["zone"] == "zone.home"


def test_capteur_choisi_puis_liste_changee_a_la_main_y_revient():
    etats = _maison_capteurs()
    declencheur = _liste_changee("input_text.tab5_meteo_uv", UV, "sensor.autre", par_une_personne=True)
    next(e for e in etats if e.entity_id == "input_text.tab5_meteo_uv").state = "sensor.autre"
    p = Passage({"meteo_uv": UV}, etats, declencheur)
    assert p["meteo_a_ecrire"] == [{"entite": "input_text.tab5_meteo_uv", "valeur": UV}]
    branche = _chercher(p.corps["actions"], lambda d: (d.get("alias") or "").startswith("Météo choisie"))
    notification = next(n for n in branche["sequence"] if "if" in n)
    assert p.modele(notification["if"]) is True
