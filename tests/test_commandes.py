# -*- coding: utf-8 -*-
"""Une file de commandes par appareil (packages/tab5_commandes.yaml, 27/12/2026).

Le blueprint est une seule file : une lampe lente y retenait toutes les commandes suivantes,
« Stop » d'un volet compris. Il confie maintenant les ordres de chaque appui à
script.tab5_commande, qui les range dans la file de leur appareil. Ici, au rendu : aucune
branche n'appelle plus elle-même un appareil, le choix de la file, le tri des ordres.
L'enchaînement dans le temps (une vraie file, un appareil lent) demande un vrai Home
Assistant : il n'est pas joué par ces tests. Joué à la main le 28/12/2026 dans un Home Assistant
isolé, une lampe de 6 s devant « Stop » : le volet le recevait 5 s après l'appui, tout de
suite maintenant."""
import re
from types import SimpleNamespace

import pytest
from tests.commun import charger, lire
from tests.test_tuiles_blueprint import Etat, Etats, _blueprint, _chercher, _environnement, _rendre

FILES = [f"script.tab5_file_{n}" for n in range(1, 7)]
TV, REMOTE = "media_player.tele", "remote.tele"
LANCEMENT = "script.tab5_tv_lancement"
DIRECTE = "script.tab5_commande_directe"


def _paquet():
    return charger("HomeAssistant_Config", "packages", "tab5_commandes.yaml")


def _env(etats=(), appareils=None):
    env = _environnement(Etats(list(etats)), {})
    env.globals["is_state"] = lambda e, s: env.globals["states"](e) == s
    env.globals["device_id"] = lambda e: (appareils or {}).get(e)
    env.filters["regex_replace"] = lambda v, motif, par: re.sub(motif, par, v)
    env.filters["unique"] = lambda l: list(dict.fromkeys(l))
    return env


def _ordre(*entites, **autres):
    return {"action": "light.toggle", "target": {"entity_id": list(entites)}, **autres}


def _choisir(ordres, occupees=None, etats=(), appareils=None, courant=None, depuis=60, delai=""):
    """(file choisie, files à laisser finir, contenu des files après cet appui). `depuis` : secondes
    depuis le dernier appui rangé dans une file ; `delai` : ce que la commande sans file doit attendre."""
    occupees = occupees or {}
    maison = [Etat(f, "on" if f[-1] in occupees else "off", current=(courant or {}).get(f[-1], 1),
                   last_triggered=1000 - depuis) for f in FILES]
    # Le capteur garde aussi le souvenir de files finies : elles ne comptent plus.
    memoire = {**{str(n): ["light.ancienne"] for n in range(1, 7)}, **occupees}
    env = _env([*maison, Etat("sensor.tab5_files", "1", files=memoire), *etats], appareils)
    env.globals.update(now=lambda: 1000, as_timestamp=lambda v, d=None: d if v is None else v)
    variables, neuf, pleine, evenement, attente, lancer = _paquet()["script"]["tab5_commande"]["sequence"]
    ctx = {"ordres": ordres, "context": SimpleNamespace(id="appui_7", parent_id="evt_7")}
    for cle, modele in variables["variables"].items():
        ctx[cle] = _rendre(env, modele, ctx)
    assert _rendre(env, neuf["value_template"], ctx) is True
    donnees = _rendre(env, evenement["event_data"], ctx)
    # Le capteur se met à jour après l'événement : la file ne part qu'une fois l'appui retenu.
    for jeton, retenu in (("appui_6", False), (donnees["jeton"], True)):
        apres = _env([Etat("sensor.tab5_files", "1", jeton=jeton)])
        assert _rendre(apres, attente["wait_template"], ctx) is retenu
    assert lancer["action"] == "script.turn_on", "script.turn_on rend la main sans attendre la file"
    assert _rendre(env, pleine["value_template"], ctx) is True
    cible = _rendre(env, lancer["target"], ctx)["entity_id"]
    v = _rendre(env, lancer["data"]["variables"], ctx)
    assert v["ordres"] == ordres and v["appareils"] == ctx["appareils"] and v["delai"] == delai
    if cible == DIRECTE:
        assert donnees["files"] == occupees, "hors des files : rien à y retenir"
        return DIRECTE, v["attendre"], donnees["files"]
    assert cible == f"script.tab5_file_{donnees['file']}"
    return cible[-1], v["attendre"], donnees["files"]


def _parcourir(noeud):
    if isinstance(noeud, dict):
        yield noeud
        noeud = list(noeud.values())
    if isinstance(noeud, list):
        for n in noeud:
            yield from _parcourir(n)


# ─── Le blueprint ─────────────────────────────────────────────────────────────

def _commande():
    return _chercher(_blueprint()["actions"], lambda d: d.get("alias") == "Commande d'un bouton de l'écran")["sequence"]


def test_aucune_branche_n_attend_un_appareil():
    variables, aiguillage, envoi = _commande()
    assert variables["variables"]["ordres"] == []
    directes, ordres = set(), 0
    for branche in aiguillage["choose"]:
        for n in _parcourir(branche["sequence"]):
            if "ordres" in n.get("variables", {}):
                ordres += len(n["variables"]["ordres"])
        # Hors des ordres : seulement script.turn_on, qui n'attend pas.
        sans = [n for n in _parcourir(_sans_ordres(branche["sequence"])) if "action" in n and "target" in n]
        directes |= {(n["action"], str(n.get("target"))) for n in sans}
        assert not re.search(r"'(delay|wait_template|wait_for_trigger)'", str(branche["sequence"])), branche["alias"]
    assert directes == {("script.turn_on", "{'entity_id': 'script.tab5_volet_action'}")}
    assert ordres >= 30
    (choix,) = envoi["then"]
    assert choix["then"] == [{"action": "script.tab5_commande", "data": {"ordres": "{{ ordres }}"}}]
    for ordres_, attendu in (([], False), ([_ordre("light.a")], True)):
        assert _rendre(_env(), envoi["if"], {"ordres": ordres_}) is attendu
    # Package retiré : Home Assistant garde le script « unavailable ».
    for etat, attendu in (("off", True), ("on", True), ("unavailable", False)):
        assert _rendre(_env([Etat("script.tab5_commande", etat)]), choix["if"], {}) is attendu
    assert _rendre(_env(), choix["if"], {}) is False


def _ordres_de(alias):
    branche = next(b for b in _commande()[1]["choose"] if b["alias"].startswith(alias))
    return next(n["variables"]["ordres"] for n in _parcourir(branche["sequence"]) if "ordres" in n.get("variables", {}))


@pytest.mark.parametrize("files, attendu", [("off", LANCEMENT), ("unavailable", "script.tab5_tv_app")])
def test_une_application_garde_sa_place_dans_la_file_de_la_tv(files, attendu):
    """Dans la file de la TV, on attend la fin du lancement ; sans les files, tab5_tv_app."""
    (ordre,) = _ordres_de("Télécommande : application")
    env = _env([Etat("script.tab5_commande", files), Etat(LANCEMENT, "off"), Etat("select.tab5_tv_samsung", TV)])
    env.globals["now"] = lambda: SimpleNamespace(timestamp=lambda: 1000.5)
    ctx = {"valeur": "netflix", "tc_entite": REMOTE, "sources": {"tv": "media_player.autre"}}
    ordre = _rendre(env, ordre, ctx)
    assert ordre == {"action": attendu, "data": {"app": "netflix", "demande": 1000.5},
                     "cles": [REMOTE, "media_player.autre", TV]}


def test_pc_et_tv_dans_la_file_de_la_tv():
    eteindre, pc, tele = _ordres_de("PC : ")
    assert pc["cles"] == eteindre["target"]["entity_id"] == "{{ tv }}"
    # TV allumée : elle s'éteint, et rien ne la rallume.
    assert eteindre["si"] == pc["sauf"] == tele["sauf"] == {"entite": "{{ tv }}", "etats": "{{ allumee }}"}


def _sans_ordres(noeud):
    if isinstance(noeud, list):
        return [_sans_ordres(n) for n in noeud]
    if isinstance(noeud, dict):
        return {k: _sans_ordres(v) for k, v in noeud.items() if k != "ordres"}
    return noeud


def test_meme_tri_dans_le_blueprint_sans_le_package():
    repli = _commande()[2]["then"][0]["else"][0]["repeat"]
    boucle = _paquet()["script"]["tab5_file_1"]["sequence"][1]["repeat"]
    assert repli == boucle


# ─── Le choix de la file ──────────────────────────────────────────────────────

def test_un_autre_appareil_prend_une_file_libre():
    assert _choisir([_ordre("light.a")]) == ("1", [], {"1": ["light.a"]})
    assert _choisir([_ordre("light.b")], {"1": ["light.a"]})[:2] == ("2", [])


def test_le_meme_appareil_reste_dans_sa_file():
    assert _choisir([_ordre("light.a")], {"1": ["light.x"], "3": ["light.a"]})[:2] == ("3", [])


def test_la_telecommande_et_le_lecteur_d_une_tv_sont_un_appareil():
    tele = {TV: "d_tv", REMOTE: "d_tv"}
    _, _, files = _choisir([_ordre(REMOTE)], appareils=tele)
    assert files == {"1": ["d_tv"]}
    assert _choisir([_ordre(TV)], files, appareils=tele)[0] == "1"
    # Une application n'a pas d'entité visée : `cles` dit de quel appareil elle est.
    appli = {"action": "script.tab5_tv_lancement", "data": {"app": "netflix"}, "cles": [REMOTE, "", "Not set"]}
    assert _choisir([appli], files, appareils=tele)[0] == "1"


def test_un_groupe_ou_une_scene_compte_ses_membres():
    salon = Etat("light.salon", "on")
    salon.attributes["entity_id"] = ("light.a", "light.b")
    groupe = [salon]
    _, _, files = _choisir([_ordre("light.salon")], etats=groupe)
    assert files == {"1": ["light.salon", "light.a", "light.b"]}
    assert _choisir([_ordre("light.b")], files)[0] == "1"


def test_plusieurs_files_la_plus_haute_attend_les_autres():
    """« Tout éteindre » après deux lampes encore en route : après elles, jamais avant."""
    file, attendre, files = _choisir([_ordre("light.a", "light.b", "light.c")],
                                     {"2": ["light.a"], "4": ["light.b"], "5": ["light.z"]})
    assert (file, attendre) == ("4", ["2"])
    assert files["4"] == ["light.b", "light.a", "light.c"] and files["2"] == ["light.a"]
    # La lampe a, touchée ensuite, passe derrière « tout éteindre ».
    assert _choisir([_ordre("light.a")], files)[:2] == ("4", ["2"])


@pytest.mark.parametrize("parent, entite, vus, part", [
    ("evt_1", "light.a", ["evt_1 light.a"], False),   # deuxième automatisation, même appui
    ("evt_2", "light.a", ["evt_1 light.a"], True),    # appui suivant
    ("evt_1", "light.b", ["evt_1 light.a"], True),    # même appui, autre appareil
    (None, "light.a", ["light.a"], True),            # appelé à la main
    ("evt_1", "light.a", None, True),                 # capteur absent, ou d'avant cet attribut
])
def test_deux_automatisations_un_seul_ordre_par_appui(parent, entite, vus, part):
    """L'un après l'autre, deux « basculer » du même appui s'annuleraient."""
    variables, neuf, _pleine, evenement, *_ = _paquet()["script"]["tab5_commande"]["sequence"]
    env = _env([Etat("sensor.tab5_files", "1", files={}, **({} if vus is None else {"appuis": vus * 20}))])
    ctx = {"ordres": [_ordre(entite)], "context": SimpleNamespace(id="x", parent_id=parent)}
    for cle, modele in variables["variables"].items():
        ctx[cle] = _rendre(env, modele, ctx)
    assert _rendre(env, neuf["value_template"], ctx) is part
    retenus = _rendre(env, evenement["event_data"], ctx)["appuis"]
    assert retenus[-1] == f"{parent or ''} {entite}".strip() and len(retenus) == (20 if vus else 1)


def test_deux_relais_d_un_module_sont_deux_ordres():
    """Deux écrans différents, le même appui : le relais de chacun part (même appareil, autre entité)."""
    variables, neuf, *_ = _paquet()["script"]["tab5_commande"]["sequence"]
    module = {"switch.r1": "d_module", "switch.r2": "d_module"}
    env = _env([Etat("sensor.tab5_files", "1", files={}, appuis=["evt_1 switch.r1"])], module)
    for entite, part in (("switch.r1", False), ("switch.r2", True)):
        ctx = {"ordres": [_ordre(entite)], "context": SimpleNamespace(id="x", parent_id="evt_1")}
        for cle, modele in variables["variables"].items():
            ctx[cle] = _rendre(env, modele, ctx)
        assert ctx["appareils"] == ["d_module"] and _rendre(env, neuf["value_template"], ctx) is part


def test_capteur_des_files():
    (bloc,) = _paquet()["template"]
    evenement = _paquet()["script"]["tab5_commande"]["sequence"][3]
    assert [t["event_type"] for t in bloc["triggers"]] == [evenement["event"]]
    (capteur,) = bloc["sensor"]
    assert capteur["default_entity_id"] == "sensor.tab5_files"
    donnees = {"file": 2, "files": {"2": ["light.a"]}, "jeton": "x", "appuis": ["e light.a"]}
    ctx = {"trigger": SimpleNamespace(event=SimpleNamespace(data=donnees))}
    assert _rendre(_env(), capteur["attributes"], ctx) == {k: donnees[k] for k in ("files", "jeton", "appuis")}


def test_sans_le_capteur_une_seule_file():
    """Quel appareil occupe quelle file, inconnu : tout dans la file 1, donc dans l'ordre."""
    env = _env([Etat(FILES[0], "on"), *(Etat(f, "off") for f in FILES[1:])])
    ctx = {"ordres": [_ordre("light.a")], "context": SimpleNamespace(id="x", parent_id=None)}
    for cle, modele in _paquet()["script"]["tab5_commande"]["sequence"][0]["variables"].items():
        ctx[cle] = _rendre(env, modele, ctx)
    assert ctx["file"] == 1 and ctx["partagees"] == []


def test_toutes_les_files_prises_la_moins_chargee():
    prises = {str(n): [f"light.l{n}"] for n in range(1, 7)}
    assert _choisir([_ordre("light.z")], prises, courant={"1": 3, "2": 2, "3": 1, "4": 2, "5": 2, "6": 2})[:2] == ("3", [])


# ─── « Stop » d'un volet ──────────────────────────────────────────────────────

def _stop(*entites):
    return [{"action": "cover.stop_cover", "target": {"entity_id": list(entites)}, "urgent": True}]


def test_seul_stop_est_urgent():
    for alias, sens in (("Volet : ", "sens"), ("Tuile : ouvrir, fermer, arrêter", "sens")):
        (ordre,) = _ordres_de(alias)
        assert [_rendre(_env(), ordre["urgent"], {sens: s}) for s in ("open", "close", "stop")] == [False, False, True]
    urgents = [o for b in _commande()[1]["choose"] for n in _parcourir(b["sequence"])
               for o in n.get("variables", {}).get("ordres", []) if "urgent" in o]
    assert len(urgents) == 2


def test_stop_part_meme_les_six_files_prises():
    prises = {str(n): [f"light.l{n}"] for n in range(1, 7)}
    assert _choisir(_stop("cover.v"), prises, delai=0) == (DIRECTE, [], prises)
    assert _choisir(_stop("cover.v"), delai=0) == (DIRECTE, [], {})


def test_stop_part_pendant_l_ouverture_du_meme_volet():
    """La commande d'un volet fait maison dure souvent toute sa course."""
    assert _choisir(_stop("cover.v"), {"1": ["cover.v"], "2": ["light.a"]}, delai=0)[:2] == (DIRECTE, ["1"])
    # Un ordre ordinaire, lui, attend son tour derrière l'ouverture.
    assert _choisir([_ordre("cover.v")], {"1": ["cover.v"], "2": ["light.a"]})[:2] == ("1", [])


@pytest.mark.parametrize("depuis, delai", [(0, 3), (1, 2), (2.5, 0.5), (3, 0), (-5, 3)])
def test_stop_laisse_partir_un_volet_lent(depuis, delai):
    """29/12/2026 : « Ouvrir » qui met 2 s à lancer le moteur, « Stop » 1 s après : arrivé avant le
    départ, il ne faisait rien et le volet roulait. Il laisse 3 s à l'ordre en cours pour finir."""
    assert _choisir(_stop("cover.v"), {"1": ["cover.v"]}, depuis=depuis, delai=delai)[:2] == (DIRECTE, ["1"])


def test_stop_sans_file_n_attend_que_l_ordre_en_cours():
    (attendre,) = _paquet()["script"]["tab5_commande_directe"]["sequence"][0]["then"]
    for delai, timeout in ((0.5, 0.5), (0, 0), ("", 30)):
        assert _rendre(_env(), attendre["timeout"], {"delai": delai}) == timeout
    assert _rendre(_env(), attendre["timeout"], {}) == 30
    # Un « Fermer » donné après « Stop » attend dans la file : « Stop » part avant lui.
    for delai, courant, fini in ((2, 1, False), (2, 2, True), ("", 2, False)):
        env = _env([Etat(FILES[0], "on", current=courant), Etat("sensor.tab5_files", "1", files={"1": ["cover.v"]})])
        ctx = {"attendre": ["1"], "appareils": ["cover.v"], "delai": delai}
        assert _rendre(env, attendre["wait_template"], ctx) is fini


def test_stop_ne_double_pas_un_ordre_du_meme_volet_qui_attend():
    """Passé devant, « Stop » serait suivi du départ du volet."""
    # Un deuxième ordre derrière celui qui court.
    assert _choisir(_stop("cover.v"), {"1": ["cover.v"]}, courant={"1": 2})[:2] == ("1", [])
    # Un ordre de groupe (file 2) attend peut-être le volet w, occupé dans la file 1.
    assert _choisir(_stop("cover.v"), {"1": ["cover.w"], "2": ["cover.v", "cover.w"]})[:2] == ("2", [])


def test_une_file_pleine_n_arrete_pas_les_autres():
    """script.turn_on attendrait sa place : tab5_commande, une par une, garderait tous les appuis."""
    garde = _paquet()["script"]["tab5_commande"]["sequence"][2]["value_template"]
    env = _env([Etat(FILES[0], "on", current=50), Etat(FILES[1], "on", current=49)])
    assert [_rendre(env, garde, {"file": f, "directe": d})
            for f, d in ((1, False), (2, False), (3, False), (1, True))] == [False, True, True, True]


def test_stop_sans_le_capteur_reste_dans_la_file():
    env = _env([Etat(FILES[0], "on"), *(Etat(f, "off") for f in FILES[1:])])
    ctx = {"ordres": _stop("cover.v"), "context": SimpleNamespace(id="x", parent_id=None)}
    for cle, modele in _paquet()["script"]["tab5_commande"]["sequence"][0]["variables"].items():
        ctx[cle] = _rendre(env, modele, ctx)
    assert (ctx["file"], ctx["directe"]) == (1, False)


# ─── Une file ─────────────────────────────────────────────────────────────────

def test_les_files_gardent_l_ordre_et_survivent_a_une_erreur():
    scripts = _paquet()["script"]
    assert [f"script.{n}" for n in scripts] == ["script.tab5_commande", *FILES, DIRECTE]
    assert {s["max"] for s in scripts.values()} == {50} and len({s["alias"] for s in scripts.values()}) == 8
    assert {n for n, s in scripts.items() if s["mode"] != "queued"} == {DIRECTE.split(".")[1]}
    directe = scripts["tab5_commande_directe"]
    assert (directe["mode"], directe["sequence"]) == ("parallel", scripts["tab5_file_1"]["sequence"])
    # Home Assistant écrit un avertissement par clé redéfinie après `<<:` (huit à chaque lecture).
    assert "<<:" not in lire("HomeAssistant_Config", "packages", "tab5_commandes.yaml")
    for n in range(1, 7):
        file = scripts[f"tab5_file_{n}"]
        assert file["sequence"] == scripts["tab5_file_1"]["sequence"]
        assert file["sequence"][1]["repeat"]["sequence"][-1]["continue_on_error"] is True
    (attendre,) = scripts["tab5_file_1"]["sequence"][0]["then"]
    assert attendre["continue_on_timeout"] is True
    # Finie, ou reprise depuis par un autre appareil : « tout éteindre » ne l'attend plus.
    # Capteur absent un instant (modèles rechargés) : elle attend encore.
    a, z = {"2": ["light.a"]}, {"2": ["light.z"]}
    for etat, sert, fini in (("on", a, False), ("off", a, True), ("on", z, True), ("on", None, False)):
        env = _env([Etat(FILES[1], etat), *([Etat("sensor.tab5_files", "2", files=sert)] if sert else [])])
        ctx = {"attendre": ["2"], "appareils": ["light.a", "light.b"]}
        assert _rendre(env, scripts["tab5_file_1"]["sequence"][0]["if"], ctx) is True
        assert _rendre(env, attendre["wait_template"], ctx) is fini


@pytest.mark.parametrize("etat, attendu", [
    ("off", [("depart", {"hvac_mode": "cool"})]),
    ("heat", [("suite", {"hvac_mode": "heat"})]),     # « @etat » : le mode du moment
])
def test_si_sauf_et_etat_lus_au_moment_d_agir(etat, attendu):
    quand = {"entite": "climate.c", "etats": ["off", "unavailable"]}
    cible = {"entity_id": "climate.c"}
    ordres = [{"action": "depart", "target": cible, "data": {"hvac_mode": "cool"}, "si": quand},
              {"action": "suite", "target": cible, "data": {"hvac_mode": "@etat"}, "sauf": quand},
              {"action": "sans_cible", "target": {"entity_id": ""}}]
    env = _env([Etat("climate.c", etat)])
    boucle = _paquet()["script"]["tab5_file_1"]["sequence"][1]["repeat"]
    variables, action = boucle["sequence"]
    envoyes = []
    for o in _rendre(env, boucle["for_each"], {"ordres": ordres}):
        ctx = {"repeat": {"item": o}}
        ctx["donnees"] = _rendre(env, variables["variables"]["donnees"], ctx)
        assert _rendre(env, action["target"], ctx) == {"entity_id": "climate.c"}
        envoyes.append((_rendre(env, action["action"], ctx), _rendre(env, action["data"], ctx)))
    assert envoyes == attendu
