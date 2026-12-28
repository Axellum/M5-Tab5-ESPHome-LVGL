"""Aucune zone redessinée ne tombe sur la taille qui bloque le PPA de l'ESP32-P4.

La rotation matérielle d'une zone peut, rarement, ne jamais signaler sa fin quand son dernier
morceau est petit (défaut matériel DIG-734). Le contournement d'ESP-IDF 6.1.1
(components/esp_driver_ppa/src/ppa_srm.c) couvre les morceaux de moins de 1536 bits, pas celui
de 1536 bits exactement, qui bloque aussi d'après
https://github.com/espressif/esp-idf/issues/19462. ESPHome attend cette fin sans limite :
l'écran se figerait, puis le chien de garde redémarrerait la tablette.

`draw_rounding` (Tab5/paquets/tab5-styles.yaml) impose la taille des zones : ce test refait le
calcul d'ESP-IDF sur toutes les zones possibles des deux écrans. Il ne prouve pas que la
tablette ne se fige plus, seulement que cette taille n'arrive plus.
"""
from __future__ import annotations

import re
from pathlib import Path

import pytest

RACINE = Path(__file__).resolve().parents[1]
STYLES = RACINE / "Tab5" / "paquets" / "tab5-styles.yaml"
GEOMETRIES = ["geometrie-tab5.yaml", "geometrie-waveshare-7b.yaml"]
SEUIL_BITS = 12 * 128  # profondeur de la file du DMA2D
BITS_PAR_PIXEL = 16  # RGB565


def arrondi() -> int:
    trouves = re.findall(r"^  draw_rounding: (\d+)$", STYLES.read_text(encoding="utf-8"), re.M)
    assert len(trouves) == 1, "draw_rounding attendu une seule fois dans tab5-styles.yaml"
    return int(trouves[0])


def ecran(nom: str) -> tuple[int, int]:
    texte = (RACINE / "Tab5" / "paquets" / nom).read_text(encoding="utf-8")
    largeur = re.search(r'^  carte_ecran_l: "(\d+)"', texte, re.M)
    hauteur = re.search(r'^  carte_ecran_h: "(\d+)"', texte, re.M)
    assert largeur and hauteur, nom
    return int(largeur[1]), int(hauteur[1])


def bloque(largeur: int, hauteur: int, quart_de_tour: bool) -> bool:
    """Vrai si ESP-IDF 6.1.1 laisse passer un dernier morceau de 1536 bits exactement.

    En RGB565 sur une puce v1.x : colonnes de 64 pixels, blocs de 16 lignes, largeur et hauteur
    échangées pour une rotation de 90 ou 270 degrés.
    """
    l, h = (hauteur, largeur) if quart_de_tour else (largeur, hauteur)
    if l <= 64 and h <= 16:
        return False  # un seul morceau : le cas ne se pose pas
    return (l % 64 or 64) * (h % 16 or 16) * BITS_PAR_PIXEL == SEUIL_BITS


def tailles_bloquantes(pas: int, dim: tuple[int, int], quart_de_tour: bool) -> list[tuple[int, int]]:
    return [
        (l, h)
        for l in range(pas, dim[0] + 1, pas)
        for h in range(pas, dim[1] + 1, pas)
        if bloque(l, h, quart_de_tour)
    ]


@pytest.mark.parametrize("quart_de_tour", [True, False], ids=["90-270", "180"])
@pytest.mark.parametrize("nom", GEOMETRIES)
def test_aucune_zone_ne_bloque_le_ppa(nom: str, quart_de_tour: bool) -> None:
    dim = ecran(nom)
    # Sans quoi l'arrondi ferait déborder une zone du bord droit ou du bas.
    assert dim[0] % arrondi() == 0 and dim[1] % arrondi() == 0
    # L'écran en paysage, puis en portrait (le flipper).
    for d in (dim, dim[::-1]):
        assert tailles_bloquantes(arrondi(), d, quart_de_tour) == []


def test_le_calcul_retrouve_le_defaut() -> None:
    """Avec l'arrondi d'ESPHome par défaut (2), des tailles bloquantes existent bien."""
    assert (166, 80) in tailles_bloquantes(2, (1280, 720), True)  # reste de 16 x 6 pixels
    assert tailles_bloquantes(4, (1280, 720), True)
