# -*- coding: utf-8 -*-
"""tab5_internal.h : chaque fonction déclarée sert à une autre unité que la sienne.

La règle 12 de tools/check_tab5_code_rules.py le vérifie pour tab5_custom.h et les en-têtes de
modules qu'il inclut, pas pour tab5_internal.h (il n'en fait pas partie) : du code sans appelant
pouvait s'y accumuler sans alerte. Comme pour la règle 12, ni un commentaire, ni une déclaration, ni
la définition ne comptent. Un texte entre guillemets et un nom de fichier non plus. En C++, une
fonction donnée par son adresse (`= ui_poser;`, `brancher(suite)`) compte comme appelée. Les
fonctions `inline`, définies dans l'en-tête même, ne sont pas vérifiées.
"""
import re
from pathlib import Path

import check_tab5_code_rules as regles

# Relevé du 27/12/2026 : ces fonctions ne servent qu'à leur propre fichier. Ne pas en ajouter ; les
# sortir de l'en-tête (namespace anonyme de leur .cpp) quand un lot touche déjà leur fichier.
SANS_APPELANT = {
    "clim_afficher_piece",      # tab5_clim.cpp
    "clim_piece_connue",
    "clim_ref_choisir",
    "clims_enumerer",
    "forecast_page_suivante",   # tab5_central.cpp
}
# Appelée nulle part, et déjà retirée par la PR #696 : permise, pas exigée, pour que cette PR passe
# avant ou après sans rien casser. Ligne à retirer une fois la #696 fusionnée.
EN_COURS_DE_RETRAIT = {"pages_onglet_largeur"}


RE_TEXTE = re.compile(r'"(?:[^"\\\n]|\\.)*"')
RE_APPEL = re.compile(r"(?<![\w.>])([A-Za-z_]\w*)\s*\(")
RE_ADRESSE = re.compile(r"[=(,{&?:]\s*([A-Za-z_]\w*)\s*(?=[;,)}:])")
RE_FIN_COMMENTEE = re.compile(r"(?:\s#|//).*$", re.M)


def sans_appelant(tab5: Path = regles.TAB5, entry: Path = regles.ENTRY) -> set[str]:
    """Fonctions de tab5_internal.h qu'aucun YAML ni aucune autre unité C++ ne nomme."""
    entete = tab5 / "ecran" / "tab5_internal.h"
    noms = set(regles.fonctions_publiques(entete))
    assert len(noms) > 100, f"{len(noms)} fonctions lues dans tab5_internal.h : le motif ne les reconnaît plus"
    yaml, cpp, definies = [], {}, {}
    for p in regles.firmware_sources(tab5, entry):
        if p == entete:
            continue
        texte = p.read_text(encoding="utf-8")
        if p.suffix == ".yaml":
            yaml.append(RE_FIN_COMMENTEE.sub("", regles.strip_yaml_comments(texte)))
            continue
        texte = regles.strip_cpp_comments(texte)
        definies[p.name] = set(regles.RE_CPP_DEF.findall(texte))
        texte = RE_TEXTE.sub('""', regles.RE_CPP_PROTO.sub("", texte))
        cpp[p.name] = set(RE_APPEL.findall(texte)) | set(RE_ADRESSE.findall(texte))
    appels_yaml = set(RE_APPEL.findall("\n".join(yaml)))
    return {n for n in noms if n not in appels_yaml
            and not any(n in appels for f, appels in cpp.items() if n not in definies[f])}


def test_chaque_fonction_de_l_entete_interne_sert_ailleurs():
    trouvees = sans_appelant() - EN_COURS_DE_RETRAIT
    assert not trouvees - SANS_APPELANT, (
        f"{sorted(trouvees - SANS_APPELANT)} : déclarée dans tab5_internal.h, aucune autre unité ne l'appelle ; "
        "la retirer, ou la garder dans le namespace anonyme de son fichier")
    assert not SANS_APPELANT - trouvees, (
        f"{sorted(SANS_APPELANT - trouvees)} : a maintenant un appelant, ou n'est plus déclarée ; retirer l'exception")


def test_le_controle_voit_une_fonction_orpheline(tmp_path):
    ecran = tmp_path / "Tab5" / "ecran"
    ecran.mkdir(parents=True)
    source = (regles.TAB5 / "ecran" / "tab5_internal.h").read_text(encoding="utf-8")
    (ecran / "tab5_internal.h").write_text(
        source + "\nvoid essai_orpheline(int n);\nvoid essai_appelee();\nvoid essai_adresse();\n"
        "void essai_alias();\n", encoding="utf-8")
    (ecran / "tab5_a.cpp").write_text(
        "void essai_orpheline(int n) { (void) n; }\n// essai_orpheline(2) en commentaire\n"
        "void essai_appelee() { essai_orpheline(1); }\nvoid essai_adresse() {}\nvoid essai_alias() {}\n", encoding="utf-8")
    (ecran / "tab5_b.cpp").write_text(
        "void essai_orpheline(int n);\n// essai_orpheline(3)\nstatic_assert(true, \"essai_orpheline() ici\");\n"
        "void suite() { essai_appelee(); brancher(essai_adresse); }\nauto alias = essai_alias;\n", encoding="utf-8")
    composants = tmp_path / "Tab5" / "ui_components"
    composants.mkdir()
    (composants / "a.yaml").write_text(
        "obj: !include essai_orpheline.yaml\nid: x   # essai_orpheline() en fin de ligne\n", encoding="utf-8")
    trouvees = sans_appelant(tmp_path / "Tab5", tmp_path / "absent.yaml")
    assert "essai_orpheline" in trouvees
    assert not {"essai_appelee", "essai_adresse", "essai_alias"} & trouvees
