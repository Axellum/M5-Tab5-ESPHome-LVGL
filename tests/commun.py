# -*- coding: utf-8 -*-
"""[AI-CONTEXT] Boîte à outils commune des tests : à réutiliser avant d'en écrire une copie.

Constat OUT-3 de l'audit du 07/10/2026 : chaque fichier de test avait recopié son chargeur
YAML (25 `_Chargeur(yaml.SafeLoader)`), sa lecture de fichier (27 `_lire`), ses
`sys.path.insert` (39) et ses découpes `.split("- service: X")` de l'API du firmware.
Tout est ici, une fois :

- `REPO`, `TAB5`, `HA` : chemins (`pathlib.Path`) de la racine du dépôt, de `Tab5/` et de
  `HomeAssistant_Config/`. Le `sys.path` des outils (`tools/`, `tools/demo/`…) est posé
  une fois par `tests/conftest.py`.
- `source(nom)`, `sources(*motifs)` : un fichier du firmware par son nom seul, et les
  fichiers d'un motif, dans `Tab5/socle|ecran|jeux|paquets` (tools/tab5_sources.py).
- `lire(*chemin)` : texte UTF-8 d'un fichier, chemin relatif à la racine ou absolu.
- `fichiers_du_depot(dossier, motif)` : comme `rglob`, sans les fichiers que .gitignore
  écarte (le même jeu en local qu'en CI).
- Chargeurs YAML, tous sur le chargeur C de PyYAML (libyaml, ~10 fois plus rapide, mêmes
  objets que le chargeur Python sur les 169 YAML du dépôt, vérifié le 08/10/2026) :
  * `ChargeurSansBalises` : une balise (`!lambda`, `!include`, `!secret`, `!input`…) vaut None ;
  * `ChargeurBalisesBrutes` : une balise sur un scalaire vaut ce scalaire brut, sinon None ;
  * `ChargeurEntrees` : un `!input x` de blueprint vaut `{"!input": "x"}`.
- `jeton(nom)`, `avec_jetons(texte)` : un jeton de géométrie de
  `Tab5/paquets/tab5-ui-tokens.yaml` en entier, et un texte YAML où chaque `${jeton}` connu
  est remplacé par sa valeur (pour lire une hauteur posée par un jeton comme un nombre).
  Calculés pour une carte (`carte=`, Tab5 par défaut ; ADR-0061) : `CARTES`,
  `geometrie(carte)` (substitutions `carte_*`), `resoudre(valeur, contexte)` (une
  expression `${ … }` comme ESPHome la calcule), `taille_police(size, carte)`,
  `geometrie_cpp(carte)` (les constantes de tab5_geometrie.h pour la carte) et
  `vue_tab5(chemins)` (sans les packages propres aux autres cartes).
- Fenêtres (« plein écran », 31/12/2026) : `jetons_fenetre(fichier, carte)` (les jetons vus par
  un popup, avec les `vars` de son `!include` dans tab5-lvgl.yaml : `corps_h` = `page_h` dans
  une fenêtre à onglets), `fenetre(fichier, carte)` (son arbre, chaque `!include` déplié et
  chaque `${…}` calculé, comme ESPHome le voit), `widgets(arbre)` (tous ses widgets),
  `boites(fichier, carte)` et `boite(fichier, id, carte)` (leur place à l'écran), `FENETRES` (tous les `*_popup.yaml`) et
  `textes(libelle)` (un texte de l'écran dans les sept langues).
- `largeur_texte(texte, taille)` : largeur d'un texte dans la police de l'écran (roboto_700) ;
  `onglets(noms, carte)` : la place des noms des pages, le calcul de pages_onglets()
  (tab5_pages.cpp) refait avec ses constantes.
- `bloc_service(nom)` : le texte d'un service de `Tab5/paquets/tab5-api-logic.yaml`, de sa ligne
  `- service: nom` à la suivante (ou à la fin du bloc `api:`).
- `CacheJinja` : cache en mémoire du code compilé des modèles Jinja (`bytecode_cache=` d'un
  environnement, pour les modèles lus par un loader ; `.depuis_texte(env, texte)` pour un
  `env.from_string(texte)`). Une instance par configuration d'environnement (mêmes
  extensions, filtres et tests) : le code compilé n'est partagé qu'entre environnements
  bâtis par la même fonction.

Un test garde ses propres outils quand ils font autre chose (par exemple le `_Chargeur` du
blueprint de test_tuiles_blueprint.py, qui garde les `!input` comme objets `_Entree`).
"""
from __future__ import annotations

import functools
import re
import subprocess
from pathlib import Path
from types import MappingProxyType
from typing import NamedTuple

import jinja2
import yaml

REPO = Path(__file__).resolve().parent.parent
TAB5 = REPO / "Tab5"
HA = REPO / "HomeAssistant_Config"
API = TAB5 / "paquets" / "tab5-api-logic.yaml"

# Sources du firmware rangées dans Tab5/socle|ecran|jeux|paquets (08/10/2026) :
# `source("x.cpp")` trouve un fichier par son nom seul, `sources("*.cpp", …)` remplace
# un glob sur la racine de Tab5/ (qui ne trouverait plus rien). Voir tools/tab5_sources.py
# (tools/ est dans le sys.path posé par tests/conftest.py). `contrat()` : le texte de
# tab5_custom.h et des en-têtes de modules qu'il inclut (un par module depuis le 08/10/2026).
from tab5_sources import contrat, fichiers as sources, source  # noqa: E402,F401

# Chargeur C de PyYAML s'il est compilé (roues officielles), sinon le chargeur Python.
BaseChargeur = getattr(yaml, "CSafeLoader", yaml.SafeLoader)


def lire(*chemin) -> str:
    """Texte UTF-8 d'un fichier ; `lire("Tab5", "x.cpp")` ou `lire(chemin_absolu)`."""
    return REPO.joinpath(*chemin).read_text(encoding="utf-8")


class ChargeurSansBalises(BaseChargeur):
    """YAML ESPHome ou HA sans résoudre ses balises : chacune vaut None."""


ChargeurSansBalises.add_multi_constructor("!", lambda chargeur, suffixe, noeud: None)


class ChargeurBalisesBrutes(BaseChargeur):
    """Balises ESPHome (!lambda, !extend, !include…) : leur valeur brute suffit."""


ChargeurBalisesBrutes.add_multi_constructor(
    "!", lambda chargeur, suffixe, noeud: chargeur.construct_scalar(noeud) if isinstance(noeud, yaml.ScalarNode) else None)


class ChargeurEntrees(BaseChargeur):
    """Blueprint HA : un `!input x` vaut `{"!input": "x"}`."""


ChargeurEntrees.add_constructor("!input", lambda chargeur, noeud: {"!input": chargeur.construct_scalar(noeud)})


def fichiers_du_depot(dossier: Path, motif: str = "*") -> list[Path]:
    """Fichiers de `dossier` qui correspondent à `motif`, SANS ceux que .gitignore écarte
    (HomeAssistant_Config/rendered/, placeholders.yaml…) : en local, le même jeu qu'en CI,
    où ils n'existent pas (constat HA-12 de l'audit du 07/10/2026). Un fichier neuf pas
    encore ajouté à git compte. Sans git : tout le dossier (rglob)."""
    try:
        sortie = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", str(dossier)],
                                cwd=REPO, capture_output=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return sorted(dossier.rglob(motif))
    chemins = {REPO / p for p in sortie.decode("utf-8").split("\0") if p}
    return sorted(p for p in chemins if p.match(motif) and p.is_file())


def charger(*chemin, chargeur=ChargeurSansBalises):
    """Un YAML du dépôt (chemin comme `lire`), lu par `chargeur`."""
    return yaml.load(lire(*chemin), Loader=chargeur)


# Cartes (ADR-0061) : `tab5_carte` de tab5-ha-hmi.yaml, une Tab5/paquets/carte-<carte>.yaml
# et une Tab5/paquets/geometrie-<carte>.yaml chacune. La première est le défaut.
CARTES = ("tab5", "waveshare-7b")
_EXPRESSION = re.compile(r"\$\{([^}]*)\}")
_JINJA = jinja2.Environment()


def geometrie(carte: str = "tab5") -> dict[str, str]:
    """Substitutions `carte_*` d'une carte (Tab5/paquets/geometrie-<carte>.yaml)."""
    return {k: str(v) for k, v in charger("Tab5", "paquets", f"geometrie-{carte}.yaml")["substitutions"].items()}


@functools.lru_cache(maxsize=None)
def _expression(texte: str):
    return _JINJA.compile_expression(texte, undefined_to_none=False)


def resoudre(valeur, contexte: dict):
    """Une valeur YAML comme ESPHome la substitue : chaque `${expression}` est évaluée par
    Jinja dans `contexte` (substitutions déjà connues) ; une valeur faite d'une seule
    expression garde son type (int pour `${ carte_ecran_l | int - 30 }`). Une variable
    inconnue laisse le texte tel quel."""
    if not isinstance(valeur, str):
        return valeur
    def evaluer(expression: str):
        return _expression(expression.strip())(**contexte)

    seule = _EXPRESSION.fullmatch(valeur.strip())
    try:
        if seule:
            return evaluer(seule.group(1))
        return _EXPRESSION.sub(lambda m: str(evaluer(m.group(1))), valeur)
    except jinja2.exceptions.UndefinedError:
        return valeur


@functools.lru_cache(maxsize=None)
def _jetons(carte: str = "tab5") -> MappingProxyType:
    """Jetons de géométrie résolus pour la carte, avec ses substitutions `carte_*`, en texte
    comme ESPHome les voit (`| int` les convertit dans les expressions).

    Calculés une fois par carte : ~170 expressions Jinja, 0,3 s à chaque appel, et un test
    qui pose un popup entier les demandait 336 fois (1 min). En lecture seule, pour qu'un
    test ne puisse pas changer les jetons des suivants."""
    contexte = dict(geometrie(carte))
    for k, v in charger("Tab5", "paquets", "tab5-ui-tokens.yaml")["substitutions"].items():
        contexte[k] = str(resoudre(v, contexte))
    return MappingProxyType(contexte)


def jeton(nom: str, carte: str = "tab5") -> int:
    """Valeur entière d'un jeton de géométrie (`Tab5/paquets/tab5-ui-tokens.yaml`), calculé
    pour la carte (Tab5 par défaut : les valeurs au pixel de la mise en page)."""
    return int(_jetons(carte)[nom])


def avec_jetons(texte: str, carte: str = "tab5") -> str:
    """`texte` où chaque `${jeton}` de `tab5-ui-tokens.yaml` (et chaque `${carte_…}`) est
    remplacé par sa valeur, comme ESPHome le fait (les autres substitutions restent telles
    quelles)."""
    valeurs = _jetons(carte)
    return re.sub(r"\$\{(\w+)\}", lambda m: valeurs.get(m.group(1), m.group(0)), texte)


class Inclusion(dict):
    """Un `!include` (`{"file": …, "vars": {…}}`), déplié par `deplier`."""


class ChargeurInclusions(ChargeurBalisesBrutes):
    """YAML de l'écran : un `!include` vaut une `Inclusion`, une autre balise sa valeur brute."""


ChargeurInclusions.add_constructor("!include", lambda chargeur, noeud: Inclusion(
    chargeur.construct_mapping(noeud, deep=True) if isinstance(noeud, yaml.MappingNode)
    else {"file": chargeur.construct_scalar(noeud)}))


def deplier(chemin: Path, contexte: dict):
    """Un fichier de `Tab5/` comme ESPHome le voit : chaque `!include` remplacé par son
    contenu (chemin relatif au fichier qui l'inclut, `vars` ajoutées au contexte) et chaque
    `${…}` calculé dans `contexte`."""
    def poser(noeud, dossier: Path, vu: dict):
        if isinstance(noeud, Inclusion):
            variables = {k: poser(v, dossier, vu) for k, v in (noeud.get("vars") or {}).items()}
            cible = (dossier / noeud["file"]).resolve()
            return poser(yaml.load(lire(cible), Loader=ChargeurInclusions), cible.parent, {**vu, **variables})
        if isinstance(noeud, dict):
            return {k: poser(v, dossier, vu) for k, v in noeud.items()}
        if isinstance(noeud, list):
            return [poser(v, dossier, vu) for v in noeud]
        return resoudre(noeud, vu)

    return poser(Inclusion(file=chemin.name), chemin.parent, dict(contexte))


@functools.lru_cache(maxsize=None)
def _inclusions_de_la_page() -> dict[str, dict]:
    """{fichier de ui_components/: ses `vars`} des `!include` de tab5-lvgl.yaml ; un gabarit
    inclus plusieurs fois n'y est qu'une fois (les fenêtres, elles, le sont une seule)."""
    trouves = {}

    def chercher(noeud):
        if isinstance(noeud, Inclusion):
            trouves[Path(noeud["file"]).name] = noeud.get("vars") or {}
        for v in noeud.values() if isinstance(noeud, dict) else noeud if isinstance(noeud, list) else ():
            chercher(v)

    chercher(charger("Tab5", "paquets", "tab5-lvgl.yaml", chargeur=ChargeurInclusions))
    return trouves


def jetons_fenetre(fichier: str, carte: str = "tab5") -> dict:
    """Jetons de géométrie vus par une fenêtre (`light_popup.yaml`) : ceux de la carte, avec
    les `vars` de son `!include` dans tab5-lvgl.yaml (`corps_h: "${page_h}"`)."""
    jetons = dict(_jetons(carte))
    variables = _inclusions_de_la_page()[fichier]
    return {**jetons, **{k: str(resoudre(v, jetons)) for k, v in variables.items()}}


@functools.lru_cache(maxsize=None)
def fenetre(fichier: str, carte: str = "tab5") -> dict:
    """L'arbre d'une fenêtre de `Tab5/ui_components/`, déplié et calculé pour la carte. Gardé en
    mémoire : ne pas le modifier."""
    return deplier(TAB5 / "ui_components" / fichier, jetons_fenetre(fichier, carte))


def widgets(noeud):
    """(type, propriétés) de chaque widget d'un arbre (`fenetre`), parents avant enfants."""
    for entree in noeud if isinstance(noeud, list) else [noeud]:
        if not isinstance(entree, dict):
            continue
        for type_, props in entree.items():
            props = props if isinstance(props, dict) else {}
            yield type_, props
            yield from widgets(props.get("widgets") or [])


def _entier(valeur):
    try:
        return int(valeur)
    except (TypeError, ValueError):
        return None


class Boite(NamedTuple):
    """Un widget posé à l'écran : son type, ses propriétés, sa place et le widget qui le tient."""
    type: str
    props: dict
    x: int
    y: int
    l: int
    h: int
    parent: "Boite | None"

    @property
    def droite(self) -> int:
        return self.x + self.l

    @property
    def bas(self) -> int:
        return self.y + self.h

    @property
    def interieur(self) -> tuple[int, int, int, int]:
        """(gauche, haut, droite, bas) où ses enfants doivent tenir : sa bordure et ses marges
        (pad_*) retirées, comme LVGL les place."""
        b = _entier(self.props.get("border_width")) or 0
        marges = [b + (_entier(self.props.get(f"pad_{cote}", self.props.get("pad_all"))) or 0)
                  for cote in ("left", "top", "right", "bottom")]
        return self.x + marges[0], self.y + marges[1], self.droite - marges[2], self.bas - marges[3]

    def couvre(self, autre: "Boite") -> bool:
        return self.x < autre.droite and autre.x < self.droite and self.y < autre.bas and autre.y < self.bas


def boites(fichier: str, carte: str = "tab5") -> tuple[Boite, ...]:
    """Chaque widget d'une fenêtre dont la place est écrite (taille en px ou en %, pas posé par un
    FLEX), à l'écran de la carte, parents avant enfants. Les mêmes objets d'un appel à l'autre :
    `b.parent is autre` se compare."""
    return _boites(fichier, carte)


@functools.lru_cache(maxsize=None)
def _boites(fichier: str, carte: str) -> tuple[Boite, ...]:
    trouvees = []

    def cote(valeur, total: int):
        if isinstance(valeur, str) and valeur.endswith("%"):
            return total * int(valeur[:-1]) // 100
        return _entier(valeur)

    def poser(entree: dict, parent: Boite | None):
        (type_, props), = entree.items()
        gauche, haut, droite, bas = parent.interieur if parent else (
            0, 0, jeton("carte_ecran_l", carte), jeton("carte_ecran_h", carte))
        pl, ph = droite - gauche, bas - haut
        l, h = cote(props.get("width"), pl), cote(props.get("height"), ph)
        if l is None or h is None:
            return
        align = str(props.get("align", "TOP_LEFT"))
        x, y = gauche + int(props.get("x", 0)), haut + int(props.get("y", 0))
        x += pl - l if "RIGHT" in align else (pl - l) // 2 if align in ("CENTER", "TOP_MID", "BOTTOM_MID") else 0
        y += ph - h if "BOTTOM" in align else (ph - h) // 2 if align in ("CENTER", "LEFT_MID", "RIGHT_MID") else 0
        boite = Boite(type_, props, x, y, l, h, parent)
        trouvees.append(boite)
        for enfant in (props.get("widgets") or []) if "layout" not in props else ():
            poser(enfant, boite)

    poser(fenetre(fichier, carte), None)
    return tuple(trouvees)


def boite(fichier: str, ident: str, carte: str = "tab5") -> Boite:
    """La place du widget `ident` d'une fenêtre."""
    return next(b for b in boites(fichier, carte) if b.props.get("id") == ident)


FENETRES = tuple(sorted(p.name for p in (TAB5 / "ui_components").glob("*_popup.yaml")))

LANGUES = ("fr", "de", "en", "es", "it", "nl", "tr")


@functools.lru_cache(maxsize=None)
def _langue(langue: str) -> MappingProxyType:
    return MappingProxyType(charger("Tab5", "lang", f"{langue}.yaml") or {})


def textes(libelle: str) -> dict[str, str]:
    """{langue: texte} d'un libellé de l'écran (le français est la clé, Tab5/lang/)."""
    return {langue: _langue(langue).get(libelle) or libelle for langue in LANGUES}


@functools.lru_cache(maxsize=None)
def _avances() -> tuple[dict, int]:
    from fontTools.ttLib import TTFont
    police = TTFont(TAB5 / "fonts" / "roboto_700.ttf")
    hmtx = police["hmtx"]
    return {c: hmtx[nom][0] for c, nom in police.getBestCmap().items()}, police["head"].unitsPerEm


def largeur_texte(texte: str, taille: int = 22) -> int:
    """Largeur d'un texte en Roboto 700 (Tab5/fonts/roboto_700.ttf), à `taille` px : 22 par
    défaut, celle de roboto_22, qui ne rétrécit pas avec la carte. La somme des avances, comme
    lv_text_get_size sans crénage."""
    avances, em = _avances()
    return round(sum(avances[ord(c)] for c in texte) * taille / em)


def onglets(noms, carte: str = "tab5") -> list[tuple[int, int]]:
    """(x dans la fenêtre, largeur) de chaque nom de page : le calcul de pages_onglets()
    (Tab5/ecran/tab5_pages.cpp) avec ses propres constantes ; vide sous deux pages. La piste
    commence `kPisteMarge` avant le premier et finit autant après le dernier.
    tests/test_pages_popup.py vérifie que le C++ fait toujours ce calcul-là."""
    c = constantes_cpp(lire(source("tab5_pages.cpp")), carte)
    n = min(len(noms), c["kOngletsMax"])
    if n < 2:
        return []
    voulues = [largeur_texte(nom) + 2 * c["kOngletAir"] for nom in noms[:n]]
    place, plafond = c["kCorpsW"] - 2 * c["kPisteMarge"] - (n - 1) * c["kOngletEcart"], max(voulues)
    while sum(min(v, plafond) for v in voulues) > place:
        plafond -= 1
    largeurs = [min(v, plafond) for v in voulues]
    total = sum(largeurs) + 2 * c["kPisteMarge"] + (n - 1) * c["kOngletEcart"]
    x, places = (c["kCarteL"] - total) // 2 + c["kPisteMarge"], []
    for l in largeurs:
        places.append((x, l))
        x += l + c["kOngletEcart"]
    return places


# Drapeau de compilation de tab5_geometrie.h → substitution de la carte qui le donne
# (build_flags de tab5-ha-hmi.yaml et de tab5-rendu-host.yaml, ADR-0061) ; police_pct est un
# jeton de tab5-ui-tokens.yaml calculé de carte_police_echelle (lot 3 du portage).
DRAPEAUX_CARTE = {"TAB5_ECRAN_L": "carte_ecran_l", "TAB5_ECRAN_H": "carte_ecran_h", "TAB5_ROTATION": "carte_rotation",
                  "TAB5_POLICE_PCT": "police_pct"}


def geometrie_cpp(carte: str | None = None) -> dict[str, int]:
    """Constantes entières de Tab5/socle/tab5_geometrie.h (`kEcranL`, `kCarteL`…), chacune
    calculée des précédentes comme le compilateur le fait. `carte=None` : avec les
    `#define` par défaut de l'en-tête (tests compilés sur PC) ; sinon avec les drapeaux
    `-DTAB5_…` que la carte passe (ses substitutions `carte_*`)."""
    texte = lire("Tab5", "socle", "tab5_geometrie.h")
    macros = {n: int(v) for n, v in re.findall(r"#define\s+(TAB5_\w+)\s+(-?\d+)", texte)}
    if carte is not None:
        g = _jetons(carte)
        macros.update({m: int(g[s]) for m, s in DRAPEAUX_CARTE.items()})
    valeurs = _constexpr_evaluer(texte, dict(macros))
    return {k: v for k, v in valeurs.items() if k not in macros}


def _constexpr_evaluer(texte: str, valeurs: dict[str, int]) -> dict[str, int]:
    """Les `constexpr int… NOM = expression;` de `texte`, dans l'ordre, chacune calculée des
    précédentes et de `valeurs` comme le compilateur le fait ; `valeurs` complété."""
    # largeur_carte(), hauteur_carte(), taille_carte() de tab5_geometrie.h (lot 4 du portage) :
    # une longueur du Tab5 ramenée au corps de la carte, arrondie en dessous comme en C++.
    def _ramene(corps: str, corps_tab5: str):
        def f(v: int) -> int:
            return -f(-v) if v < 0 else v * valeurs[corps] // valeurs[corps_tab5]
        return f
    fonctions = {"largeur_carte": _ramene("kCorpsW", "kCorpsWTab5"), "hauteur_carte": _ramene("kCorpsH", "kCorpsHTab5")}
    fonctions["taille_carte"] = lambda v: min(fonctions["largeur_carte"](v), fonctions["hauteur_carte"](v))
    # hauteur_page(), taille_page() : les mêmes pour une fenêtre à onglets (« plein écran »,
    # 31/12/2026), dont le corps s'arrête au-dessus d'eux (kPageH).
    fonctions["hauteur_page"] = _ramene("kPageH", "kCorpsHTab5")
    fonctions["taille_page"] = lambda v: min(fonctions["largeur_carte"](v), fonctions["hauteur_page"](v))
    # acc_x(), acc_y() : une longueur du Tab5 ramenée à l'écran, arrondie au plus proche.
    fonctions["acc_x"] = lambda v: (v * valeurs["kEcranL"] + 640) // 1280
    fonctions["acc_y"] = lambda v: (v * valeurs["kEcranH"] + 360) // 720
    # police_px() : une longueur qui suit les polices ramenées (kPolicePct, arrondie au plus proche).
    fonctions["police_px"] = lambda v: ((v * valeurs["kPolicePct"] + 50) // 100 if v >= 0
                                        else -((-v * valeurs["kPolicePct"] + 50) // 100))
    declarations = []
    for nom, expr in re.findall(r"constexpr\s+(?:int(?:32_t)?|bool)\s+(\w+)\s*=\s*([^;]+);", texte):
        # Plusieurs constantes sur une ligne (`kNomX = 12, kNomL = largeur_carte(230)`).
        morceaux = re.split(r",\s*(\w+)\s*=(?!=)\s*", expr)
        declarations.append((nom, morceaux[0]))
        declarations += list(zip(morceaux[1::2], morceaux[2::2]))
    for nom, expr in declarations:
        # Un `a ? b : c` (un seul, le minimum d'une valeur du Tab5 et d'une autre) en Python.
        ternaire = re.fullmatch(r"([^?]+)\?([^:]+):(.+)", expr.strip())
        if ternaire:
            expr = "({1}) if ({0}) else ({2})".format(*ternaire.groups())
        # Division entière, comme en C++ (valeurs positives : tronquer = arrondir en dessous).
        expr = expr.replace("/", "//").replace("&&", " and ")
        try:
            valeurs[nom] = int(eval(expr, {"__builtins__": {}}, {**valeurs, **fonctions}))   # expressions du fichier
        except Exception:   # noqa: BLE001 — une constante d'un .cpp qui ne se calcule pas ici
            continue
    return valeurs


def constantes_cpp(texte: str, carte: str | None = None) -> dict[str, int]:
    """Constantes entières d'un .cpp de l'écran (`kVoletFenetreH`…), calculées sur la
    géométrie de la carte (tab5_geometrie.h, comme `geometrie_cpp`) : celles qui ne s'y
    calculent pas sont absentes. Mise en page des popups ramenée au corps (lot 4)."""
    return {k: v for k, v in _constexpr_evaluer(texte, dict(geometrie_cpp(carte))).items()}


def vue_tab5(chemins) -> list[Path]:
    """`chemins` sans les packages des autres cartes (`carte-<x>.yaml`, `geometrie-<x>.yaml`
    et `tab5-imu-absente.yaml`, ADR-0061) ni les explorations inactives par défaut
    (`tab5-camera-interne.yaml`, `tab5_camera_interne: non`) : le firmware tel que le Tab5
    le compile, pour les gardes qui comptent une marque ou une broche par firmware."""
    autres = (
        {f"{p}-{c}.yaml" for c in CARTES[1:] for p in ("carte", "geometrie")}
        | {"tab5-imu-absente.yaml", "tab5-camera-interne.yaml"}
    )
    return [c for c in chemins if Path(c).name not in autres]


def taille_police(valeur, carte: str = "tab5") -> int:
    """`size:` d'une police (Tab5/paquets/tab5-styles.yaml, tab5-themes.yaml) : un nombre, ou
    l'expression de la carte `${ (130 * (carte_police_echelle | float)) | round | int }`
    (ADR-0061), calculée pour `carte`."""
    return int(resoudre(valeur, geometrie(carte)))


_SERVICE = re.compile(r"^([ \t]*)- service: (\S+)[ \t]*$", re.M)


def bloc_service(nom: str, texte: str | None = None) -> str:
    """Texte d'un service de l'API du firmware, ligne `- service: nom` comprise, jusqu'au
    service suivant ou à la première clé de premier niveau qui suit (`provisioning:`…).
    AssertionError si le service n'existe pas."""
    texte = lire(API) if texte is None else texte
    debut = next((m for m in _SERVICE.finditer(texte) if m.group(2) == nom), None)
    assert debut, f"service {nom} introuvable dans {API.name}"
    suite = texte[debut.end():]
    fins = [m.start() for m in _SERVICE.finditer(suite) if m.group(1) == debut.group(1)]
    fins += [m.start() for m in re.finditer(r"^[^\s#]", suite, re.M)]
    return texte[debut.start():debut.end() + min(fins, default=len(suite))]


class CacheJinja(jinja2.BytecodeCache):
    """Code compilé des modèles, en mémoire, partagé par les environnements d'une même
    configuration. Clé : nom du modèle ET somme du source (un source modifié se recompile)."""

    def __init__(self):
        self._codes = {}

    def load_bytecode(self, bucket):
        code = self._codes.get((bucket.key, bucket.checksum))
        if code is not None:
            bucket.code = code

    def dump_bytecode(self, bucket):
        self._codes[(bucket.key, bucket.checksum)] = bucket.code

    def depuis_texte(self, env, texte: str):
        """Comme `env.from_string(texte)`, sans recompiler un texte déjà vu."""
        code = self._codes.get(("texte", texte))
        if code is None:
            code = self._codes[("texte", texte)] = env.compile(texte)
        return env.template_class.from_code(env, code, env.make_globals(None))


def envoi_tablettes(etape):
    """L'envoi d'une étape mise en boucle sur les tablettes (ADR-0063, plusieurs écrans) :
    `repeat: for_each` dont la séquence pose `tablette` puis appelle `esphome.{{ tablette }}_…` ;
    renvoie cette action. Toute autre étape est rendue telle quelle."""
    boucle = etape.get("repeat") if isinstance(etape, dict) else None
    if isinstance(boucle, dict) and "for_each" in boucle:
        for e in boucle.get("sequence") or []:
            if isinstance(e, dict) and str(e.get("action", "")).startswith("esphome."):
                return e
    return etape
