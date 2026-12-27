# -*- coding: utf-8 -*-
"""Applications de la TV (packages/tab5_tv.yaml) : une TV éteinte ne retient plus les autres
commandes de la tablette. Le blueprint traite les commandes une par une et attend la fin de
script.tab5_tv_app ; avec une TV qui ne s'allumait pas, une lampe touchée juste après
« Netflix » attendait 18 s (15 s d'attente de la TV, puis 3 s ; 27/12/2026)."""
from types import SimpleNamespace

import pytest
from tests.commun import charger
from tests.test_tuiles_blueprint import MAINTENANT, Etat, Etats, _environnement, _rendre

TV = "media_player.tele"
LANCEMENT = "script.tab5_tv_lancement"
APPUI = MAINTENANT.timestamp()


def _scripts():
    return charger("HomeAssistant_Config", "packages", "tab5_tv.yaml")["script"]


def _env(*etats):
    env = _environnement(Etats([Etat(e, s) for e, s in etats]), {})
    env.globals["is_state"] = lambda e, s: env.globals["states"](e) == s
    return env


def _appel(tv, lancement="off", choisie=TV, app="netflix"):
    """L'action que script.tab5_tv_app exécute, dans cet état de la maison."""
    env = _env((TV, tv), ("select.tab5_tv_samsung", choisie), (LANCEMENT, lancement))
    appui, etape = _scripts()["tab5_tv_app"]["sequence"]
    contexte = {"app": app, **_rendre(env, appui["variables"], {})}
    (condition,) = etape["if"]
    (action,) = etape["then" if _rendre(env, condition["value_template"], contexte) else "else"]
    return _rendre(env, action, contexte)


# script.turn_on n'attend pas la fin du script ; l'appeler par son nom l'attend.
def _sans_attendre(app="netflix"):
    return {"action": "script.turn_on", "target": {"entity_id": LANCEMENT},
            "data": {"variables": {"app": app, "demande": APPUI}}}


def _en_attendant(app="netflix"):
    return {"action": LANCEMENT, "data": {"app": app, "demande": APPUI}}


@pytest.mark.parametrize("tv, lancement, choisie, attendu", [
    ("off", "off", TV, _sans_attendre()),
    # Démarrage en cours, la TV se dit déjà allumée : derrière lui, pas avant.
    ("on", "on", TV, _sans_attendre()),
    # TV allumée : une touche de la télécommande attend, comme avant.
    ("on", "off", TV, _en_attendant()),
    # Aucune TV choisie : la notification des réglages manquants, comme avant.
    ("off", "off", "Not set", _en_attendant()),
])
def test_seule_une_tv_eteinte_n_est_pas_attendue(tv, lancement, choisie, attendu):
    assert _appel(tv, lancement, choisie) == attendu


@pytest.mark.parametrize("lancement", ["off", "on"])
def test_une_entree_physique_est_toujours_attendue(lancement):
    """Sa séquence de touches ne doit pas être coupée par une touche de la télécommande."""
    variables = _scripts()["tab5_tv_lancement"]["sequence"][0]["variables"]
    for app in variables["sequences"]:
        assert _appel("off", lancement, app=app) == _en_attendant(app), app
    assert _appel("off", lancement, app=" PC ")["action"] == LANCEMENT
    for app in variables["catalogue"]:
        assert _appel("off", lancement, app=app) == _sans_attendre(app), app


def _etapes():
    """Les étapes du lancement après ses réglages : garde, démarrage de la TV, garde, envoi."""
    sequence = _scripts()["tab5_tv_lancement"]["sequence"]
    i = next(i for i, e in enumerate(sequence) if "wait_template" in str(e))
    return sequence[i - 1], sequence[i], sequence[i + 1], sequence[i + 2]


@pytest.mark.parametrize("tv, change, demande, lance", [
    ("off", -3600, APPUI, True),     # éteinte depuis longtemps : on l'allume
    ("off", 2, APPUI, False),        # éteinte après l'appui (marche/arrêt) : on renonce
    ("on", 2, APPUI, True),          # allumée par nous
    ("off", 2, None, True),          # script appelé sans l'heure de l'appui
])
def test_une_tv_eteinte_apres_l_appui_n_est_pas_rallumee(tv, change, demande, lance):
    avant, _, apres, envoi = _etapes()
    assert avant == apres, "relu avant d'allumer la TV, et avant d'envoyer l'application"
    assert "choose" in envoi
    env = _env((TV, tv))
    env.globals["states"] = {TV: SimpleNamespace(last_changed=APPUI + change)}
    env.globals["is_state"] = lambda e, s: tv == s
    env.globals["as_timestamp"] = lambda v: v
    assert _rendre(env, avant["value_template"], {"tv": TV, "demande": demande}) is lance


def test_le_demarrage_de_la_tv_garde_l_ordre():
    _, etape, _, _ = _etapes()
    (condition,) = etape["if"]
    allumer, attendre, laisser = etape["then"]
    for tv in ("off", "on"):
        env = _env((TV, tv))
        assert _rendre(env, condition["value_template"], {"tv": TV}) is (tv == "off")
        assert _rendre(env, attendre["wait_template"], {"tv": TV}) is (tv == "on")
    assert allumer["action"] == "media_player.turn_on"
    assert (attendre["timeout"], attendre["continue_on_timeout"]) == ("00:00:15", True)
    assert laisser == {"delay": "00:00:03"}
    scripts = _scripts()
    assert scripts["tab5_tv_app"]["mode"] == "restart"
    # queued : deux applications touchées de suite partent toutes les deux, dans l'ordre.
    assert (scripts["tab5_tv_lancement"]["mode"], scripts["tab5_tv_lancement"]["max"]) == ("queued", 50)
