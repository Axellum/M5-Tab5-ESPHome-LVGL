"""Style « Nuages » des jours (ADR-0088, 30/12/2026) : les huit champs que tab5_push.yaml ajoute à
la fin de chaque jour (vent, direction, pluie, nuages par étage et force de la pluie par tranche de
3 h, température de chaque heure). Données inventées."""
import datetime as dt
import re
from pathlib import Path

import pytest

from tests.test_meteo_icones_nuit import ACTION_JOURS, UTC
from tests.test_meteo_sans_meteo_france import (
    ISTANBUL, _action, _entrees, _maison, _parcourir, _poussee, _rendre,
)

MAINTENANT = dt.datetime(2026, 10, 2, 13, 30, tzinfo=ISTANBUL)
VIDE = "--------"
TRAVAIL = "08:00-12:00 / 14:00-18:00"


def _heure(jour, h, **valeurs):
    t = dt.datetime(2026, 10, 2, h, tzinfo=ISTANBUL) + dt.timedelta(days=jour)
    return dict({"datetime": t.astimezone(UTC).isoformat(), "condition": "rainy", "temperature": 15.0}, **valeurs)


def _jour(j, **valeurs):
    t = dt.datetime(2026, 10, 2, tzinfo=ISTANBUL) + dt.timedelta(days=j)
    return dict({"datetime": t.astimezone(UTC).isoformat(), "condition": "rainy", "temperature": 20, "templow": 10}, **valeurs)


def _envoi(jours, heures, travail=False, **unites):
    etats, env = _maison(maintenant=MAINTENANT)[:2]
    auto, contexte = _poussee(etats, env)
    entite = contexte["meteo"]
    etats[entite].attributes.update({"wind_speed_unit": "km/h", "precipitation_unit": "mm"}, **unites)
    contexte["daily_var"] = {entite: {"forecast": jours}}
    contexte["hourly_var_tab5"] = {entite: {"forecast": heures}}
    if travail:
        contexte["jours_travail"] = {(MAINTENANT + dt.timedelta(days=j)).strftime("%Y-%m-%d"): TRAVAIL for j in range(15)}
    modele = next(n["variables"]["ciel_jours"] for n in _parcourir(auto["actions"])
                  if "ciel_jours" in (n.get("variables") or {}))
    contexte["ciel_jours"] = _rendre(env, modele, contexte)
    return _rendre(env, _action(auto["actions"], ACTION_JOURS)["data"]["payload"], contexte)


def _plus(*args, **kwargs):
    entrees = _entrees(_envoi(*args, **kwargs))
    assert len(entrees) == 15
    return [e[9:] for e in entrees]


def test_nuages_et_pluie_par_tranche():
    heures = [_heure(0, h, precipitation=0.0, cloud_coverage_high=100, cloud_coverage_mid=50, cloud_coverage_low=0)
              for h in range(13, 24)]
    heures += [_heure(1, h, precipitation=p, cloud_coverage_high=0, cloud_coverage_mid=c, cloud_coverage_low=100)
               for h, p, c in [(0, 0.0, 0), (1, 0.05, 30), (2, 0.0, 60), (3, 0.2, 0), (6, 1.0, 0), (9, 3.0, 0), (12, 5.0, 0),
                               (13, 1.5, 0), (21, 0.0, 0)]]
    vu = _plus([_jour(0, precipitation=0.0), _jour(1, precipitation=10.8)], heures)
    # Aujourd'hui : les tranches passées sont inconnues ; celle de 12 h commence à 13 h.
    assert vu[0][:7] == ["", "", "0.0", "----9999", "----4444", "----0000", "----0000"]
    # Demain : 0 à 4 selon les seuils (0,1, 1, 3 et 6 mm), « - » sans prévision.
    assert vu[1][:7] == ["", "", "10.8", "00000--0", "30000--0", "99999--9", "01234--0"]
    assert vu[2:] == [[]] * 13, "jours sans ces données : inchangés"


@pytest.mark.parametrize("total, forces", [
    (0.0, "00000000"), (0.4, "00000000"), (1.0, "01010101"), (1.9, "01010101"),
    (8.0, "22222222"), (24.0, "33333333"), (60.0, "44444444"),
])
def test_total_du_jour_sans_heures(total, forces):
    assert _plus([_jour(0, precipitation=total)], [])[0] == ["", "", str(total), VIDE, VIDE, VIDE, forces]


def test_reste_du_jour_apres_les_dernieres_heures():
    """Heures connues jusqu'à 11 h, 4 mm ; il en reste 10 pour les quatre tranches d'après."""
    heures = [_heure(2, h, precipitation=4.0 if h == 9 else 0.0) for h in range(12)]
    assert _plus([_jour(0), _jour(1), _jour(2, precipitation=14.0)], heures)[2][6] == "00032222"
    assert _plus([_jour(0), _jour(1), _jour(2, precipitation=4.2)], heures)[2][6] == "00030000"
    assert _plus([_jour(0), _jour(1), _jour(2)], heures)[2][6] == "0003----", "total inconnu"


@pytest.mark.parametrize("unite, vent", [("km/h", "10"), ("m/s", "36"), ("mph", "16"), ("Beaufort", "")])
def test_vent_du_jour(unite, vent):
    vu = _plus([_jour(0, wind_speed=10.0, wind_bearing=251.4)], [], wind_speed_unit=unite)[0]
    assert vu == [vent, "251", "", VIDE, VIDE, VIDE, VIDE]


def test_pluie_en_pouces():
    vu = _plus([_jour(0, precipitation=1.0)], [_heure(0, 15, precipitation=0.1)], precipitation_unit="in")[0]
    assert (vu[2], vu[6][5]) == ("25.4", "2")


def test_sans_ces_donnees_le_jour_d_avant():
    assert _plus([_jour(j) for j in range(15)], [_heure(0, 14, temperature=None)]) == [[]] * 15


def test_temperature_heure_par_heure():
    """De 5 degrés sous la plus basse (10) à 5 au-dessus de la plus haute (20) : 0 à 61."""
    heures = [_heure(0, 14, temperature=5.0), _heure(0, 15, temperature=10.0), _heure(0, 16, temperature=20.0),
              _heure(0, 17, temperature=25.0), _heure(0, 18, temperature=-9), _heure(0, 19, temperature=40)]
    vu = _plus([_jour(0), _jour(1)], heures)
    assert vu[0] == ["", "", "", VIDE, VIDE, VIDE, VIDE, "-" * 14 + "0Fkz--" + "-" * 4]
    assert vu[1] == []


def test_un_ciel_illisible_n_arrete_pas_les_envois():
    auto = _poussee(*_maison(maintenant=MAINTENANT)[:2])[0]
    etape = next(n for n in _parcourir(auto["actions"]) if "ciel_jours" in (n.get("variables") or {}))
    assert etape["continue_on_error"] is True


def test_quinze_jours_pleins_tiennent_dans_le_payload():
    heures = [_heure(j, h, precipitation=9.9, cloud_coverage_high=100, cloud_coverage_mid=100, cloud_coverage_low=100)
              for j in range(15) for h in range(24)]
    jours = [_jour(j, condition="partlycloudy-night", temperature=-10.5, templow=-20.5, wind_speed=120.0, wind_bearing=359,
                   precipitation=237.6) for j in range(15)]
    payload = _envoi(jours, heures, travail=True)
    assert TRAVAIL in payload
    assert len(payload.encode("utf-8")) <= 2048, "au-delà, la tablette refuse tout le payload (kPrevisionsMax)"


def test_temperature_du_jour_inconnue():
    """Sans plus basse ou plus haute, pas d'échelle : les heures ne partent pas, le jour oui."""
    vu = _entrees(_envoi([_jour(0, templow=None), _jour(1)], [_heure(0, 14), _heure(1, 14)]))
    assert vu[0][3:5] == ["", "20.0"] and vu[0][9:] == []
    assert vu[1][16] == "-" * 14 + "U" + "-" * 9


def test_heures_de_tous_les_jours_montres():
    """Home Assistant envoie la température des heures pour chaque jour de la page Météo."""
    montres = int(re.search(r"kCielJours = (\d+);", (Path(__file__).resolve().parent.parent / "Tab5/socle/tab5_ciel.h").read_text(encoding="utf-8"))[1])
    vu = _plus([_jour(j) for j in range(15)], [_heure(j, 15, temperature=12.0) for j in range(15)])
    assert [len(j) == 8 for j in vu] == [True] * montres + [False] * (15 - montres)
