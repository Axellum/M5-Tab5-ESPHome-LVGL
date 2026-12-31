# -*- coding: utf-8 -*-
"""[AI-CONTEXT] Formats de couleur de LVGL que le firmware dessine (17/10/2026).

Une image RGB565 réduite (caméras, pochettes en COVER) ou arrondie et recolorée (vignette
de caméra appuyée) passe par lv_draw_sw_transform, qui la convertit en RGB565A8. ESPHome
n'active LV_DRAW_SW_SUPPORT_RGB565A8 que pour une `image:` RGB565 transparente ; sans
lui, LVGL écrit « Color format 0x12 is not enabled » et dessine un tampon non initialisé
(journal de husyildiz, discussion #278). Trois verrous, gardés ici :

- le drapeau dans `esphome: build_flags` de la tablette et du rendu (lu directement
  depuis ESPHome 2026.9.1 ; l'ancienne clé `platformio_options:` est retirée) ;
- le `#error` de tab5_cameras.cpp, qui arrête le build si le drapeau se perd ;
- l'étape « Formats de couleur de LVGL » des deux tâches du rendu (rendu-host.yml), qui
  échoue si le journal du rendu contient l'avertissement.

Et les anciennes fonctions à drapeau (31/12/2026) : LVGL 9.6 les garde, mais écrit un avertissement
au journal à chaque appel (une ligne par page ouverte, vu sur la 7B).
"""
from __future__ import annotations

import re

import yaml

from tests.commun import REPO, TAB5, ChargeurSansBalises, fichiers_du_depot, lire, source

DRAPEAU = "-DLV_DRAW_SW_SUPPORT_RGB565A8=1"


def _esphome(fichier: str) -> dict:
    """Le seul bloc `esphome:` (le reste du fichier a des `<<: !include` que PyYAML refuse)."""
    lignes = lire(fichier).splitlines()
    debut = lignes.index("esphome:")
    fin = next(n for n in range(debut + 1, len(lignes)) if lignes[n][:1] not in ("", " ", "#"))
    return yaml.load("\n".join(lignes[debut:fin]), Loader=ChargeurSansBalises)["esphome"]


def test_drapeau_dans_build_flags_de_la_tablette_et_du_rendu():
    for fichier in ("tab5-ha-hmi.yaml", "tab5-rendu-host.yaml"):
        bloc = _esphome(fichier)
        assert DRAPEAU in bloc.get("build_flags", []), (
            f"{fichier} : {DRAPEAU} doit être sous esphome: build_flags "
            "(ESPHome 2026.12.2 retire la clé platformio_options:)")
        assert "platformio_options" not in bloc, f"{fichier} : platformio_options ne doit plus être présent"


def test_le_build_s_arrete_sans_le_drapeau():
    texte = source("tab5_cameras.cpp").read_text(encoding="utf-8")
    assert "#if !LV_DRAW_SW_SUPPORT_RGB565A8\n#error" in texte


def test_le_rendu_echoue_sur_un_format_non_active():
    flux = yaml.load(lire(".github/workflows/rendu-host.yml"), Loader=ChargeurSansBalises)
    for tache in ("rendu", "rendu-7b"):
        etapes = [e for e in flux["jobs"][tache]["steps"] if str(e.get("name", "")).startswith("Formats de couleur de LVGL")]
        assert len(etapes) == 1, f"tâche {tache} : étape « Formats de couleur de LVGL » absente"
        run = etapes[0]["run"]
        assert "is not enabled" in run and "exit 1" in run
        assert etapes[0].get("if") == "always()"


def test_aucune_ancienne_fonction_a_drapeau():
    """lv_obj_set_flag(o, LV_OBJ_FLAG_X, v) et ses sœurs : lv_obj_set_x(o, v), sans ligne au journal."""
    ancienne = re.compile(r"\blv_obj_(?:set|add|remove|clear|update|has)_flag(?:_any)?\(")
    fautes = []
    for motif in ("*.cpp", "*.h", "*.yaml"):
        for fichier in fichiers_du_depot(TAB5, motif):
            for n, ligne in enumerate(fichier.read_text(encoding="utf-8").splitlines(), 1):
                if ancienne.search(ligne.split("//")[0]):
                    fautes.append(f"{fichier.relative_to(REPO).as_posix()}:{n}")
    assert not fautes, f"fonction périmée de LVGL 9.6 : {fautes}"
