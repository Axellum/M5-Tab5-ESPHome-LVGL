# -*- coding: utf-8 -*-
"""Applications de la TV (packages/tab5_tv.yaml) : une TV éteinte ne retient plus les autres
commandes de la tablette. Le blueprint traite les commandes une par une et attend la fin de
script.tab5_tv_app ; avec une TV qui ne s'allumait pas, une lampe touchée juste après
« Netflix » attendait 18 s (15 s d'attente de la TV, puis 3 s ; 27/12/2026)."""
import pytest
from tests.commun import charger
from tests.test_tuiles_blueprint import Etat, Etats, _environnement, _rendre

TV = "media_player.tele"
LANCEMENT = "script.tab5_tv_lancement"


def _scripts():
    return charger("HomeAssistant_Config", "packages", "tab5_tv.yaml")["script"]


def _appel(tv, lancement="off", choisie=TV):
    """L'action que script.tab5_tv_app exécute, dans cet état de la maison."""
    env = _environnement(Etats([Etat(TV, tv), Etat("select.tab5_tv_samsung", choisie),
                                Etat(LANCEMENT, lancement)]), {})
    env.globals["is_state"] = lambda e, s: env.globals["states"](e) == s
    (etape,) = _scripts()["tab5_tv_app"]["sequence"]
    (condition,) = etape["if"]
    (action,) = etape["then" if _rendre(env, condition["value_template"], {}) else "else"]
    return _rendre(env, action, {"app": "netflix"})


# script.turn_on n'attend pas la fin du script ; l'appeler par son nom l'attend.
SANS_ATTENDRE = {"action": "script.turn_on", "target": {"entity_id": LANCEMENT},
                 "data": {"variables": {"app": "netflix"}}}
EN_ATTENDANT = {"action": LANCEMENT, "data": {"app": "netflix"}}


@pytest.mark.parametrize("tv, lancement, choisie, attendu", [
    ("off", "off", TV, SANS_ATTENDRE),
    # Démarrage en cours, la TV se dit déjà allumée : derrière lui, pas avant.
    ("on", "on", TV, SANS_ATTENDRE),
    # TV allumée : une touche de la télécommande ne se glisse pas dans la séquence « PC ».
    ("on", "off", TV, EN_ATTENDANT),
    # Aucune TV choisie : la notification des réglages manquants, comme avant.
    ("off", "off", "Not set", EN_ATTENDANT),
])
def test_seule_une_tv_eteinte_n_est_pas_attendue(tv, lancement, choisie, attendu):
    assert _appel(tv, lancement, choisie) == attendu


def test_les_attentes_sont_dans_le_script_qui_garde_l_ordre():
    scripts = _scripts()
    assert not any(mot in str(scripts["tab5_tv_app"]) for mot in ("wait_template", "delay"))
    lancement = scripts["tab5_tv_lancement"]
    assert "wait_template" in str(lancement["sequence"])
    # queued : deux applications touchées de suite partent toutes les deux, dans l'ordre.
    assert lancement["mode"] == "queued"
