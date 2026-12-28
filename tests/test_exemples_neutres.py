# -*- coding: utf-8 -*-
"""[AI-CONTEXT] Les exemples du dépôt (usages, commentaires, documentation) valent pour tout
le monde : un chemin est relatif au dépôt ou part d'un dossier standard, une adresse est
celle des exemples (192.168.1.x, ou 192.168.4.1, le point d'accès de la tablette).

@ai_instruction Un échec se corrige dans le fichier cité, avec un exemple neutre : pas
      d'exception ici pour un poste ou un réseau précis.
"""
from __future__ import annotations

import re
import subprocess

import pytest

from tests.commun import REPO

MOTIFS = {
    # C: est le disque standard de Windows ; `x://` est une adresse, pas un chemin.
    "disque": re.compile(r"(?<![A-Za-z0-9])[ABD-Z]:(?:\\|/(?!/))"),
    # web_user : le dossier fixe d'Emscripten (démo web).
    "dossier personnel": re.compile(r"\bUsers[\\/]+\w|(?<![\w.])/home/(?!web_user\b)\w"),
    "adresse": re.compile(r"\b(?:192\.168\.(?!1\.\d|4\.1\b)\d{1,3}\.\d{1,3}"
                          r"|10\.\d{1,3}\.\d{1,3}\.\d{1,3}"
                          r"|172\.(?:1[6-9]|2\d|3[01])\.\d{1,3}\.\d{1,3})\b"),
}


def _ecarts(texte: str) -> list[tuple[int, str]]:
    return [(n, nom) for n, ligne in enumerate(texte.splitlines(), 1)
            for nom, motif in MOTIFS.items() if motif.search(ligne)]


@pytest.mark.parametrize("ligne", [
    r"--build X:\dossier", "--build X:/dossier", r"C:\Users" + r"\nom\fichier",
    "/home" + "/nom/fichier", "--host 192.168." + "7.7", r"\\10.0." + r"0.7\config"])
def test_un_exemple_personnel_est_vu(ligne):
    assert _ecarts(ligne.replace("X:", "Q" + ":"))


@pytest.mark.parametrize("ligne", [
    r"C:\espidf", "https://exemple.org/home/x", "192.168.1.42", "http://192.168.4.1", "192.168.x.x"])
def test_un_exemple_neutre_passe(ligne):
    assert not _ecarts(ligne)


def test_exemples_neutres_dans_tout_le_depot():
    noms = subprocess.run(["git", "ls-files", "-z"], cwd=REPO, capture_output=True,
                          check=True).stdout.decode("utf-8").split("\0")
    ecarts = []
    for nom in filter(None, noms):
        chemin = REPO / nom
        if nom == "tests/test_exemples_neutres.py" or not chemin.is_file():
            continue
        try:
            texte = chemin.read_text(encoding="utf-8")
        except UnicodeDecodeError:
            continue  # image, police, son
        ecarts += [f"{nom}:{n} ({quoi})" for n, quoi in _ecarts(texte)]
    assert not ecarts, "exemple à rendre neutre : " + ", ".join(ecarts)
