# -*- coding: utf-8 -*-
"""Garde (i) « mémoire basse », packages/tab5_health.yaml (27/12/2026).

Home Assistant recevait la mémoire libre de la tablette sans jamais prévenir. Les modèles
sont rendus ici avec les écrans « salon » et « chambre » ; le seuil est comparé aux valeurs
normales de docs/performance.md, le délai et le câblage sont relus."""
import re
from types import SimpleNamespace

import jinja2
import pytest
import yaml

from tests.commun import ChargeurSansBalises, lire

SALON = "sensor.m5stack_tab5_home_assistant_hmi_free_ram_2"
CHAMBRE = "sensor.chambre_free_ram"
ORPHELINE = "sensor.chambre_tab5_free_ram"  # ancienne entité du même appareil, sans valeur


def _sante():
    return yaml.load(lire("HomeAssistant_Config", "packages", "tab5_health.yaml"), Loader=ChargeurSansBalises)


def _bloc():
    return next(b for b in _sante()["template"] for c in b.get("binary_sensor") or []
                if c["unique_id"] == "tab5_memoire_basse")


def _env(**globales):
    def flottant(valeur, defaut):
        try:
            return float(valeur)
        except ValueError:
            return defaut

    env = jinja2.Environment(undefined=jinja2.StrictUndefined)
    env.filters["float"] = flottant
    env.filters["states"] = globales.get("states")
    env.tests["match"] = lambda v, motif: re.match(motif, v) is not None
    env.globals.update(globales)
    return env


def _releve(avant, salon, chambre="181000"):
    """Un relevé, comme HA : (allumé, comptes, écrans signalés)."""
    env = _env(
        states={SALON: salon, CHAMBRE: chambre, ORPHELINE: "unavailable"}.__getitem__,
        state_attr=lambda e, a: avant if a == "releves" else [{"appareil": "salon"}, {"appareil": "chambre"}],
        device_entities=lambda d: {"salon": ["light.salon_display_backlight", SALON],
                                   "chambre": [CHAMBRE, ORPHELINE, "sensor.chambre_loop_time"]}[d])
    bloc = _bloc()
    (capteur,) = bloc["binary_sensor"]
    comptes = yaml.safe_load(env.from_string(bloc["variables"]["releves"]).render())
    allume, ecrans = (env.from_string(m).render(releves=comptes)
                      for m in (capteur["state"], capteur["attributes"]["ecrans"]))
    return allume == "True", comptes, yaml.safe_load(ecrans)


@pytest.mark.parametrize("valeur", ["290000", "194416", "134000", "100000"])
def test_valeur_normale_remet_a_zero(valeur):
    assert _releve({"salon": 6}, valeur) == (False, {}, [])


@pytest.mark.parametrize("valeur", ["unavailable", "unknown"])
def test_valeur_illisible_garde_le_compte_sans_l_avancer(valeur):
    assert _releve({"salon": 6}, valeur) == (False, {"salon": 6}, [])
    assert _releve({"salon": 7}, valeur) == (True, {"salon": 7}, ["salon"])
    assert _releve({}, valeur) == (False, {}, [])


def test_une_fois_signale_il_faut_120_ko_pour_s_eteindre():
    assert _releve({"salon": 7}, "110000") == (True, {"salon": 7}, ["salon"])
    assert _releve({"salon": 7}, "120000") == (False, {}, [])


def test_trente_minutes_sous_le_seuil():
    assert _bloc()["triggers"] == [{"trigger": "time_pattern", "minutes": "/5"}]
    comptes = None
    for n in range(1, 10):
        allume, comptes, ecrans = _releve(comptes, "99999")
        assert (allume, ecrans) == ((True, ["salon"]) if n >= 7 else (False, [])), n
    assert comptes == {"salon": 7}, "compte arrêté : plus rien n'est écrit en base"


def test_chaque_ecran_a_son_compte():
    # Le creux bref de la chambre n'est pas signalé avec le salon, ni son compte hérité.
    assert _releve({"salon": 6}, "90000", "60000") == (True, {"salon": 7, "chambre": 1}, ["salon"])
    assert _releve({"salon": 6}, "181000", "60000") == (False, {"chambre": 1}, [])


def test_une_ancienne_entite_sans_valeur_ne_fige_pas_le_compte():
    assert _releve({"chambre": 1}, "181000", "60000")[1] == {"chambre": 2}
    assert _releve({"chambre": 7}, "181000", "181000") == (False, {}, [])


def _etat(ecrans):
    return SimpleNamespace(attributes={} if ecrans is None else {"ecrans": ecrans})


@pytest.mark.parametrize("avant, apres, attendus", [
    ([], ["salon"], ["salon"]),
    (["salon"], ["salon", "chambre"], ["chambre"]),
    (["salon"], [], []),
    (None, ["salon"], []),       # rechargement des modèles : déjà signalé
    (["salon"], None, []),
])
def test_une_alerte_par_ecran_qui_entre_dans_la_liste(avant, apres, attendus):
    auto = next(a for a in _sante()["automation"] if a["id"] == "tab5_health_memoire_basse")
    (capteur,) = _bloc()["binary_sensor"]
    assert auto["triggers"] == [
        {"trigger": "state", "entity_id": capteur["default_entity_id"], "attribute": "ecrans"}]
    rendu = _env().from_string(auto["variables"]["nouveaux"]).render(
        trigger=SimpleNamespace(from_state=_etat(avant), to_state=_etat(apres)))
    assert yaml.safe_load(rendu) == attendus
    (boucle,) = [a["repeat"] for a in auto["actions"]]
    (notif,) = [a for a in boucle["sequence"] if a.get("action") == "script.tab5_health_notify"]
    assert notif["data"]["notification_id"] == "tab5_health_memoire_{{ repeat.item }}"
