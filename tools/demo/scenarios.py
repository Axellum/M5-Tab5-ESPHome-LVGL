# -*- coding: utf-8 -*-
"""tools/demo/scenarios.py — Données synthétiques et constructeurs de payload pour le mode démo Tab5.

Module pur (stdlib uniquement, aucune dépendance externe) pour rester
vérifiable sans matériel ni `aioesphomeapi` installé (cf. `demo_pusher.py --dry-run`).

Le contrat exact (nombre de champs, délimiteurs, valeurs acceptées) vient de la
lecture directe de Tab5/paquets/tab5-api-logic.yaml et Tab5/ecran/tab5_custom.cpp — voir
docs/demo_mode.md pour le détail et les sources. Ne pas modifier ces règles ici
sans revérifier contre le firmware réel.
"""
from __future__ import annotations

import calendar
import datetime as _dt
import math
import re
from dataclasses import dataclass, field

# ---------------------------------------------------------------------------
# Emplacements de la maison (lot 6a, ADR-0019) : la tablette ne connaît plus
# d'entité ; HA (le blueprint « Tab5 — emplacements ») lui pousse chaque
# emplacement par tab5_maj_emplacements, « clé|état|valeur;… ». La démo fait de
# même. Clés = table de tab5_maj_emplacements (Tab5/paquets/tab5-api-logic.yaml),
# vérifiées par tests/test_demo.py. Valeurs statiques pour la session : la
# variation vient des scènes météo qui tournent.
# ---------------------------------------------------------------------------

EMPLACEMENTS: dict[str, tuple[str, str]] = {
    # clé : (état tel que HA l'envoie, valeur affichée — luminosité 0-255, %, °C…)
    "lumiere_1": ("off", "nan"),
    "lumiere_2": ("on", "180"),
    "lumiere_3": ("off", "nan"),
    "pc": ("on", "nan"),
    "tv": ("off", "nan"),
    "telephone": ("68", "68"),
    "salon": ("21.4", "21.4"),
    "salon_hum": ("48", "48"),
    "serre": ("22.1", "22.1"),
    # Un pot volontairement asséché pour illustrer le tri dynamique des emplacements
    # plantes (sort_and_update_moisture_slots).
    "pot_1": ("61", "61"),
    "pot_2": ("12", "12"),
    "pot_3": ("74", "74"),
    "pot_4": ("45", "45"),
    "pot_5": ("38", "38"),
}
for _n, (_ec, _lux, _temp, _bat) in enumerate(
        [(350, 2400, 21.8, 90), (120, 800, 22.5, 35), (410, 5200, 23.1, 76),
         (280, 1500, 21.2, 18), (300, 3100, 22.0, 64)], start=1):
    EMPLACEMENTS[f"pot_{_n}_ec"] = (str(_ec), str(_ec))
    EMPLACEMENTS[f"pot_{_n}_lux"] = (str(_lux), str(_lux))
    EMPLACEMENTS[f"pot_{_n}_temp"] = (str(_temp), str(_temp))
    EMPLACEMENTS[f"pot_{_n}_bat"] = (str(_bat), str(_bat))


def zone_de(cle: str) -> str:
    """Zone d'une clé d'emplacement : pot_3_ec -> pot_3, salon_hum -> salon."""
    if cle.startswith("pot_"):
        return cle[:5]
    return "salon" if cle == "salon_hum" else cle


def build_emplacements_payload(absentes: frozenset = frozenset(), pieces: dict | None = None,
                               clim: dict | None = None, rangee: "Rangee | None" = None,
                               reglables: tuple = (), nabu: "Rangee | None" = None) -> str:
    """tab5_maj_emplacements : tous les emplacements, sauf ceux d'une zone retirée
    (`--maison-minimale` : comme le blueprint, rien n'est poussé pour une case vide).
    Avec `pieces` (firmware qui a tab5_maj_tuiles), les états des tuiles suivent (clés
    tRT, build_etats_tuiles) ; `clim` = celle de la scène, pour la tuile de la clim ;
    `rangee` : les états de la rangée sous l'horloge après eux (clés hLI, ADR-0031) ;
    `nabu` : ceux du panneau Ok Nabu (clés nLI, ADR-0041) ; `reglables` : puis ceux des
    appareils de la tuile − / + (clés rN, ADR-0033)."""
    payload = "".join(f"{cle}|{etat}|{valeur};" for cle, (etat, valeur) in EMPLACEMENTS.items()
                      if zone_de(cle) not in absentes)
    if pieces is not None:
        payload += (build_etats_tuiles(pieces, clim, rangee, nabu) + build_etats_reglables(reglables)
                    + build_climat_pieces(pieces))
    assert len(payload.encode("utf-8")) < 32 * 1024, "au-delà d'un message API ESPHome (32 Kio)"
    return payload


# ---------------------------------------------------------------------------
# Zones optionnelles (lot 5, Tab5/paquets/tab5-zones.yaml, ADR-0018) : la tablette envoie
# esphome.tab5_zones, HA répond tab5_maj_zones avec les clés des zones absentes.
# Clés = kCles de Tab5/ecran/tab5_zones.cpp (tests/test_demo.py vérifie la concordance).
# ---------------------------------------------------------------------------

# Zones suivies par la tablette, dans l'ordre de l'enum Zone.
ZONES_SUIVIES = ("lumiere_1", "lumiere_2", "lumiere_3", "pc", "tv", "telephone", "salon",
                 "serre", "pot_1", "pot_2", "pot_3", "pot_4", "pot_5")
# Zones que seul HA connaît : il les ajoute lui-même à sa réponse (« discussion » :
# aucun pipeline de discussion, boutons Domo / Discu masqués ; la maison minimale la garde).
ZONES_HA = ("clim", "volet", "planning", "discussion", "meteo")

# `--maison-minimale` : la même maison que l'essai du 27/09/2026 sur la tablette de
# l'auteur (clim, TV, téléphone, LEDs, serre, pots 3 à 5 retirés), plus le volet et
# le planning. Reste : PC, deux lampes, salon, deux pots.
MAISON_MINIMALE: frozenset = frozenset({
    "lumiere_3", "tv", "telephone", "serre", "pot_3", "pot_4", "pot_5",
    "clim", "volet", "planning",
})

def build_zones_absentes(absentes: frozenset) -> str:
    """Réponse tab5_maj_zones : clés triées dans l'ordre de la tablette."""
    ordre = list(ZONES_SUIVIES) + list(ZONES_HA)
    inconnues = set(absentes) - set(ordre)
    assert not inconnues, f"clés de zone inconnues de la tablette : {sorted(inconnues)}"
    return ",".join(c for c in ordre if c in absentes)


# ---------------------------------------------------------------------------
# Pièces et tuiles (ADR-0023, firmware 3.2) : chaque page des cinq tuiles du bas est
# une pièce de cinq appareils au plus, décrits par HA. Le blueprint pousse d'abord les
# DÉFINITIONS (action tab5_maj_tuiles, instantané complet : ce qui n'est pas listé est
# vide), puis les ÉTATS dans tab5_maj_emplacements, sous des clés tRT à quatre champs.
# La démo fait de même, mais seulement si la tablette a l'action (demo_pusher.py) :
# comme le blueprint, qui n'appelle jamais une action absente (erreur que
# continue_on_error ne rattrape pas). Grammaire relue dans l'ADR par
# tests/test_demo_pieces.py.
# ---------------------------------------------------------------------------

TYPES_TUILE = ("lum", "int", "vol", "med", "act", "cap", "bin", "cli")
OPTIONS_TUILE = "dcokrtme"
# Lettres réservées à un type : variateur et couleur (lampe), TV du blueprint (média),
# clim du blueprint (clim), capteur de la section « Énergie » (capteur, ADR-0028). o, k
# et r valent pour tous.
OPTIONS_DU_TYPE = {"d": "lum", "c": "lum", "t": "med", "m": "cli", "e": "cap"}
# Le firmware garde 24 octets d'un nom (coupé entre deux caractères) ; une unité en
# fait 7 au plus (« °C », « kWh »…).
NOM_OCTETS_GARDES = 24
UNITE_OCTETS_MAX = 7
# Pièce R ↔ page de la rangée du bas, dans l'ordre où un geste les atteint depuis
# l'accueil (page 2) : 3 et 4 vers la gauche, 1 et 0 vers la droite. Les pièces 5 à 9
# (ADR-0066, « pn|N ») ont la page 5 à 9, après les jours 10-14 : page_de_la_piece().
PAGE_DE_LA_PIECE = {0: 2, 1: 3, 2: 4, 3: 1, 4: 0}
PIECES_MAX = 10  # kPiecesMax (Tab5/socle/tab5_geometrie.h)
# Éléments d'une pièce (ADR-0066) : T = 0 … 19, le caractère de la clé « tRT » (et « crRT »,
# « ceRT ») « 0 » … « 9 » puis « a » … « j » (modele_ha::tuile_car, tab5_modele_ha.h).
CARS_TUILE = "0123456789abcdefghij"
TUILES_MAX = len(CARS_TUILE)


def cle_tuile(r: int, t: int) -> str:
    """Clé « tRT » de l'élément T de la pièce R (ADR-0023, ADR-0066)."""
    assert 0 <= r < PIECES_MAX, f"pièce {r} : R va de 0 à {PIECES_MAX - 1}"
    assert 0 <= t < TUILES_MAX, f"pièce {r} : T va de 0 à {TUILES_MAX - 1}"
    return f"t{r}{CARS_TUILE[t]}"


def page_de_la_piece(r: int) -> int:
    """Page de la météo de la pièce R (page_de_piece, Tab5/socle/tab5_core.cpp)."""
    assert 0 <= r < PIECES_MAX, r
    return PAGE_DE_LA_PIECE.get(r, r)


_CODE_ICONE = re.compile(r"[a-z0-9_]{0,15}")
_CLASSE_APPAREIL = re.compile(r"[a-z_]+")
_COULEUR = re.compile(r"[0-9A-F]{6}")
_HORS_LIGNE = ("unavailable", "unknown")
_ETATS_VOLET = ("open", "closed", "opening", "closing")


@dataclass(frozen=True)
class Tuile:
    """Un appareil d'une pièce : sa définition (tab5_maj_tuiles) et son état (clé tRT)."""
    type: str              # TYPES_TUILE
    nom: str               # texte affiché : le firmware en garde NOM_OCTETS_GARDES octets
    icone: str = ""        # code de la palette (Tab5/socle/tab5_tuiles_icones.h), '' = défaut du type
    options: str = ""      # lettres parmi OPTIONS_TUILE
    complement: str = ""   # cap : unité ; bin : classe d'appareil ; sinon ''
    etat: str = "off"      # état HA tel quel
    valeur: str = "nan"    # lum : luminosité 0-255 ; vol : position 0-100 ; cap : le nombre ;
                           # cli : température de la pièce ; sinon nan
    couleur: str = ""      # lum allumée qui donne sa rgb_color : « RRGGBB »


@dataclass(frozen=True)
class ClimatPiece:
    """Température, humidité et clim d'une pièce (ADR-0040, champs « Température de la
    pièce », « Humidité de la pièce » et « Climatisation de la pièce » du blueprint). En
    mode HA sur la pièce, la tablette les montre à la place du salon et de la serre, et
    la tuile − / + règle la clim. Poussés dans tab5_maj_emplacements comme le blueprint :
    « crpR|réglages; », « pR|température|humidité|clim; », « cepR|état; »."""
    temperature: str        # la mesure (« nan » : inconnue)
    humidite: str = ""      # '' : non déclarée (rien à droite)
    reglages: str = ""      # clim : « min|max|pas|unité|capacités|nom » (ceux de crRT) ; '' : aucune
    etat: str = ""          # clim : « consigne|pièce|mode|préréglage|ventilation|oscillation » (ceRT)


@dataclass(frozen=True)
class Piece:
    nom: str      # '' : pas d'entrée « p », la tablette écrit « Pièce n » dans sa langue
    tuiles: dict  # élément T (son rang dans la liste, 0 … 19, ADR-0066) -> Tuile ; jusqu'à cinq
                  # d'index < 5, T = position (0 = gauche … 4 = droite) en mode météo
    climat: ClimatPiece | None = None  # ADR-0040 ; None : l'écran d'avant en mode HA


# La maison de la démo : cinq pièces, tous les types et toutes les options, un nom que
# la tablette coupe, des accents, un appareil hors ligne, une pièce de deux tuiles
# (recentrées en mode HA) et une de trois tuiles espacées. États cohérents avec les
# emplacements 3.x ci-dessus : TV éteinte (« tv »), PC allumé (« pc »).
PIECES: dict = {
    # Accueil (jours 0-4). Les deux lampes en T2 et T3 : l'appui long des captures
    # « lumieres-chambre » et « lumieres-salon » (tools/rendu/ecrans.py) y ouvre le
    # popup des lumières de la pièce.
    0: Piece("Salon", {
        0: Tuile("med", "Télévision", "tv", "t"),
        1: Tuile("vol", "Volet du salon", "volet", etat="opening", valeur="45"),
        2: Tuile("lum", "Lampe d'ambiance", "canape", "dc", etat="on", valeur="180", couleur="FF8C1A"),
        3: Tuile("lum", "Plafonnier", "plafonnier", "d"),
        # Une scène a pour état l'heure de sa dernière activation.
        4: Tuile("act", "Soirée cinéma", "scene", etat="2026-06-15T20:45:00+00:00"),
    }),
    # Jours 5-9. Une température déclarée, sans humidité ni clim (ADR-0040).
    1: Piece("Entrée", climat=ClimatPiece("19.6"), tuiles={
        0: Tuile("bin", "Porte d'entrée", "porte", complement="door"),
        1: Tuile("bin", "Mouvement du couloir", "mouvement", complement="motion", etat="on"),
        # Lecture seule : c'est le détecteur qui l'allume.
        2: Tuile("lum", "Applique", "applique", "r", etat="on"),
        # Script à confirmer : un second appui dans les 3 s l'envoie.
        3: Tuile("act", "Je pars", options="k"),
        4: Tuile("int", "Prise du portail", "prise", etat="unavailable"),
    }),
    # Jours 10-14. Nom de 26 octets (la tablette en garde 24) ; trois tuiles espacées,
    # côte à côte et centrées en mode HA.
    2: Piece("Chambre d'amis à l'étage", {
        0: Tuile("lum", "Chevet", "lit", "d", etat="on", valeur="90"),
        # La clim du blueprint : état et température suivent tab5_maj_clim (etat_tuile).
        2: Tuile("cli", "Climatisation", "clim", "m", etat="cool", valeur="23.5"),
        4: Tuile("bin", "Présence", "presence", complement="presence"),
    }),
    # Heures 0-4. Deux tuiles à gauche : recentrées en mode HA. Température, humidité et
    # clim de la pièce (ADR-0040) : un climatiseur qui n'est sur aucune tuile, réglé par
    # la tuile − / + en mode HA.
    3: Piece("Bureau", climat=ClimatPiece(
        "22.8", "45", "16.0|30.0|0.5|°C|chdfq|Climatiseur du bureau", "22.0|22.8|cool|none|auto|stop"), tuiles={
        # Jamais éteint depuis l'écran (réveil par le réseau).
        0: Tuile("int", "Ordinateur", "ordinateur", "o", etat="on"),
        # Le capteur solaire de la section « Énergie » (option e, ADR-0028) : son appui
        # ouvre le popup Énergie. Même valeur que l'instantané (ENERGIE_INSTANTANE).
        1: Tuile("cap", "Solaire", "solaire", "e", complement="W", etat="1450", valeur="1450"),
    }),
    # Heures 5-9.
    4: Piece("Jardin", {
        0: Tuile("vol", "Store de la terrasse", "store", etat="open", valeur="60"),
        1: Tuile("cap", "Humidité du sol", "plante", complement="%", etat="34", valeur="34"),
        2: Tuile("med", "Enceinte", "enceinte", etat="playing"),
        # 36 octets, coupé ; indigo, trop sombre pour le fond : la tablette l'éclaircit.
        3: Tuile("lum", "Guirlande lumineuse de la terrasse", "guirlande", "dc", etat="on", valeur="255",
                 couleur="4B0082"),
        # 24 octets tout juste : gardé en entier.
        4: Tuile("cap", "Température extérieure", "thermometre", complement="°C", etat="17.8", valeur="17.8"),
    }),
}

# Huit pièces (ADR-0066, rendu hors tablette) : la maison de la démo et trois pièces de
# plus, chacune avec une lumière (le popup Lumières a six pages) ; le Garage et l'Atelier
# ont un volet (Volets : quatre pages). Poussées avec « pn|8 » ; huit pièces occupées, le
# popup Maison a deux pages de quatre colonnes, et la famille Pièces de la roue de
# navigation deux pages (Maison, six pièces, « Suite » ; « Retour », deux pièces).
PIECES_HUIT: dict = {
    **PIECES,
    5: Piece("Garage", {
        0: Tuile("vol", "Porte du garage", "garage", etat="closed", valeur="0"),
        1: Tuile("lum", "Néon", "plafonnier", etat="off"),
        2: Tuile("bin", "Porte latérale", "porte", complement="door"),
    }),
    6: Piece("Buanderie", {
        0: Tuile("int", "Lave-linge", "lave_linge", etat="on"),
        1: Tuile("cap", "Humidité", "humidite", complement="%", etat="62", valeur="62"),
        2: Tuile("lum", "Plafonnier", "plafonnier", "d", etat="on", valeur="200"),
        3: Tuile("int", "Chauffe-eau", "chauffe_eau", etat="off"),
    }),
    7: Piece("Atelier", {
        0: Tuile("lum", "Établi", "lampe_bureau", "d", etat="on", valeur="255"),
        1: Tuile("vol", "Volet de l'atelier", "volet", etat="open", valeur="100"),
        2: Tuile("int", "Compresseur", "prise", etat="off"),
        3: Tuile("cap", "Température", "thermometre", complement="°C", etat="16.4", valeur="16.4"),
        4: Tuile("int", "Aspirateur", "aspirateur", etat="unavailable"),
    }),
}
PIECES_HUIT_NOMBRE = 8

# `--maison-minimale` : ses appareils (le PC et deux lampes) dans une seule pièce, sans
# nom (« Pièce 1 » à l'écran), aux places qu'ils ont en 3.x. Glisser en mode HA ne
# change rien : il n'y a pas d'autre pièce.
PIECES_MINIMALES: dict = {
    0: Piece("", {
        0: Tuile("int", "PC", "ordinateur", etat="on"),
        2: Tuile("lum", "Chambre", "lit", "d"),
        3: Tuile("lum", "Salon", "canape", "d", etat="on", valeur="180"),
    }),
}


def pieces_de(absentes: frozenset) -> dict:
    """Les pièces poussées : la maison minimale (des zones retirées) a les siennes."""
    return PIECES_MINIMALES if absentes else PIECES


def echapper(texte: str) -> str:
    """Champ texte d'un payload : « | » devient « / » et « ; » devient « , », comme le
    blueprint (tab5_emplacements.yaml) et le contrat (ADR-0023)."""
    return texte.replace("|", "/").replace(";", ",")


def _nombre(texte: str) -> float | None:
    try:
        v = float(texte)
    except ValueError:
        return None
    return None if v != v else v  # « nan » n'est pas un nombre


def verifier_definition(cle: str, tuile: Tuile) -> None:
    """Assertions du contrat (ADR-0023) sur la définition d'une tuile."""
    assert tuile.type in TYPES_TUILE, f"{cle} : type inconnu {tuile.type!r}"
    assert _CODE_ICONE.fullmatch(tuile.icone), f"{cle} : code d'icône hors palette {tuile.icone!r}"
    assert set(tuile.options) <= set(OPTIONS_TUILE), f"{cle} : option inconnue dans {tuile.options!r}"
    assert len(set(tuile.options)) == len(tuile.options), f"{cle} : option répétée"
    for lettre, type_ in OPTIONS_DU_TYPE.items():
        assert lettre not in tuile.options or tuile.type == type_, f"{cle} : option {lettre} hors {type_}"
    if tuile.type == "cap":
        assert 0 < len(tuile.complement.encode("utf-8")) <= UNITE_OCTETS_MAX, f"{cle} : unité"
    elif tuile.type == "bin":
        assert _CLASSE_APPAREIL.fullmatch(tuile.complement), f"{cle} : classe d'appareil"
    else:
        assert tuile.complement == "", f"{cle} : complément réservé à cap et bin"
    assert tuile.nom.strip(), f"{cle} : nom vide"


def etat_tuile(tuile: Tuile, clim: dict | None = None) -> tuple:
    """(état, valeur, couleur) poussés pour une tuile. La clim du blueprint (option m)
    est celle de tab5_maj_clim : la tuile et la carte clim disent la même chose."""
    if tuile.type == "cli" and "m" in tuile.options and clim:
        return clim["mode"], clim["current"], ""
    return tuile.etat, tuile.valeur, tuile.couleur


def verifier_etat(cle: str, tuile: Tuile, etat: str, valeur: str, couleur: str) -> None:
    """Assertions du contrat (ADR-0023) sur l'état d'une tuile, selon son type."""
    assert etat, f"{cle} : état vide"
    v = _nombre(valeur)
    assert v is not None or valeur == "nan", f"{cle} : valeur {valeur!r} ni nombre ni nan"
    assert couleur == "" or (tuile.type == "lum" and etat == "on" and "c" in tuile.options
                             and _COULEUR.fullmatch(couleur)), f"{cle} : couleur {couleur!r}"
    if etat in _HORS_LIGNE:
        assert valeur == "nan" and couleur == "", f"{cle} : hors ligne sans valeur"
    elif tuile.type == "lum":
        if etat == "on" and "d" in tuile.options:
            assert v is not None and 0 <= v <= 255 and v == int(v), f"{cle} : luminosité 0-255"
        else:
            assert valeur == "nan", f"{cle} : luminosité sans variateur allumé"
    elif tuile.type == "vol":
        assert etat in _ETATS_VOLET, f"{cle} : état de volet {etat!r}"
        assert valeur == "nan" or 0 <= v <= 100, f"{cle} : position 0-100"
    elif tuile.type == "cap":
        assert v is not None, f"{cle} : un capteur a une valeur"
    elif tuile.type != "cli":
        assert valeur == "nan", f"{cle} : pas de valeur pour {tuile.type}"


def _tuiles_de(pieces: dict):
    """(clé « tRT », tuile) vérifiée, pièce par pièce dans l'ordre de R, tuiles dans
    l'ordre de T."""
    for r, piece in sorted(pieces.items()):
        assert 0 <= r < PIECES_MAX, f"pièce {r} : R va de 0 à 9"
        assert piece.tuiles, f"pièce {r} sans appareil : ne pas la déclarer"
        for t, tuile in sorted(piece.tuiles.items()):
            cle = cle_tuile(r, t)
            verifier_definition(cle, tuile)
            yield cle, tuile


def build_tuiles_payload(pieces: dict, rangee: "Rangee | None" = None, reglables: tuple = (),
                         nabu: "Rangee | None" = None, nombre: int | None = None) -> str:
    """tab5_maj_tuiles : « pR|nom;tRT|type|icône|options|complément|nom;… » (ADR-0023).
    Instantané complet : une tuile ou une pièce absente est vide. Une pièce sans nom n'a
    pas d'entrée « p » (la tablette écrit « Pièce n »). `rangee` : la rangée sous
    l'horloge à la suite (build_rangee_payload, ADR-0031) ; `nabu` : le panneau Ok Nabu,
    au même format (clés n…, ADR-0041) ; `reglables` : les appareils de la tuile − / +
    (build_reglables_payload, ADR-0033). `nombre` : le nombre de pièces (« pn|N » en tête,
    ADR-0066 ; None : pas d'entrée, la tablette en compte cinq comme un blueprint d'avant)."""
    entrees = []
    if nombre is not None:
        assert 1 <= nombre <= PIECES_MAX and all(r < nombre for r in pieces), "pn : les pièces R < N"
        entrees.append(f"pn|{nombre}")
    for r, piece in sorted(pieces.items()):
        if piece.nom:
            entrees.append(f"p{r}|{echapper(piece.nom)}")
        for cle, tuile in _tuiles_de({r: piece}):
            entrees.append("|".join((cle, tuile.type, tuile.icone, tuile.options,
                                     echapper(tuile.complement), echapper(tuile.nom))))
    payload = "".join(f"{e};" for e in entrees) + (build_rangee_payload(rangee) if rangee is not None else "")
    payload += build_rangee_payload(nabu) if nabu is not None else ""
    payload += build_reglables_payload(reglables)
    assert len(payload.encode("utf-8")) < 32 * 1024, "au-delà d'un message API ESPHome (32 Kio)"
    return payload


def build_climat_pieces(pieces: dict) -> str:
    """Climat des cinq pièces (ADR-0040), comme la dernière poussée du blueprint après
    une connexion : pièce par pièce, « crpR|réglages; » (s'il y a une clim), « pR|
    température|humidité|clim; » (champs vides : rien de déclaré, la tablette oublie la
    pièce), « cepR|état; ». Une pièce absente ou sans climat : « pR|||0; »."""
    parts = []
    for r in range(len(PAGE_DE_LA_PIECE)):
        piece = pieces.get(r)
        c = piece.climat if piece is not None else None
        if c is None:
            parts.append(f"p{r}|||0;")
            continue
        assert _nombre(c.temperature) is not None or c.temperature == "nan", f"p{r} : température"
        assert c.humidite == "" or _nombre(c.humidite) is not None, f"p{r} : humidité"
        assert bool(c.reglages) == bool(c.etat), f"p{r} : une clim a ses réglages et son état"
        if c.reglages:
            assert len(c.reglages.split("|")) == 6 and len(c.etat.split("|")) == 6, f"p{r} : champs de la clim"
            parts.append(f"crp{r}|{c.reglages};")
        parts.append(f"p{r}|{c.temperature}|{c.humidite}|{'1' if c.reglages else '0'};")
        if c.etat:
            parts.append(f"cep{r}|{c.etat};")
    return "".join(parts)


def build_etats_tuiles(pieces: dict, clim: dict | None = None, rangee: "Rangee | None" = None,
                       nabu: "Rangee | None" = None) -> str:
    """Clés tRT de tab5_maj_emplacements : « tRT|état|valeur|couleur;… », toutes les
    tuiles, comme le blueprint juste après les définitions. `clim` : voir etat_tuile.
    `rangee` : puis les éléments de la rangée sous l'horloge (clés hLI, mêmes champs) ;
    `nabu` : puis ceux du panneau Ok Nabu (clés nLI)."""
    parts = []
    for cle, tuile in _tuiles_de(pieces):
        etat, valeur, couleur = etat_tuile(tuile, clim)
        verifier_etat(cle, tuile, etat, valeur, couleur)
        parts.append(f"{cle}|{echapper(etat)}|{valeur}|{couleur};")
    for zone in (rangee, nabu):
        for cle, element in _elements_de(zone) if zone is not None else ():
            t = element.tuile
            verifier_etat(cle, t, t.etat, t.valeur, t.couleur)
            parts.append(f"{cle}|{echapper(t.etat)}|{t.valeur}|{t.couleur};")
    return "".join(parts)


# ---------------------------------------------------------------------------
# Rangée sous l'horloge (ADR-0031) : jusqu'à trois lignes de quatre éléments, plus la
# ligne des plantes, qui tournent avec la carte centrale. Le blueprint pousse, après les
# pièces dans tab5_maj_tuiles, « hp|place des plantes;hd|secondes d'une ligne; » puis
# « hLI|type|icône|options|complément|nom|classe; » (élément I de la ligne L : les six
# champs d'une tuile, plus la classe d'appareil, qui colore la valeur) ; les états
# « hLI|état|valeur|couleur; » suivent ceux des tuiles. Pas d'action (les scènes,
# scripts et boutons n'ont rien à montrer) : la rangée ne commande rien.
# Le panneau « Ok Nabu » (lot 3, ADR-0041) a le même format, clés n… : « np|place de la
# ligne d'écoute;nd|secondes;nLI|…; » (Rangee(lettre="n")).
# ---------------------------------------------------------------------------

PLACES_PLANTES = ("0", "1", "2", "-")
LETTRES_ZONE = ("h", "n")   # h : rangée sous l'horloge ; n : panneau Ok Nabu
ELEMENTS_PAR_LIGNE = 4
LIGNES_MAX = 3


@dataclass(frozen=True)
class Element:
    """Un élément de la rangée : une tuile (définition et état) et sa classe d'appareil."""
    tuile: Tuile
    classe: str = ""   # device_class : temperature, humidity, battery, power… ('' : aucune)


@dataclass(frozen=True)
class Rangee:
    lignes: tuple          # LIGNES_MAX lignes au plus, de ELEMENTS_PAR_LIGNE éléments au plus
    plantes: str = "0"     # place de la ligne spéciale : les plantes sous l'horloge, l'écoute
                           # dans le panneau Ok Nabu (PLACES_PLANTES ; « - » : masquée)
    duree: int = 32        # secondes d'une ligne (arrondies aux tours de 8 s de la carte centrale)
    lettre: str = "h"      # LETTRES_ZONE : la zone, première lettre de ses clés


# La rangée de la démo : les plantes d'abord (les pots de EMPLACEMENTS), puis une ligne
# « climat » (quatre valeurs sur les échelles de température et d'humidité de l'écran)
# et une ligne « énergie et maison » (production en or, batterie sur son échelle, mêmes
# valeurs que l'instantané du popup Énergie, ENERGIE_INSTANTANE ; une
# présence et une prise en icônes). Trois lignes : le rendu les capture une à une
# (tools/rendu/ecrans.py, « accueil-rangee-ligne-2 » et « -3 »).
RANGEE = Rangee((
    (Element(Tuile("cap", "Salon", "thermometre", complement="°C", etat="21.4", valeur="21.4"), "temperature"),
     Element(Tuile("cap", "Chambre", "thermometre", complement="°C", etat="19.8", valeur="19.8"), "temperature"),
     Element(Tuile("cap", "Humidité du salon", "humidite", complement="%", etat="58", valeur="58"), "humidity"),
     Element(Tuile("cap", "Extérieur", "thermometre", complement="°C", etat="17.8", valeur="17.8"), "temperature")),
    (Element(Tuile("cap", "Solaire", "solaire", "e", complement="W", etat="1450", valeur="1450"), "power"),
     Element(Tuile("cap", "Batterie de la maison", "batterie", complement="%", etat="64", valeur="64"), "battery"),
     Element(Tuile("bin", "Présence", "presence", complement="presence", etat="on")),
     Element(Tuile("int", "Prise du bureau", "prise", etat="on"))),
))
# `--maison-minimale` : aucune ligne choisie, les réglages par défaut (plantes seules).
RANGEE_MINIMALE = Rangee(())

# Panneau Ok Nabu (ADR-0041) : celui du blueprint sans ligne choisie, l'écoute seule
# (« np|0;nd|32; ») ; la démo le garde, l'accueil reste celui des références du rendu.
NABU = Rangee((), lettre="n")
# Avec deux lignes de capteurs (l'écoute d'abord) : capturé par le rendu, lignes 1 à 3
# (tools/rendu/ecrans.py, « accueil-nabu-ligne-1 » à « -3 »). Ligne « air » (CO2, humidité,
# cave, fumée) et ligne « ouvertures » (porte, fenêtre, serrure, garage).
NABU_TROIS_LIGNES = Rangee((
    (Element(Tuile("cap", "CO2 du bureau", "co2", complement="ppm", etat="612", valeur="612"), "carbon_dioxide"),
     Element(Tuile("cap", "Humidité de la chambre", "humidite", complement="%", etat="47", valeur="47"), "humidity"),
     Element(Tuile("cap", "Cave", "thermometre", complement="°C", etat="14.2", valeur="14.2"), "temperature"),
     Element(Tuile("bin", "Fumée", "fumee", complement="smoke", etat="off"))),
    (Element(Tuile("bin", "Porte d'entrée", "porte", complement="door", etat="off")),
     Element(Tuile("bin", "Fenêtre de la chambre", "fenetre", complement="window", etat="on")),
     Element(Tuile("bin", "Serrure", "serrure", complement="lock", etat="locked")),
     Element(Tuile("bin", "Garage", "garage", complement="garage_door", etat="off"))),
), lettre="n")
# Une ligne de capteurs seule, l'écoute masquée : le panneau sans pastilles.
NABU_UNE_LIGNE = Rangee(NABU_TROIS_LIGNES.lignes[:1], plantes="-", lettre="n")


def rangee_de(absentes: frozenset) -> Rangee:
    """La rangée poussée : la maison minimale (des zones retirées) n'en a pas."""
    return RANGEE_MINIMALE if absentes else RANGEE


def nabu_de(absentes: frozenset) -> Rangee:
    """Le panneau Ok Nabu poussé : celui d'un blueprint sans ligne, dans les deux maisons."""
    return NABU


def _elements_de(rangee: Rangee):
    """(clé « hLI » ou « nLI », élément) vérifié, ligne par ligne, comme une tuile plus sa
    classe."""
    assert rangee.lettre in LETTRES_ZONE, f"zone {rangee.lettre!r}"
    assert rangee.plantes in PLACES_PLANTES, f"place de la ligne spéciale {rangee.plantes!r}"
    assert 1 <= rangee.duree <= 999, f"durée d'une ligne {rangee.duree}"
    assert len(rangee.lignes) <= LIGNES_MAX, "trois lignes au plus"
    for l, ligne in enumerate(rangee.lignes):
        assert 0 < len(ligne) <= ELEMENTS_PAR_LIGNE, f"ligne {l} : un à quatre éléments"
        for i, element in enumerate(ligne):
            cle = f"{rangee.lettre}{l}{i}"
            verifier_definition(cle, element.tuile)
            assert element.tuile.type != "act", f"{cle} : une action n'a rien à montrer"
            assert _CODE_ICONE.fullmatch(element.classe), f"{cle} : classe d'appareil {element.classe!r}"
            yield cle, element


def build_rangee_payload(rangee: Rangee) -> str:
    """Définitions de la rangée dans tab5_maj_tuiles : « hp|place;hd|secondes;
    hLI|type|icône|options|complément|nom|classe;… » (ADR-0031) ; « np|…;nd|…;nLI|…; »
    pour le panneau Ok Nabu (ADR-0041)."""
    z = rangee.lettre
    entrees = [f"{z}p|{rangee.plantes}", f"{z}d|{rangee.duree}"]
    for cle, element in _elements_de(rangee):
        t = element.tuile
        entrees.append("|".join((cle, t.type, t.icone, t.options, echapper(t.complement), echapper(t.nom),
                                 element.classe)))
    return "".join(f"{e};" for e in entrees)


# ---------------------------------------------------------------------------
# Tuile − / + (ADR-0033) : les − / + de la carte clim règlent l'appareil choisi sur la
# tablette dans une liste (la clim du blueprint, ces appareils, le volume de la
# tablette). Le blueprint pousse, après la rangée dans tab5_maj_tuiles,
# « rN|type|icône|options|lien|min|max|pas|unité|nom; » (N de 0 à 7 ; option t = la TV
# du blueprint ; lien = la tuile tRT qui porte la même entité) ; les états
# « rN|état|valeur; » suivent ceux de la rangée.
# ---------------------------------------------------------------------------

TYPES_REGLABLE = ("son", "lum", "cli", "eau", "hum", "ven", "vol", "nbr")
REGLABLES_MAX = 8


@dataclass(frozen=True)
class Reglable:
    """Un appareil de la tuile − / + : sa définition et son état."""
    type: str                                 # TYPES_REGLABLE
    nom: str
    icone: str = ""                           # code de la palette, '' = défaut du type
    options: str = ""                         # t : la TV du blueprint
    lien: str = ""                            # tRT de la tuile de la même entité, '' sinon
    bornes: tuple = ("0", "100", "5", "%")    # min, max, pas, unité
    etat: str = "on"                          # état HA tel quel
    valeur: str = "nan"                       # dans l'unité des bornes, nan sinon


# Les appareils de la démo : la TV du salon (éteinte, sans volume : « -- »), la lampe
# d'ambiance et l'enceinte du jardin (leurs tuiles t02 et t42 : la valeur ouvre leur
# popup), un radiateur sans tuile. Le rendu capture la liste et l'enceinte choisie
# (tools/rendu/ecrans.py, « accueil-tuile-liste » et « accueil-tuile-enceinte »).
REGLABLES = (
    Reglable("son", "Télévision", "tv", "t", "t00", etat="off"),
    Reglable("lum", "Lampe d'ambiance", "canape", lien="t02", bornes=("0", "100", "10", "%"), valeur="71"),
    Reglable("cli", "Radiateur de la chambre", "radiateur", bornes=("7", "30", "0.5", "°C"), etat="heat",
             valeur="19.5"),
    Reglable("son", "Enceinte", "enceinte", lien="t42", etat="playing", valeur="35"),
)


def reglables_de(absentes: frozenset) -> tuple:
    """Les appareils poussés : la maison minimale (des zones retirées) n'en a pas."""
    return () if absentes else REGLABLES


def _reglables_de(reglables: tuple):
    """(clé « rN », appareil) vérifié, dans l'ordre de la liste."""
    assert len(reglables) <= REGLABLES_MAX, "huit au plus"
    for n, r in enumerate(reglables):
        cle = f"r{n}"
        assert r.type in TYPES_REGLABLE, f"{cle} : type inconnu {r.type!r}"
        assert _CODE_ICONE.fullmatch(r.icone), f"{cle} : code d'icône hors palette {r.icone!r}"
        assert r.options in ("", "t") and (r.options != "t" or r.type == "son"), f"{cle} : option {r.options!r}"
        assert r.lien == "" or (len(r.lien) == 3 and r.lien[0] == "t" and r.lien[1] in "01234"
                                and r.lien[2] in "01234"), f"{cle} : lien {r.lien!r}"
        mn, mx, pas, unite = r.bornes
        assert float(mn) < float(mx) and float(pas) > 0, f"{cle} : bornes {r.bornes}"
        assert len(unite.encode("utf-8")) <= 7, f"{cle} : unité de 7 octets au plus"
        assert r.etat and (_nombre(r.valeur) is not None or r.valeur == "nan"), f"{cle} : état"
        yield cle, r


def build_reglables_payload(reglables: tuple) -> str:
    """Définitions de la tuile − / + dans tab5_maj_tuiles (ADR-0033)."""
    return "".join("|".join((cle, r.type, r.icone, r.options, r.lien, *r.bornes[:3], echapper(r.bornes[3]),
                             echapper(r.nom))) + ";" for cle, r in _reglables_de(reglables))


def build_etats_reglables(reglables: tuple) -> str:
    """États de la tuile − / + dans tab5_maj_emplacements : « rN|état|valeur; »."""
    return "".join(f"{cle}|{echapper(r.etat)}|{r.valeur};" for cle, r in _reglables_de(reglables))


def nom_de_la_piece(r: int, piece: Piece) -> str:
    return piece.nom or f"Pièce {r + 1}"


def decrire_emplacement(cle: str, pieces: dict) -> str:
    """Pour le journal des commandes de l'écran : « t02 (Salon › Lampe d'ambiance, lum) »."""
    m = re.fullmatch(r"t([0-4])([0-4])", cle)
    if m:
        r, t = int(m.group(1)), int(m.group(2))
        piece = pieces.get(r)
        tuile = piece.tuiles.get(t) if piece else None
        if tuile is None:
            return f"{cle} (tuile vide : absente des définitions poussées)"
        return f"{cle} ({nom_de_la_piece(r, piece)} › {tuile.nom}, {tuile.type})"
    m = re.fullmatch(r"p([0-4])", cle)
    if m:
        r = int(m.group(1))
        piece = pieces.get(r)
        if piece is None:
            return f"{cle} (pièce vide : absente des définitions poussées)"
        return f"{cle} ({nom_de_la_piece(r, piece)}, toutes ses lumières)"
    return cle


# ---------------------------------------------------------------------------
# Énergie (ADR-0028, discussion #278) : une maison solaire inventée, avec batterie, au
# matin du 16 juin (l'heure figée des captures : 07:45). Ce que pousserait
# script.tab5_energie (HomeAssistant_Config/packages/tab5_energie.yaml) :
#   - tab5_maj_energie : « solaire|maison|reseau|batterie|batterie_puissance|
#     batterie_temperature|unite_temperature|jour » — W entiers, réseau + achat / − vente,
#     batterie + charge / − décharge, jour en kWh ; vide = non choisi, nan = sans valeur ;
#   - tab5_maj_energie_historique : vue, debut (AAAA-MM-JJ), valeurs en kWh « ; ».
# Cohérent : solaire 1450 = maison 620 + charge 400 + vente 430.
# ---------------------------------------------------------------------------

ENERGIE_CHAMPS = ("solaire", "maison", "reseau", "batterie", "batterie_puissance",
                  "batterie_temperature", "unite_temperature", "jour")
ENERGIE_VUES = {"heures": 24, "jours": 30, "mois": 12}
ENERGIE_INSTANTANE = {
    "solaire": "1450", "maison": "620", "reseau": "-430", "batterie": "64",
    "batterie_puissance": "400", "batterie_temperature": "21.5", "unite_temperature": "°C",
    "jour": "1.47",
}
# Production de chaque heure du jour (heures à venir vides), des 30 derniers jours et
# des 12 derniers mois, en kWh. Le dernier créneau est le jour, le mois ou l'heure en
# cours ; le jour en cours = ENERGIE_INSTANTANE["jour"].
ENERGIE_HISTORIQUE = {
    "heures": ["0"] * 6 + ["0.53", "0.94"] + [""] * 16,
    "jours": ["24.8", "27.1", "18.4", "9.6", "21.3", "29.4", "31.2", "30.6", "26.9", "14.2",
              "12.7", "22.5", "28.8", "32.1", "33.4", "31.9", "25.6", "19.3", "27.7", "30.2",
              "33.8", "34.1", "29.5", "16.8", "23.9", "30.7", "32.6", "28.4", "31.5", "1.47"],
    "mois": ["821", "742", "563", "381", "192", "118", "151", "263", "472", "641", "758", "412"],
}


def _nombre_ou_vide(champ: str, v: str) -> None:
    assert v == "" or v == "nan" or _nombre(v) is not None, f"{champ} : {v!r} n'est pas un nombre"


def build_energie_payload(instantane: dict | None = None) -> str:
    """tab5_maj_energie : les huit champs dans l'ordre du contrat, séparés par « | »."""
    e = ENERGIE_INSTANTANE if instantane is None else instantane
    assert set(e) <= set(ENERGIE_CHAMPS), f"champ inconnu : {set(e) - set(ENERGIE_CHAMPS)}"
    valeurs = [str(e.get(c, "")) for c in ENERGIE_CHAMPS]
    for champ, v in zip(ENERGIE_CHAMPS, valeurs):
        assert "|" not in v and ";" not in v, f"{champ} : séparateur dans {v!r}"
        if champ != "unite_temperature":
            _nombre_ou_vide(champ, v)
    for champ in ("solaire", "maison", "reseau", "batterie_puissance"):
        assert valeurs[ENERGIE_CHAMPS.index(champ)] in ("", "nan") or             float(valeurs[ENERGIE_CHAMPS.index(champ)]).is_integer(), f"{champ} : W entiers"
    return "|".join(valeurs)


# ---------------------------------------------------------------------------
# Voitures de la page Flux (ADR-0076) — tab5_maj_voiture(rang, payload), payload d'une voiture :
#   « nom|batterie|autonomie|unite_distance|etat|puissance|energie|limite|minutes|compteur »
# batterie et limite en % (0-100), autonomie dans l'unité donnée (km ou mi), etat 0 inconnu /
# 1 débranchée / 2 branchée / 3 en charge, puissance en W entiers, energie en kWh ajoutés,
# minutes avant la fin de la charge, compteur « 1 » = le compteur de la maison compte les
# voitures. Champ vide = inconnu ; payload vide = voiture absente (la tablette retire son cercle).
# La démo montre deux voitures : la première en charge à 7,2 kW, la seconde branchée. Leurs noms
# sont ceux d'une maison réelle, sans modèle (« Tesla 2023 », « Tesla 2025 ») : les modèles ne sont
# pas connus.
# ---------------------------------------------------------------------------

# Onze champs de plus à la FIN (page « État » du popup Voitures, ADR-0081 ; l'ancien payload de dix
# champs reste lisible) : pneu_av_g|pneu_av_d|pneu_ar_g|pneu_ar_d|unite_pression|temp_int|temp_ext|
# unite_temperature|verrouillee|sentinelle|logiciel_a_jour. Pressions dans l'unité donnée (bar, psi,
# kPa, hPa, mbar, cbar, Pa ; vide = bar), températures en °C ou °F (vide = °C), verrouillee /
# sentinelle / logiciel_a_jour « 1 » oui, « 0 » non. Tous facultatifs : champ vide = inconnu, la
# tablette écrit « -- » ; sans aucun d'eux, la page « État » n'existe pas.
VOITURE_CHAMPS = ("nom", "batterie", "autonomie", "unite_distance", "etat", "puissance", "energie",
                  "limite", "minutes", "compteur",
                  "pneu_av_g", "pneu_av_d", "pneu_ar_g", "pneu_ar_d", "unite_pression", "temp_int",
                  "temp_ext", "unite_temperature", "verrouillee", "sentinelle", "logiciel_a_jour")
VOITURE_CHAMPS_ETAT = VOITURE_CHAMPS[10:]
VOITURES = (
    {"nom": "Tesla 2023", "batterie": "78", "autonomie": "412", "unite_distance": "km", "etat": "3",
     "puissance": "7200", "energie": "12.4", "limite": "90", "minutes": "95", "compteur": "1"},
    {"nom": "Tesla 2025", "batterie": "52", "autonomie": "275", "unite_distance": "km", "etat": "2",
     "puissance": "0", "energie": "", "limite": "80", "minutes": "", "compteur": "1"},
)
# Ce que la page « État » montre de ces deux voitures (démo --voitures, captures de la page État) :
# la première, pneus corrects, fermée à clé, logiciel à jour ; la seconde, un pneu trop mou (2,1 bar,
# sous le seuil de 2,2 bar de la tablette), portes ouvertes, Sentinelle activée, une mise à jour qui
# attend. Les écrans d'avant (Flux, Aperçu) gardent VOITURES telle quelle : leurs captures ne changent pas.
VOITURES_ETAT = (
    {"pneu_av_g": "2.9", "pneu_av_d": "2.9", "pneu_ar_g": "2.8", "pneu_ar_d": "2.8", "unite_pression": "bar",
     "temp_int": "19", "temp_ext": "12", "unite_temperature": "°C",
     "verrouillee": "1", "sentinelle": "0", "logiciel_a_jour": "1"},
    {"pneu_av_g": "2.9", "pneu_av_d": "2.9", "pneu_ar_g": "2.1", "pneu_ar_d": "2.9", "unite_pression": "bar",
     "temp_int": "21", "temp_ext": "12", "unite_temperature": "°C",
     "verrouillee": "0", "sentinelle": "1", "logiciel_a_jour": "0"},
)
VOITURES_COMPLETES = tuple({**v, **e} for v, e in zip(VOITURES, VOITURES_ETAT))
# Instantané qui va avec (une maison solaire sans batterie, en pleine journée) : 6,4 kW de soleil,
# la maison mesurée à 8,1 kW avec la voiture en charge (7,2 kW) dedans, donc 0,9 kW pour la
# maison seule, et 1,7 kW achetés au réseau pour finir la charge.
ENERGIE_INSTANTANE_VOITURES = {
    "solaire": "6400", "maison": "8100", "reseau": "1700", "batterie": "", "batterie_puissance": "",
    "batterie_temperature": "", "unite_temperature": "", "jour": "21.4",
}
# La même journée avec la batterie de la démo, qui se vide de 500 W vers la voiture : 6400 de
# soleil + 1200 du réseau + 500 de la batterie = 8100 mesurés à la maison, dont 7200 pour la voiture.
ENERGIE_INSTANTANE_VOITURES_BATTERIE = {
    "solaire": "6400", "maison": "8100", "reseau": "1200", "batterie": "64", "batterie_puissance": "-500",
    "batterie_temperature": "21.5", "unite_temperature": "°C", "jour": "21.4",
}


def build_voiture_payload(voiture: dict | None) -> str:
    """tab5_maj_voiture : les vingt et un champs dans l'ordre du contrat, séparés par « | » (les onze
    derniers, ceux de la page « État », vides si on ne les donne pas) ; None = payload vide (voiture
    absente)."""
    if voiture is None:
        return ""
    assert set(voiture) <= set(VOITURE_CHAMPS), f"champ inconnu : {set(voiture) - set(VOITURE_CHAMPS)}"
    valeurs = [str(voiture.get(c, "")) for c in VOITURE_CHAMPS]
    for champ, v in zip(VOITURE_CHAMPS, valeurs):
        assert "|" not in v and ";" not in v, f"{champ} : séparateur dans {v!r}"
        if champ not in ("nom", "unite_distance", "unite_pression", "unite_temperature"):
            assert v == "" or _nombre(v) is not None, f"{champ} : {v!r} n'est pas un nombre"
    d = dict(zip(VOITURE_CHAMPS, valeurs))
    for champ in ("batterie", "limite"):
        assert d[champ] == "" or 0 <= float(d[champ]) <= 100, f"{champ} : un pourcentage"
    assert d["etat"] in ("", "0", "1", "2", "3"), "etat : 0 à 3"
    assert d["puissance"] == "" or float(d["puissance"]).is_integer(), "puissance : W entiers"
    assert d["compteur"] in ("", "0", "1"), "compteur : 0 ou 1"
    assert d["unite_pression"] in ("", "bar", "cbar", "mbar", "hPa", "kPa", "Pa", "psi"), "unite_pression"
    assert d["unite_temperature"] in ("", "°C", "°F"), "unite_temperature : °C ou °F"
    for champ in ("verrouillee", "sentinelle", "logiciel_a_jour"):
        assert d[champ] in ("", "0", "1"), f"{champ} : 0 ou 1"
    for champ in ("pneu_av_g", "pneu_av_d", "pneu_ar_g", "pneu_ar_d"):
        assert d[champ] == "" or float(d[champ]) > 0, f"{champ} : une pression positive"
    return "|".join(valeurs)


# ---------------------------------------------------------------------------
# Charges des voitures, page « Charges » du popup Énergie (ADR-0077) —
# tab5_maj_voiture_charges(payload) : jusqu'à six lignes séparées par « ; », la plus récente d'abord,
# chacune « rang|jour|heure|duree_min|kwh|part_soleil_pct » (la chaîne `charges` de
# script.tab5_voitures_analyse, ADR-0074) : rang 1 ou 2 (la voiture de tab5_maj_voiture), jour
# AAAA-MM-JJ et heure HH:MM locaux du début, durée en minutes, énergie en kWh, part du soleil de 0 à
# 100 (vide : aucun capteur solaire choisi ; « nan » : non calculable). Payload vide = aucune charge :
# la page disparaît. La démo montre six charges des deux voitures : la plus récente est en cours
# (la voiture 1 charge à 7,2 kW depuis 06:02 quand l'horloge des captures marque 07:45).
# ---------------------------------------------------------------------------

CHARGES_CHAMPS = ("rang", "jour", "heure", "duree_min", "kwh", "part_soleil_pct")
CHARGES_MAX = 6
# (rang, jours avant aujourd'hui, heure, minutes, kWh, part du soleil en %) : « Aujourd'hui », « Hier »,
# puis des jours de la semaine (un 12 juin est un vendredi).
CHARGES = (
    (1, 0, "06:02", 103, "12.4", "76"),
    (2, 0, "01:00", 120, "14.4", "0"),
    (2, 1, "11:15", 133, "15.9", "74"),
    (1, 3, "14:05", 92, "11.0", "92"),
    (2, 3, "10:40", 180, "21.6", "78"),
    (1, 4, "10:20", 165, "19.8", "54"),
)


def build_charges_payload(aujourd_hui: _dt.date, charges=CHARGES) -> str:
    """tab5_maj_voiture_charges : les lignes de `charges` (rang, jours avant `aujourd_hui`, heure, minutes,
    kWh, part du soleil) dans le format du contrat, la plus récente d'abord ; () = payload vide (aucune
    charge : la page « Charges » disparaît)."""
    assert len(charges) <= CHARGES_MAX, f"{CHARGES_MAX} charges au plus"
    lignes = []
    for rang, avant, heure, minutes, kwh, soleil in charges:
        assert rang in (1, 2), "rang : 1 ou 2"
        assert re.fullmatch(r"([01]\d|2[0-3]):[0-5]\d", heure), f"heure HH:MM : {heure!r}"
        assert 0 <= minutes <= 7 * 24 * 60, "durée : de 0 à une semaine"
        assert _nombre(kwh) is not None and float(kwh) >= 0, f"kwh : {kwh!r}"
        assert soleil in ("", "nan") or 0 <= float(soleil) <= 100, f"part du soleil : {soleil!r}"
        jour = aujourd_hui - _dt.timedelta(days=avant)
        lignes.append("|".join((str(rang), jour.isoformat(), heure, str(minutes), kwh, soleil)))
    return ";".join(lignes)


# ---------------------------------------------------------------------------
# Consommation du jour, page « Aujourd'hui » du popup Énergie (ADR-0078) —
# tab5_maj_voiture_jour(rang, debut, valeurs) : rang « 0 » = la maison SANS les voitures, « 1 » et « 2 »
# = les voitures (les chaînes jour_maison, jour_1 et jour_2 de script.tab5_voitures_analyse, ADR-0074),
# debut = AAAA-MM-JJ du jour, valeurs = 24 kWh par heure locale séparés par « ; » (vide = pas de donnée :
# heure à venir). Une série vide retire le rang de la page. La démo montre le matin figé des captures
# (07:45) : la voiture 2 a chargé de 01:00 à 03:00 à 7,2 kW (14,4 kWh, la deuxième charge de CHARGES), la
# voiture 1 charge depuis 06:02 (6,96 kWh à 6 h, 5,4 kWh à 7 h, 12,4 kWh en tout comme la première charge de
# CHARGES) ; la maison hors voitures consomme 0,2 à 0,3 kWh par heure. La page « Charge » du popup
# Voitures (ADR-0082) lit les mêmes séries (ses plages vertes : 1 h à 3 h pour la voiture 2, 6 h à 8 h
# pour la 1) et, avec ENERGIE_SOLEIL plus bas, en tire son créneau conseillé (10 h – 16 h le matin des captures).
# ---------------------------------------------------------------------------

CONSO_JOUR_RANGS = ("0", "1", "2")
CONSO_JOUR_HEURES = 24
CONSO_JOUR = {
    "0": ("0.31", "0.28", "0.27", "0.29", "0.33", "0.31", "0.18", "0.22"),
    "1": ("0.0", "0.0", "0.0", "0.0", "0.0", "0.0", "6.96", "5.4"),
    "2": ("0.0", "7.2", "7.2", "0.0", "0.0", "0.0", "0.0", "0.0"),
}


def build_conso_jour(rang: str, aujourd_hui: _dt.date, valeurs: tuple[str, ...] | None = None) -> dict[str, str]:
    """Les variables de tab5_maj_voiture_jour pour `rang` : debut (le jour) et valeurs (24 champs, ceux de
    `valeurs` — CONSO_JOUR[rang] par défaut — puis des champs vides). () = série vide : le rang est retiré."""
    assert rang in CONSO_JOUR_RANGS, f"rang : {rang!r} (0, 1 ou 2)"
    v = CONSO_JOUR[rang] if valeurs is None else valeurs
    assert len(v) <= CONSO_JOUR_HEURES, f"{CONSO_JOUR_HEURES} valeurs au plus"
    for x in v:
        assert x == "" or (_nombre(x) is not None and float(x) >= 0), f"kWh : {x!r}"
    champs = [] if not v else list(v) + [""] * (CONSO_JOUR_HEURES - len(v))
    return {"rang": rang, "debut": aujourd_hui.isoformat(), "valeurs": ";".join(champs)}


# ---------------------------------------------------------------------------
# Bilan du mois des voitures, bouton « Voitures » de la page « Bilan » (ADR-0080) —
# tab5_maj_voiture_bilan(vue, debut, payload) : vue « mois_civil » (la seule lue), debut = le 1er du mois
# (AAAA-MM-JJ), payload = « kwh|part_soleil|km|kwh_100km|reseau » de la voiture 1, des mêmes cinq champs de
# la voiture 2, puis la part de la maison (la chaîne `bilan` de script.tab5_voitures_analyse, ADR-0074 ;
# `bilan_debut` pour debut). kWh chargés ce mois-ci, part du soleil et part de la maison en %, km parcourus
# (vide : pas d'odomètre choisi), kWh/100 km (énergie chargée / km, vide sans km : une approximation, pas une
# consommation mesurée) et kWh venus du réseau. Champ vide = inconnu ; les cinq champs d'une voiture tous vides
# = voiture absente ; payload vide = aucun bilan (le bouton disparaît). La démo montre deux voitures sur les
# douze premiers jours du mois (celui des captures) : la première avec un odomètre, la seconde sans (« -- »).
# Les kWh des deux voitures sont de l'ordre de ceux des six charges de CHARGES (les charges des cinq derniers
# jours : 43,2 kWh pour la voiture 1, 51,9 pour la 2).
# ---------------------------------------------------------------------------

VOITURE_BILAN_CHAMPS = ("kwh", "part_soleil", "km", "kwh_100km", "reseau")
VOITURE_BILAN_VUE = "mois_civil"
# Les cinq champs de chaque voiture, puis la part de la maison.
VOITURE_BILAN = (
    ("86.4", "68", "410", "21.1", "27.6"),
    ("71.2", "52", "", "", "34.2"),
)
VOITURE_BILAN_PART_MAISON = "54"


def build_voiture_bilan(aujourd_hui: _dt.date, voitures=VOITURE_BILAN,
                        part_maison: str = VOITURE_BILAN_PART_MAISON) -> dict[str, str]:
    """Les variables de tab5_maj_voiture_bilan : vue, debut (le 1er du mois de `aujourd_hui`) et payload (les
    cinq champs de chaque voiture de `voitures` — deux au plus, une voiture absente = cinq champs vides —, puis
    `part_maison`). () = payload vide : aucun bilan, le bouton « Voitures » disparaît."""
    assert len(voitures) <= 2, "deux voitures au plus"
    if not voitures:
        return {"vue": VOITURE_BILAN_VUE, "debut": aujourd_hui.replace(day=1).isoformat(), "payload": ""}
    champs: list[str] = []
    for voiture in list(voitures) + [("",) * len(VOITURE_BILAN_CHAMPS)] * (2 - len(voitures)):
        assert len(voiture) == len(VOITURE_BILAN_CHAMPS), f"{len(VOITURE_BILAN_CHAMPS)} champs par voiture"
        kwh, soleil, km, conso, reseau = voiture
        assert not kwh or (_nombre(kwh) is not None and float(kwh) >= 0), f"kwh : {kwh!r}"
        assert soleil in ("", "nan") or 0 <= float(soleil) <= 100, f"part du soleil : {soleil!r}"
        assert km == "" or (_nombre(km) is not None and float(km) >= 0), f"km : {km!r}"
        assert conso == "" or (_nombre(conso) is not None and float(conso) >= 0), f"kwh_100km : {conso!r}"
        assert reseau == "" or (_nombre(reseau) is not None and float(reseau) >= 0), f"reseau : {reseau!r}"
        assert (km == "") == (conso == ""), "les km et les kWh/100 km vont ensemble (même odomètre)"
        champs.extend(voiture)
    assert part_maison == "" or 0 <= float(part_maison) <= 100, f"part de la maison : {part_maison!r}"
    champs.append(part_maison)
    for x in champs:
        assert "|" not in x and ";" not in x, f"séparateur dans {x!r}"
    return {"vue": VOITURE_BILAN_VUE, "debut": aujourd_hui.replace(day=1).isoformat(), "payload": "|".join(champs)}


# ---------------------------------------------------------------------------
# Trajets des voitures, page « Trajets » du popup Voitures (ADR-0083) —
# tab5_maj_voiture_trajets(rang, payload), payload d'une voiture (les chaînes trajets_1 et trajets_2 de
# script.tab5_voitures_analyse, ADR-0074 et ADR-0083) :
#   « debut|compteur_km|km_mois|kwh_100km|km_jours|kwh_jours »
# debut = AAAA-MM-JJ du premier des sept jours (le dernier est aujourd'hui), compteur = le dernier relevé
# de l'odomètre, km_mois = les kilomètres du mois, kwh_100km = l'énergie chargée ce mois-ci divisée par ces
# kilomètres (une ESTIMATION, pas une consommation mesurée), km_jours et kwh_jours = sept nombres séparés
# par « ; », du plus ancien à aujourd'hui (vide = pas de relevé ce jour-là, ce n'est pas 0). Un payload
# vide = la voiture n'a pas d'odomètre choisi : elle n'a pas de colonne. La démo montre deux voitures
# (la planche C3 du plan) : leurs kWh par jour sont ceux de CHARGES et de CONSO_JOUR (la voiture 1 a chargé
# 19,8 kWh il y a quatre jours, 11,0 il y a trois jours et 12,4 ce matin ; la voiture 2 21,6 kWh il y a
# trois jours, 15,9 hier et 14,4 cette nuit).
# ---------------------------------------------------------------------------

TRAJETS_CHAMPS = ("compteur", "km_mois", "kwh_100km", "km_jours", "kwh_jours")
TRAJETS_JOURS = 7
TRAJETS = {
    "1": {"compteur": "41280", "km_mois": "600", "kwh_100km": "18.6",
          "km_jours": ("62", "81", "47", "112", "74", "38", "5"),
          "kwh_jours": ("0.0", "0.0", "19.8", "11.0", "0.0", "0.0", "12.4")},
    "2": {"compteur": "9640", "km_mois": "520", "kwh_100km": "15.7",
          "km_jours": ("55", "72", "44", "96", "65", "36", "4"),
          "kwh_jours": ("0.0", "0.0", "0.0", "21.6", "0.0", "15.9", "14.4")},
}


def build_trajets_payload(aujourd_hui: _dt.date, trajets: dict | None = None) -> str:
    """tab5_maj_voiture_trajets : le payload d'une voiture dans le format du contrat, la fenêtre de sept jours
    finissant à `aujourd_hui` ; None = payload vide (la voiture n'a pas d'odomètre choisi). Un jour sans
    relevé s'écrit « » (champ vide) dans km_jours ou kwh_jours."""
    if trajets is None:
        return ""
    assert set(trajets) <= set(TRAJETS_CHAMPS), f"champ inconnu : {set(trajets) - set(TRAJETS_CHAMPS)}"
    debut = aujourd_hui - _dt.timedelta(days=TRAJETS_JOURS - 1)
    for champ in ("compteur", "km_mois", "kwh_100km"):
        v = trajets.get(champ, "")
        assert v == "" or (_nombre(v) is not None and float(v) >= 0), f"{champ} : {v!r}"
    listes = []
    for champ in ("km_jours", "kwh_jours"):
        v = tuple(trajets.get(champ, ("",) * TRAJETS_JOURS))
        assert len(v) == TRAJETS_JOURS, f"{champ} : {TRAJETS_JOURS} valeurs"
        for x in v:
            assert x == "" or (_nombre(x) is not None and float(x) >= 0), f"{champ} : {x!r}"
        listes.append(";".join(v))
    return "|".join((debut.isoformat(), trajets.get("compteur", ""), trajets.get("km_mois", ""),
                     trajets.get("kwh_100km", ""), listes[0], listes[1]))


# ---------------------------------------------------------------------------
# Popup Serveur IA (ADR-0059) — tab5_maj_serveur_ia, payload d'un serveur :
#   « nom|etat|modele|tps|cours|file|vram|vram_total|vram_pct|temp|niveau|ram|puissance|actions »
# etat 1 / 0 / vide ; nombres à point décimal, vides si inconnus ; niveau 0-2 (seuils de
# packages/tab5_serveur_ia.yaml : 80 et 90 °C) ; actions (ADR-0060) : codes
# SERVEUR_IA_ACTIONS séparés par « , », « -code » grisé. Un serveur par scène : la démo
# montre un serveur qui travaille (sans bouton : le rendu « serveur-ia » reste celui de
# l'ADR-0059), un serveur chaud et chargé, un serveur au repos.
# ---------------------------------------------------------------------------

SERVEUR_IA_CHAMPS = ("nom", "etat", "modele", "tps", "cours", "file", "vram", "vram_total",
                     "vram_pct", "temp", "niveau", "ram", "puissance", "actions")
SERVEUR_IA_ACTIONS = ("decharger", "reveiller", "redemarrer")  # kServeurIaActionCodes (tab5_parse.h)
SERVEUR_IA_SCENES = {
    "Journée ensoleillée": {
        "nom": "PC bureau", "etat": "1", "modele": "qwen2.5-coder-32b-instruct", "tps": "42.7",
        "cours": "1", "file": "0", "vram": "11.2", "vram_total": "16.0", "vram_pct": "70",
        "temp": "71", "niveau": "0", "ram": "43", "puissance": "285",
    },
    "Pluie + alerte orange": {
        "nom": "PC bureau", "etat": "1", "modele": "llama-3.3-70b-instruct", "tps": "9.4",
        "cours": "2", "file": "3", "vram": "15.6", "vram_total": "16.0", "vram_pct": "98",
        "temp": "84", "niveau": "1", "ram": "81", "puissance": "342",
        "actions": "decharger,-reveiller,redemarrer",
    },
    "Jour de repos, plantes à surveiller": {
        "nom": "PC bureau", "etat": "1", "modele": "", "tps": "0.0",
        "cours": "0", "file": "0", "vram": "0.4", "vram_total": "16.0", "vram_pct": "3",
        "temp": "42", "niveau": "0", "ram": "22", "puissance": "61",
        # Aucun modèle chargé : rien à décharger (grisé).
        "actions": "-decharger,-reveiller,redemarrer",
    },
}


def build_serveur_ia_payload(valeurs: dict | None) -> str:
    """tab5_maj_serveur_ia : les quatorze champs dans l'ordre du contrat, séparés par « | » ;
    None : aucun capteur choisi (payload vide)."""
    if valeurs is None:
        return ""
    assert set(valeurs) <= set(SERVEUR_IA_CHAMPS), f"champ inconnu : {set(valeurs) - set(SERVEUR_IA_CHAMPS)}"
    champs = [str(valeurs.get(c, "")) for c in SERVEUR_IA_CHAMPS]
    for champ, v in zip(SERVEUR_IA_CHAMPS, champs):
        assert "|" not in v and ";" not in v, f"{champ} : séparateur dans {v!r}"
        if champ == "actions":
            for code in filter(None, v.split(",")):
                assert code.lstrip("-") in SERVEUR_IA_ACTIONS, f"actions : code inconnu {code!r}"
        elif champ not in ("nom", "modele"):
            _nombre_ou_vide(champ, v)
    assert champs[1] in ("", "0", "1"), f"etat : {champs[1]!r}"
    assert champs[10] in ("", "0", "1", "2"), f"niveau : {champs[10]!r}"
    for champ in ("cours", "file", "vram_pct", "temp", "ram", "puissance"):
        v = champs[SERVEUR_IA_CHAMPS.index(champ)]
        assert v == "" or float(v).is_integer(), f"{champ} : entier attendu"
    return "|".join(champs)

# Page « Normale » du popup Météo (ADR-0087) : tab5_maj_normale, les 17 champs de
# l'attribut `payload` de sensor.tab5_normale (packages/tab5_meteo_sources.yaml), tirés du
# capteur « Écart à la normale » de l'intégration Vigie.
NORMALE_CHAMPS = ("verdict", "mois", "ecart_jour", "ecart_nuit", "maxi", "mini", "normale_max", "normale_min",
                  "record_chaud", "date_chaud", "record_froid", "date_froid", "pluie", "record_pluie",
                  "date_pluie", "station", "distance_km")
NORMALE_VERDICTS = ("", "heat_record", "cold_record", "above_normal", "below_normal", "near_normal")
# Chiffres réels de Biarritz le 22/11/2026 (capteur de Vigie, station Météo-France
# BIARRITZ-PAYS-BASQUE à 2,4 km, normales 1991-2020) : la démo est en juin, mais la page
# nomme son mois (« de novembre ») et ne montre que des valeurs vraies, jamais inventées
# sous le nom de Météo-France.
NORMALE_BIARRITZ = {
    "verdict": "above_normal", "mois": "11", "ecart_jour": "2.7", "ecart_nuit": "5.4", "maxi": "18.1",
    "mini": "13.3", "normale_max": "15.4", "normale_min": "7.9", "record_chaud": "27.8",
    "date_chaud": "2020-11-01", "record_froid": "-5.7", "date_froid": "1988-11-23", "pluie": "14.7",
    "record_pluie": "74.6", "date_pluie": "1967-11-05", "station": "Biarritz-Pays-Basque", "distance_km": "2.4",
}
_DATE_NORMALE = re.compile(r"\d{4}(-\d{2}-\d{2})?")


def build_normale_payload(valeurs: dict | None) -> str:
    """tab5_maj_normale : les 17 champs dans l'ordre du contrat, séparés par « | » ; None :
    pas de normales (hors de France, sans Vigie : payload vide, la page disparaît)."""
    if valeurs is None:
        return ""
    assert set(valeurs) <= set(NORMALE_CHAMPS), f"champ inconnu : {set(valeurs) - set(NORMALE_CHAMPS)}"
    champs = [str(valeurs.get(c, "")) for c in NORMALE_CHAMPS]
    for champ, v in zip(NORMALE_CHAMPS, champs):
        assert "|" not in v, f"{champ} : séparateur dans {v!r}"
        if champ.startswith("date_"):
            assert v == "" or _DATE_NORMALE.fullmatch(v), f"{champ} : {v!r} n'est pas AAAA-MM-JJ"
        elif champ not in ("verdict", "station"):
            _nombre_ou_vide(champ, v)
    assert champs[0] in NORMALE_VERDICTS, f"verdict : {champs[0]!r}"
    assert champs[1].isdigit() and 1 <= int(champs[1]) <= 12, "mois : 1 à 12"
    assert champs[6] != "" and champs[7] != "", "les deux normales du mois"
    assert len(champs[15].encode()) < 48, "station : 47 octets au plus (kNormaleStationMax)"
    return "|".join(champs)


def debut_energie(vue: str, aujourd_hui: _dt.date) -> _dt.date:
    """Premier créneau d'une vue : le jour même (heures), 29 jours avant (jours), le 1er du
    mois 11 mois avant (mois) — comme packages/tab5_energie.yaml."""
    if vue == "heures":
        return aujourd_hui
    if vue == "jours":
        return aujourd_hui - _dt.timedelta(days=29)
    m = aujourd_hui.month - 11
    return _dt.date(aujourd_hui.year - (1 if m < 1 else 0), m + (12 if m < 1 else 0), 1)


def build_energie_historique(vue: str, aujourd_hui: _dt.date) -> dict:
    """Variables de tab5_maj_energie_historique pour une vue, datée de `aujourd_hui`."""
    assert vue in ENERGIE_VUES, vue
    valeurs = ENERGIE_HISTORIQUE[vue]
    assert len(valeurs) == ENERGIE_VUES[vue], f"{vue} : {len(valeurs)} valeurs"
    for v in valeurs:
        _nombre_ou_vide(vue, v)
        assert v in ("", "nan") or float(v) >= 0, f"{vue} : production négative {v!r}"
    return {"vue": vue, "debut": debut_energie(vue, aujourd_hui).isoformat(), "valeurs": ";".join(valeurs)}


# Page « Aujourd'hui » du popup Énergie (ADR-0058) : tab5_maj_energie_soleil, ce que pousserait
# script.tab5_energie. « lever|midi|coucher|prevu_jour|prevu_demain|source|creneau_debut|
# creneau_fin|prevu|clair » — HH:MM locaux, kWh, source a (courbe apprise × météo) ou e
# (prévision externe), créneau en heures entières 0-24 (fin exclue), prevu et clair = 24
# valeurs en kWh séparées par « ; » (vide = pas de donnée). La courbe « ciel clair » est en
# cloche entre le lever et le coucher ; la prévision en est une part (nuages l'après-midi).
ENERGIE_SOLEIL_CHAMPS = ("lever", "midi", "coucher", "prevu_jour", "prevu_demain", "source",
                         "creneau_debut", "creneau_fin", "prevu", "clair")
ENERGIE_SOLEIL = {
    # Un jour de juin à Paris, comme l'historique de la démo (production dès 6 h) : prevu
    # reprend les deux heures déjà produites (0,53 et 0,94 kWh), nuages de 16 h à 20 h.
    "lever": "05:47", "midi": "13:52", "coucher": "21:56",
    "prevu_jour": "32.3", "prevu_demain": "27.4", "source": "a",
    "creneau_debut": "12", "creneau_fin": "15",
    "prevu": ["0"] * 6 + ["0.53", "0.94", "1.77", "2.32", "2.79", "3.15", "3.39", "3.5", "3.48",
                          "3.33", "1.87", "1.63", "1.33", "0.98", "0.96", "0.3"] + ["0"] * 2,
    "clair": ["0"] * 6 + ["0.54", "1.28", "1.97", "2.58", "3.1", "3.5", "3.77", "3.89", "3.87",
                          "3.7", "3.4", "2.96", "2.41", "1.78", "1.07", "0.33"] + ["0"] * 2,
}


def _heure_minutes(champ: str, v: str) -> int:
    m = re.fullmatch(r"([01]\d|2[0-3]):([0-5]\d)", v)
    assert m, f"{champ} : {v!r} n'est pas HH:MM"
    return int(m.group(1)) * 60 + int(m.group(2))


def build_energie_soleil(soleil: dict | None = None) -> str:
    """tab5_maj_energie_soleil : les dix champs dans l'ordre du contrat, séparés par « | »,
    prevu et clair par « ; »."""
    e = ENERGIE_SOLEIL if soleil is None else soleil
    assert set(e) <= set(ENERGIE_SOLEIL_CHAMPS), f"champ inconnu : {set(e) - set(ENERGIE_SOLEIL_CHAMPS)}"
    champs = []
    for c in ENERGIE_SOLEIL_CHAMPS:
        v = e.get(c, "")
        champs.append(";".join(v) if isinstance(v, (list, tuple)) else str(v))
    d = dict(zip(ENERGIE_SOLEIL_CHAMPS, champs))
    for c, v in d.items():
        assert "|" not in v, f"{c} : séparateur dans {v!r}"
        if c not in ("prevu", "clair"):
            assert ";" not in v, f"{c} : séparateur dans {v!r}"
    horaires = [_heure_minutes(c, d[c]) for c in ("lever", "midi", "coucher") if d[c]]
    assert len(horaires) in (0, 3) and horaires == sorted(horaires), "lever < midi < coucher, ou aucun"
    for c in ("prevu_jour", "prevu_demain"):
        _nombre_ou_vide(c, d[c])
    assert d["source"] in ("", "a", "e"), f"source : {d['source']!r}"
    debut, fin = d["creneau_debut"], d["creneau_fin"]
    assert (debut == "") == (fin == ""), "créneau : début et fin ensemble"
    if debut:
        assert debut.isdigit() and fin.isdigit() and 0 <= int(debut) < int(fin) <= 24, f"créneau {debut}-{fin}"
    series = {}
    for c in ("prevu", "clair"):
        valeurs = d[c].split(";") if d[c] else []
        assert len(valeurs) in (0, 24), f"{c} : {len(valeurs)} valeurs au lieu de 24"
        for v in valeurs:
            assert _nombre(v) is not None and float(v) >= 0, f"{c} : {v!r}"
        series[c] = [float(v) for v in valeurs]
    if series["prevu"] and d["prevu_jour"] not in ("", "nan"):
        assert abs(sum(series["prevu"]) - float(d["prevu_jour"])) <= 0.2, "prevu_jour ≠ somme de prevu"
    if series["prevu"] and debut:
        meilleur = max(range(0, 22), key=lambda a: sum(series["prevu"][a:a + 3]))
        assert int(debut) == meilleur and int(fin) == meilleur + 3, "créneau ≠ les 3 heures de plus forte prévision"
    return "|".join(champs)


# Page « Bilan » (ADR-0062, en kWh) : tab5_maj_energie_bilan(vue, debut, payload), payload
# « devise|vente|achat|gain|prod|conso|estime ». Ce que pousserait packages/tab5_energie.yaml
# pour une maison en compensation mensuelle qui n'a que la production et la consommation
# (aucun compteur d'achat ni de vente, aucun prix : husyildiz, discussion #278) :
#   - heures   (debut = le jour) : les 24 heures du jour, à venir vides ;
#   - mois_civil (debut = le 1er du mois) : un créneau par jour du mois, à venir vides ;
#   - annee_civile (debut = le 1er janvier) : 12 mois, à venir vides.
# prod = la production du créneau (celle de ENERGIE_HISTORIQUE aux mêmes dates : la page
# Production et le Bilan disent la même chose), conso = la consommation de la maison.
# Sans compteur d'achat ni de vente, HA estime heure par heure vente = max(0, prod − conso)
# et achat = max(0, conso − prod) (estime « 1 ») ; un jour additionne ses heures, d'où une
# part de la production vendue même les jours en déficit (le soleil de midi dépasse la
# maison, la nuit tire sur le réseau). L'année n'a aucune estimation (vente, achat et gain
# vides, estime « 1 » quand même). La variante `prix` est une maison qui a ses compteurs et un prix : mesurés
# (estime vide), gain = autoconsommé × prix d'achat + vendu × prix de revente, l'année
# comprise.
ENERGIE_VUES_BILAN = {"heures": 24, "mois_civil": 30, "annee_civile": 12}   # juin : 30 jours
ENERGIE_DEVISE = "€"
ENERGIE_PRIX_ACHAT, ENERGIE_PRIX_REVENTE = 0.2516, 0.13   # € par kWh
# Consommation de chaque heure du jour (la nuit, puis le petit-déjeuner), en kWh : la
# production des heures est ENERGIE_HISTORIQUE["heures"].
ENERGIE_CONSO_HEURES = ["0.22", "0.19", "0.18", "0.18", "0.21", "0.28", "0.45", "0.60"] + [""] * 16
# Part de la production vendue (cycle de 7 jours, lundi d'abord) et consommation de la maison
# (kWh, pompe à chaleur pour l'eau chaude, voiture le week-end) par jour de la semaine ; part
# vendue et consommation de janvier à décembre.
ENERGIE_PART_VENTE_JOURS = (0.46, 0.52, 0.49, 0.41, 0.55, 0.43, 0.38)
ENERGIE_CONSO_JOURS = (20.5, 19.2, 21.8, 23.4, 20.1, 26.6, 24.9)
ENERGIE_PART_VENTE_MOIS = (0.20, 0.27, 0.35, 0.40, 0.44, 0.47, 0.46, 0.45, 0.40, 0.33, 0.24, 0.18)
ENERGIE_CONSO_MOIS = (738.0, 655.0, 562.0, 488.0, 461.0, 433.0, 468.0, 452.0, 431.0, 518.0, 640.0, 724.0)


def _arrondi(v: float, decimales: int = 2) -> str:
    return f"{round(v, decimales):.{decimales}f}".rstrip("0").rstrip(".") or "0"


def debut_bilan(vue: str, aujourd_hui: _dt.date) -> _dt.date:
    """Premier créneau d'une vue du bilan : le jour, le 1er du mois, le 1er janvier."""
    assert vue in ENERGIE_VUES_BILAN, vue
    if vue == "heures":
        return aujourd_hui
    return aujourd_hui.replace(day=1) if vue == "mois_civil" else aujourd_hui.replace(month=1, day=1)


def _somme(creneaux: list) -> tuple:
    connus = [x for x in creneaux if x]
    return tuple(sum(x[i] for x in connus) for i in range(3))


def _bilan_creneaux(vue: str, aujourd_hui: _dt.date) -> list:
    """(produit, consommé, vendu) de chaque créneau de la vue, None pour un créneau à venir :
    les heures déjà écoulées (vendu = ce que la production dépasse), les jours du mois
    jusqu'à aujourd'hui (la somme des heures pour aujourd'hui, une part de la production
    vendue avant), les mois de l'année jusqu'au mois en cours (la somme de ses jours)."""
    if vue == "heures":
        return [(float(p), float(c), max(float(p) - float(c), 0.0)) if p and c else None
                for p, c in zip(ENERGIE_HISTORIQUE["heures"], ENERGIE_CONSO_HEURES)]
    jours_hist = debut_energie("jours", aujourd_hui)
    if vue == "mois_civil":
        jours = calendar.monthrange(aujourd_hui.year, aujourd_hui.month)[1]
        sortie = []
        for i in range(jours):
            jour = aujourd_hui.replace(day=i + 1)
            if jour > aujourd_hui:
                sortie.append(None)
            elif jour == aujourd_hui:
                sortie.append(_somme(_bilan_creneaux("heures", aujourd_hui)))
            else:
                # Le 1er d'un mois de 31 jours, un 31, sort des 30 jours de l'historique : la
                # démo reprend sa fin (un lancement à blanc un 31 ne casse pas).
                k = (jour - jours_hist).days % ENERGIE_VUES["jours"]
                p = float(ENERGIE_HISTORIQUE["jours"][k])
                sortie.append((p, ENERGIE_CONSO_JOURS[jour.weekday()], p * ENERGIE_PART_VENTE_JOURS[jour.weekday()]))
        return sortie
    debut_mois = debut_energie("mois", aujourd_hui)
    sortie = []
    for m in range(1, 13):
        if m > aujourd_hui.month:
            sortie.append(None)
        elif m == aujourd_hui.month:
            sortie.append(_somme(_bilan_creneaux("mois_civil", aujourd_hui)))
        else:
            k = (aujourd_hui.year - debut_mois.year) * 12 + m - debut_mois.month
            p = float(ENERGIE_HISTORIQUE["mois"][k])
            sortie.append((p, ENERGIE_CONSO_MOIS[m - 1], p * ENERGIE_PART_VENTE_MOIS[m - 1]))
    return sortie


def build_energie_bilan(vue: str, aujourd_hui: _dt.date, prix: bool = False) -> dict:
    """Variables de tab5_maj_energie_bilan pour une vue du bilan, datée de `aujourd_hui`."""
    creneaux = _bilan_creneaux(vue, aujourd_hui)
    debut = debut_bilan(vue, aujourd_hui)
    estime = "" if prix else "1"   # HA le dit pour chaque vue, l'année comprise
    vente, achat, gain, prod, conso = [], [], [], [], []
    for i, x in enumerate(creneaux):
        if x is None:
            for liste in (vente, achat, gain, prod, conso):
                liste.append("")
            continue
        p, c, v = x
        sur_place = min(p - v, c)
        v, a = p - sur_place, c - sur_place
        d = 1 if vue == "annee_civile" else 2
        prod.append(_arrondi(p, d))
        conso.append(_arrondi(c, d))
        estimable = vue != "annee_civile" or prix   # aucune estimation sur l'année
        vente.append(_arrondi(v, d) if estimable else "")
        achat.append(_arrondi(a, d) if estimable else "")
        gain.append(_arrondi(sur_place * ENERGIE_PRIX_ACHAT + v * ENERGIE_PRIX_REVENTE) if prix else "")
    n = ENERGIE_VUES_BILAN[vue] if vue != "mois_civil" else calendar.monthrange(debut.year, debut.month)[1]
    assert all(len(liste) == n for liste in (vente, achat, gain, prod, conso)), f"{vue} : créneaux"
    for c, valeurs in (("vente", vente), ("achat", achat), ("gain", gain), ("prod", prod), ("conso", conso)):
        for v in valeurs:
            _nombre_ou_vide(c, v)
            assert v in ("", "nan") or float(v) >= 0, f"{vue} : {c} négatif {v!r}"
    if vue == "annee_civile" and not prix:
        champs = ["", "", "", ""]   # aucune estimation sur l'année, aucun prix
    else:
        champs = [ENERGIE_DEVISE if prix else "", ";".join(vente), ";".join(achat), ";".join(gain) if prix else ""]
    assert len(ENERGIE_DEVISE.encode("utf-8")) <= 7, "devise : 7 octets au plus"
    payload = "|".join(champs + [";".join(prod), ";".join(conso), estime])
    assert payload.count("|") == 6
    return {"vue": vue, "debut": debut.isoformat(), "payload": payload}


def vues_bilan(vues) -> tuple:
    """Vues du bilan que pousse HA pour des vues demandées (packages/tab5_energie.yaml) : les
    heures si la vue des heures est demandée, le mois civil toujours (la « Batterie réseau »
    le lit), l'année civile avec la vue des mois."""
    return (("heures",) if "heures" in vues else ()) + ("mois_civil",) + \
        (("annee_civile",) if "mois" in vues else ())


# ---------------------------------------------------------------------------
# Popup Température (ADR-0032) : l'historique d'une des deux températures de l'accueil
# et, pour la seconde, la prévision de la météo. Ce que pousserait script.tab5_historique
# (HomeAssistant_Config/packages/tab5_historique.yaml) en réponse à l'événement
# esphome.tab5_historique (cle, vue), action tab5_maj_historique :
#   entete = « nom|debut|pas|maintenant|actuel|exterieur[|humidite] » (debut
#   AAAA-MM-JJTHH:MM local, minutes à l'horloge locale ; humidite : avec un capteur
#   d'humidité, ADR-0047), mesures = « moy,min,max[,h_moy,h_min,h_max] » par créneau,
#   « ; » (nb + 1 créneaux, le dernier en cours), previsions = « minute,moy[,min,max] », « ; ».
# Humidité : le salon (« salon_hum ») et le Bureau (p3) ; l'Entrée (p1) n'a que sa
# température.
# Courbes inventées, finies sur la valeur de l'accueil (EMPLACEMENTS) : la pièce chauffée,
# une serre qui monte au soleil ; dehors, la prévision (ou toute la courbe si la seconde
# température est dehors : la case du blueprint).
# ---------------------------------------------------------------------------

# salon, serre, puis la température de la pièce R en mode HA (ADR-0040) : pR, dix pièces au
# plus (ADR-0066).
HISTORIQUE_CLES = ("salon", "serre") + tuple(f"p{r}" for r in range(10))
# vue : (minutes par créneau, créneaux complets avant celui en cours)
HISTORIQUE_VUES = {"jour": (60, 24), "semaine": (180, 56), "mois": (1440, 30)}
HISTORIQUE_PREV_MAX = 48     # kHistoriquePrevMax de Tab5/socle/tab5_parse.h
HISTORIQUE_MESURES_MAX = 64  # kHistoriqueMesuresMax


def _onde(t: _dt.datetime, pic: float, ampl: float, periode_j: float, ampl_j: float) -> float:
    """Une journée (maximum à l'heure `pic`) et une dérive de quelques jours."""
    h = t.hour + t.minute / 60
    jours = t.toordinal() + h / 24
    return ampl * math.sin(2 * math.pi * (h - pic + 6) / 24) + ampl_j * math.sin(2 * math.pi * jours / periode_j)


def _dehors(t: _dt.datetime) -> float:
    return 18.0 + _onde(t, 15, 6.0, 4.1, 1.5)


def climat_historique(cle: str) -> ClimatPiece | None:
    """Climat de la pièce d'une clé pR (ADR-0040), None pour salon, serre ou une pièce
    sans température : le package répond alors comme sans capteur (nom vide, actuel nan,
    aucune mesure)."""
    if not cle.startswith("p"):
        return None
    piece = PIECES.get(int(cle[1:]))
    return piece.climat if piece is not None else None


def historique_actuel(cle: str) -> str:
    """Valeur de l'accueil sur laquelle la courbe finit (« nan » : pas de capteur)."""
    if cle in ("salon", "serre"):
        return EMPLACEMENTS[cle][1]
    c = climat_historique(cle)
    return c.temperature if c is not None else "nan"


def historique_humidite(cle: str) -> str:
    """Humidité sur laquelle la courbe d'humidité finit (ADR-0047) : celle du salon
    (« salon_hum ») ou de la pièce ; '' sans capteur d'humidité (la serre, une pièce sans)."""
    if cle == "salon":
        return EMPLACEMENTS["salon_hum"][1]
    c = climat_historique(cle)
    return c.humidite if c is not None and c.temperature else ""


def _humidite(cle: str):
    """Humidité de la démo à l'instant t, avant recalage : plus humide la nuit, sèche
    l'après-midi quand la pièce chauffe."""
    decalage = 0 if cle == "salon" else int(cle[1:]) * 2
    return lambda t: 50.0 - _onde(t, 17 + decalage, 6.0, 4.3, 3.0)


def _courbe(cle: str, exterieur: bool):
    """Température de la démo à l'instant t (heure locale naïve), avant recalage."""
    if cle == "salon" or cle.startswith("p"):
        # Une pièce chauffée ; la phase change d'une pièce à l'autre.
        decalage = 0 if cle == "salon" else int(cle[1:]) * 2
        return lambda t: 20.8 + _onde(t, 18 + decalage, 0.8, 5.3, 0.4)
    if exterieur:
        return _dehors
    return lambda t: 19.0 + _onde(t, 14, 5.0, 6.7, 1.2)


def debut_historique(vue: str, maintenant: _dt.datetime) -> _dt.datetime:
    """Premier créneau : l'heure, les trois heures ou le jour en cours, moins nb créneaux
    (comme le package, à l'horloge locale)."""
    pas, nb = HISTORIQUE_VUES[vue]
    n = maintenant.replace(second=0, microsecond=0)
    if vue == "mois":
        return n.replace(hour=0, minute=0) - _dt.timedelta(days=nb)
    h = pas // 60
    return n.replace(hour=n.hour // h * h, minute=0) - _dt.timedelta(minutes=pas * nb)


def _minutes(a: _dt.datetime, b: _dt.datetime) -> int:
    return int((b - a).total_seconds() // 60)


def build_historique(cle: str, vue: str, maintenant: _dt.datetime, exterieur: bool = False) -> dict:
    """Variables de tab5_maj_historique pour une température et une vue, à `maintenant`
    (heure locale naïve). exterieur : la seconde température est dehors."""
    assert cle in HISTORIQUE_CLES and vue in HISTORIQUE_VUES, (cle, vue)
    exterieur = exterieur and cle == "serre"
    pas, nb = HISTORIQUE_VUES[vue]
    debut = debut_historique(vue, maintenant)
    if historique_actuel(cle) == "nan":
        # Pièce sans température déclarée : comme le package sans capteur.
        entete = "|".join(["", debut.strftime("%Y-%m-%dT%H:%M"), str(pas), str(_minutes(debut, maintenant)),
                           "nan", "0"])
        return {"cle": cle, "vue": vue, "entete": entete, "mesures": "", "previsions": ""}
    actuel = float(historique_actuel(cle))
    brute = _courbe(cle, exterieur)
    decalage = actuel - brute(maintenant)
    temp = (lambda t: brute(t) + decalage)
    # Humidité (ADR-0047) : recalée sur celle de l'accueil, en % entiers comme le package.
    h_actuelle = historique_humidite(cle)
    if h_actuelle:
        h_brute = _humidite(cle)
        h_decalage = float(h_actuelle) - h_brute(maintenant)
        humid = (lambda t: min(100.0, max(0.0, h_brute(t) + h_decalage)))

    def echantillons(f, t, fin):
        valeurs = []
        while t < fin:
            valeurs.append(f(t))
            t += _dt.timedelta(minutes=10)
        return valeurs or [f(fin)]

    mesures = []
    for i in range(nb + 1):
        t, fin = debut + _dt.timedelta(minutes=i * pas), min(debut + _dt.timedelta(minutes=(i + 1) * pas), maintenant)
        valeurs = echantillons(temp, t, fin)
        creneau = f"{sum(valeurs) / len(valeurs):.1f},{min(valeurs):.1f},{max(valeurs):.1f}"
        if h_actuelle:
            h = echantillons(humid, t, fin)
            creneau += f",{round(sum(h) / len(h))},{round(min(h))},{round(max(h))}"
        mesures.append(creneau)
    assert len(mesures) == nb + 1 <= HISTORIQUE_MESURES_MAX, vue

    previsions = []
    if cle == "serre":
        # Dehors : la courbe recalée la prolonge ; une serre : la prévision de dehors.
        prevue = temp if exterieur else _dehors
        if vue == "mois":
            for j in range(1, 8):
                jour = (maintenant + _dt.timedelta(days=j)).replace(hour=0, minute=0, second=0, microsecond=0)
                heures = [prevue(jour + _dt.timedelta(hours=h)) for h in range(24)]
                mn, mx = min(heures), max(heures)
                midi = jour.replace(hour=12)
                previsions.append(f"{_minutes(debut, midi)},{(mn + mx) / 2:.1f},{mn:.1f},{mx:.1f}")
        else:
            horizon, tous = (24, 1) if vue == "jour" else (72, 3)
            t = maintenant.replace(minute=0, second=0, microsecond=0) + _dt.timedelta(hours=1)
            while t <= maintenant + _dt.timedelta(hours=horizon):
                if t.hour % tous == 0:
                    previsions.append(f"{_minutes(debut, t)},{prevue(t):.1f}")
                t += _dt.timedelta(hours=1)
    assert len(previsions) <= HISTORIQUE_PREV_MAX, vue
    minutes = [int(p.split(",")[0]) for p in previsions]
    assert minutes == sorted(set(minutes)), "prévision hors de l'ordre"

    # Le package nomme la pièce du capteur : pour pR, celle de la démo.
    nom = {"salon": "Salon", "serre": "Jardin" if exterieur else "Serre"}.get(cle) or PIECES[int(cle[1:])].nom
    champs = [nom, debut.strftime("%Y-%m-%dT%H:%M"), str(pas), str(_minutes(debut, maintenant)),
              f"{actuel:.1f}", "1" if exterieur else "0"]
    if h_actuelle:
        champs.append(h_actuelle)   # septième champ : seulement avec un capteur d'humidité
    entete = "|".join(champs)
    assert len(entete.split("|")) == (7 if h_actuelle else 6) and ";" not in entete
    return {"cle": cle, "vue": vue, "entete": entete, "mesures": ";".join(mesures),
            "previsions": ";".join(previsions)}


# ---------------------------------------------------------------------------
# Vigilance météo (tab5_maj_alerte_meteo_france ; format : variable `payload` dans
# Tab5/paquets/tab5-api-logic.yaml, découpage : parse_and_update_vigilance() dans
# Tab5/ecran/tab5_services.cpp). Le firmware lit 11 à 13 champs '|' : la démo envoie les
# 11 de Météo-France ; brouillard et feux de forêt (MeteoAlarm, lot 4c) sont
# facultatifs en fin de payload. Jusqu'au correctif qui a suivi le lot F, strtok_r
# fusionnait les délimiteurs consécutifs et un champ vide au milieu décalait tous les
# suivants (un firmware 3.7.0 le fait encore) : on ne laisse donc jamais un champ
# vide, "Vert" par défaut pour les 9 niveaux de vigilance, comme HA.
# Nombres tenus par tests/test_doc_comptes.py.
# ---------------------------------------------------------------------------

ALERTE_CHAMPS = (
    "phrase_pluie", "globale", "vent", "inondation", "orages",
    "pluie_inondation", "neige_verglas", "grand_froid",
    "vagues_submersion", "canicule", "avalanches",
)
ALERTE_BUF_OCTETS = 1024  # char buf[1024] de parse_and_update_vigilance() (1023 octets utiles)


def build_alerte_payload(**champs: str) -> str:
    """Construit le payload de tab5_maj_alerte_meteo_france, forme Météo-France (11 champs)."""
    valeurs = []
    for nom in ALERTE_CHAMPS:
        defaut = "" if nom == "phrase_pluie" else "Vert"
        valeurs.append(str(champs.get(nom, defaut)) or defaut)
    payload = "|".join(valeurs)
    taille = len(payload.encode("utf-8"))
    assert taille < ALERTE_BUF_OCTETS, f"payload alerte trop long ({taille} octets >= {ALERTE_BUF_OCTETS})"
    return payload


# ---------------------------------------------------------------------------
# Prévisions horaires / journalières (bulk) : enregistrements séparés par ';',
# champs séparés par '|'. Rejet total et silencieux côté firmware au-delà de
# 2048 octets (tab5_custom.cpp:238-241/283-286) — d'où le pacing en plusieurs
# appels côté prod (repris ici, cf. demo_pusher.py).
# ---------------------------------------------------------------------------

BULK_MAX_OCTETS = 2048
JOURS_FR = ("Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam")


@dataclass
class HeureForecast:
    idx: int          # 0-14
    heure_texte: str  # "14:00"
    condition: str    # cf. update_meteo_icon() : sunny/cloudy/partlycloudy/rainy/pouring/...
    temp: float
    pluvio: float
    # Styles météo (ADR-0088) : vent et rafale (km/h), direction (°), nuages (%, total, bas,
    # moyens, hauts), lumière (W/m²) ; vide = le payload d'avant, sans ces champs.
    ciel: tuple = ()


@dataclass
class JourForecast:
    idx: int              # 0-14
    nom_jour: str          # "Auj", "Mer"… : le jour seul, comme tab5_push.yaml
    condition: str
    tmin: float
    tmax: float
    est_repos: bool
    est_dimanche: bool
    est_passe: bool = False
    heures_ouverture: str = ""
    # Style « Nuages » (ADR-0088), facultatifs : vent (km/h), direction (degrés), pluie (mm), puis
    # par tranche de 3 h nuages hauts, moyens, bas (0 à 9) et force de la pluie (0 à 4), « - » inconnu.
    ciel: tuple = ()


PLUIE_LIBELLES = ("Temps sec", "Pluie faible", "Pluie modérée", "Pluie forte", "Pluie très forte")


def build_pluie_1h_bulk_payload(intensites) -> str:
    """« idx|intensité;… » pour tab5_maj_pluie_1h_bulk (9 barres, un appel)."""
    assert len(intensites) == 9, f"9 intensités attendues, {len(intensites)} reçues"
    for lib in intensites:
        assert lib in PLUIE_LIBELLES, f"intensité inconnue du firmware : {lib!r}"
    payload = ";".join(f"{i}|{lib}" for i, lib in enumerate(intensites)) + ";"
    assert len(payload.encode("utf-8")) < 256, "payload pluie trop long (tampon firmware 256 octets)"
    return payload


# Nuages (bas, moyens, hauts, en %) inventés pour la démo, par condition.
_NUAGES_DEMO = {"sunny": (0, 5, 15), "clear-night": (0, 5, 10), "partlycloudy": (30, 25, 45), "cloudy": (75, 60, 50),
                "rainy": (85, 90, 70), "pouring": (100, 100, 80), "lightning-rainy": (100, 100, 95)}


def ciel_demo(i: int, heure: int, condition: str) -> tuple:
    """Vent, nuages et lumière d'une heure de démo : plausibles, jamais une vraie mesure."""
    bas, moyens, hauts = _NUAGES_DEMO.get(condition, (60, 50, 40))
    vent = 8 + (i * 5) % 26
    soleil = max(0.0, math.sin((heure - 6) / 15 * math.pi)) if 6 <= heure <= 21 else 0.0
    total = max(bas, moyens, hauts)
    return (vent, round(vent * 1.8), (230 + i * 12) % 360, total, bas, moyens, hauts,
            round(850 * soleil * (1 - 0.7 * total / 100)))


# Pluie du jour (mm) et sa force par tranche de 3 h, inventées pour la démo, par condition.
_PLUIE_JOUR_DEMO = {"rainy": (6.4, "00012210"), "pouring": (21.0, "00234320"), "lightning-rainy": (14.0, "00000342")}


_SIGNES_TEMP = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"


def temperatures_jour(tmin: float, tmax: float, de: int = 0, a: int = 24) -> str:
    """Les 24 heures d'un jour inventé, codées comme tab5_push.yaml ; connues de `de` à `a`."""
    s = ""
    for h in range(24):
        # La plus basse à 6 h, la plus haute à 15 h.
        rang = (h - 6) / 9 if 6 <= h <= 15 else 1 + ((h - 15) % 24) / 15
        t = tmin + (tmax - tmin) * (1 - math.cos(math.pi * rang)) / 2
        s += _SIGNES_TEMP[round((t - tmin + 5) * 61 / (tmax - tmin + 10))] if de <= h < a else "-"
    return s


def ciel_jour_demo(i: int, condition: str, tmin: float, tmax: float) -> tuple:
    """Le ciel d'un jour de démo ; après le troisième, plus de prévision heure par heure."""
    bas, moyens, hauts = _NUAGES_DEMO.get(condition, (60, 50, 40))
    mm, forces = _PLUIE_JOUR_DEMO.get(condition, (0.0, "00000000"))
    etages = ["".join(str(max(0, min(9, round(v * 0.09) + (t + i) % 3 - 1))) for t in range(8)) if i < 3 else "-" * 8
              for v in (hauts, moyens, bas)]
    return (8 + (i * 7) % 26, (230 + i * 25) % 360, mm, *etages, forces,
            *([temperatures_jour(tmin, tmax)] if i < 3 else []))


# Le soleil inventé de la démo (ADR-0091) : lever, coucher, hauteur à midi en degrés.
SOLEIL_DEMO = "06:20|21:50|69"


def build_heures_bulk_payload(records, soleil=None) -> str:
    """`soleil` (premier bloc) : « lever|coucher|hauteur », "" si HA ne sait pas, None : payload d'avant."""
    parts = [f"{r.idx}|{r.heure_texte}|{r.condition}|{r.temp}|{r.pluvio}"
             + "".join(f"|{'' if v is None else v}" for v in r.ciel) for r in records]
    if soleil is not None:
        parts.append(f"soleil|{soleil}")
    payload = ";".join(parts) + ";"
    taille = len(payload.encode("utf-8"))
    assert taille <= BULK_MAX_OCTETS, f"payload heures trop long ({taille} octets, rejeté par le firmware)"
    return payload


def build_jours_bulk_payload(records) -> str:
    parts = []
    for r in records:
        parts.append("|".join([
            str(r.idx), r.nom_jour, r.condition, str(r.tmin), str(r.tmax),
            "1" if r.est_repos else "0",
            "1" if r.est_dimanche else "0",
            "1" if r.est_passe else "0",
            r.heures_ouverture,
            *("" if v is None else str(v) for v in r.ciel),
        ]))
    payload = ";".join(parts) + ";"
    taille = len(payload.encode("utf-8"))
    assert taille <= BULK_MAX_OCTETS, f"payload jours trop long ({taille} octets, rejeté par le firmware)"
    return payload


def _heures_depuis_maintenant(condition: str, temp_base: float, pluvio_base: float) -> tuple:
    """15 tranches horaires (idx 0-14), variation légère autour d'une base."""
    maintenant = _dt.datetime.now()
    records = []
    for i in range(15):
        heure = maintenant + _dt.timedelta(hours=i)
        variation = (i % 5) - 2  # petite oscillation +/-2°C sur la journée
        records.append(HeureForecast(
            idx=i,
            heure_texte=heure.strftime("%H:00"),
            condition=condition,
            temp=round(temp_base + variation, 1),
            pluvio=pluvio_base,
            ciel=ciel_demo(i, heure.hour, condition),
        ))
    return tuple(records)


def _jours_depuis_aujourdhui(condition: str, tmax_base: float, tmin_base: float,
                              jours_repos_supplementaires: frozenset = frozenset()) -> tuple:
    """15 jours (idx 0-14) à partir d'aujourd'hui, week-ends marqués repos par défaut."""
    aujourdhui = _dt.datetime.now()
    records = []
    for i in range(15):
        jour = aujourdhui + _dt.timedelta(days=i)
        est_dimanche = jour.weekday() == 6
        est_weekend = jour.weekday() >= 5
        est_repos = est_weekend or i in jours_repos_supplementaires
        # Le jour SEUL, sans date, comme HA (tab5_push.yaml) : la tablette le traduit
        # (ha_day_name, tab5_forecast.cpp). « Auj 16 » n'était reconnu par aucune langue
        # et restait en français sur un écran anglais (vu sur le rendu hors tablette).
        nom = "Auj" if i == 0 else JOURS_FR[(jour.weekday() + 1) % 7]
        variation = (i % 4) - 1
        records.append(JourForecast(
            idx=i,
            nom_jour=nom,
            condition=condition,
            tmin=round(tmin_base + variation, 1),
            tmax=round(tmax_base + variation, 1),
            est_repos=est_repos,
            est_dimanche=est_dimanche,
            # « HH:MM-HH:MM », comme HA (tab5_push.yaml) : le réveil et le bandeau
            # planning le découpent (alarm_clock.cpp, cal_is_early_shift).
            heures_ouverture="" if est_repos else "09:00-17:30",
            ciel=ciel_jour_demo(i, condition, round(tmin_base + variation, 1), round(tmax_base + variation, 1)),
        ))
    return tuple(records)


def code_pluie(niveau: int, dans_min: int | None) -> str:
    """Code « @niveau,début » du lot 4c (tab5_central.cpp) : la tablette compose la
    phrase dans sa langue et décompte les minutes. niveau -1 pas de données, 0 sec,
    1 à 4 faible à très forte ; début = epoch UTC, 0 s'il pleut déjà (dans_min None).
    Calculé à l'envoi : un epoch figé à l'import vieillirait pendant la démo."""
    assert -1 <= niveau <= 5, f"niveau de pluie hors contrat : {niveau}"
    if dans_min is None:
        return f"@{niveau},0"
    debut = _dt.datetime.now(_dt.timezone.utc) + _dt.timedelta(minutes=dans_min)
    return f"@{niveau},{int(debut.timestamp())}"


# ---------------------------------------------------------------------------
# Scène : un jeu complet de valeurs pour les 10 services tab5_maj_*.
# ---------------------------------------------------------------------------

@dataclass
class Scene:
    nom: str
    meteo_condition: str
    meteo_temperature: float
    meteo_humidite: float
    probabilites: dict          # uv, gel, neige (str -> int)
    pluie_1h: tuple             # 9 intensités (index 0..8 = 0,5,10,15,20,25,35,45,55 min)
    pluie: tuple                # (niveau, dans_min) -> code_pluie(), 1er champ de l'alerte
    alerte: dict                # vigilances (cf. ALERTE_CHAMPS sauf phrase_pluie), absents = "Vert"
    heures: tuple                # 15 HeureForecast
    jours: tuple                 # 15 JourForecast
    clim: dict                  # target, current, mode, preset, fan, swing (toutes en str)
    volet_etat: str
    info_texte: tuple            # (texte, couleur, meteo_id) — texte = code du lot 4c
                                  # « @ha|nb MAJ|titre|nb erreurs|nb indispo|jaune 0/1|vigilance »,
                                  # composé par la tablette dans sa langue (compose_info_code,
                                  # tab5_central.cpp) ; vigilance « orange »/« rouge » affiche la
                                  # bannière de vigilance. meteo_id = identifiant de dismiss (tap sur
                                  # le bandeau) ; vide = bandeau non masquable. Les 3 champs sont
                                  # OBLIGATOIRES : le service tab5_maj_info_texte déclare 3 variables
                                  # et aioesphomeapi lève un KeyError si l'une manque.


SCENES: tuple = (
    Scene(
        nom="Journée ensoleillée",
        meteo_condition="sunny",
        meteo_temperature=27.0,
        meteo_humidite=38.0,
        probabilites={"uv": 6, "gel": 0, "neige": 0},
        pluie_1h=("Temps sec",) * 9,
        pluie=(0, None),
        alerte={},
        heures=_heures_depuis_maintenant("sunny", 26.0, 0.0),
        jours=_jours_depuis_aujourdhui("sunny", 28.0, 16.0),
        clim={"target": "22.0", "current": "23.5", "mode": "cool", "preset": "eco", "fan": "auto", "swing": "off"},
        volet_etat="Ouvert",
        # Rien à signaler côté HA : pas de bandeau info.
        info_texte=("@ha|0||0|0|0|", "Blanc", ""),
    ),
    Scene(
        nom="Pluie + alerte orange",
        meteo_condition="rainy",
        meteo_temperature=14.0,
        meteo_humidite=82.0,
        probabilites={"uv": 1, "gel": 0, "neige": 0},
        pluie_1h=("Pluie faible", "Pluie modérée", "Pluie modérée", "Pluie forte",
                   "Pluie forte", "Pluie modérée", "Pluie faible", "Temps sec", "Temps sec"),
        pluie=(2, 10),  # « Pluie modérée dans 10 mn », décomptée par la tablette
        alerte={
            "globale": "Orange",
            "pluie_inondation": "Orange",
            "orages": "Jaune",
        },
        heures=_heures_depuis_maintenant("lightning-rainy", 13.0, 3.5),
        jours=_jours_depuis_aujourdhui("rainy", 15.0, 10.0),
        clim={"target": "21.0", "current": "20.0", "mode": "heat", "preset": "none", "fan": "low", "swing": "off"},
        volet_etat="En_mouvement",
        # vigilance « orange » -> bannière de vigilance du firmware ; meteo_id non vide :
        # un tap sur le bandeau le masque jusqu'au prochain id différent — c'est la
        # démo de la fonction « tap pour masquer ».
        info_texte=("@ha|0||0|0|0|orange", "Orange", "meteo:orange"),
    ),
    Scene(
        nom="Jour de repos, plantes à surveiller",
        meteo_condition="partlycloudy",
        meteo_temperature=19.0,
        meteo_humidite=55.0,
        probabilites={"uv": 3, "gel": 0, "neige": 0},
        pluie_1h=("Temps sec",) * 7 + ("Pluie faible", "Pluie faible"),
        pluie=(1, 45),
        alerte={},
        heures=_heures_depuis_maintenant("partlycloudy", 18.0, 0.5),
        jours=_jours_depuis_aujourdhui("partlycloudy", 20.0, 12.0, jours_repos_supplementaires=frozenset({0})),
        clim={"target": "20.0", "current": "19.5", "mode": "fan_only", "preset": "none", "fan": "quiet", "swing": "vertical"},
        volet_etat="Ferme",
        # Une mise à jour et deux entités indisponibles : bandeau « 1 MAJ · … · 2 indispo ».
        info_texte=("@ha|1|Home Assistant Core 2026.10.0|0|2|0|", "Orange", ""),
    ),
)
