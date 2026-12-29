# -*- coding: utf-8 -*-
"""En clair, l'heure et la date se lisent sans « Fond de l'horloge », son réglage de départ
(28/12/2026). Le choix de la palette est testé sur PC avec le vrai C++ :
tools/test_tab5_socle.cpp (test_horloge_lisible)."""
from tests.commun import lire


def _apres(texte: str, debut: str, fin: str) -> str:
    return texte.split(debut, 1)[1].split(fin, 1)[0]


def test_le_reglage_repeint_l_heure():
    reglage = _apres(lire("Tab5", "paquets", "tab5-ha-controls.yaml"), "id: tab5_horloge_fond", "- platform:")
    assert "if (theme_horloge_fond(x" in reglage and ")) id(tab5_theme_repeindre).execute();" in reglage


def test_une_seule_ecriture_de_la_palette_de_l_horloge():
    """Le thème, le mode et le réglage passent par la même fonction."""
    theme = lire("Tab5", "ecran", "tab5_theme.cpp")
    assert theme.count("UIHorloge = ") == 1
    choisir = _apres(theme, "bool theme_selectionner(", "\n}")
    assert choisir.index("s_clair = clair;") < choisir.index("horloge_palette();")
    assert "horloge_palette();" in _apres(theme, "bool theme_horloge_fond(bool fond) {", "\n}")


def test_la_date_suit_l_heure():
    assert "lv_color_hex(couleur_lisible_horloge(col_date))" in lire("Tab5", "ecran", "tab5_services.cpp")


def test_les_interfaces_sans_tuile_d_horloge():
    """« Alertes » et « Journée » posent l'heure sur la page, même avec le fond allumé."""
    reglage = _apres(lire("Tab5", "paquets", "tab5-ha-controls.yaml"), "id: tab5_horloge_fond", "- platform:")
    assert "theme_horloge_fond(x && !interface_grande())" in reglage
    decors = _apres(lire("Tab5", "paquets", "tab5-interface.yaml"), "- id: tab5_interface_decors", "- id: tab5_interface_ui")
    assert "theme_horloge_fond(id(tab5_horloge_fond).state && !interface_grande())" in decors
