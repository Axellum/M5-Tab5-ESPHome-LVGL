# -*- coding: utf-8 -*-
"""tools/web/preparer_build.py — Démo web : ce que `construire.py` doit savoir du build
`host` d'ESPHome (options de compilation, dossiers de LVGL, noise-c et libsodium).

Depuis ESPHome 2026.12, la plateforme host ne passe plus par PlatformIO : plus de
platformio.ini, ESPHome calcule ses options et télécharge les bibliothèques lui-même, au
moment de compiler. Ce script lance `esphome compile` avec une étape de compilation
remplacée : elle demande à ESPHome ces options et ces dossiers, les écrit dans
<build>/demo_web.json et s'arrête là. Marche aussi sous Windows, où la compilation host
est refusée.

[AI-WARNING] `_flag_lists` et `_resolve_host_libraries` sont internes à ESPHome (lus dans la
2026.12.2) : une nouvelle version peut les renommer. demo-web.yml tourne donc sur les PR
qui changent tab5-ha-hmi.yaml (min_version), avant la release.

Usage : python tools/web/preparer_build.py [options d'esphome] <fichier.yaml>
    python tools/web/preparer_build.py -s rendu_nom tab5-web tab5-rendu-host.yaml
Donne le dossier de build sur une ligne de la sortie standard (« BUILD=… »).
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

DESCRIPTION = "demo_web.json"
# Clé de construire.py → nom de la bibliothèque (ESPHome la nomme « esphome__noise-c »).
BIBLIOTHEQUES = {"lvgl": "lvgl", "noise": "noise-c", "sodium": "libsodium"}


def racine_bibliotheque(dossier: Path) -> Path:
    """Le dossier qui porte library.json : celui d'un en-tête ou d'une source, ou un parent."""
    for d in (dossier, *dossier.parents):
        if (d / "library.json").is_file():
            return d
    raise SystemExit(f"library.json introuvable au-dessus de {dossier}")


def decrire(drapeaux: list[str], bibliotheques) -> dict:
    """Le contenu de demo_web.json, d'après les options C++ et les bibliothèques d'ESPHome."""
    dossiers = {}
    for lib in bibliotheques:
        nom = lib.name.replace("__", "/").rsplit("/", 1)[-1].lower()
        for cle, attendu in BIBLIOTHEQUES.items():
            if nom == attendu:
                dossiers[cle] = racine_bibliotheque(Path((lib.include_dirs or lib.sources)[0])).as_posix()
    if absentes := sorted(set(BIBLIOTHEQUES) - set(dossiers)):
        raise SystemExit(f"bibliothèques absentes du build : {absentes} "
                         f"(vues : {[lib.name for lib in bibliotheques]})")
    return {"drapeaux": list(drapeaux), "bibliotheques": dossiers}


def main() -> int:
    from esphome import __main__ as esphome
    from esphome.build_gen import host as generateur
    from esphome.components import host
    from esphome.core import CORE

    ecrits: list[Path] = []

    def noter_au_lieu_de_compiler(args, config) -> bool:
        _, cxx, _ = generateur._flag_lists()
        sortie = Path(CORE.build_path) / DESCRIPTION
        sortie.write_text(json.dumps(decrire(cxx, generateur._resolve_host_libraries()), indent=1),
                          encoding="utf-8")
        ecrits.append(sortie)
        return True

    host.run_compile = noter_au_lieu_de_compiler
    *options, fichier = sys.argv[1:]
    code = esphome.run_esphome(["esphome", *options, "compile", fichier])
    if not ecrits:
        print("ESPHome n'a pas appelé la compilation host : rien à décrire", file=sys.stderr)
        return code or 1
    print(f"BUILD={ecrits[0].parent.as_posix()}")
    return code or 0


if __name__ == "__main__":
    sys.exit(main())
