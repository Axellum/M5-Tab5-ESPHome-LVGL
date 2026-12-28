# -*- coding: utf-8 -*-
"""Les comptes écrits dans la doc, comparés au code.

Constatés faux le 29/09/2026 (pendant la PR #259) : « douze packages » dans
docs/architecture.md (l'entrée en importe dix-neuf, et la liste recopiée en
oubliait quatre), « 18 services » dans la cartographie (19 dans
Tab5/paquets/tab5-api-logic.yaml), « 25 décisions d'architecture » sur le site et dans le
README (26 dans docs/decisions/). Là où un nombre reste écrit, ce test vérifie :

- les packages de `tab5-ha-hmi.yaml` : leur nombre dans la cartographie (la copie du bloc
  et le nombre en lettres de docs/architecture.md sont retirés le 22/12/2026 : un lien) ;
- les actions (`- service:`) de `Tab5/paquets/tab5-api-logic.yaml` : leur nombre dans la
  cartographie, et la table de Tab5/README.md, qui les liste chacune une fois ;
- les ADR de docs/decisions/ : leur nombre dans le README et la cartographie.

Ajouté le même jour (schéma de la cartographie) : le schéma Mermaid n'avait pas de nœud
pour quatre packages de l'entrée et pas d'arête pour trois autres, annonçait 40
`ui_components` pour 45, docs/architecture.md « 23 » inclus directs pour 24 et n'avait
pas de section pour sept packages, et le README comptait « quatre » fichiers de plus de
500 lignes pour cinq. D'où :

- un nœud et une arête `ENTRY -->|packages:|` par package de l'entrée, dans son ordre ;
- une section « ### `fichier` » par package dans « Package roles » et « Rôles des packages » ;
- le nombre de `ui_components/*.yaml`, et de ceux que `tab5-lvgl.yaml` inclut lui-même.

Ajouté le 30/09/2026 (lot D de l'audit, contrat HA ↔ tablette) : le nombre de champs
de la vigilance, les services appelés ou non par la démo (AGENTS.md, docs/demo_mode.md)
et la table des événements de Tab5/README.md (données émises, consommateurs).

Ajouté le 02/10/2026 (après le turc) : le nombre de langues de Tab5/lang/ dans le README
(EN et FR) et sur la racine du site.

Le 05/10/2026, la vitrine (web/index.html) est devenue un renvoi vers l'accueil de la
documentation, qui est le README : ses comptes ne sont plus vérifiés qu'une fois.

Un texte qui n'a pas besoin du nombre l'omet (vue d'ensemble d'architecture.md) : il
ne se périme plus. Un motif qui ne trouve plus rien fait échouer le test : le texte a
changé, il faut adapter le motif, pas le laisser vérifier le vide."""
import pathlib
import re

import prochain_adr
import pytest
from tests.commun import lire as _lire, sources as _sources

REPO = pathlib.Path(__file__).resolve().parents[1]
ENTREE = REPO / "tab5-ha-hmi.yaml"
API = REPO / "Tab5" / "paquets" / "tab5-api-logic.yaml"
DECISIONS = REPO / "docs" / "decisions"
ARCHITECTURE = REPO / "docs" / "architecture.md"
CARTOGRAPHIE = REPO / "CARTOGRAPHIE_TAB5.md"
README = REPO / "README.md"
README_TAB5 = REPO / "Tab5" / "README.md"
INVENTAIRE = REPO / "docs" / "INVENTAIRE_CONFIGS_TESTS.md"
SITE = REPO / "web" / "index.html"
LVGL = REPO / "Tab5" / "paquets" / "tab5-lvgl.yaml"
UI = REPO / "Tab5" / "ui_components"

_UNITES_EN = ("zero one two three four five six seven eight nine ten eleven twelve thirteen "
              "fourteen fifteen sixteen seventeen eighteen nineteen").split()
_UNITES_FR = ("zéro un deux trois quatre cinq six sept huit neuf dix onze douze treize "
              "quatorze quinze seize dix-sept dix-huit dix-neuf").split()
_DIZAINES_EN = "twenty thirty forty fifty".split()
_DIZAINES_FR = "vingt trente quarante cinquante".split()


def _en_lettres(n):
    """(anglais, français) de n < 60, comme dans une phrase : twenty-one, vingt et un."""
    assert 0 <= n < 60, f"{n} : étendre _en_lettres"
    if n < 20:
        return _UNITES_EN[n], _UNITES_FR[n]
    dizaine, unite = divmod(n, 10)
    en, fr = _DIZAINES_EN[dizaine - 2], _DIZAINES_FR[dizaine - 2]
    if unite == 0:
        return en, fr
    return f"{en}-{_UNITES_EN[unite]}", f"{fr} et un" if unite == 1 else f"{fr}-{_UNITES_FR[unite]}"


def _packages(texte):
    """[(clé, fichier)] du bloc `packages:` de premier niveau, dans l'ordre."""
    debuts = list(re.finditer(r"^packages:\n", texte, re.M))
    assert len(debuts) == 1, f"{len(debuts)} blocs `packages:` de premier niveau"
    fin = re.compile(r"^\S", re.M).search(texte, debuts[0].end())
    bloc = texte[debuts[0].end():fin.start() if fin else len(texte)]
    # Le chemin va jusqu'au commentaire ou à la fin de ligne : `ecran-${ tab5_ecran | … }.yaml`
    # contient des espaces.
    return re.findall(r"^  (\w+):\s*!include\s+(.+?)\s*(?:#.*)?$", bloc, re.M)


def _nom(fichier):
    """Nom d'un package dans la doc : `Tab5/paquets/ecran-${ tab5_ecran | … }.yaml` → `ecran-*.yaml`."""
    return re.sub(r"\$\{[^}]*\}", "*", fichier.rsplit("/", 1)[-1])


def _noms_des_packages():
    return [_nom(f) for _, f in _packages(_lire(ENTREE))]


def _schema():
    texte = _lire(CARTOGRAPHIE)
    debut = texte.index("```mermaid\n")
    return texte[debut:texte.index("\n```", debut + 1)]


def _services():
    return re.findall(r"^    - service: (\w+)", _lire(API), re.M)


def _adr():
    return sorted(DECISIONS.glob("[0-9][0-9][0-9][0-9]-*.md"))


def _nombres(chemin, motif):
    """Chaque nombre capturé par `motif` dans `chemin` ; au moins un."""
    trouves = [int(n) for n in re.findall(motif, _lire(chemin))]
    assert trouves, f"{chemin.name} : plus rien ne correspond à {motif!r}, adapter le motif"
    return trouves


def test_en_lettres():
    assert _en_lettres(12) == ("twelve", "douze")
    assert _en_lettres(19) == ("nineteen", "dix-neuf")
    assert _en_lettres(20) == ("twenty", "vingt")
    assert _en_lettres(21) == ("twenty-one", "vingt et un")
    assert _en_lettres(26) == ("twenty-six", "vingt-six")


# ─── Les packages de l'entrée ────────────────────────────────────────────────

# Les motifs de la cartographie visent les phrases qui décrivent l'état actuel : son
# historique (« RÉSOLU … Architecture effective = 8 packages », juillet 2026) reste daté.
def test_cartographie_nombre_de_packages():
    n = len(_packages(_lire(ENTREE)))
    assert set(_nombres(CARTOGRAPHIE, r"YAML modulaire par domaine\*\* \((\d+) packages")) == {n}


def test_schema_un_noeud_et_une_arete_par_package():
    schema = _schema()
    debut = schema.index("subgraph PKG[")
    bloc = schema[debut:schema.index("\n    end\n", debut)]
    # Le libellé d'un nœud commence par le nom du fichier : `ID["nom.yaml<br/>…` ou `ID["nom.yaml (…`.
    noeuds = re.findall(r'^ +(\w+)\["([^\s"<]+)', bloc, re.M)
    assert [nom for _, nom in noeuds] == _noms_des_packages(), \
        "un nœud par package de tab5-ha-hmi.yaml, dans l'ordre du bloc `packages:`"
    aretes = re.findall(r"^ +ENTRY -->\|packages:\| (\w+)$", schema, re.M)
    assert aretes == [id_ for id_, _ in noeuds], "une arête `ENTRY -->|packages:|` par nœud du subgraph PKG"


def test_architecture_une_section_par_package():
    texte = _lire(ARCHITECTURE)
    for nom in _noms_des_packages():
        titres = re.findall(rf"^### `{re.escape(nom)}`$", texte, re.M)
        assert len(titres) == 2, f"docs/architecture.md : « ### `{nom}` » {len(titres)} fois, attendu EN + FR"


# ─── Les composants UI ───────────────────────────────────────────────────────

def _ui_total():
    return len(list(UI.glob("*.yaml")))


def _ui_directs():
    """Fichiers de ui_components/ que tab5-lvgl.yaml inclut lui-même (un fichier à `vars` compte une fois)."""
    return len(set(re.findall(r"ui_components/([\w.]+\.yaml)", _lire(LVGL))))


@pytest.mark.parametrize("chemin, motif, compte", [
    (CARTOGRAPHIE, r'subgraph UI\["ui_components/\*\.yaml \((\d+) fichiers', _ui_total),
    (CARTOGRAPHIE, r"ui_components/\*\.yaml \(\d+ fichiers, (\d+) inclus par tab5-lvgl", _ui_directs),
    (CARTOGRAPHIE, r"`ui_components/\*\.yaml` — (\d+) fichiers, dont", _ui_total),
    (CARTOGRAPHIE, r"fichiers, dont (\d+) inclus directement par `tab5-lvgl\.yaml`", _ui_directs),
    (ARCHITECTURE, r"`!include`s (\d+) `ui_components/\*\.yaml` files directly", _ui_directs),
    (ARCHITECTURE, r"for (\d+) component files in total", _ui_total),
    (ARCHITECTURE, r"`!include` directement (\d+) fichiers `ui_components", _ui_directs),
    (ARCHITECTURE, r"soit (\d+) fichiers de composants au total", _ui_total),
    (ARCHITECTURE, r"split into (\d+) reusable `ui_components", _ui_total),
    (ARCHITECTURE, r"découpée en (\d+) `ui_components/\*\.yaml` réutilisables", _ui_total),
    (README_TAB5, r"Les (\d+) composants et templates LVGL", _ui_total),
    (INVENTAIRE, r"\((\d+) composants UI dont", _ui_total),
    (INVENTAIRE, r"composants UI dont (\d+) inclus par", _ui_directs),
], ids=["schema-total", "schema-directs", "carto-total", "carto-directs", "archi-en-directs",
        "archi-en-total", "archi-fr-directs", "archi-fr-total", "archi-en-choix", "archi-fr-choix",
        "readme-tab5", "inventaire-total", "inventaire-directs"])
def test_nombre_de_composants_ui(chemin, motif, compte):
    assert _ui_directs() > 10, "le motif ne reconnaît plus les !include de tab5-lvgl.yaml"
    assert set(_nombres(chemin, motif)) == {compte()}


# ─── Les actions du contrat API ──────────────────────────────────────────────

@pytest.mark.parametrize("motif", [
    r"contrat HA, (\d+) services",                  # nœud API du schéma
    r"bloc `api: services:` \((\d+) services",      # ligne de tab5-api-logic.yaml
    r"table des services API \((\d+)\)",            # ligne de Tab5/README.md
], ids=["schema", "fichier", "readme-tab5"])
def test_cartographie_nombre_de_services(motif):
    assert set(_nombres(CARTOGRAPHIE, motif)) == {len(_services())}


@pytest.mark.parametrize("motif", [
    r"inclus par `tab5-lvgl\.yaml`, (\d+) services",   # en-tête de l'inventaire
    r"bloc `api: services:` \((\d+) services",         # ligne de tab5-api-logic.yaml
], ids=["entete", "fichier"])
def test_inventaire_nombre_de_services(motif):
    assert set(_nombres(INVENTAIRE, motif)) == {len(_services())}


def test_table_des_services_du_readme_tab5():
    texte = _lire(README_TAB5)
    debut = texte.index("## Services HA exposés")
    section = texte[debut:texte.index("\n## ", debut + 1)]
    lignes = re.findall(r"^\| `(\w+)` \|", section, re.M)
    services = _services()
    assert len(services) > 10, "le motif ne reconnaît plus les `- service:` du contrat"
    assert len(lignes) == len(set(lignes)), "une action listée deux fois"
    assert sorted(lignes) == sorted(services)


# ─── Les décisions d'architecture ────────────────────────────────────────────

# Motifs de tools/prochain_adr.py (une seule liste) : `--write` y recale ces comptes, plutôt
# qu'un conflit à résoudre à la main quand deux PR ajoutent chacune un ADR.
@pytest.mark.parametrize("chemin, motif", [(REPO / nom, motif) for nom, motif in prochain_adr.COMPTES],
                         ids=["readme-en", "readme-fr", "cartographie"])
def test_nombre_d_adr(chemin, motif):
    assert len(_adr()) > 20, "docs/decisions/ ne contient plus les ADR numérotés"
    assert set(_nombres(chemin, motif)) == {len(_adr())}, (
        f"{chemin.name} : nombre d'ADR faux, lancer `python tools/prochain_adr.py --write`")


# ─── Les langues de l'écran (02/10/2026) ─────────────────────────────────────
# Constaté faux ce jour-là, après l'ajout du turc : « Six languages / Six langues » sur
# le site au-dessus d'une liste de sept. Le nombre se compte dans Tab5/lang/ ; écrit en
# chiffres ou en lettres, avec ou sans majuscule.

def _langues():
    return sorted((REPO / "Tab5" / "lang").glob("*.yaml"))


def _nombres_ecrits(chemin, motif):
    """Comme _nombres, mais « 7 », « seven », « Sept », « Twenty-one », « Vingt et un »…
    valent tous un nombre (jusqu'à 59, _en_lettres)."""
    trouves = re.findall(motif, _lire(chemin))
    assert trouves, f"{chemin.name} : plus rien ne correspond à {motif!r}, adapter le motif"
    en_lettres = {}
    for n in range(60):
        for mot in _en_lettres(n):
            en_lettres[mot] = n
    nombres = []
    for mot in trouves:
        mot = mot.lower()
        if mot.isdigit():
            nombres.append(int(mot))
        else:
            assert mot in en_lettres, f"{chemin.name} : nombre inconnu {mot!r}"
            nombres.append(en_lettres[mot])
    return nombres


@pytest.mark.parametrize("chemin, motif", [
    (README, r"in (\w+) languages\."),
    (README, r"\*\*(\w+) languages, down to the details"),
    (README, r"en (\w+) langues\."),
    (README, r"\*\*(\w+) langues, jusque dans les détails"),
    (SITE, r'in (\w+) languages\.">'),
], ids=["readme-en-accroche", "readme-en-pourquoi", "readme-fr-accroche", "readme-fr-pourquoi",
        "site-apercu"])
def test_nombre_de_langues(chemin, motif):
    assert len(_langues()) > 5, "Tab5/lang/ ne contient plus les fichiers de langue"
    assert set(_nombres_ecrits(chemin, motif)) == {len(_langues())}


# ─── Les thèmes de l'écran (05/10/2026) ──────────────────────────────────────
# Écrit dans le README, docs/screens.md et docs/installation/settings.md pour la 3.6.0 :
# le nombre se compte dans Tab5/themes/ (un fichier par thème ; `_polices.yaml`, généré,
# n'en est pas un).

def _themes():
    return sorted(f for f in (REPO / "Tab5" / "themes").glob("*.yaml") if not f.name.startswith("_"))


# Un nombre en lettres peut avoir un trait d'union (« Twenty-one », « Dix-huit ») ou
# « et un » (« Vingt et un ») : `(\w+)` n'en lirait que la fin (« one », « un »).
@pytest.mark.parametrize("chemin, motif", [
    (README, r"([\w-]+) themes, light or dark"),
    (README, r"([\w-]+(?: et un)?) thèmes, clairs ou sombres"),
    (REPO / "docs" / "screens.md", r"([\w-]+) themes, each with a dark and a light mode"),
    (REPO / "docs" / "screens.md", r"([\w-]+(?: et un)?) thèmes, chacun en sombre et en clair"),
    # « Theme » : le nom de l'entité dans Home Assistant (« Thème » avant la migration, #540).
    (REPO / "docs" / "installation" / "settings.md", r"\| Theme \| (\d+) themes"),
    (REPO / "docs" / "installation" / "settings.md", r"\| Theme \| (\d+) thèmes"),
], ids=["readme-en", "readme-fr", "ecrans-en", "ecrans-fr", "installation-en", "installation-fr"])
def test_nombre_de_themes(chemin, motif):
    assert len(_themes()) > 10, "Tab5/themes/ ne contient plus les fichiers de thème"
    assert set(_nombres_ecrits(chemin, motif)) == {len(_themes())}


# ─── Limites, pages et versions minimales (audit de la doc du 22/12/2026) ────
# Constatés faux ce jour-là : « cinq pièces » et « cinq appareils » (dix et vingt depuis
# l'ADR-0066), « quatre pages » d'Énergie (cinq), ESPHome 2026.9 et Home Assistant 2026.8
# dans le guide d'installation. Chaque phrase qui garde un nombre est tenue par le code.

GUIDE = REPO / "docs" / "installation"
NOTICE = REPO / "docs" / "notice"
SITE_INSTALLATION = REPO / "web" / "install" / "index.html"


def _constante(nom):
    """Valeur de `nom = N` dans le C++ de Tab5/ ; une seule définition numérique."""
    valeurs = {int(n) for p in _sources("*.h", "*.cpp")
               for n in re.findall(rf"\b{nom} = (\d+)\b", p.read_text(encoding="utf-8"))}
    assert len(valeurs) == 1, f"{nom} : {sorted(valeurs)}, une seule valeur attendue"
    return valeurs.pop()


def _nb_pages_reveil():
    corps = re.search(r"enum ReveilPage[^{]*\{(.*?)\bREVEIL_NB_PAGES\b",
                      _lire(REPO / "Tab5" / "ecran" / "alarm_render.h"), re.S)
    assert corps, "alarm_render.h : enum ReveilPage introuvable, adapter le motif"
    return len(re.findall(r"^\s*REVEIL_PAGE_\w+", corps.group(1), re.M))


@pytest.mark.parametrize("chemin, motif, constante", [
    (README, r"up to ([\w-]+) rooms of \d+ devices", "kPiecesMax"),
    (README, r"up to \d+ rooms of ([\w-]+) devices", "kTuilesMax"),
    (README, r"jusqu'à ([\w-]+) pièces de \d+ appareils", "kPiecesMax"),
    (README, r"jusqu'à \d+ pièces de ([\w-]+) appareils", "kTuilesMax"),
    (REPO / "docs" / "screens.md", r"is also a room, up to ([\w-]+) in all", "kPiecesMax"),
    (REPO / "docs" / "screens.md", r"of up to ([\w-]+) devices each", "kTuilesMax"),
    (REPO / "docs" / "screens.md", r"est aussi une pièce, ([\w-]+) au plus en tout", "kPiecesMax"),
    (REPO / "docs" / "screens.md", r"de ([\w-]+) appareils au plus chacune", "kTuilesMax"),
    (GUIDE / "adapt-to-your-home.md", r"\*\*Up to (\d+) rooms", "kPiecesMax"),
    (GUIDE / "adapt-to-your-home.md", r"\*\*Jusqu'à (\d+) pièces", "kPiecesMax"),
    (GUIDE / "devices.md", r"a name and up to ([\w-]+) devices", "kTuilesMax"),
    (GUIDE / "devices.md", r"un nom et jusqu'à ([\w-]+) appareils", "kTuilesMax"),
    (NOTICE / "tiles.md", r"up to (\d+) rooms", "kPiecesMax"),
    (NOTICE / "tiles.md", r"up to (\d+) devices per room", "kTuilesMax"),
    (NOTICE / "tiles.md", r"jusqu'à (\d+) pièces", "kPiecesMax"),
    (NOTICE / "tiles.md", r"jusqu'à (\d+) appareils par pièce", "kTuilesMax"),
    (SITE_INSTALLATION, r"up to ([\w-]+) devices in", "kTuilesMax"),
    (SITE_INSTALLATION, r"jusqu'à ([\w-]+) appareils dans", "kTuilesMax"),
    (README, r"\(optional\): up to ([\w-]+) pages", "kEnergiePages"),
    (README, r"\(facultatif\) : jusqu'à ([\w-]+) pages", "kEnergiePages"),
    (NOTICE / "energy.md", r"The window has up to ([\w-]+) pages", "kEnergiePages"),
    (NOTICE / "energy.md", r"La fenêtre a jusqu'à ([\w-]+) pages", "kEnergiePages"),
    (REPO / "docs" / "screens.md", r"The window has up to ([\w-]+) pages", "kEnergiePages"),
    (REPO / "docs" / "screens.md", r"La fenêtre a jusqu'à ([\w-]+) pages", "kEnergiePages"),
    (REPO / "docs" / "screens.md", r"The window has ([\w-]+) pages \(Time", "REVEIL_NB_PAGES"),
    (REPO / "docs" / "screens.md", r"La fenêtre a ([\w-]+) pages \(Heure", "REVEIL_NB_PAGES"),
    (NOTICE / "alarm.md", r"The window has \*\*([\w-]+) pages", "REVEIL_NB_PAGES"),
    (NOTICE / "alarm.md", r"La fenêtre a \*\*([\w-]+) pages", "REVEIL_NB_PAGES"),
])
def test_limites_et_pages(chemin, motif, constante):
    attendu = _nb_pages_reveil() if constante == "REVEIL_NB_PAGES" else _constante(constante)
    assert attendu >= 4, f"{constante} = {attendu} : le motif lit autre chose ?"
    assert set(_nombres_ecrits(chemin, motif)) == {attendu}


def _versions_minimales():
    """(ESPHome, Home Assistant) écrits dans l'entrée du firmware."""
    entree = _lire(ENTREE)
    esphome = re.search(r"^  min_version: ([\d.]+)$", entree, re.M)
    ha = re.search(r"^  #   Prérequis côté Home Assistant : ≥ ([\d.]+?)\.?$", entree, re.M)
    assert esphome and ha, "tab5-ha-hmi.yaml : min_version ou prérequis Home Assistant introuvable"
    return esphome.group(1), ha.group(1)


@pytest.mark.parametrize("chemin, motif", [
    (REPO / "AGENTS.md", r"firmware \(ESPHome ([\d.]+) \+ LVGL"),
    (REPO / "tools" / "AGENTS.md", r"ESPHome \*\*([\d.]+)\*\* at least, as for the Tab5"),
    (README, r"from `main`, ESPHome \*\*([\d.]+) or later"),
    (README, r"depuis `main`, ESPHome \*\*([\d.]+) ou plus récent"),
    (REPO / "docs" / "hardware.md", r"build with ESPHome ([\d.]+) or newer"),
    (REPO / "docs" / "hardware.md", r"compilez avec ESPHome ([\d.]+) ou plus récent"),
    (README, r"waveshare-7b` and ESPHome ([\d.]+) or newer"),
    (README, r"waveshare-7b` et ESPHome ([\d.]+) au moins"),
    (REPO / "docs" / "waveshare-7b.md", r"\*\*ESPHome ([\d.]+) or newer\*\* to build"),
    (REPO / "docs" / "waveshare-7b.md", r"\*\*ESPHome ([\d.]+) ou plus récent\*\* pour c"),
    (GUIDE / "build.md", r"\*\*ESPHome ([\d.]+) or newer\*\* to build"),
    (GUIDE / "build.md", r"\*\*ESPHome ([\d.]+) ou plus récent\*\* pour c"),
    (GUIDE / "build.md", r"then to ([\d.]+), which brings LVGL"),
    (GUIDE / "build.md", r"puis à ([\d.]+), qui apporte LVGL"),
])
def test_version_minimale_esphome(chemin, motif):
    trouves = re.findall(motif, _lire(chemin))
    assert trouves, f"{chemin.name} : plus rien ne correspond à {motif!r}, adapter le motif"
    assert set(trouves) == {_versions_minimales()[0]}


def _minimums_ha(texte):
    """Versions (année.mois) des « Home Assistant X or newer / ou plus récent » de `texte`."""
    return [m.group(1) for m in re.finditer(
                r"Home Assistant (?:\*\*)?(\d{4}\.\d+)(?:\.\d+)?(?:\*\*)? (?:or (?:newer|later)|ou plus récent)", texte)
            if not (m.group(1) == "2026.11" and "Marketplace" in texte[m.end():m.end() + 80].split("\n")[0])]


def test_minimums_ha_n_ecarte_que_la_version_du_marketplace():
    """Falsifiabilité : une version fausse se voit, même sur la ligne du Marketplace."""
    marketplace = "Home Assistant 2026.11 or later: the Marketplace"
    assert _minimums_ha(marketplace) == []
    assert _minimums_ha(marketplace + ". Home Assistant 2026.8 or newer") == ["2026.8"]
    assert _minimums_ha("Home Assistant 2026.8 or newer (Marketplace)") == ["2026.8"]
    assert _minimums_ha("Home Assistant 2026.11 ou plus récent\nMarketplace") == ["2026.11"]


@pytest.mark.parametrize("chemin, nb", [
    (README, 2), (GUIDE / "README.md", 2), (GUIDE / "build.md", 2), (GUIDE / "updates.md", 2),
    (REPO / "docs" / "faq.md", 2), (SITE_INSTALLATION, 2),
], ids=["readme", "guide", "compiler", "mises-a-jour", "faq", "site"])
def test_version_minimale_home_assistant(chemin, nb):
    """« Home Assistant 2026.9 or newer » : la même version partout, EN et FR (la `.0` est facultative).

    2026.11, la version qui apporte le Marketplace, n'est pas un minimum : cette mention-là est
    écartée, et seulement quand « Marketplace » la suit ; tout le reste de la ligne est contrôlé."""
    trouves = _minimums_ha(_lire(chemin))
    assert len(trouves) >= nb, f"{chemin.name} : {len(trouves)} mention(s) du minimum, {nb} attendues (EN et FR)"
    assert set(trouves) == {_versions_minimales()[1].rsplit(".", 1)[0]}


# ─── Le contrat HA ↔ tablette (audit du 30/09/2026, lot D) ───────────────────
# Constatés faux ce jour-là : « 11 champs » de vigilance (le parseur en lit jusqu'à 13),
# « 10 dashboard push services » et « 6 other services » dans AGENTS.md (la démo en
# appelle 12, et 7 non, dont tab5_maj_planning oublié), tab5_maj_rdv_prochains et
# tab5_maj_planning absents des services hors démo de docs/demo_mode.md, et dans la table
# des événements de Tab5/README.md, le blueprint (tab5_maj_ecran) et tab5_reglages.yaml
# (tab5_connected) absents des consommateurs. Champs et appels eux-mêmes :
# tests/test_contrat.py.

AGENTS = REPO / "AGENTS.md"
# Découpage d'AGENTS.md du 30/10/2026 : la phrase du --dry-run est dans tools/AGENTS.md,
# la boîte à outils dans un AGENTS.md par dossier du firmware.
AGENTS_OUTILS = REPO / "tools" / "AGENTS.md"
AGENTS_BOITES = [REPO / "Tab5" / d / "AGENTS.md" for d in ("socle", "ecran", "jeux")]
DEMO_MODE = REPO / "docs" / "demo_mode.md"
SERVICES_CPP = REPO / "Tab5" / "ecran" / "tab5_services.cpp"
PARSE_H = REPO / "Tab5" / "socle" / "tab5_parse.h"

import demo_pusher  # noqa: E402
import scenarios  # noqa: E402
from tests.test_actions_ha import _consommateurs  # noqa: E402
from tests.test_contrat import champs_emis  # noqa: E402


def _vigilance_min_max():
    """(champs de la forme Météo-France, champs lus au plus par parse_and_update_vigilance).

    La lecture est dans vigilance_lire() (Tab5/socle/tab5_parse.h, lot F) : kVigilanceChamps
    champs, dans le tampon de VigilanceLue."""
    corps = _lire(SERVICES_CPP).split("VigilanceVue parse_and_update_vigilance(", 1)[1].split("\n}\n", 1)[0]
    assert "vigilance_lire(payload.c_str(), lue);" in corps, "parse_and_update_vigilance ne lit plus par vigilance_lire"
    entete = _lire(PARSE_H)
    lus = re.search(r"constexpr int kVigilanceChamps = (\d+);", entete)
    assert lus, "tab5_parse.h : plus de `constexpr int kVigilanceChamps = N;`, adapter le motif"
    tampon = re.search(r"struct VigilanceLue \{\s*char buf\[(\d+)\];", entete)
    assert tampon and int(tampon.group(1)) == scenarios.ALERTE_BUF_OCTETS, \
        "tools/demo/scenarios.py : ALERTE_BUF_OCTETS = le tampon de VigilanceLue (tab5_parse.h)"
    return len(scenarios.ALERTE_CHAMPS), int(lus.group(1))


@pytest.mark.parametrize("chemin, motif", [
    (README_TAB5, r"`tab5_maj_alerte_meteo_france` \| payload \(string, (\d+) à (\d+) champs"),
    (ARCHITECTURE, r"`tab5_maj_alerte_meteo_france`, (\d+) to (\d+) `\|`-delimited fields"),
    (ARCHITECTURE, r"`tab5_maj_alerte_meteo_france`, (\d+) à (\d+) champs délimités"),
    (API, r"// (\d+) à (\d+) champs « \| »"),
], ids=["readme-tab5", "archi-en", "archi-fr", "api-logic"])
def test_champs_de_vigilance(chemin, motif):
    trouves = re.findall(motif, _lire(chemin))
    assert trouves, f"{chemin.name} : plus rien ne correspond à {motif!r}, adapter le motif"
    assert {(int(a), int(b)) for a, b in trouves} == {_vigilance_min_max()}


def _demo():
    """Actions appelées par la démo (tests/test_demo.py le vérifie en la jouant)."""
    return set(demo_pusher.SERVICES_ATTENDUS) | {demo_pusher.SERVICE_TUILES,
                                                 demo_pusher.SERVICE_ENERGIE,
                                                 demo_pusher.SERVICE_ENERGIE_HISTORIQUE,
                                                 demo_pusher.SERVICE_HISTORIQUE, demo_pusher.SERVICE_ENERGIE_SOLEIL, demo_pusher.SERVICE_ENERGIE_BILAN,
                                                 demo_pusher.SERVICE_SERVEUR_IA, demo_pusher.SERVICE_VOITURE,
                                                 demo_pusher.SERVICE_VOITURE_CHARGES,
                                                 demo_pusher.SERVICE_VOITURE_JOUR,
                                                 demo_pusher.SERVICE_VOITURE_BILAN,
                                                 demo_pusher.SERVICE_VOITURE_TRAJETS, demo_pusher.SERVICE_NORMALE}


def _noms(texte):
    """Noms d'actions entre accents graves ; « `_jour` » reprend le préfixe du précédent."""
    noms = []
    for nom in re.findall(r"`(\w+)`", texte):
        if nom.startswith("_") and noms:
            nom = noms[-1].rsplit("_", 1)[0] + nom
        noms.append(nom)
    return [n for n in noms if n.startswith("tab5_")]


def test_agents_services_de_la_demo():
    texte = _lire(AGENTS_OUTILS)
    appeles = re.search(r"the \*\*(\d+) push services\*\* the demo calls", texte)
    autres = re.search(r"The (\d+) other services \(([^)]*)\) are out of its scope", texte)
    assert appeles and autres, "tools/AGENTS.md : phrase du --dry-run changée, adapter les motifs"
    hors_demo = set(_services()) - _demo()
    assert int(appeles.group(1)) == len(_demo())
    assert int(autres.group(1)) == len(hors_demo)
    assert sorted(_noms(autres.group(2))) == sorted(hors_demo)


@pytest.mark.parametrize("motif_nombre, motif_restants, langue", [
    (r"driving ([a-z]+) dashboard push services",
     r"The remaining services are out of scope by design (.*?)\n", 0),
    (r"qui pilotent ([a-zé]+) services de push du dashboard",
     r"Les services restants sont hors périmètre par choix (.*?)\n", 1),
], ids=["en", "fr"])
def test_demo_mode_services(motif_nombre, motif_restants, langue):
    """« nine dashboard push services » + zones + emplacements + tuiles + énergie + historique,
    nommées à part ;
    les services restants, tous nommés."""
    texte = _lire(DEMO_MODE)
    nombre, restants = re.search(motif_nombre, texte), re.search(motif_restants, texte)
    assert nombre and restants, "docs/demo_mode.md : phrase changée, adapter les motifs"
    a_part = {"tab5_maj_zones", "tab5_maj_emplacements", demo_pusher.SERVICE_TUILES,
              demo_pusher.SERVICE_ENERGIE, demo_pusher.SERVICE_ENERGIE_HISTORIQUE,
              demo_pusher.SERVICE_HISTORIQUE, demo_pusher.SERVICE_ENERGIE_SOLEIL, demo_pusher.SERVICE_ENERGIE_BILAN, demo_pusher.SERVICE_SERVEUR_IA,
              demo_pusher.SERVICE_VOITURE, demo_pusher.SERVICE_VOITURE_CHARGES, demo_pusher.SERVICE_VOITURE_JOUR,
              demo_pusher.SERVICE_VOITURE_BILAN,
              demo_pusher.SERVICE_VOITURE_TRAJETS, demo_pusher.SERVICE_NORMALE}
    assert nombre.group(1) == _en_lettres(len(_demo() - a_part))[langue]
    assert sorted(set(_noms(restants.group(1)))) == sorted(set(_services()) - _demo())


def _table_des_evenements():
    """{événement: (données, consommateurs)} de la table de Tab5/README.md."""
    texte = _lire(README_TAB5)
    debut = texte.index("## Événements émis vers HA")
    section = texte[debut:texte.index("\n## ", debut + 1)]
    lignes = {}
    for evenements, donnees, _, consommateurs in re.findall(
            r"^\| (`tab5_[^|]+) \| ([^|]*) \| ([^|]*) \| ([^|]*) \|$", section, re.M):
        noms = re.findall(r"`(tab5_\w+)`", evenements)
        # « `tab5_alarm_start` / `_stop` / … » : même préfixe.
        noms += [noms[0].rsplit("_", 1)[0] + s for s in re.findall(r"`(_\w+)`", evenements)]
        for nom in noms:
            lignes["esphome." + nom] = (donnees, consommateurs)
    return lignes


def test_table_des_evenements_du_readme_tab5():
    table = _table_des_evenements()
    emis = champs_emis()
    assert len(emis) > 15 and sorted(table) == sorted(emis), "une ligne par événement émis"
    consommateurs = _consommateurs()
    for evt, (donnees, qui) in sorted(table.items()):
        # Données : « a, b », « option (`preferred` / …) » ou « — ».
        champs = {c.strip().split(" ")[0] for c in donnees.split(",")} - {"—"}
        assert champs == set(emis[evt]), f"{evt} : « {donnees} », le firmware émet {sorted(emis[evt])}"
        for fichier in consommateurs.get(evt, []):
            nom = "blueprint" if "/blueprints/" in fichier else f"`{fichier.rsplit('/', 1)[1]}`"
            assert nom in qui, f"{evt} : {nom} l'écoute, absent de la colonne « Consommateur » ({qui})"


# ─── Les règles de code et la boîte à outils (audit du 07/10/2026, lot L4) ───────
# AGENTS.md annonçait « 8 mandatory code rules » pour 9 règles numérotées (la 9ᵉ,
# glyphes MDI, ajoutée le 25/09/2026), et la cartographie « 8 règles de code ». Les
# règles sont numérotées deux fois : AGENTS.md (résumé) et Tab5/AGENTS.md (détail ; une
# troisième copie, dans Tab5/README.md, est devenue un lien le 22/12/2026).
AGENTS_REGLES = "## Code rules (full detail in `Tab5/AGENTS.md`)"
DETAIL_REGLES = "## Code rules, in full"
AGENTS_TAB5 = REPO / "Tab5" / "AGENTS.md"


def _numeros(texte, titre):
    """Numéros des items « N. » de la section `titre`, jusqu'au titre suivant."""
    debut = texte.index(titre)
    fin = re.compile(r"^#{1,3} ", re.M).search(texte, debut + len(titre))
    bloc = texte[debut:fin.start() if fin else len(texte)]
    return [int(n) for n in re.findall(r"^(\d+)\. ", bloc, re.M)]


def _ecarts_regles(agents, detail, carto):
    """Ce qui ne va pas entre les règles numérotées et leur nombre annoncé ; [] si tout va."""
    ecarts = []
    regles = _numeros(detail, DETAIL_REGLES)
    n = len(regles)
    if regles != list(range(1, n + 1)):
        ecarts.append(f"Tab5/AGENTS.md : règles numérotées {regles}")
    if _numeros(agents, AGENTS_REGLES) != regles:
        ecarts.append(f"AGENTS.md : règles {_numeros(agents, AGENTS_REGLES)}, Tab5/AGENTS.md : {regles}")
    for nom, texte, motif in (("AGENTS.md", agents, r"\*\*(\d+) mandatory code rules\*\*"),
                              ("CARTOGRAPHIE_TAB5.md", carto, r"les (\d+) règles de code sont dans")):
        annonces = [int(x) for x in re.findall(motif, texte)]
        if not annonces:
            ecarts.append(f"{nom} : plus rien ne correspond à {motif!r}, adapter le motif")
        ecarts += [f"{nom} annonce {a} règles, il y en a {n}" for a in annonces if a != n]
    return ecarts


def test_nombre_de_regles_de_code():
    assert len(_numeros(_lire(AGENTS_TAB5), DETAIL_REGLES)) >= 9
    assert _ecarts_regles(_lire(AGENTS), _lire(AGENTS_TAB5), _lire(CARTOGRAPHIE)) == []


def test_nombre_de_regles_faux_detecte():
    """Falsifiabilité : un nombre faux, une règle en plus ou un motif disparu se voient."""
    agents, detail, carto = _lire(AGENTS), _lire(AGENTS_TAB5), _lire(CARTOGRAPHIE)
    n = len(_numeros(detail, DETAIL_REGLES))
    assert _ecarts_regles(agents.replace(f"**{n} mandatory", f"**{n - 1} mandatory"), detail, carto)
    assert _ecarts_regles(agents, detail, carto.replace(f"les {n} règles de code", f"les {n + 1} règles de code"))
    debut = detail.index(DETAIL_REGLES)
    plus = detail[:debut] + detail[debut:].replace(f"\n{n}. ", f"\n{n}. x\n{n + 1}. ", 1)
    assert _ecarts_regles(agents, plus, carto)
    assert _ecarts_regles(agents.replace("mandatory code rules", "code rules"), detail, carto)


def _boite_a_outils():
    sections = []
    for chemin in AGENTS_BOITES:
        texte = _lire(chemin)
        debut = texte.index("## Toolbox")
        fin = texte.find("\n## ", debut + 1)
        sections.append(texte[debut:fin if fin >= 0 else len(texte)])
    return "\n".join(sections)


def test_boite_a_outils_noms_reels():
    """Chaque fonction et chaque fichier cités par les boîtes à outils (Tab5/*/AGENTS.md) existent :
    une liste qui nomme un helper disparu enverrait un agent le chercher en vain."""
    section = _boite_a_outils()
    sources = "\n".join(p.read_text(encoding="utf-8", errors="replace")
                        for p in _sources("*.h", "*.cpp", "*.yaml"))
    fonctions = re.findall(r"`([A-Za-z_][\w:]*)\(", section)
    assert len(fonctions) > 40, "la boîte à outils ne liste plus de fonctions `nom()`, adapter le motif"
    absentes = [f for f in fonctions if not re.search(rf"\b{re.escape(f)}\s*\(", sources)]
    assert absentes == [], f"absentes de Tab5/ : {absentes}"
    autres = re.findall(r"`(tab5_time_source|tab5_ecran_ouvrir|tab5_modal_registry_init|NvsSlot|SlotMenu|SlotGeom|UIColor)\b", section)
    assert len(set(autres)) == 7 and all(re.search(rf"\b{a}\b", sources) for a in autres), autres
    fichiers = re.findall(r"`((?:Tab5|tools)/[\w./*-]+)`", section)
    assert fichiers and [f for f in fichiers if not list(REPO.glob(f))] == [], fichiers
