# -*- coding: utf-8 -*-
"""Ce qui est posé sur la page nue se lit en clair dans les 32 thèmes (28/12/2026) : la rangée
sous l'horloge, les icônes d'état, l'alerte de froid. Les couleurs elles-mêmes sont testées sur
PC avec le vrai C++ : tools/test_tab5_socle.cpp (test_page_lisible)."""
import re

from tests.commun import REPO, lire


def _apres(texte: str, debut: str, fin: str) -> str:
    return texte.split(debut, 1)[1].split(fin, 1)[0]


def test_la_rangee_sous_l_horloge():
    """Celle du cadre Ok Nabu, posée sur une carte, garde ses couleurs."""
    rangee = lire("Tab5", "ecran", "tab5_rangee.cpp")
    assert "const bool page = d.z == RANGEE_HORLOGE;" in rangee
    for fonction, champ in (("couleur_icone_page", "couleur"), ("couleur_lisible_page", "couleur_texte")):
        assert f"page ? {fonction}(e[i].{champ}) : e[i].{champ}" in rangee


def test_la_regle_essayee_sur_pc_est_celle_de_l_ecran():
    theme = lire("Tab5", "ecran", "tab5_theme.cpp")
    assert "return s_page_foncee ? couleur_icone_sur_page(UIColor, c) : c;" in theme


def test_les_icones_d_etat_et_les_plantes():
    """Wi-Fi, téléphone, PC, réveil, batterie, soleil, plantes : jamais la couleur brute."""
    cartes, zones = lire("Tab5", "ecran", "tab5_cards.cpp"), lire("Tab5", "ecran", "tab5_zones.cpp")
    assert "set_icon_page_ui(slots[s].icon_lbl," in cartes and "set_icon_page_ui(icon_pc," in cartes
    assert "set_icon_page_ui(icone, batterie_couleur());" in zones
    assert "set_icon_page_ui(icone, solaire_couleur(s_solaire));" in zones
    reveil = _apres(lire("Tab5", "ecran", "alarm_render.cpp"), "void alarm_render_status_icon(", "\n}")
    assert reveil.count("set_icon_page_ui(icon, ") == 2 and "ui_text_color(" not in reveil
    paquets = "".join(p.read_text(encoding="utf-8") for p in sorted((REPO / "Tab5" / "paquets").glob("*.yaml")))
    appels = re.findall(r"(set_icon_\w+)\(id\(icon_phone\)", paquets)
    assert appels and set(appels) == {"set_icon_page_ui"}
    # Celle du Wi-Fi se peint par liaison_peindre_ui() (tests/test_icone_liaison.py).
    assert re.findall(r"(\w+)\(id\(icon_wifi\)", paquets) == ["liaison_peindre_ui"] * 2
    assert "set_icon_page_ui(icon, " in _apres(cartes, "void liaison_peindre_ui(lv_obj_t* icon, bool wifi) {", "\n}")


def test_previsions_perimees_et_nom_de_la_piece():
    """Relecture : posés sur la page eux aussi. Le nom de la pièce seulement quand la grande carte
    de « Journée » est coupée et descend ; sinon il est sur elle."""
    previsions = _apres(lire("Tab5", "ecran", "tab5_forecast.cpp"), "void previsions_fraicheur_tick(", "\n}")
    assert "couleur_icone_page(UIColor.WARNING)" in previsions and "couleur_lisible_page(UIColor.TEXT_DIM)" in previsions
    assert "previsions_fraicheur_tick(" in lire("Tab5", "paquets", "tab5-themes.yaml"), "repeintes avec le thème"
    journee = lire("Tab5", "ecran", "tab5_interface_journee.cpp")
    assert "s_piece_page ? couleur_lisible_page(UIColor.INFO, kContrasteGros) : UIColor.INFO" in journee
    assert "s_piece_page = coupee;" in _apres(journee, "void interface_carte(", "\n}")
    assert "couleur_piece();" in _apres(journee, "void journee_theme() {", "\n}")


def test_l_alerte_de_froid():
    """Repeinte au changement de thème, et quand « Fond de l'horloge » change ce qu'elle a derrière elle."""
    froid = lire("Tab5", "ecran", "tab5_froid.cpp")
    assert "ui_text_color(ui().alerte_icone, couleur_alerte_horloge())" in froid
    assert "couleur_alerte();" in _apres(froid, "void froid_rejouer_theme() {", "\n}")
    theme = lire("Tab5", "ecran", "tab5_theme.cpp")
    assert "return s_page_foncee ? UIHorloge.ERROR : UIColor.ERROR;" in theme, "avec un fond, celui de la tuile"
    assert "return s_horloge_page != avant || s_page_foncee;" in _apres(theme, "bool theme_horloge_fond(bool fond) {", "\n}")


def test_une_valeur_trop_longue_a_toute_la_largeur_du_quart():
    """« Journée » sur la 7B : « Schließen » et « Confirmer ? » ne tiennent pas à côté de l'icône."""
    cases = _apres(lire("Tab5", "ecran", "tab5_tuiles_cases.cpp"), "void peindre(const Case& c", "\n}")
    assert "const bool seule = m.valeur_dabord && !tient && hv + kInterligne + hi <= h;" in cases
    assert "if (seule) l_valeur = w - 2 * m.marge;" in cases
    assert "ui_x(c.valeur, seule ? m.marge : x_texte(m));" in cases, "et elle revient à sa place"
    assert "ui_texte_coupe(c.valeur, v.ligne, l_valeur);" in cases
