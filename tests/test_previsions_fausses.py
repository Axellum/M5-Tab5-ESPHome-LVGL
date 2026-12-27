# -*- coding: utf-8 -*-
"""Prévisions et pluie : jamais un 0 inventé, jamais un jour à la place d'un autre (27/12/2026).
Les deux témoins gardent ce qui était juste."""
import datetime as dt

import jinja2
from jinja2.sandbox import ImmutableSandboxedEnvironment

import tests.test_meteo_sans_meteo_france as meteo
from tests.test_meteo_icones_nuit import ACTION_JOURS, _payload_heures
from tests.test_meteo_sans_meteo_france import ISTANBUL, _action, _entrees, _maison, _poussee, _rendre
from tests.test_pluie_sans_meteo_france import _capteur_pluie

UTC = dt.timezone.utc


def _jour(d, maxi, **autres):
    minuit = dt.datetime(2026, 10, d, tzinfo=ISTANBUL)
    return dict({"datetime": minuit.astimezone(UTC).isoformat(), "condition": "sunny",
                 "temperature": maxi, "templow": maxi - 10}, **autres)


def _jours(maintenant, previsions):
    etats, env = _maison(maintenant=maintenant)[:2]
    auto, contexte = _poussee(etats, env)
    contexte = dict(contexte, type_jours="daily")
    contexte["daily_var"] = {contexte["meteo"]: {"forecast": previsions}}
    return _entrees(_rendre(env, _action(auto["actions"], ACTION_JOURS)["data"]["payload"], contexte))


def _nombre(champ):
    try:
        return float(champ)
    except ValueError:
        return None


LISTE = [_jour(2, 22), _jour(3, 23), _jour(4, 24)]


def test_temoin_avant_minuit():
    e = _jours(dt.datetime(2026, 10, 2, 23, 50, tzinfo=ISTANBUL), LISTE)
    assert [_nombre(x[4]) for x in e[:3]] == [22, 23, 24]


def test_apres_minuit_aujourdhui_est_bien_aujourdhui():
    e = _jours(dt.datetime(2026, 10, 3, 0, 10, tzinfo=ISTANBUL), LISTE)
    assert [_nombre(x[4]) for x in e[:2]] == [23, 24]


def test_liste_qui_commence_demain():
    e = _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL), LISTE[1:])
    assert _nombre(e[1][4]) == 23
    assert e[0][7] == "1" or _nombre(e[0][4]) is None, "aujourd'hui inconnu"


def test_minuit_utc_a_l_ouest_de_greenwich(monkeypatch):
    """Météo-France date ses jours à minuit UTC : aux Antilles (UTC-4), l'heure locale est la veille."""
    antilles = dt.timezone(dt.timedelta(hours=-4))
    monkeypatch.setattr(meteo, "ISTANBUL", antilles)
    liste = [dict(_jour(2, m), datetime=f"2026-10-{d:02d}T00:00:00+00:00") for d, m in [(2, 22), (3, 23)]]
    e = _jours(dt.datetime(2026, 10, 2, 11, tzinfo=antilles), liste)
    assert [_nombre(x[4]) for x in e[:2]] == [22, 23]


def test_releve_dans_la_minute_de_minuit_utc(monkeypatch):
    """Une source qui date ses jours à l'heure du relevé (19:00:42 à New York) : le jour local."""
    est = dt.timezone(dt.timedelta(hours=-5))
    monkeypatch.setattr(meteo, "ISTANBUL", est)
    liste = [dict(_jour(2, m), datetime=f"2026-10-{d:02d}T00:00:42+00:00") for d, m in [(3, 22), (4, 23)]]
    e = _jours(dt.datetime(2026, 10, 2, 19, 5, tzinfo=est), liste)
    assert [_nombre(x[4]) for x in e[:2]] == [22, 23]


def test_un_jour_sans_date_n_arrete_pas_l_envoi():
    e = _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL), [{"condition": "sunny", "temperature": 9.0}] + LISTE)
    assert [_nombre(x[4]) for x in e[:3]] == [22, 23, 24]


def test_mini_ou_maxi_absente_nest_pas_zero():
    e = _jours(dt.datetime(2026, 10, 2, 12, tzinfo=ISTANBUL),
               [_jour(2, 22, templow=None), _jour(3, 23, temperature=None)])
    assert e[0][7] == "1" or _nombre(e[0][3]) is None
    assert e[1][7] == "1" or _nombre(e[1][4]) is None


def test_heure_sans_temperature_nest_pas_zero():
    t = dt.datetime(2026, 10, 2, 13, 30, tzinfo=ISTANBUL)
    e = _payload_heures(t, [{"datetime": t.astimezone(UTC).isoformat(), "condition": "cloudy"}])
    assert _nombre(e[0][3]) is None


def _pluie(etat):
    env = ImmutableSandboxedEnvironment(undefined=jinja2.StrictUndefined)
    env.globals.update(states=lambda e: etat, has_value=lambda e: False, state_attr=lambda e, a: None,
                       now=lambda: dt.datetime(2026, 10, 2, 12, tzinfo=UTC))
    return env.from_string(_capteur_pluie()[1]["state"]).render(
        source="Météo-France", mf_pluie="sensor.x_next_rain", serie=None).strip()


def test_temoin_pluie_unknown_reste_temps_sec():
    assert _pluie("unknown") == "@0,0"


def test_pluie_meteo_france_muette_nest_pas_temps_sec():
    assert _pluie("unavailable") == "@-1,0"
