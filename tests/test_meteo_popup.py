# -*- coding: utf-8 -*-
"""Popup Météo (ADR-0043) sur chaque carte (lot 4 du portage 1024×600, ADR-0061).

Le YAML (meteo_popup.yaml, meteo_carte.yaml) pose les cartes et les zones des tracés,
ramenées au corps de la carte ; tab5_meteo.cpp dessine dans ces zones avec leurs hauteurs
(kZoneHeuresH, kZonePluieH) et place ses lignes et ses colonnes, la page
« Normale » (tab5_meteo_normale.cpp, ADR-0087) dans la sienne (kZoneNormaleH). Ce fichier
vérifie, carte par carte, que les deux côtés donnent les mêmes nombres, que tout tient
dans sa zone et dans le corps, et que le Tab5 garde ses valeurs au pixel."""
import re

import pytest

from tests.commun import CARTES, constantes_cpp, geometrie_cpp, jetons_fenetre, lire, resoudre, source

POPUP = lire("Tab5", "ui_components", "meteo_popup.yaml")
CARTE = lire("Tab5", "ui_components", "meteo_carte.yaml")
STYLES = lire("Tab5", "paquets", "tab5-styles.yaml")
CPP = lire(source("tab5_meteo.cpp"))
CPP_NORMALE = lire(source("tab5_meteo_normale.cpp"))
CPP_CIEL = lire(source("tab5_ciel_page.cpp"))


def _zone(ident: str, jetons: dict) -> tuple[int, int]:
    """(y, hauteur) d'une zone de tracé de meteo_popup.yaml, résolus pour la carte."""
    m = re.search(rf"id: {ident}\s+align: TOP_LEFT\s+x: 18\s+y: (.+)\s+width: .+\s+height: (.+)", POPUP)
    assert m, f"{ident} introuvable"
    return tuple(int(resoudre(v.strip(), jetons)) for v in m.groups())


def _cartes(jetons: dict) -> list[tuple[int, int]]:
    """(y, hauteur) des cartes vitrées d'une page qui commencent à x 24, dans l'ordre."""
    blocs = re.findall(r"x: 24\s+y: (.+)\s+width: \$\{corps_w\}\s+height: (.+)\s+styles: style_glass_card", POPUP)
    return [tuple(int(resoudre(v.strip(), jetons)) for v in b) for b in blocs]


@pytest.mark.parametrize("carte", CARTES)
def test_zones_des_traces_egales_au_cpp(carte):
    jetons = jetons_fenetre("meteo_popup.yaml", carte)
    k = constantes_cpp(CPP, carte)
    corps_h = int(jetons["corps_h"])
    (m_y, m_h), (h_y, h_h), (p_y, p_h), _normale = _cartes(jetons)
    # Aujourd'hui : « Maintenant » puis les heures, 16 px d'écart, jusqu'au bas du corps.
    assert m_y == 0 and h_y == m_h + 16 and h_y + h_h == corps_h
    zy, zh = _zone("meteo_zone_heures", jetons)
    assert zh == k["kZoneHeuresH"] == constantes_cpp(CPP_CIEL, carte)["kH"] and zy + zh <= h_h
    assert k["kCourbeHaut"] < k["kCourbeBas"] < k["kPluieBase"] - k["kPluieH"]
    assert k["kPluieTexteY"] + 26 <= k["kZoneHeuresH"], "hauteur d'eau sous les barres, dans la zone"
    # « Nuages » : la quantité, puis une ligne de vent (deux avec les rafales), dans la zone aussi.
    vents = (2 if k["kNuagesRafale"] else 1) * k["kNuagesLigne"]
    assert k["kPluieBase"] - (vents - 14) + 2 + vents + 26 <= k["kZoneHeuresH"]
    # Détails : la pluie dans l'heure, puis les quatre cartes jusqu'au bas du corps.
    assert p_y == 0
    zy, zh = _zone("meteo_zone_pluie", jetons)
    assert zh == k["kZonePluieH"] and zy + zh <= p_h
    assert k["kPiedY"] - 4 * k["kNiveauH"] >= 34 - 4 and k["kAxeY"] + 26 <= k["kZonePluieH"]
    assert k["kTempsX1"] <= k["kGraphiqueL"]
    if carte == "tab5":
        assert (m_h, h_y, h_h, zh) == (134, 150, 386, 259)
        assert (k["kZoneHeuresH"], k["kPluieBase"], k["kPluieTexteY"], k["kCourbeBas"]) == (360, 306, 312, 227)
        assert (k["kTempsX1"], k["kPiedY"], k["kNiveauH"], k["kAxeY"]) == (1150, 195, 40, 213)


@pytest.mark.parametrize("carte", CARTES)
def test_l_icone_de_la_carte_du_haut_entiere(carte):
    """La police des icônes ne rétrécit pas sur une petite carte : sa boîte garde la place d'une
    ligne entière (le nuage coupé des deux côtés sur la 7B, 31/12/2026), avant la température."""
    jetons = jetons_fenetre("meteo_popup.yaml", carte)
    police = re.search(r"IconeMeteo\.ttf\"\s+id: font_meteo_card\s+size: (\d+)", STYLES)
    assert police, "font_meteo_card introuvable"
    boite = re.search(r"x: (\d+)\s+y: 0\s+width: (.+)\s+height: (.+)\s+styles: style_transparent\s+scrollable: false\s+"
                      r"widgets:\s+- label: \{ id: meteo_maintenant_l2,", POPUP)
    assert boite, "boîte de l'icône introuvable"
    x, largeur, hauteur = (int(resoudre(v.strip(), jetons)) for v in boite.groups())
    # Une ligne de la police fait un pixel de plus que sa taille.
    assert min(largeur, hauteur) >= int(police.group(1)) + 1
    temperature = re.search(r"id: meteo_maintenant_temperature, .*?x: \"(.+?)\"", POPUP)
    assert temperature and x + largeur <= int(resoudre(temperature.group(1), jetons))
    assert hauteur == _cartes(jetons)[0][1] == geometrie_cpp(carte)["kMeteoHautH"]


@pytest.mark.parametrize("carte", CARTES)
def test_page_normale_dans_sa_zone(carte):
    """Page « Normale » (ADR-0087) : une carte du corps entier, la zone de tab5_meteo_normale.cpp
    dedans ; le thermomètre tient dans la largeur, la barre du jour dans la piste."""
    jetons = jetons_fenetre("meteo_popup.yaml", carte)
    k = constantes_cpp(CPP_NORMALE, carte)
    corps_h = int(jetons["corps_h"])
    assert _cartes(jetons)[3] == (0, corps_h)
    zy, zh = _zone("meteo_zone_normale", jetons)
    assert zh == k["kZoneNormaleH"] and zy >= 0 and zy + zh <= corps_h
    assert k["kPisteX"] > 0 and k["kPisteX"] + k["kPisteL"] < k["kL"]
    assert 0 < k["kJourH"] < k["kPisteH"] and k["kRepereY"] > 0
    if carte == "tab5":
        assert (zy, zh, k["kPisteX"], k["kPisteY"], k["kPisteH"]) == (8, 520, 56, 220, 26)


@pytest.mark.parametrize("carte", CARTES)
def test_cartes_des_details_dans_le_corps(carte):
    jetons = jetons_fenetre("meteo_popup.yaml", carte)
    corps_w, corps_h = int(jetons["corps_w"]), int(jetons["corps_h"])
    xs = [int(x) for x in re.findall(r'file: meteo_carte\.yaml, vars: \{ n: "\d", x: "(\d+)"', POPUP)]
    assert xs == [24, 329, 633, 938]
    m = re.search(r"  x: (.+)\n  y: (.+)\n  width: (.+)\n  height: (.+)\n", CARTE.replace("\r\n", "\n"))
    y, w, h = (int(resoudre(v.strip(), jetons)) for v in m.groups()[1:])
    places = [int(resoudre(m.group(1).replace("(x | int)", str(x)), jetons)) for x in xs]
    _p_y, p_h = _cartes(jetons)[2]
    assert y == p_h + 16 and y + h == corps_h, "sous la pluie dans l'heure, jusqu'au bas du corps"
    for a, b in zip(places, places[1:]):
        assert a + w < b, "cartes séparées"
    assert places[-1] + w <= 24 + corps_w
    if carte == "tab5":
        assert (places, y, w, h) == ([24, 329, 633, 938], 349, 288, 187)


def test_les_jours_ont_la_page_des_heures():
    """« N jours » reprend la page d'« Aujourd'hui » : mêmes cadres, donc mêmes marges et tailles."""
    script = lire("Tab5", "paquets", "tab5-meteo.yaml")
    for page in ("METEO_PAGE_JOUR", "METEO_PAGE_JOURS"):
        assert f"u.page[{page}] = id(meteo_page_jour);" in script
    assert "u.page[i] != u.page[page]" in CPP, "le conteneur commun ne doit pas être masqué par l'autre page"
