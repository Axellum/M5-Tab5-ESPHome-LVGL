# -*- coding: utf-8 -*-
"""Captures du rendu en parts parallèles (tools/rendu/en_parallele.py) : aucun écran perdu
ni répété par le découpage, et un bilan réuni égal à celui d'une seule passe."""
import argparse
import json
import sys

import capturer
import en_parallele
from ecrans import ECRANS
import pytest
import yaml
from tests.commun import lire


@pytest.mark.parametrize("carte, sans_jeux", [("tab5", False), ("tab5", True), ("waveshare-7b", False)])
@pytest.mark.parametrize("n", [1, 2, 4, 7])
def test_les_parts_redonnent_tous_les_ecrans(carte, sans_jeux, n):
    ecrans = capturer.ecrans_a_capturer(carte, sans_jeux=sans_jeux)
    parts = [capturer.tranche(ecrans, (i, n), capturer.duree_ecran) for i in range(1, n + 1)]
    assert len(ecrans) > 100
    assert [e.nom for p in parts for e in p] == [e.nom for e in ecrans]
    durees = [sum(map(capturer.duree_ecran, p)) for p in parts]
    assert max(durees) - min(durees) < 60, "parts déséquilibrées : la plus longue fait la durée de la tâche"


def test_les_parts_redonnent_la_galerie():
    combis = capturer.combinaisons_galerie()
    assert sum((capturer.tranche(combis, (i, 4)) for i in range(1, 5)), []) == combis


@pytest.mark.parametrize("texte", ["0/4", "5/4", "2", "a/b", "1/0"])
def test_part_mal_ecrite_refusee(texte):
    with pytest.raises(argparse.ArgumentTypeError):
        capturer.lire_part(texte)


def _part(dossier, captures: dict[str, bytes], doublons=()):
    dossier.mkdir()
    for nom, contenu in captures.items():
        (dossier / f"{nom}.png").write_bytes(contenu)
    bilan = {n: {"ecran": "Home", "coupes": 0, "hors": 0, "barres": 0, "doublon_de": dict(doublons).get(n)}
             for n in captures}
    (dossier / "ecrans-tab5.json").write_text(json.dumps(bilan), encoding="utf-8")
    return dossier


def test_reunir_garde_l_ordre_et_voit_les_doublons_entre_parts(tmp_path):
    a = _part(tmp_path / "part-1", {"1-scene": b"s", "volet": b"v"})
    b = _part(tmp_path / "part-2", {"1-scene": b"s", "clim": b"v", "aide": b"x"})
    cible = tmp_path / "captures"
    cible.mkdir()
    alertes = en_parallele.reunir([a, b], cible)
    bilan = json.loads((cible / "ecrans-tab5.json").read_text(encoding="utf-8"))
    assert list(bilan) == ["1-scene", "volet", "clim", "aide"]
    assert bilan["clim"]["doublon_de"] == "volet" and bilan["aide"]["doublon_de"] is None
    assert len(alertes) == 1 and "clim : identique à volet" in alertes[0]
    assert sorted(p.stem for p in cible.glob("*.png")) == ["1-scene", "aide", "clim", "volet"]


def test_reunir_signale_une_scene_differente(tmp_path):
    a = _part(tmp_path / "part-1", {"1-scene": b"s"})
    b = _part(tmp_path / "part-2", {"1-scene": b"autre"})
    cible = tmp_path / "captures"
    cible.mkdir()
    assert any("1-scene : capture différente dans part-2" in t for t in en_parallele.reunir([a, b], cible))
    assert (cible / "1-scene.png").read_bytes() == b"s"


def test_les_workflows_passent_par_les_parts():
    for fichier, job in (("rendu-host.yml", "rendu"), ("rendu-host.yml", "rendu-7b"), ("sanitizers.yml", "sanitizers")):
        etapes = yaml.safe_load(lire(".github", "workflows", fichier))["jobs"][job]["steps"]
        assert "tools/rendu/en_parallele.py" in "\n".join(str(e.get("run", "")) for e in etapes), (fichier, job)


# --- Codes de sortie : un écran perdu ne passe jamais au vert --------------------------

def _lancer(monkeypatch, tmp_path, jouer, *options):
    """en_parallele.main avec des tablettes simulées : `jouer(numero, dossier)` écrit les
    captures de la part et rend (code du script, tablette vivante)."""
    class Fausse:
        def __init__(self, numero, programme, prefs, captures, journal):
            self.numero, self.captures = numero, captures
            captures.mkdir(parents=True)

        def passe(self, *_):
            (self.captures / "capturer.log").write_text("", encoding="utf-8")
            code, vivante = jouer(self.numero, self.captures)
            return code == 0 and vivante

    cle = tmp_path / "cle.txt"
    cle.write_text("x", encoding="utf-8")
    import demo_pusher
    monkeypatch.setattr(demo_pusher, "FICHIER_CLE_DEMO", cle)
    monkeypatch.setattr(en_parallele, "Tablette", Fausse)
    monkeypatch.setenv("ESPHOME_PREFDIR", str(tmp_path / "prefs"))
    monkeypatch.setattr(sys, "argv", ["en_parallele.py", "--programme", "p", "--dossier", str(tmp_path / "c"),
                                      "--parts", "2", *options])
    return en_parallele.main()


def _ecrire(dossier, captures: dict[str, bytes]):
    for nom, contenu in captures.items():
        (dossier / f"{nom}.png").write_bytes(contenu)
    (dossier / "ecrans-tab5.json").write_text(json.dumps({n: {"doublon_de": None} for n in captures}),
                                              encoding="utf-8")


@pytest.mark.parametrize("code, vivante, attendu", [(0, True, 0), (1, True, 1), (0, False, 1)])
def test_script_en_echec_ou_tablette_morte_font_echouer(monkeypatch, tmp_path, code, vivante, attendu):
    def jouer(numero, dossier):
        _ecrire(dossier, {f"e{numero}": bytes([numero])})
        return (code, vivante) if numero == 2 else (0, True)
    assert _lancer(monkeypatch, tmp_path, jouer) == attendu


def test_aucune_capture_fait_echouer(monkeypatch, tmp_path):
    assert _lancer(monkeypatch, tmp_path, lambda *_: (0, True)) == 1


def _tous_ouverts() -> dict[str, dict]:
    """Un bilan où chaque écran est ouvert, chacun avec son image."""
    return {e.nom: {"ecran": "Home" if en_parallele.sur_l_accueil(e.nom) else "Autre",
                    "image": e.nom.encode()} for e in ECRANS}


def _strict(monkeypatch, tmp_path, ecrans: dict[str, dict], *options) -> int:
    def jouer(numero, dossier):
        part = {n: m for i, (n, m) in enumerate(ecrans.items()) if (i < len(ecrans) // 2) == (numero == 1)}
        for nom, m in part.items():
            if m["image"] is not None:
                (dossier / f"{nom}.png").write_bytes(m["image"])
        (dossier / "ecrans-tab5.json").write_text(
            json.dumps({n: {"ecran": m["ecran"], "doublon_de": None} for n, m in part.items()}), encoding="utf-8")
        return 0, True
    return _lancer(monkeypatch, tmp_path, jouer, *options)


@pytest.mark.parametrize("nom, change, attendu", [
    (None, {}, 0),
    ("jeu-go", {"ecran": "Home"}, 1),                    # resté sur l'accueil, image différente (l'horloge)
    ("jeu-go", {"image": None}, 1),                      # aucune capture
    ("jeu-go", {"image": b"arcade"}, 1),                 # même image que l'Arcade
    ("accueil-mode-discussion", {"ecran": "Weather"}, 1),  # une fenêtre restée ouverte sur l'accueil
    ("aller-volet", {"image": b"volet"}, 0),             # doublon attendu
])
def test_un_ecran_non_ouvert_fait_echouer_en_mode_strict(monkeypatch, tmp_path, nom, change, attendu):
    ecrans = _tous_ouverts()
    if nom:
        ecrans[nom] |= change
    assert _strict(monkeypatch, tmp_path, ecrans, "--ecrans-stricts") == attendu
    if attendu:
        (tmp_path / "bis").mkdir()
        assert _strict(monkeypatch, tmp_path / "bis", ecrans) == 0


def test_un_ecran_absent_du_bilan_fait_echouer(monkeypatch, tmp_path):
    ecrans = _tous_ouverts()
    del ecrans["jeu-go"]
    assert _strict(monkeypatch, tmp_path, ecrans, "--ecrans-stricts") == 1


def test_jumeaux_du_mode_ha():
    noms = {e.nom for e in capturer.ecrans_a_capturer("tab5")}
    assert set(en_parallele.JUMEAUX_DU_MODE_HA) | set(en_parallele.JUMEAUX_DU_MODE_HA.values()) <= noms
    assert en_parallele.jumeaux("accueil-appareils-6-elements", "accueil-ha-6-elements")
    assert en_parallele.jumeaux("accueil-ha-6-elements", "accueil-appareils-6-elements")
    assert not en_parallele.jumeaux("jeu-go", "accueil-appareils-6-elements")


def test_doublons_attendus_sont_des_ecrans():
    attendus = en_parallele.DOUBLONS_ATTENDUS | en_parallele.DOUBLONS_SANS_DATE_FIGEE
    assert attendus <= {e.nom for e in capturer.ecrans_a_capturer("tab5")}


@pytest.mark.parametrize("depart, attendu", [("2026-06-16 07:45:00", 1), ("", 0)])
def test_les_pages_datees_ne_manquent_que_sans_date_figee(monkeypatch, tmp_path, depart, attendu):
    ecrans = _tous_ouverts()
    ecrans["voitures-charge-1"]["image"] = ecrans["voitures-1"]["image"]
    monkeypatch.setenv("DEPART", depart)
    assert _strict(monkeypatch, tmp_path, ecrans, "--ecrans-stricts") == attendu


@pytest.mark.parametrize("part, attendu", [("1/4", 0), ("1/1", 1)])
def test_part_sans_ecran(monkeypatch, tmp_path, part, attendu):
    """`--seulement` avec moins d'écrans que de parts : une part vide n'est pas un échec ; un
    écran demandé mais sans image en reste un."""
    async def rien(*_):
        return []
    monkeypatch.setattr(capturer, "capturer", rien)
    monkeypatch.setattr(sys, "argv", ["capturer.py", "--dossier", str(tmp_path), "--part", part,
                                      "--seulement", "calendrier"])
    vides = [i for i in range(1, 5) if not capturer.tranche(
        capturer.ecrans_a_capturer("tab5", {"calendrier"}), (i, 4), capturer.duree_ecran)]
    assert 1 in vides
    assert capturer.main() == attendu


def test_un_ecran_a_la_demande_n_est_ni_capture_ni_attendu(tmp_path):
    """« reglages-camera » : seulement nommé, et seulement sur le Tab5 (firmware avec caméra)."""
    a_part = {e.nom for e in ECRANS if e.a_la_demande}
    assert a_part == {"reglages-camera", "reglages-camera-coupee"}
    assert not a_part & {e.nom for e in capturer.ecrans_a_capturer("tab5")}
    assert a_part == {e.nom for e in capturer.ecrans_a_capturer("tab5", a_part)}
    assert not capturer.ecrans_a_capturer("waveshare-7b", a_part)
    assert not a_part & set(en_parallele.ecrans_fermes(tmp_path))
