# -*- coding: utf-8 -*-
"""Un agenda choisi qui ne répond pas n'est pas un agenda vide (24/12/2026).

Indisponible (jeton expiré, HA qui démarre, panne du service), l'agenda de travail donnait
quinze jours de « repos » : le réveil calé sur le travail ne sonnait pas, et le briefing
disait « pas de travail aujourd'hui ». La tablette garde ce qu'elle a : la poussée des jours
(packages/tab5_push.yaml) et celle des rendez-vous (packages/tab5_reveil.yaml) ne partent
pas. Agenda sur « Not set » : comme avant, tous les jours en repos.

Ce que répond un vrai Home Assistant pour un agenda indisponible est constaté dans le CI
(tools/installation_ha/verifier_installation.py, verifier_agenda_muet).
"""
from __future__ import annotations

import datetime as dt

import pytest

from tests.test_meteo_sans_meteo_france import (
    MAINTENANT, Etat, _action, _entrees, _maison, _paquet, _parcourir, _poussee, _rendre)

TRAVAIL = "calendar.travail"
RDV = "calendar.famille"
JOURS = "esphome.{{ tablette }}_tab5_maj_previsions_jours_bulk"
RDVS = "esphome.{{ tablette }}_tab5_maj_rdv_prochains"
POSTE = {"start": "2026-10-03T06:00:00+03:00", "end": "2026-10-03T14:00:00+03:00", "summary": "Travail"}
DENTISTE = {"start": "2026-10-03T09:15:00+03:00", "end": "2026-10-03T10:00:00+03:00", "summary": "Dentiste"}


def _agenda(entity_id, etat, depuis=dt.timedelta(minutes=30)):
    e = Etat(entity_id, etat)
    e.last_changed = MAINTENANT - depuis
    return e


def _variable(actions, nom):
    return next(n["variables"][nom] for n in _parcourir(actions)
                if isinstance(n.get("variables"), dict) and nom in n["variables"])


def _garde(actions, action):
    """Le `if` qui entoure l'action : sa condition (celui du bloc le plus proche)."""
    blocs = [n for n in _parcourir(actions) if isinstance(n.get("then"), list)
             and any(m.get("action") == action for m in _parcourir(n["then"]))]
    return blocs[-1]["if"][0]["value_template"]


def _jours(*etats_agenda, reponse=None):
    """(les jours partent-ils ?, contexte, env, auto) avec ces états et cette réponse."""
    etats, env = _maison()[:2]
    for e in etats_agenda:
        etats.ajouter(e)
    auto, contexte = _poussee(etats, env)
    if reponse is not None:
        contexte["agenda_events"] = reponse
    contexte["agenda_muet"] = _rendre(env, _variable(auto["actions"], "agenda_muet"), contexte)
    return _rendre(env, _garde(auto["actions"], JOURS), contexte), contexte, env, auto


CHOISI = Etat("select.tab5_agenda_de_travail", TRAVAIL)


@pytest.mark.parametrize("etats, reponse", [
    ((CHOISI, _agenda(TRAVAIL, "unavailable")), None),              # appel en erreur
    ((CHOISI, _agenda(TRAVAIL, "unavailable")), {}),                # réponse sans lui
    ((CHOISI, _agenda(TRAVAIL, "off")), None),                      # disponible, appel en erreur
    ((CHOISI,), None),                                              # disparu de HA
    # Démarrage de HA : la liste n'est pas encore calculée, sa mémoire dit l'agenda.
    ((Etat("select.tab5_agenda_de_travail", "unknown"),
      Etat("input_text.tab5_choix_agenda_travail", TRAVAIL), _agenda(TRAVAIL, "unavailable")), None),
])
def test_agenda_muet_les_jours_ne_partent_pas(etats, reponse):
    assert _jours(*etats, reponse=reponse)[0] is False


def test_agenda_qui_repond_les_jours_partent():
    part, contexte, env, auto = _jours(CHOISI, _agenda(TRAVAIL, "off"), reponse={TRAVAIL: {"events": [POSTE]}})
    assert part is True
    contexte["mots_travail"] = ["travail"]
    entrees = _entrees(_rendre(env, _action(auto["actions"], JOURS)["data"]["payload"], contexte))
    assert [e[5] for e in entrees[:3]] == ["1", "0", "1"] and entrees[1][8] == "06:00-14:00"


def test_agenda_vide_n_est_pas_muet():
    assert _jours(CHOISI, _agenda(TRAVAIL, "off"), reponse={TRAVAIL: {"events": []}})[0] is True


@pytest.mark.parametrize("etats", [
    (),
    (Etat("select.tab5_agenda_de_travail", "Not set"),),
    (Etat("select.tab5_agenda_de_travail", "unknown"), Etat("input_text.tab5_choix_agenda_travail", "")),
])
def test_sans_agenda_les_jours_partent(etats):
    assert _jours(*etats)[0] is True


# ─── Rendez-vous ─────────────────────────────────────────────────────────────

def _rendez_vous(ag_rdv, ag_travail, ev=None):
    """La liste poussée, ou None si le script s'arrête avant."""
    etats, env = _maison()[:2]
    for liste, agenda in (("select.tab5_agenda_des_rendez_vous", ag_rdv), ("select.tab5_agenda_de_travail", ag_travail)):
        etats.ajouter(Etat(liste, agenda.entity_id if agenda else "Not set"))
        if agenda:
            etats.ajouter(agenda)
    etats.ajouter(Etat("input_text.tab5_mot_travail", "travail"))
    sequence = _paquet("tab5_reveil.yaml")["script"]["tab5_rdv_prochains"]["sequence"]
    contexte = {}
    for etape in sequence:
        for nom, modele in (etape.get("variables") or {}).items():
            contexte[nom] = _rendre(env, modele, contexte)
        if "if" in etape and ev is not None:
            contexte["ev"] = ev
        if etape.get("condition") == "template" and "agenda_muet" in etape["value_template"]:
            if not _rendre(env, etape["value_template"], contexte):
                return None
    assert "agenda_muet" in contexte
    return _rendre(env, _action(sequence, RDVS)["data"]["payload"], contexte)


def test_rendez_vous_gardes_quand_leur_agenda_est_muet():
    muet = _agenda(RDV, "unavailable")
    assert _rendez_vous(muet, None) is None
    # HA ne répond que pour l'autre : pousser effacerait ceux du muet.
    assert _rendez_vous(muet, _agenda(TRAVAIL, "off"), {TRAVAIL: {"events": [POSTE]}}) is None
    # Disponible mais l'appel échoue.
    assert _rendez_vous(_agenda(RDV, "off", dt.timedelta(days=3)), None) is None


def test_rendez_vous_apres_un_jour_l_autre_agenda_repart():
    vieux = _agenda(TRAVAIL, "unavailable", dt.timedelta(hours=25))
    sortie = _rendez_vous(_agenda(RDV, "off"), vieux, {RDV: {"events": [DENTISTE]}})
    assert sortie.endswith("|Dentiste")


def test_rendez_vous_sans_agenda_liste_vide():
    assert _rendez_vous(None, None) == ""


# ─── Briefing du matin ───────────────────────────────────────────────────────

def _briefing(travail_choisi, ev_jour):
    etats, env = _maison()[:2]
    script = _paquet("tab5_reveil.yaml")["script"]["tab5_reveil_annonce"]
    contexte = {"langue_reveil": "select.langue", "ag_travail": TRAVAIL if travail_choisi else "", "ag_rdv": "",
                "travail_choisi": travail_choisi, "mots_travail": ["travail"]}
    if ev_jour is not None:
        contexte["ev_jour"] = ev_jour
    return _rendre(env, _action(script["sequence"], "assist_satellite.announce")["data"]["message"], contexte)


def test_briefing_ne_dit_pas_repos_sans_reponse():
    assert "travail" not in _briefing(True, None).lower()
    assert "travail" not in _briefing(True, {}).lower()
    assert "Pas de travail aujourd'hui." in _briefing(True, {TRAVAIL: {"events": []}})
    assert "Vous travaillez de 06 heures 00" in _briefing(True, {TRAVAIL: {"events": [POSTE]}})
    assert "Pas de travail aujourd'hui." in _briefing(False, None)
