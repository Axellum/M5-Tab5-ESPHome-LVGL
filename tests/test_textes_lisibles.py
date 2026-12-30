# -*- coding: utf-8 -*-
"""Textes presque invisibles (analyse du 27/12/2026) : l'état « Hors ligne », le pourcentage
d'une lampe et le total de pluie se lisent dans tous les thèmes ; le réveil ne parle pas d'un
interrupteur que l'écran ne montre pas. Le calcul des couleurs et la coupe des noms sont testés
sur PC avec le vrai C++ : tools/test_tab5_socle.cpp (test_couleurs_lisibles, test_noms_longs)."""
import re

import gen_themes
import pytest

from tests.commun import CARTES, REPO, _jetons as jetons_resolus, charger, lire
from tests.test_geometrie_partagee import _largeur_roboto_22

LANGUES = ("de", "en", "es", "it", "nl", "tr")


def _apres(texte: str, debut: str, fin: str) -> str:
    return texte.split(debut, 1)[1].split(fin, 1)[0]


def test_hors_ligne_dans_le_gris_des_textes():
    tuiles = lire("Tab5", "ecran", "tab5_tuiles.cpp")
    bloc = _apres(tuiles, '} else if (est(s, "unavailable")', 'tr("Hors ligne")')
    assert "c_ligne = couleur_lisible_carte(UIColor.TEXT_DIM);" in bloc
    volet = lire("Tab5", "ecran", "tab5_tuiles_popups.cpp")
    assert "couleur = couleur_lisible_carte(UIColor.TEXT_DIM);" in _apres(
        volet, "if (etat_indisponible(e.brut)) {", 'tr("Hors ligne")')


def test_couleurs_de_lampe_et_de_pluie_rendues_lisibles():
    assert "couleur_lisible_carte(e.couleur)" in lire("Tab5", "ecran", "tab5_tuiles.cpp")
    meteo = lire("Tab5", "ecran", "tab5_meteo.cpp")
    for texte in ("pluie_total", "pluie_phrase"):
        appels = re.findall(rf"ui_text_color\(u\.{texte}, ([^;]*)\);", meteo)
        colores = [a for a in appels if "couleur_" in a]
        assert colores and all("couleur_lisible_carte(" in a for a in colores), texte


def test_fonds_des_lignes_essayes_en_cpp():
    """tools/test_tab5_socle.cpp essaie les couleurs sur les six fonds de couleur_lisible_carte.
    Les deux derniers, ceux d'une ligne de Lumières ou Volets, viennent des `formes:` des thèmes :
    sa table kFondsLignes en est la copie exacte."""
    lisible = _apres(lire("Tab5", "ecran", "tab5_tuiles.cpp"), "uint32_t couleur_lisible_carte(uint32_t c) {", "\n}")
    assert "UIColor.GLASS_HI, UIColor.GLASS_LO, UIColor.GLASS_HI_PAGE, UIColor.GLASS_LO_PAGE};" in lisible
    assert "g_tuiles_ui.lum_ligne[0]" in lisible
    assert "styles: style_clim_btn\n" in lire("Tab5", "ui_components", "piece_ligne.yaml")
    compiles, attendu = gen_themes.styles_compiles(), []
    for i, theme in enumerate(gen_themes.charger()):
        formes, fonds, dessine = gen_themes.formes_resolues(theme, compiles), [], False
        for mode in ("sombre", "clair"):
            for prop, role in (("bg_color", "GLASS_HI"), ("bg_grad_color", "GLASS_LO")):
                assert compiles["style_clim_btn"][prop] == ("role", role)
                forme = formes[mode].get("style_clim_btn", {}).get(prop)
                dessine = dessine or forme is not None
                genre, valeur = forme or ("role", role)
                fonds.append(theme.modes[mode][valeur] if genre == "role" else valeur)
        if dessine:
            attendu.append("{%d, {0x%06X, 0x%06X}, {0x%06X, 0x%06X}},  // %s" % (i, *fonds, theme.nom))
    table = _apres(lire("tools", "test_tab5_socle.cpp"), "constexpr FondsLigne kFondsLignes[] = {\n", "\n};")
    assert [ligne.strip() for ligne in table.splitlines()] == attendu


def test_une_lampe_sous_l_horloge_garde_sa_teinte():
    """La rangée est posée sur la page : la couleur y repart de celle de la lampe, pas de celle de
    la vue, déjà réglée pour une carte (quatre thèmes de fête ont l'une sombre et l'autre claire)."""
    element = _apres(lire("Tab5", "ecran", "tab5_tuiles.cpp"), "bool rangee_element(", "\n}")
    assert re.search(r"if \(z == RANGEE_HORLOGE && type == Type::LUM && e\.a_couleur && [^\n]*\)\n"
                     r"\s+out\.couleur = couleur_lisible_sur\(e\.couleur, &UIColor\.BG, 1, kContrasteGros\);", element)


def test_un_nom_trop_long_finit_par_des_points():
    """Appareils et pièces : le tampon de 24 octets les tranchait net."""
    tuiles = lire("Tab5", "ecran", "tab5_tuiles.cpp")
    assert "copier_nom(d.nom, " in tuiles and "copier_nom(m.pieces[r], " in tuiles
    assert "texte_glyphes_copier_nom(dst, kNom, " in _apres(tuiles, "void copier_nom(", "\n}")


@pytest.mark.parametrize("carte", CARTES)
def test_le_reveil_nomme_le_bouton_montre(carte):
    """La phrase cite le bouton par le mot qu'il affiche, dans les sept langues, et tient sur une
    ligne dans sa carte."""
    bouton, phrase = "Réveil éteint", "Touchez « Réveil éteint » pour l'activer"
    c_brut = lire("Tab5", "socle", "alarm_clock.cpp").encode().decode("unicode_escape").encode("latin-1", "ignore")
    assert phrase in c_brut.decode("utf-8", "ignore") and bouton in phrase
    popup = lire("Tab5", "ui_components", "alarm_popup.yaml")
    assert re.search(r'id: lbl_alarm_next_sub, [^\n]*width: "\$\{ demi_w \| int - 32 \}"', popup)
    place = int(jetons_resolus(carte)["demi_w"]) - 32
    assert _largeur_roboto_22(phrase) <= place
    for langue in LANGUES:
        textes = charger("Tab5", "lang", f"{langue}.yaml")
        assert textes[bouton] in textes[phrase], langue
        assert _largeur_roboto_22(textes[phrase]) <= place, (langue, carte)


def test_tester_ne_dit_pas_d_activer_le_reveil():
    """La sonnerie d'essai, réveil éteint, affichait la phrase qui dit comment l'activer."""
    assert re.search(r"id\(alarm_ring_sub\) = t\.is_valid\(\) && g_alarm_cfg\.enabled \? alarm_next_detail",
                     lire("Tab5", "paquets", "tab5-alarm.yaml"))


def test_un_seul_mot_pour_un_volet_qui_bouge():
    """La liste des volets disait « Mouvement » et le grand état, à côté, « En mouvement »."""
    textes = "".join(p.read_text(encoding="utf-8") for p in sorted((REPO / "Tab5" / "ecran").glob("tab5_tuiles*.cpp")))
    mots = re.findall(r'\btr\("([^"\n]*[Mm]ouvement[^"\n]*)"\)', textes)
    assert len(mots) >= 3 and set(mots) == {"Mouvement"}
