# -*- coding: utf-8 -*-
"""Icône de liaison du bandeau : Wi-Fi présent, Home Assistant arrêté, elle restait verte
(27/12/2026). Elle change de dessin en plus de la couleur, pour rester lisible sans distinguer
le vert de l'orange."""
import re

from tests.commun import lire


def _apres(texte: str, debut: str, fin: str) -> str:
    return texte.split(debut, 1)[1].split(fin, 1)[0]


def test_orange_et_autre_dessin_quand_home_assistant_ne_repond_pas():
    cartes = lire("Tab5", "ecran", "tab5_cards.cpp")
    corps = _apres(cartes, "void liaison_peindre_ui(lv_obj_t* icon, bool wifi) {", "\n}")
    assert "const bool sans_ha = wifi && ha_injoignable();" in corps
    assert "!wifi ? UIColor.INACTIVE : (sans_ha ? UIColor.WARNING : UIColor.SUCCESS)" in corps
    assert "ui_text(icon, glyphe_liaison(sans_ha));" in corps
    # wifi-alert quand Home Assistant ne répond pas, wifi sinon : pas l'inverse.
    glyphe = _apres(cartes, "const char* glyphe_liaison(bool sans_ha) {", "\n}")
    assert re.findall(r'(if \(sans_ha\) )?return "(.+)";', glyphe) == [
        ("if (sans_ha) ", "\\U000F16B5"), ("", "\\U000F05A9")]


def test_repeinte_selon_le_wifi():
    diagnostics = " ".join(lire("Tab5", "paquets", "tab5-sensors-diagnostics.yaml").split())
    assert ("wifi.connected: then: - lambda: 'liaison_peindre_ui(id(icon_wifi), true);' "
            "else: - lambda: 'liaison_peindre_ui(id(icon_wifi), false);'") in diagnostics
