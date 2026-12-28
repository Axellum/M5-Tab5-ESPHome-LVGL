# -*- coding: utf-8 -*-
"""Zones sensibles plus grandes que le dessin (28/12/2026) : croix, onglets, − et + de l'accueil,
« ⋯ » de Maison, curseurs de Musique.

Le comportement est essayé au doigt virtuel (tools/comportement/, scénario doigt_imprecis). Ici,
la géométrie : une zone n'atteint jamais le dessin ni la zone du voisin, sur chaque carte."""
import re

import pytest

from tests.commun import CARTES, TAB5, geometrie_cpp, jeton, lire

UI = TAB5 / "ui_components"
ONGLETS = ("pages_onglet.yaml", "reglages_onglet.yaml", "historique_onglet.yaml")
ANIM = lire(TAB5 / "ecran" / "tab5_anim.cpp")


def _zone(nom: str) -> tuple[int, int, int, int]:
    """(gauche, haut, droite, bas) d'une constante de tab5_anim.cpp."""
    return tuple(int(v) for v in re.search(rf"ZoneTactile {nom} = {{(\d+), (\d+), (\d+), (\d+)}};", ANIM).groups())


def _nombre(texte: str, cle: str) -> int:
    return int(re.search(rf"^\s*{cle}: (-?\d+)$", texte, re.M).group(1))


def _curseur(fichier: str, ident: str) -> tuple[int, int]:
    """(haut, bas) du dessin d'un curseur, dans son parent."""
    bloc = lire(UI / fichier).split(f"id: {ident}\n", 1)[1]
    assert bloc.split("align: ", 1)[1].startswith("TOP_LEFT\n"), "zone_curseur() lit sa place telle quelle"
    y = _nombre(bloc, "y")
    return y, y + _nombre(bloc, "height")


def test_seuls_la_croix_et_les_onglets_sont_marques():
    """zones_entete_poser() donne une zone de barre de titre à tout bouton marqué d'une fenêtre
    (LVGL marque aussi ses images : elles ne comptent pas)."""
    marques = {f.name for f in TAB5.rglob("*.yaml") if re.search(r"^\s*adv_hittest: true", lire(f), re.M)}
    assert marques == {"modal_header.yaml", *ONGLETS}
    assert "lv_obj_check_type(o, &lv_button_class) && lv_obj_is_adv_hittest(o)" in ANIM
    assert "zone_tactile(o, croix ? kZoneCroix : kZoneOnglet);" in ANIM
    assert "zones_entete_poser(obj);" in lire(TAB5 / "ecran" / "tab5_registry.cpp")


def test_barre_de_titre():
    for nom in ("kZoneOnglet", "kZoneCroix"):
        _, haut, _, bas = _zone(nom)
        assert 4 + 44 + bas < int(jeton("modal_body_y")), "le corps de la fenêtre garde ses touchers"
        assert haut >= 4 + 15, "jusqu'au bord de l'écran, au-dessus de la carte"
    # Rien sur les côtés : 10 px séparent deux onglets, 8 le dernier et la croix, et
    # « Éteindre les lumières » (Maison) est à gauche de la croix.
    assert _zone("kZoneOnglet")[0::2] == (0, 0) and _zone("kZoneCroix")[0] == 0
    for f in ONGLETS:
        bouton = lire(UI / f)
        assert (_nombre(bouton, "  y"), _nombre(bouton, "  height")) == (4, 44)


def test_le_voile_demande_d_abord_aux_onglets():
    assert "if (!voile_onglet_touche()) {" in lire(UI / "modal_scrim.yaml")


@pytest.mark.parametrize("carte", CARTES)
def test_moins_et_plus_de_l_accueil(carte):
    """Entre − et +, la valeur ouvre une fenêtre : elle garde sa place, et de l'air."""
    libre = (jeton("acc_col_l", carte) - jeton("acc_consigne_l", carte)) // 2
    fin = 1 + jeton("acc_pas_x", carte) + jeton("acc_pas_l", carte) + jeton("acc_pas_zone", carte)
    assert fin + 8 <= libre
    poses = lire(TAB5 / "paquets" / "tab5-reglables.yaml")
    assert "zone_tactile(id(btn_clim_minus), {${acc_pas_x}, 10, ${acc_pas_zone}, 10});" in poses
    assert "zone_tactile(id(btn_clim_plus), {${acc_pas_zone}, 10, ${acc_pas_x}, 10});" in poses
    # Un glissement parti de là ne règle rien : les deux branches de chaque bouton le demandent.
    boutons = lire(UI / "climate_card.yaml").split("id: btn_clim_minus\n", 1)[1]
    assert boutons.count("return !appui_parti() && reglables_clim_choisie();") == 2
    assert boutons.count("if (!appui_parti()) reglables_pas(") == 2


@pytest.mark.parametrize("carte", CARTES)
def test_plus_de_maison_sous_le_nom(carte):
    """« ⋯ » reste dans sa ligne, sous le nom : le reste de la ligne commande l'appareil."""
    maison = lire(TAB5 / "ecran" / "tab5_maison.cpp")
    tab5, etroite = re.search(r"kPlusZone = kMiseEnPageTab5 \? ZoneTactile{(.+?)} : ZoneTactile{(.+?)};", maison).groups()
    gauche, haut, _, bas = (8 if v == "kPlusX" else int(v) for v in (tab5 if carte == "tab5" else etroite).split(", "))
    hauteur = min(104, (geometrie_cpp(carte)["kCarteH"] - 12 - 120 - 4 * 8) // 5)
    pastille = min(44, hauteur - 26 - 19)
    air = (hauteur - 26 - pastille) // 3
    y = 2 * air + 26 + (pastille - 36) // 2
    assert air + 26 <= y - haut and y + 36 + bas <= hauteur
    colonne = (geometrie_cpp(carte)["kCarteL"] - 24 - 48) // 5
    assert gauche + 36 + 8 <= 0.35 * colonne


def test_curseurs_de_musique():
    """Entre un curseur et les boutons d'au-dessous ou d'au-dessus, 4 px au moins."""
    lecteur, musique = lire(TAB5 / "paquets" / "tab5-lecteur.yaml"), lire(TAB5 / "paquets" / "tab5-musique.yaml")

    def zone(texte: str, objet: str) -> tuple[int, int]:
        return tuple(int(v) for v in re.search(rf"zone_curseur\({objet}, {{7, (\d+), 7, (\d+)}}\);", texte).groups())

    haut, bas = zone(lecteur, r"u\.position")
    y1, y2 = _curseur("lecteur_popup.yaml", "lecteur_barre")
    assert y1 - haut >= 0 and y2 + bas <= 64 - 4  # lecture / pause, y 64 à 160
    haut, bas = zone(lecteur, r"u\.volume")
    y1, y2 = _curseur("lecteur_popup.yaml", "lecteur_volume")
    assert y1 - haut >= 160 + 4 and y2 + bas <= 232
    haut, bas = zone(musique, "volume")
    y1, y2 = _curseur("musique_piece.yaml", "musique_piece_volume_${n}")
    assert y1 - haut >= 54 + 26 and y2 + bas <= 126 - 4  # l'état au-dessus, les boutons au-dessous
