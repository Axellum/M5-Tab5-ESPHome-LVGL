"""Un texte de l'écran qui envoie dans Home Assistant cite un nom qui s'y trouve.

Les listes « Tab5 · … » de Home Assistant portent un nom anglais, le même dans toutes les
langues (ADR-0070, 24/10/2026). Les fenêtres vides de la tablette disaient encore « Tab5 ·
serveur IA » ou « Tab5 · serveur IA · AI server » : introuvables. Ce test relit chaque texte
de l'écran, en français et dans chaque langue de Tab5/lang/, et compare ce qu'il cite aux
vrais noms des packages et du blueprint :

- « Tab5 · x » : une liste ou un champ se nomme « Tab5 · x », ou commence par « Tab5 · x, »
  (la famille « Tab5 · AI server, … ») ;
- un texte qui parle du blueprint : un titre de section ou d'entrée a cette moitié
  (« Énergie : voitures · Energy: cars »), ou les deux ;
- une traduction cite les mêmes listes que le français ;
- un texte qui nomme Home Assistant ne cite rien d'autre entre guillemets.
"""
from __future__ import annotations

import re

import gen_i18n
import i18n_keys
from tests.commun import HA, ChargeurSansBalises, charger

LANGUES = gen_i18n.load_languages()[1:]
# « x », «x», “x”, „x“, „x” et "x" : les guillemets des sept langues de l'écran.
RE_CITE = re.compile(r'[«“„"]\s*([^«»“”„"]+?)\s*[»”“"]')
# Domaines où la personne choisit ou écrit une valeur ; les mémoires sont internes.
AIDES = ("input_select", "input_text", "input_number", "input_boolean", "input_datetime", "input_button")
MODELES = ("select", "number", "switch", "button")


def _noms_ha() -> set[str]:
    noms: set[str] = set()
    for chemin in sorted((HA / "packages").glob("*.yaml")):
        package = charger(chemin, chargeur=ChargeurSansBalises) or {}
        entites = [e for d in AIDES for e in (package.get(d) or {}).values()]
        modeles = package.get("template") or []
        for bloc in modeles if isinstance(modeles, list) else [modeles]:
            for d in MODELES:
                e = bloc.get(d) or []
                entites += e if isinstance(e, list) else [e]
        noms |= {e["name"] for e in entites if e and str(e.get("name", "")).startswith("Tab5 · ")}
    return {n for n in noms if not n.startswith("Tab5 · memory · ")}


def _titres_blueprint() -> set[str]:
    """Titres des sections et des entrées du blueprint : entiers, et chaque moitié « fr · en »."""
    bp = charger(HA / "blueprints" / "automation" / "tab5" / "tab5_emplacements.yaml", chargeur=ChargeurSansBalises)
    titres: set[str] = set()
    for section in bp["blueprint"]["input"].values():
        for bloc in (section or {}, *((section or {}).get("input") or {}).values()):
            nom = (bloc or {}).get("name")
            if nom:
                titres |= {nom, *nom.split(" · ")}
    return titres


NOMS, TITRES = _noms_ha(), _titres_blueprint()


def _existe(cite: str) -> bool:
    return any(n == cite or n.startswith(cite + ",") for n in NOMS)


def _textes():
    """(langue, clé française, texte affiché) de tout ce que l'écran peut montrer."""
    cles = set(i18n_keys.cles_tr()) | set(i18n_keys.textes_yaml())
    for l in LANGUES:
        cles |= set(l["entries"])
    for cle in sorted(cles):
        yield "fr", cle, gen_i18n.split_key(cle)[1]
        for l in LANGUES:
            if l["entries"].get(cle):
                yield l["code"], cle, l["entries"][cle]


def _fautes(textes) -> list[str]:
    fautes = []
    for langue, cle, texte in textes:
        cites = RE_CITE.findall(texte)
        blueprint = "blueprint" in cle.lower()
        for cite in cites:
            if cite.startswith("Tab5 ·"):
                bon = _existe(cite)
            elif blueprint:
                bon = cite in TITRES
            else:
                bon = "Home Assistant" not in cle
            if not bon:
                fautes.append(f"{langue} : « {cite} » n'existe pas dans Home Assistant ({texte})")
        # Un nom cité sans guillemets, ou perdu dans une traduction, échapperait au reste.
        if texte.count("Tab5 ·") != sum(c.startswith("Tab5 ·") for c in cites):
            fautes.append(f"{langue} : « Tab5 · … » hors guillemets ({texte})")
        attendus = RE_CITE.findall(cle)
        if blueprint and len(cites) != len(attendus):
            fautes.append(f"{langue} : pas autant de noms cités qu'en français ({texte})")
        # Un vrai nom, mais celui d'une autre liste, enverrait au mauvais endroit.
        if sorted(c for c in cites if c.startswith("Tab5 ·")) != sorted(c for c in attendus if c.startswith("Tab5 ·")):
            fautes.append(f"{langue} : pas les mêmes listes qu'en français ({texte})")
    return fautes


def test_les_textes_citent_des_noms_qui_existent():
    fautes = _fautes(_textes())
    assert not fautes, "\n".join(fautes)


def test_le_releve_trouve_les_noms_et_les_textes():
    """Témoins : sans eux, un relevé vide laisserait tout passer."""
    assert {"Tab5 · music players", "Tab5 · AI server, status"} <= NOMS
    assert "Énergie : voitures" in TITRES and "Energy: cars" in TITRES
    citants = {(langue, cle) for langue, cle, texte in _textes()
               if any(c.startswith("Tab5 ·") or c in TITRES for c in RE_CITE.findall(texte))}
    for langue in ("fr", *(l["code"] for l in LANGUES)):
        assert sum(x == langue for x, _ in citants) >= 5, f"{langue} : les cinq textes qui citent un nom"


def test_le_controle_voit_un_nom_faux():
    cle = "Dans Home Assistant : « Tab5 · fridges »."
    assert not _fautes([("fr", cle, cle)])
    for faux in ("„Tab5 · réfrigérateurs · fridges“", "“Tab5 · fridge”", "«Tab5 · memory · fridges»",
                 "Tab5 · fridges", "", "“Kühlschränke”", "„Tab5 · freezers“"):
        assert _fautes([("de", cle, f"In Home Assistant: {faux}.")]), faux
    cle = "Choisissez-les dans le blueprint, section « Énergie : voitures »."
    assert not _fautes([("en", cle, "Blueprint, section “Energy: cars”.")])
    assert _fautes([("en", cle, "Blueprint, section “Energy: car”.")])
