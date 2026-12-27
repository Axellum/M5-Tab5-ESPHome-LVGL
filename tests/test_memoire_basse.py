# -*- coding: utf-8 -*-
"""Garde (i) « mémoire basse », packages/tab5_health.yaml (27/12/2026).

Home Assistant recevait la mémoire libre de la tablette sans jamais prévenir. Les modèles
sont rendus ici avec les écrans « salon » et « chambre » ; le seuil est comparé aux valeurs
normales de docs/performance.md, le délai et le câblage sont relus."""
import re

import jinja2
import pytest
import yaml

from tests.commun import ChargeurSansBalises, lire

SALON = "sensor.m5stack_tab5_home_assistant_hmi_free_ram_2"
CHAMBRE = "sensor.chambre_free_ram"


def _sante():
    return yaml.load(lire("HomeAssistant_Config", "packages", "tab5_health.yaml"), Loader=ChargeurSansBalises)


def _capteur():
    return next(c for bloc in _sante()["template"] for c in bloc.get("binary_sensor") or []
                if c["unique_id"] == "tab5_memoire_basse")


def _rendre(salon, chambre="181000"):
    """(allumé, écrans bas) pour ces deux valeurs, comme HA rend l'état et l'attribut."""
    etats = {SALON: salon, CHAMBRE: chambre}

    def flottant(valeur, defaut):
        try:
            return float(valeur)
        except ValueError:
            return defaut

    env = jinja2.Environment(undefined=jinja2.StrictUndefined)
    env.filters["float"] = flottant
    env.tests["match"] = lambda v, motif: re.match(motif, v) is not None
    env.globals.update(
        states=etats.__getitem__,
        state_attr=lambda e, a: [{"appareil": "salon"}, {"appareil": "chambre"}],
        device_entities=lambda d: {"salon": ["light.salon_display_backlight", SALON],
                                   "chambre": [CHAMBRE, "sensor.chambre_loop_time"]}[d])
    c = _capteur()
    allume, ecrans = (env.from_string(m).render().strip() for m in (c["state"], c["attributes"]["ecrans"]))
    return allume == "True", yaml.safe_load(ecrans)


@pytest.mark.parametrize("valeur", ["290000", "194416", "134000", "100000", "unavailable", "unknown"])
def test_valeurs_normales_ou_illisibles_n_allument_pas(valeur):
    assert _rendre(valeur) == (False, [])


def test_sous_le_seuil_l_ecran_est_designe():
    assert _rendre("99999") == (True, ["salon"])
    assert _rendre("181000", "60000") == (True, ["chambre"])
    assert _rendre("90000", "60000") == (True, ["salon", "chambre"])


def test_ni_creux_bref_ni_demarrage():
    assert _capteur()["delay_on"] == "00:30:00"


def test_l_automatisation_previent_pour_chaque_ecran():
    auto = next(a for a in _sante()["automation"] if a["id"] == "tab5_health_memoire_basse")
    assert auto["triggers"] == [
        {"trigger": "state", "entity_id": _capteur()["default_entity_id"], "to": "on"}]
    (boucle,) = [a["repeat"] for a in auto["actions"]]
    assert "'ecrans'" in boucle["for_each"]
    (notif,) = [a for a in boucle["sequence"] if a.get("action") == "script.tab5_health_notify"]
    assert notif["data"]["notification_id"] == "tab5_health_memoire_{{ repeat.item }}"
