#!/usr/bin/env python3
"""Garde-fou du cadre modal v4 du Tab5 (ADR-0009).

Vérifie que chaque popup de Tab5/ui_components/ utilise le chrome partagé au
lieu de le redupliquer :

  1. toute carte `style_modal_card` (ou sa variante `style_modal_card_verre`) a parmi ses
     enfants un include modal_header.yaml (barre de titre : icône + titre + croix) ;
  2. aucun voile inline : le style de rôle du voile (`style_bg_modal_scrim`, couleur
     MODAL_SCRIM de la palette) n'apparaît que dans modal_scrim.yaml ;
  3. aucune croix inline dans un popup : le glyphe F0156 n'apparaît que dans
     modal_header.yaml (les pages LVGL plein écran, sans carte modale, sont hors
     périmètre : elles fournissent leur propre sortie) ;
  4. les includes modal_scrim.yaml passent bien `scrim_opa` ;
  5. la largeur et la hauteur d'une carte modale passent par un jeton
     (${modal_card_w}, ${lecteur_card_w}…, aucune valeur en dur ; seul un
     sous-popup de SOUS_POPUPS garde sa taille), et les boutons d'options
     d'en-tête restent sur la ligne de la barre (y: 4, height: 44) ;
  6. au moins CARTES_MIN cartes sont trouvées : un dossier vide ou un style
     renommé rendrait sinon « conforme » sans avoir rien regardé.

Les cartes sont cherchées dans le YAML lu, pas dans son texte (22/12/2026) : la
forme liste `styles: [style_modal_card, …]` passait à côté de toutes les règles,
et seules les largeurs 1230, 1250 et 1180 comptaient comme « en dur ».

Usage : python tools/check_tab5_modal_chrome.py   (aussi lancé par `pytest`, tests/test_guards.py)
Sortie : 0 si tout est conforme, 1 sinon (liste des écarts sur stdout).

Historique : vivait dans le workspace privé (`scripts/`) jusqu'au 06/09/2026 —
cité par Tab5/README.md et ADR-0009 sans qu'un clone puisse le lancer.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

import yaml

REPO = Path(__file__).resolve().parent.parent
UI = REPO / "Tab5" / "ui_components"

# Fichiers qui ONT le droit de contenir le chrome (ce sont les templates).
TEMPLATE_HEADER = "modal_header.yaml"
TEMPLATE_SCRIM = "modal_scrim.yaml"
# La couleur du voile, par son style de rôle (tab5-styles.yaml, lot 1 des thèmes).
SCRIM_STYLE = "style_bg_modal_scrim"

# mdi close — uniquement dans modal_header.yaml. Les YAML du projet écrivent les
# glyphes en séquence d'échappement ("\U000F0156") ; on couvre aussi le caractère
# brut au cas où quelqu'un le colle directement.
GLYPH_CLOSE = ("F0156", chr(0xF0156))
HDR_OPTION_GEOMETRY = ("y: 4", "height: 44")

# Le style d'une carte modale et sa variante opaque (tab5-styles.yaml).
CARTES = {"style_modal_card", "style_modal_card_verre"}
# Sous-popups imbriqués dans une autre carte : ils gardent leur propre taille.
SOUS_POPUPS = {"cal_day_carte"}
# 22 cartes au 22/12/2026 (21 popups et le détail d'un jour du calendrier).
CARTES_MIN = 20
# Une taille prise dans un jeton : `${modal_card_w}`, `${ modal_card_w | int - 20 }`.
JETON = re.compile(r"\$\{[^}]*[a-z]\w*_\w+[^}]*\}")


class _Include(dict):
    """Un `!include` : {"file": …, "vars": …}."""


class _Chargeur(getattr(yaml, "CSafeLoader", yaml.SafeLoader)):
    """YAML ESPHome : `!include` gardé, toute autre balise (`!lambda`…) vaut None."""


def _include(chargeur, noeud):
    if isinstance(noeud, yaml.MappingNode):
        return _Include(chargeur.construct_mapping(noeud, deep=True))
    return _Include(file=chargeur.construct_scalar(noeud))


_Chargeur.add_constructor("!include", _include)
_Chargeur.add_multi_constructor("!", lambda chargeur, suffixe, noeud: None)


def _noeuds(noeud):
    """Tous les mappings de l'arbre, includes compris."""
    if isinstance(noeud, dict):
        yield noeud
        for valeur in noeud.values():
            yield from _noeuds(valeur)
    elif isinstance(noeud, list):
        for valeur in noeud:
            yield from _noeuds(valeur)


def _styles(noeud: dict) -> set[str]:
    """`styles: x`, `styles: [x, y]` ou une liste à tirets."""
    styles = noeud.get("styles") or []
    return {str(s) for s in ([styles] if isinstance(styles, str) else styles)}


def _inclut(noeud, modele: str) -> bool:
    return isinstance(noeud, _Include) and Path(str(noeud.get("file"))).name == modele


def strip_comments(text: str) -> str:
    """Retire les lignes de commentaire : un chrome commenté n'en est pas un."""
    return "\n".join(l for l in text.splitlines() if not l.lstrip().startswith("#"))


def scan(ui_dir: Path = UI, cartes_min: int = CARTES_MIN) -> list[str]:
    problems: list[str] = []
    n_cartes = 0

    if not ui_dir.is_dir():
        return [f"dossier introuvable : {ui_dir}"]

    for path in sorted(ui_dir.glob("*.yaml")):
        name = path.name
        raw = path.read_text(encoding="utf-8")
        text = strip_comments(raw)

        noeuds = list(_noeuds(yaml.load(raw, Loader=_Chargeur)))
        # Un fichier n'est soumis au chrome modal que s'il construit une carte
        # modale. Les pages LVGL plein écran (page_arcade, pages de jeux) sont
        # hors périmètre d'ADR-0009 — c'est l'exception déjà documentée règle 7
        # de Tab5/README.md pour les flux plein cadre.
        cartes = [n for n in noeuds if _styles(n) & CARTES]
        n_cartes += len(cartes)

        for carte in cartes:
            ident = carte.get("id", "sans id")
            # 1. carte modale => barre de titre partagée
            if not any(_inclut(w, TEMPLATE_HEADER) for w in carte.get("widgets") or []):
                problems.append(
                    f"{name}: carte modale ({ident}) sans include "
                    f"{TEMPLATE_HEADER} — barre de titre dupliquée ou absente"
                )
            # 5a. taille de carte en dur
            for cle, jeton in (("width", "modal_card_w"), ("height", "modal_card_h")):
                if ident not in SOUS_POPUPS and not JETON.search(str(carte.get(cle))):
                    problems.append(
                        f"{name}: {cle} de la carte modale ({ident}) en dur "
                        f"({carte.get(cle)}) — utiliser ${{{jeton}}}"
                    )

        # 2. voile inline
        if SCRIM_STYLE in text and name != TEMPLATE_SCRIM:
            problems.append(
                f"{name}: voile inline ({SCRIM_STYLE}) — utiliser "
                f"!include {TEMPLATE_SCRIM} avec scrim_opa"
            )

        # 3. croix inline — seulement dans un fichier qui construit VRAIMENT une
        #    carte modale. ADR-0009 encadre le chrome des popups ; il ne dit rien
        #    des pages LVGL plein écran, qui n'ont ni carte, ni voile, ni barre de
        #    titre partagée et doivent donc fournir leur propre sortie.
        #    Sans cette restriction le garde-fou était rouge en permanence sur
        #    game_selector.yaml (page_arcade), ce qui le rendait inutile : une
        #    vraie régression serait passée inaperçue dans le bruit.
        if (name != TEMPLATE_HEADER and cartes
                and any(g in text for g in GLYPH_CLOSE)):
            problems.append(
                f"{name}: croix de fermeture inline (glyphe {GLYPH_CLOSE[0]}) — "
                f"elle est fournie par {TEMPLATE_HEADER}"
            )

        # 4. scrim sans opacité explicite
        for noeud in noeuds:
            if _inclut(noeud, TEMPLATE_SCRIM) and "scrim_opa" not in (noeud.get("vars") or {}):
                problems.append(f"{name}: include {TEMPLATE_SCRIM} sans var scrim_opa")

        # 5b. boutons d'options d'en-tête (frères de la barre) hors ligne
        if "Options d'en-tête" in raw:
            for key in HDR_OPTION_GEOMETRY:
                if key not in text:
                    problems.append(
                        f"{name}: options d'en-tête sans '{key}' — elles doivent "
                        f"rester sur la ligne de la barre de titre"
                    )

    # 6. rien trouvé = rien vérifié
    if n_cartes < cartes_min:
        problems.append(
            f"{n_cartes} carte(s) modale(s) trouvée(s) dans {ui_dir.name}/, au "
            f"moins {cartes_min} attendues — style renommé, ou garde à revoir"
        )

    return problems


def main() -> int:
    problems = scan()
    if problems:
        print(f"[KO] {len(problems)} écart(s) au cadre modal v4 (ADR-0009) :")
        for p in problems:
            print(f"  - {p}")
        return 1
    print("[OK] cadre modal v4 : chrome partagé respecté sur tous les popups")
    return 0


if __name__ == "__main__":
    sys.exit(main())
