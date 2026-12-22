# -*- coding: utf-8 -*-
"""Captures du rendu en parts parallèles (tools/rendu/en_parallele.py) : aucun écran perdu
ni répété par le découpage, et un bilan réuni égal à celui d'une seule passe."""
import argparse
import json

import capturer
import en_parallele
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
