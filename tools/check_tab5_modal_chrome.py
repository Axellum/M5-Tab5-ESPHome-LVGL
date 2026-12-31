#!/usr/bin/env python3
"""Garde-fou de l'habillage des fenêtres du Tab5 : « Le plein écran » (ADR-0009, 31/12/2026).

Vérifie que chaque popup de Tab5/ui_components/ utilise le chrome partagé au
lieu de le redupliquer :

  1. toute fenêtre (`style_fenetre`, ou la carte `style_modal_card` d'une petite fenêtre) a
     parmi ses enfants un include modal_header.yaml (en-tête : titre + croix) ;
  2. aucun voile inline : le style de rôle du voile (`style_bg_modal_scrim`, couleur
     MODAL_SCRIM de la palette) n'apparaît que dans modal_scrim.yaml ;
  3. aucune croix inline dans un popup : le glyphe F0156 n'apparaît que dans
     modal_header.yaml (les pages LVGL plein écran, sans fenêtre, sont hors
     périmètre : elles fournissent leur propre sortie) ;
  4. les includes modal_scrim.yaml passent bien `scrim_opa` ; derrière une fenêtre plein
     écran, le fond de la page : `scrim_opa: "100"`, et rien à fermer en touchant à côté
     (ni `popup_id`, ni `close_lambda`) ;
  5. une fenêtre fait ${modal_card_w} sur ${modal_card_h}, sans cadre : une carte encadrée
     n'est permise qu'aux PETITES (Musique, le détail d'un jour du calendrier), et sa taille
     passe par un jeton (${lecteur_card_w}…), sauf un sous-popup de SOUS_POPUPS ; les options
     d'en-tête sont sur la ligne de la croix (`y: ${modal_option_y}`, hauteur ${modal_croix}) ;
  6. au moins FENETRES_MIN fenêtres sont trouvées : un dossier vide ou un style
     renommé rendrait sinon « conforme » sans avoir rien regardé.

Les fenêtres sont cherchées dans le YAML lu, pas dans son texte (22/12/2026) : la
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

# Le style d'une fenêtre plein écran ; ceux d'une petite fenêtre encadrée (tab5-styles.yaml).
FENETRE = "style_fenetre"
CARTES = {"style_modal_card", "style_modal_card_verre"}
# Les deux petites fenêtres posées sur un voile : Musique (ADR-0050), le détail d'un jour.
PETITES = {"lecteur_popup.yaml", "calendar_popup.yaml"}
# Sous-popups imbriqués dans une autre fenêtre : ils gardent leur propre taille.
SOUS_POPUPS = {"cal_day_carte"}
# 20 fenêtres plein écran et 2 petites au 31/12/2026.
FENETRES_MIN = 20
# La ligne du titre s'arrête à ${modal_body_y} (88 px sur le Tab5) : un enfant de la fenêtre
# posé plus haut par un nombre écrit n'est pas sur la ligne de la croix.
EN_TETE_H = 80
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


def _pose(entree) -> dict:
    """Propriétés de placement d'un enfant : celles du widget, ou les `vars` de son include."""
    if isinstance(entree, _Include):
        return entree.get("vars") or {}
    props = next(iter(entree.values()), None) if isinstance(entree, dict) else None
    return props if isinstance(props, dict) else {}


def _hors_ligne(entree) -> bool:
    """Une option d'en-tête posée ailleurs que sur la ligne de la croix, ou d'une autre hauteur."""
    props = _pose(entree)
    y = str(props.get("y", "")).strip()
    if "modal_option_y" in y:
        return y != "${modal_option_y}" or str(props.get("height", props.get("c"))).strip() != "${modal_croix}"
    return re.fullmatch(r"-?\d+", y) is not None and int(y) < EN_TETE_H and "TOP" in str(props.get("align", "TOP_LEFT"))


def strip_comments(text: str) -> str:
    """Retire les lignes de commentaire : un chrome commenté n'en est pas un."""
    return "\n".join(l for l in text.splitlines() if not l.lstrip().startswith("#"))


def scan(ui_dir: Path = UI, fenetres_min: int = FENETRES_MIN) -> list[str]:
    problems: list[str] = []
    n_fenetres = 0

    if not ui_dir.is_dir():
        return [f"dossier introuvable : {ui_dir}"]

    for path in sorted(ui_dir.glob("*.yaml")):
        name = path.name
        raw = path.read_text(encoding="utf-8")
        text = strip_comments(raw)

        noeuds = list(_noeuds(yaml.load(raw, Loader=_Chargeur)))
        # Un fichier n'est soumis au chrome modal que s'il construit une fenêtre. Les
        # pages LVGL plein écran (page_arcade, pages de jeux) sont hors périmètre
        # d'ADR-0009 — c'est l'exception déjà documentée règle 7 de Tab5/AGENTS.md
        # pour les flux plein cadre.
        pleines = [n for n in noeuds if FENETRE in _styles(n)]
        cartes = [n for n in noeuds if _styles(n) & CARTES]
        n_fenetres += len(pleines) + len(cartes)

        for fen in pleines + cartes:
            ident = fen.get("id", "sans id")
            # 1. fenêtre => en-tête partagé
            if not any(_inclut(w, TEMPLATE_HEADER) for w in fen.get("widgets") or []):
                problems.append(
                    f"{name}: fenêtre ({ident}) sans include "
                    f"{TEMPLATE_HEADER} — en-tête dupliqué ou absent"
                )
        for fen in pleines:
            ident = fen.get("id", "sans id")
            # 5a. la fenêtre prend tout l'écran
            for cle, jeton in (("width", "modal_card_w"), ("height", "modal_card_h")):
                if str(fen.get(cle)).strip() != f"${{{jeton}}}":
                    problems.append(
                        f"{name}: {cle} de la fenêtre ({ident}) = {fen.get(cle)} — "
                        f"plein écran : ${{{jeton}}}"
                    )
            # 5b. options d'en-tête : frères de l'en-tête, sur la ligne de la croix
            for w in fen.get("widgets") or []:
                if _hors_ligne(w):
                    problems.append(
                        f"{name}: option d'en-tête ({_pose(w).get('id', 'sans id')}) hors de la ligne "
                        f"de la croix — y: ${{modal_option_y}}, hauteur ${{modal_croix}}"
                    )
        for carte in cartes:
            ident = carte.get("id", "sans id")
            # 5c. plus de carte encadrée, sauf les petites fenêtres
            if name not in PETITES:
                problems.append(f"{name}: carte encadrée ({ident}) — une fenêtre prend tout l'écran ({FENETRE})")
            for cle in ("width", "height"):
                if ident not in SOUS_POPUPS and not JETON.search(str(carte.get(cle))):
                    problems.append(f"{name}: {cle} de la carte modale ({ident}) en dur ({carte.get(cle)}) — un jeton")

        # 2. voile inline
        if SCRIM_STYLE in text and name != TEMPLATE_SCRIM:
            problems.append(
                f"{name}: voile inline ({SCRIM_STYLE}) — utiliser "
                f"!include {TEMPLATE_SCRIM} avec scrim_opa"
            )

        # 3. croix inline — seulement dans un fichier qui construit VRAIMENT une
        #    fenêtre. ADR-0009 encadre le chrome des popups ; il ne dit rien
        #    des pages LVGL plein écran, qui n'ont ni fenêtre, ni voile, ni barre de
        #    titre partagée et doivent donc fournir leur propre sortie.
        #    Sans cette restriction le garde-fou était rouge en permanence sur
        #    game_selector.yaml (page_arcade), ce qui le rendait inutile : une
        #    vraie régression serait passée inaperçue dans le bruit.
        if (name != TEMPLATE_HEADER and (pleines or cartes)
                and any(g in text for g in GLYPH_CLOSE)):
            problems.append(
                f"{name}: croix de fermeture inline (glyphe {GLYPH_CLOSE[0]}) — "
                f"elle est fournie par {TEMPLATE_HEADER}"
            )

        # 4. scrim sans opacité explicite ; le premier voile d'une fenêtre plein écran est le
        #    fond de sa page (le calendrier en a un second, celui du détail d'un jour)
        voiles = [n.get("vars") or {} for n in noeuds if _inclut(n, TEMPLATE_SCRIM)]
        for variables in voiles:
            if "scrim_opa" not in variables:
                problems.append(f"{name}: include {TEMPLATE_SCRIM} sans var scrim_opa")
        if pleines and voiles and (str(voiles[0].get("scrim_opa", "100")) != "100"
                                   or {"popup_id", "close_lambda"} & set(voiles[0])):
            problems.append(
                f"{name}: le fond d'une fenêtre plein écran est opaque et ne ferme rien "
                f"(scrim_opa: \"100\" seul)"
            )

    # 6. rien trouvé = rien vérifié
    if n_fenetres < fenetres_min:
        problems.append(
            f"{n_fenetres} fenêtre(s) trouvée(s) dans {ui_dir.name}/, au "
            f"moins {fenetres_min} attendues — style renommé, ou garde à revoir"
        )

    return problems


def main() -> int:
    problems = scan()
    if problems:
        print(f"[KO] {len(problems)} écart(s) à l'habillage des fenêtres (ADR-0009) :")
        for p in problems:
            print(f"  - {p}")
        return 1
    print("[OK] fenêtres plein écran : chrome partagé respecté sur tous les popups")
    return 0


if __name__ == "__main__":
    sys.exit(main())
