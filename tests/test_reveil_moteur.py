# -*- coding: utf-8 -*-
"""Moteur du réveil sous le détecteur d'erreurs mémoire (analyse du 27/12/2026).

`tools/test_alarm_clock.cpp` est déjà compilé et lancé par le job `python` de la CI, sans
détecteur : une lecture hors de `cal_jours_data[]` (la veille du premier jour, repos
minimum) y passait inaperçue. Ici, le même test sous ASan + UBSan, comme les échecs et les
dames. Sauté sur un poste sans g++ ; la CI, elle, en a un.
"""
import shutil
import subprocess

import pytest

from tests.commun import REPO

SOURCES = ["tools/test_alarm_clock.cpp", "Tab5/socle/alarm_clock.cpp", "Tab5/socle/tab5_core.cpp",
           "Tab5/socle/tab5_i18n.cpp"]


@pytest.mark.skipif(shutil.which("g++") is None, reason="pas de g++ sur ce poste")
def test_moteur_du_reveil_sans_erreur_memoire(tmp_path):
    binaire = tmp_path / "test_alarm_clock"
    compilation = subprocess.run(
        ["g++", "-std=c++17", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
         "-fno-omit-frame-pointer", "-I", "Tab5/socle", "-o", str(binaire), *SOURCES],
        cwd=REPO, capture_output=True, text=True)
    assert compilation.returncode == 0, compilation.stderr[-3000:]
    essai = subprocess.run([str(binaire)], cwd=REPO, capture_output=True, text=True, timeout=300)
    assert essai.returncode == 0, (essai.stdout + essai.stderr)[-3000:]
