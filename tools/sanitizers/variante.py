"""Écrit une variante de tab5-rendu-host.yaml qui ajoute les drapeaux des sanitizers.

    python tools/sanitizers/variante.py tab5-sanitizers.yaml

Depuis ESPHome 2026.12, la plateforme `host:` compile avec Ninja natif (plus PlatformIO) :
les `platformio_options: extra_scripts` sont ignorés, et les drapeaux `-g` / `-f*` (dont
`-fsanitize=...`) placés sous `esphome: build_flags:` vont au compilateur ET à l'éditeur
de liens (esphome/build_gen/host.py, `split_flags`). Les drapeaux viennent de
TAB5_SAN_CCFLAGS (complétés par les tokens absents de TAB5_SAN_LINKFLAGS). Écrite à la
racine du dépôt pour que tous les chemins relatifs restent justes ; le nom de l'appareil
ne change pas (build dans .esphome/build/tab5-rendu).
"""

from __future__ import annotations

import os
import shlex
import sys
from collections.abc import Sequence
from pathlib import Path

RACINE = Path(__file__).resolve().parents[2]
SOURCE = RACINE / "tab5-rendu-host.yaml"


def _drapeaux_env() -> list[str]:
    cc = shlex.split(os.environ.get("TAB5_SAN_CCFLAGS", ""))
    ld = shlex.split(os.environ.get("TAB5_SAN_LINKFLAGS", ""))
    drapeaux = list(cc)
    for flag in ld:
        if flag not in drapeaux:
            drapeaux.append(flag)
    if not drapeaux:
        raise SystemExit("TAB5_SAN_CCFLAGS / TAB5_SAN_LINKFLAGS vides : aucun drapeau sanitizer")
    return drapeaux


def variante(texte: str, drapeaux: Sequence[str] | None = None) -> str:
    flags = list(drapeaux) if drapeaux is not None else _drapeaux_env()
    if not flags:
        raise SystemExit("aucun drapeau sanitizer fourni")
    lignes = texte.splitlines(keepends=True)
    try:
        i = next(n for n, ligne in enumerate(lignes) if ligne.rstrip() == "esphome:")
    except StopIteration:
        raise SystemExit("bloc « esphome: » introuvable dans tab5-rendu-host.yaml") from None
    ajout_flags = "".join(f"    - {flag}\n" for flag in flags)
    for n in range(i + 1, len(lignes)):
        ligne = lignes[n]
        if ligne.strip() and not ligne.startswith(" "):
            break   # fin du bloc esphome:
        if ligne.rstrip() == "  build_flags:":
            return "".join(lignes[: n + 1]) + ajout_flags + "".join(lignes[n + 1:])
    ajout = "  build_flags:\n" + ajout_flags
    return "".join(lignes[: i + 1]) + ajout + "".join(lignes[i + 1:])


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    cible = RACINE / sys.argv[1]
    cible.write_text(variante(SOURCE.read_text(encoding="utf-8")), encoding="utf-8")
    print(f"Variante écrite : {cible.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
