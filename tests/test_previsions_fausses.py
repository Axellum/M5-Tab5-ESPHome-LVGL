# -*- coding: utf-8 -*-
"""Prévisions : jamais un jour à la place d'un autre, jamais un 0 inventé ; pluie : jamais « temps sec » quand
Météo-France ne répond pas (27/12/2026).

Les vrais modèles de packages/tab5_push.yaml et packages/tab5_meteo_sources.yaml sont rendus
avec les fausses entités de test_meteo_sans_meteo_france.py. Les tests « témoin » gardent ce
qui était juste."""
import datetime as dt

import jinja2
import pytest
from jinja2.sandbox import ImmutableSandboxedEnvironment

import tests.test_meteo_sans_meteo_france as meteo
from tests.test_meteo_icones_nuit import ACTION_JOURS, _payload_heures
from tests.test_meteo_sans_meteo_france import ISTANBUL, _action, _entrees, _maison, _poussee, _rendre
from tests.test_pluie_sans_meteo_france import _capteur_pluie

UTC = dt.timezone.utc
# Une case sans prévision, lue par tous les firmwares depuis la 3.0 : le champ « passé » à 1
# fait écrire « -- » à la tuile. Au bout de la liste, comme avant.
FIN_DE_LISTE = ("unknown", "0", "0", "1")
# Au début ou au milieu : sans condition, le popup Météo saute la ligne (tab5_meteo.cpp).
TROU = ("", "0", "0", "1")


def _jour(d, maxi):
    minuit = dt.datetime(2026, 10, d, tzinfo=ISTANBUL)
    return {"datetime": minuit.astimezone(UTC).isoformat(), "condition": "sunny",
            "temperature": maxi, "templow": maxi - 10}


def _jours(maintenant, previsions, type_jours="daily"):
    """Les quinze cases reçues par la tablette : (condition, mini, maxi, passé)."""
    etats, env = _maison(maintenant=maintenant)[:2]
    auto, contexte = _poussee(etats, env)
    contexte = dict(contexte, type_jours=type_jours)
    contexte["daily_var"] = {contexte["meteo"]: {"forecast": previsions}}
    entrees = _entrees(_rendre(env, _action(auto["actions"], ACTION_JOURS)["data"]["payload"], contexte))
    assert [e[0] for e in entrees] == [str(i) for i in range(15)]
    assert all(len(e) == 9 for e in entrees), "neuf champs, sinon la tablette ignore la case"
    return [(e[2], e[3], e[4], e[7]) for e in entrees]


def _case(maxi):
    return ("sunny", f"{maxi - 10}.0", f"{maxi}.0", "0")


LISTE = [_jour(2, 22), _jour(3, 23), _jour(4, 24)]


def test_temoin_avant_minuit():
    vu = _jours(dt.datetime(2026, 10, 2, 23, 50, tzinfo=ISTANBUL), LISTE)
    assert vu == [_case(22), _case(23), _case(24)] + [FIN_DE_LISTE] * 12


def test_temoin_sans_reponse_de_la_source():
    assert _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL), []) == [FIN_DE_LISTE] * 15


def test_apres_minuit_aujourdhui_est_bien_aujourdhui():
    """La liste du fournisseur, pas encore rafraîchie, commence à hier."""
    vu = _jours(dt.datetime(2026, 10, 3, 0, 10, tzinfo=ISTANBUL), LISTE)
    assert vu == [_case(23), _case(24)] + [FIN_DE_LISTE] * 13


def test_liste_qui_commence_demain():
    vu = _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL), LISTE[1:])
    assert vu == [TROU, _case(23), _case(24)] + [FIN_DE_LISTE] * 12


def test_jour_absent_au_milieu():
    vu = _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL), [LISTE[0], LISTE[2]])
    assert vu == [_case(22), TROU, _case(24)] + [FIN_DE_LISTE] * 12


def test_minuit_utc_a_l_ouest_de_greenwich(monkeypatch):
    """Météo-France date ses jours à minuit UTC : aux Antilles (UTC-4), l'heure locale est la veille."""
    antilles = dt.timezone(dt.timedelta(hours=-4))
    monkeypatch.setattr(meteo, "ISTANBUL", antilles)
    liste = [dict(_jour(2, m), datetime=f"2026-10-{d:02d}T00:00:00+00:00") for d, m in [(2, 22), (3, 23)]]
    vu = _jours(dt.datetime(2026, 10, 2, 11, tzinfo=antilles), liste)
    assert vu[:2] == [_case(22), _case(23)]


def test_releve_dans_la_minute_de_minuit_utc(monkeypatch):
    """Une source qui date ses jours à l'heure du relevé (19:00:42 à New York) : le jour local."""
    est = dt.timezone(dt.timedelta(hours=-5))
    monkeypatch.setattr(meteo, "ISTANBUL", est)
    liste = [dict(_jour(2, m), datetime=f"2026-10-{d:02d}T00:00:42+00:00") for d, m in [(3, 22), (4, 23)]]
    vu = _jours(dt.datetime(2026, 10, 2, 19, 5, tzinfo=est), liste)
    assert vu[:2] == [_case(22), _case(23)]


def test_un_jour_sans_date_n_arrete_pas_l_envoi():
    vu = _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL), [{"condition": "sunny", "temperature": 9}] + LISTE)
    assert vu[:3] == [_case(22), _case(23), _case(24)]


def _demi_journees(*jours):
    """Une source « twice_daily » (NWS) : un jour (sa maximale), puis une nuit (sa minimale)."""
    return [{"datetime": dt.datetime(2026, 10, d, h, tzinfo=ISTANBUL).isoformat(), "condition": "sunny",
             "temperature": t, "is_daytime": h == 6}
            for d, maxi in jours for h, t in ((6, float(maxi)), (18, float(maxi - 10)))]


@pytest.mark.parametrize("type_jours", ["twice_daily", "hourly"])
def test_source_sans_jours_liste_qui_commence_demain(type_jours):
    """Jours calculés d'après les demi-journées ou les heures : le premier jour vide arrêtait tout."""
    midi = dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL)
    vu = _jours(midi, _demi_journees((3, 23), (4, 24)), type_jours)
    assert vu == [TROU, _case(23), _case(24)] + [FIN_DE_LISTE] * 12
    vu = _jours(midi, _demi_journees((2, 22), (4, 24)), type_jours)
    assert vu == [_case(22), TROU, _case(24)] + [FIN_DE_LISTE] * 12


@pytest.mark.parametrize("type_jours", ["twice_daily", "hourly"])
def test_temoin_source_sans_jours(type_jours):
    vu = _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL), _demi_journees((2, 22), (3, 23)), type_jours)
    assert vu == [_case(22), _case(23)] + [FIN_DE_LISTE] * 13


def test_mini_ou_maxi_absente_part_vide():
    """Vide : « -- » à l'écran (tab5_parse.cpp) ; un firmware d'avant y lit 0, comme avant."""
    vu = _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL),
                [dict(LISTE[0], templow=None), dict(LISTE[1], temperature=None)])
    assert vu[:2] == [("sunny", "", "22.0", "0"), ("sunny", "13.0", "", "0")]


def test_heure_sans_temperature_part_vide():
    t = dt.datetime(2026, 10, 2, 13, 30, tzinfo=ISTANBUL)
    e = _payload_heures(t, [{"datetime": t.astimezone(UTC).isoformat(), "condition": "cloudy"}])
    assert e[0][2:] == ["cloudy", "", "0"]
    assert e[1][2:] == ["unknown", "", "0"], "au bout de la liste"


def _pluie(etat):
    env = ImmutableSandboxedEnvironment(undefined=jinja2.StrictUndefined)
    env.globals.update(states=lambda e: etat, has_value=lambda e: False, state_attr=lambda e, a: None,
                       now=lambda: dt.datetime(2026, 10, 2, 12, tzinfo=UTC))
    return env.from_string(_capteur_pluie()[1]["state"]).render(
        source="Météo-France", mf_pluie="sensor.x_next_rain", serie=None).strip()


def test_temoin_aucune_pluie_prevue_reste_temps_sec():
    assert _pluie("unknown") == "@0,0"


def test_meteo_france_muette_pas_de_donnees():
    """« @-1,0 » : « Pas de données » à l'écran (pluie_phrase_lire, tab5_parse.cpp)."""
    assert _pluie("unavailable") == "@-1,0"
