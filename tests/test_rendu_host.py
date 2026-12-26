# -*- coding: utf-8 -*-
"""Rendu hors tablette (lot 7) : tab5-rendu-host.yaml reprend l'on_boot de l'interface.

Ses lambdas sont des copies de celles de tab5-ha-hmi.yaml (sans le matériel). Si l'une
change d'un côté seulement, le rendu dessinerait autre chose que la tablette : ce test
exige que chaque lambda du rendu figure telle quelle dans le point d'entrée réel. Il
vérifie aussi que les bouchons ne partent jamais dans le firmware de la tablette."""
import os
import re

import yaml
from tests.commun import ChargeurSansBalises, lire as _lire

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def _on_boot(texte):
    return texte.split("  on_boot:", 1)[1].split("\nhost:", 1)[0].split("\npackages:", 1)[0]


def _lambdas(bloc):
    """Corps des lambdas (bloc `|-` ou ligne simple), espaces de tête retirés."""
    corps = []
    # `[ \t].*` et non `[ \t]+.*` : une seule façon de lire chaque ligne, pas de ReDoS (CodeQL py/redos).
    for m in re.finditer(r"- lambda: \|-\n((?:[ \t].*\n|\n)+?)(?=[ \t]*- |\Z)", bloc):
        lignes = [l.strip() for l in m.group(1).splitlines() if l.strip()]
        corps.append("\n".join(lignes))
    corps += re.findall(r"- lambda: '([^'\n]+)'", bloc)
    return corps


def _normaliser(texte):
    return "\n".join(l.strip() for l in texte.splitlines() if l.strip())


def test_lambdas_du_rendu_copiees_de_la_tablette():
    rendu = _lambdas(_on_boot(_lire("tab5-rendu-host.yaml")))
    tablette = _normaliser(_on_boot(_lire("tab5-ha-hmi.yaml")))
    assert len(rendu) == 4, "le motif ne trouve plus les lambdas de l'on_boot du rendu"
    for corps in rendu:
        assert corps in tablette, "lambda du rendu absente de tab5-ha-hmi.yaml :\n" + corps[:200]


def test_bouchons_jamais_dans_le_firmware():
    tablette = _lire("tab5-ha-hmi.yaml")
    assert "Tab5/rendu" not in tablette and "external_components" not in tablette
    assert "platform: snapshot" not in tablette


def test_rendu_sans_materiel_de_la_tablette():
    rendu = _lire("tab5-rendu-host.yaml")
    for package in MATERIEL:
        assert package not in rendu, package
    assert "\nhost:" in rendu


# Packages de la tablette que le rendu ne charge pas : du matériel, remplacé par
# Tab5/rendu/bouchons.yaml, ou la publication (OTA et mise à jour, sans écran, lot 6c).
# Tout autre package doit être repris. Depuis l'ADR-0061, le matériel et l'écran passent
# par le package de la carte (carte-<carte>.yaml) et la centrale inertielle par un choix
# (tab5-imu.yaml sur le Tab5, tab5-imu-absente.yaml ailleurs) ; la géométrie de la carte, elle,
# est reprise (geometrie-<carte>.yaml, voir test_geometrie_de_la_meme_carte).
MATERIEL = ("Tab5/paquets/tab5-hardware.yaml", "Tab5/paquets/ecran-", "Tab5/paquets/tab5-sensors-diagnostics.yaml", "Tab5/paquets/tab5-imu",
            "Tab5/paquets/publication-", "Tab5/paquets/carte-", "Tab5/paquets/tab5-camera-interne")
CARTE = "${ tab5_carte | default('tab5') | lower }"


def _includes(texte):
    bloc = texte.split("  includes:", 1)[1].split("\n  on_boot:", 1)[0]
    return re.findall(r"^\s+- (\S+)\s*$", bloc, re.M)


def _packages(texte):
    bloc = texte.split("\npackages:", 1)[1]
    return re.findall(r"!include (\S.*?)\s*$", bloc, re.M)


def test_memes_sources_cpp_que_la_tablette():
    rendu = _includes(_lire("tab5-rendu-host.yaml"))
    tablette = _includes(_lire("tab5-ha-hmi.yaml"))
    remplacants = [i for i in rendu if i.startswith("Tab5/rendu/")]
    assert remplacants, "les en-têtes de remplacement ont disparu"
    assert [i for i in rendu if i not in remplacants] == tablette


def test_chaque_package_de_la_tablette_repris_ou_materiel():
    rendu = set(_packages(_lire("tab5-rendu-host.yaml")))
    for package in _packages(_lire("tab5-ha-hmi.yaml")):
        if package.startswith(MATERIEL):
            continue
        assert package in rendu, f"{package} : à reprendre dans tab5-rendu-host.yaml (ou matériel ?)"


def test_geometrie_de_la_meme_carte():
    """Le rendu prend la géométrie (taille, rotation, polices) de la carte que la tablette
    compile, choisie par la même substitution `tab5_carte` (ADR-0061)."""
    assert f"Tab5/paquets/carte-{CARTE}.yaml" in _packages(_lire("tab5-ha-hmi.yaml"))
    assert f"Tab5/paquets/geometrie-{CARTE}.yaml" in _packages(_lire("tab5-rendu-host.yaml"))
    for carte in ("tab5", "waveshare-7b"):
        assert f"geometrie: !include geometrie-{carte}.yaml" in _lire("Tab5", "paquets", f"carte-{carte}.yaml"), carte


def test_workflow_seulement_si_l_ecran_change_et_annule_sur_pr():
    """rendu-host.yml (28/09/2026) : un merge de doc seule ne relance pas 13 min de rendu
    sur main, et un nouveau commit sur une PR annule le run devenu inutile."""
    workflow = yaml.safe_load(_lire(".github", "workflows", "rendu-host.yml"))
    declencheurs = workflow.get("on") or workflow[True]  # « on » lu comme un booléen
    assert declencheurs["push"]["paths"] == declencheurs["pull_request"]["paths"]
    assert "Tab5/**" in declencheurs["pull_request"]["paths"]
    assert workflow["concurrency"]["cancel-in-progress"] == "${{ github.event_name == 'pull_request' }}"


def test_rendu_compile_une_fois_et_partage_le_programme():
    """OUT-6 (audit du 07/10/2026) : les neuf tâches « rendu » recompilaient chacune la
    même tablette virtuelle (~2 min de runner chacune). La tâche « compiler » la compile
    une fois et passe le programme en artefact ; les noms des tâches lues par la protection
    de branche et par les références (rendu, comparer) ne changent pas."""
    jobs = yaml.safe_load(_lire(".github", "workflows", "rendu-host.yml"))["jobs"]
    assert {"compiler", "rendu", "comparer"} <= set(jobs)
    assert jobs["rendu"]["needs"] == "compiler"
    compiler = "\n".join(str(e.get("run", "")) for e in jobs["compiler"]["steps"])
    rendu = "\n".join(str(e.get("run", "")) for e in jobs["rendu"]["steps"])
    # Sans la caméra interne, sauf un lancement à la main qui la demande.
    assert 'esphome -s tab5_camera_interne "$CAMERA" compile tab5-rendu-host.yaml' in compiler
    camera = [e["env"]["CAMERA"] for e in jobs["compiler"]["steps"] if "CAMERA" in e.get("env", {})]
    assert camera == ["${{ inputs.camera || 'non' }}"]
    assert " compile tab5-rendu-host" not in rendu
    assert any(e.get("with", {}).get("name") == "rendu-programme" for e in jobs["rendu"]["steps"])
    assert 'chmod +x "$prog"' in rendu  # un artefact perd le bit d'exécution


def test_switch_decors_galerie_correspond_au_yaml():
    """SWITCH_DECORS de capturer.py doit désigner exactement le switch tab5_theme_decors."""
    capturer = _lire("tools", "rendu", "capturer.py")
    correspondance = re.search(r'^SWITCH_DECORS = "([^"]+)"$', capturer, re.M)
    assert correspondance, "SWITCH_DECORS absent de tools/rendu/capturer.py"
    themes = yaml.load(_lire("Tab5", "paquets", "tab5-themes.yaml"), Loader=ChargeurSansBalises)
    switch = next(s for s in themes["switch"] if s["id"] == "tab5_theme_decors")
    assert switch["name"] == correspondance.group(1)
