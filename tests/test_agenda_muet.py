# -*- coding: utf-8 -*-
"""Un agenda choisi qui ne répond pas n'est pas un agenda vide (24/12/2026).

Indisponible (jeton expiré, HA qui démarre, panne du service), l'agenda de travail donnait
quinze jours de « repos » : le réveil calé sur le travail ne sonnait pas, et le briefing
disait « pas de travail aujourd'hui ». Les derniers jours connus (sensor.tab5_jours_de_travail,
packages/tab5_push.yaml) servent à la place, avec une météo fraîche ; la liste des
rendez-vous (packages/tab5_reveil.yaml) ne part pas, la tablette garde la sienne. Agenda sur
« Not set » : comme avant, tous les jours en repos.

Ce que répond un vrai Home Assistant pour un agenda indisponible est constaté dans le CI
(tools/installation_ha/verifier_installation.py, verifier_agenda_muet).
"""
from __future__ import annotations

import datetime as dt

import pytest

from tests.test_meteo_sans_meteo_france import (
    JOURS as JOURS_METEO, MAINTENANT, Etat, _action, _entrees, _jours_travail, _maison, _paquet, _parcourir, _poussee, _rendre)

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


GARDES = "sensor.tab5_jours_de_travail"
CHOISI = Etat("select.tab5_agenda_de_travail", TRAVAIL)


def _poussee_jours(*etats_agenda, reponse=None):
    """(les 15 entrées poussées, le contexte, l'événement qui garde les jours ou None)."""
    etats, env = _maison()[:2]
    for e in (*etats_agenda, Etat("input_text.tab5_mot_travail", "travail")):
        etats.ajouter(e)
    auto, contexte = _poussee(etats, env)
    if reponse is not None:
        contexte["agenda_events"] = reponse
    _jours_travail(auto, contexte, env)
    entrees = _entrees(_rendre(env, _action(auto["actions"], JOURS)["data"]["payload"], contexte))
    assert len(entrees) == 15
    garder = next(n for n in _parcourir(auto["actions"])
                  if isinstance(n.get("then"), list) and n["then"][0].get("event") == "tab5_jours_de_travail")
    garde = (_rendre(env, garder["then"][0]["event_data"], contexte)
             if _rendre(env, garder["if"][0]["value_template"], contexte) else None)
    return entrees, contexte, garde


def _gardes(evenement):
    """sensor.tab5_jours_de_travail après cet événement (le vrai modèle du package)."""
    env = _maison()[1]
    capteur = _paquet("tab5_push.yaml")["template"][0]["sensor"][0]
    assert capteur["default_entity_id"] == GARDES
    trigger = {"trigger": {"event": {"data": evenement}}}
    return Etat(GARDES, str(_rendre(env, capteur["state"], trigger)),
                **{k: _rendre(env, v, trigger) for k, v in capteur["attributes"].items()})


def _travail(entrees):
    """{rang du jour: heures} des jours travaillés."""
    return {int(e[0]): e[8] for e in entrees if e[5] == "0"}


MUETS = [
    ((CHOISI, _agenda(TRAVAIL, "unavailable")), None),              # appel en erreur
    ((CHOISI, _agenda(TRAVAIL, "unavailable")), {}),                # réponse sans lui
    ((CHOISI, _agenda(TRAVAIL, "off")), None),                      # disponible, appel en erreur
    ((CHOISI,), None),                                              # disparu de HA
    # Démarrage de HA : la liste n'est pas encore calculée, sa mémoire dit l'agenda.
    ((Etat("select.tab5_agenda_de_travail", "unknown"),
      Etat("input_text.tab5_choix_agenda_travail", TRAVAIL), _agenda(TRAVAIL, "unavailable")), None),
]


def test_agenda_qui_repond_ses_jours_sont_gardes():
    entrees, contexte, garde = _poussee_jours(CHOISI, _agenda(TRAVAIL, "off"), reponse={TRAVAIL: {"events": [POSTE]}})
    assert contexte["agenda_muet"] is False and _travail(entrees) == {1: "06:00-14:00"}
    assert garde == {"agenda": TRAVAIL, "jours": {"2026-10-03": "06:00-14:00"}, "jusqu_au": "2026-10-16"}
    # Les mêmes une seconde fois : rien à garder de nouveau.
    assert _poussee_jours(CHOISI, _agenda(TRAVAIL, "off"), _gardes(garde), reponse={TRAVAIL: {"events": [POSTE]}})[2] is None


@pytest.mark.parametrize("etats, reponse", MUETS)
def test_agenda_muet_les_derniers_jours_connus_servent(etats, reponse):
    """Le poste de demain reste, les autres jours connus restent en repos, le 15e jour, pas
    encore lu, est « travaillé, sans horaire ». La météo du jour, elle, est la fraîche."""
    connus = _gardes({"agenda": TRAVAIL, "jours": {"2026-10-03": "06:00-14:00"}, "jusqu_au": "2026-10-15"})
    entrees, contexte, garde = _poussee_jours(*etats, connus, reponse=reponse)
    assert contexte["agenda_muet"] is True and garde is None, "des jours pas lus ne remplacent pas les connus"
    assert _travail(entrees) == {1: "06:00-14:00", 14: ""}
    assert entrees[0][2] == JOURS_METEO[0]["condition"] and entrees[0][7] == "0"


@pytest.mark.parametrize("connus", [None, "calendar.un_autre"])
def test_agenda_muet_sans_rien_de_connu_jamais_repos(connus):
    """« Travaillé, sans horaire » : le réveil sonne à l'heure fixe (alarm_clock.cpp)."""
    autres = () if connus is None else (_gardes({"agenda": connus, "jours": {}, "jusqu_au": "2026-10-16"}),)
    entrees = _poussee_jours(CHOISI, _agenda(TRAVAIL, "unavailable"), *autres)[0]
    assert _travail(entrees) == {i: "" for i in range(15)}


def test_agenda_vide_n_est_pas_muet():
    entrees, contexte, garde = _poussee_jours(CHOISI, _agenda(TRAVAIL, "off"), reponse={TRAVAIL: {"events": []}})
    assert contexte["agenda_muet"] is False and _travail(entrees) == {} and garde["jours"] == {}


@pytest.mark.parametrize("etats", [
    (),
    (Etat("select.tab5_agenda_de_travail", "Not set"),),
    (Etat("select.tab5_agenda_de_travail", "unknown"), Etat("input_text.tab5_choix_agenda_travail", "")),
])
def test_sans_agenda_tous_les_jours_en_repos(etats):
    entrees, contexte, garde = _poussee_jours(*etats)
    assert contexte["agenda_muet"] is False and _travail(entrees) == {} and garde is None


# ─── Rendez-vous ─────────────────────────────────────────────────────────────

def _rendez_vous(ag_rdv, ag_travail, ev=None, liste=None):
    """La liste poussée, ou None si le script s'arrête avant."""
    etats, env = _maison()[:2]
    for select, memoire, agenda in (
            ("select.tab5_agenda_des_rendez_vous", "input_text.tab5_choix_agenda_rdv", ag_rdv),
            ("select.tab5_agenda_de_travail", "input_text.tab5_choix_agenda_travail", ag_travail)):
        choix = agenda.entity_id if agenda else "Not set"
        etats.ajouter(Etat(select, liste or choix))
        etats.ajouter(Etat(memoire, choix))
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


def test_rendez_vous_au_demarrage_de_ha_la_memoire_dit_l_agenda():
    """Liste pas encore calculée : sa mémoire dit l'agenda, la liste n'est pas effacée."""
    assert _rendez_vous(_agenda(RDV, "unavailable"), None, liste="unknown") is None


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
