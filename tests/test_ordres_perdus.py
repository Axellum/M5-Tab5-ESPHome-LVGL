"""Home Assistant absent, une commande touchée est perdue : l'écran n'en montre pas l'effet.

Pas de rejeu non plus : une lampe ou un volet qui bouge seul après une coupure serait pire.
La musique a son propre essai (tools/test_lecteur.cpp).
"""
import re

from tests.commun import REPO, source

COMPOSANTS = REPO / "Tab5" / "ui_components"


def _corps(texte, signature):
    """Le corps de la fonction, jusqu'à son accolade fermante en début de ligne."""
    debut = texte.index(signature + " {")
    return texte[debut:texte.index("\n}\n", debut)]


def test_scene_sans_ok_ni_confirmation():
    corps = _corps(source("tab5_tuiles.cpp").read_text(encoding="utf-8"),
                   "void tuiles::tuile_appui_piece(int r, int t, bool long_appui)")
    garde = corps.index("if (ha_injoignable()) return;")
    # Les fenêtres s'ouvrent encore ; ni « Confirmer ? » ni « OK » ne s'arment.
    assert corps.rindex("ouvrir_fenetre(") < garde
    assert garde < corps.index("minuterie_armer(s_confirmation") < corps.index("minuterie_armer(s_ok")


def test_volet_reprend_sa_position():
    corps = _corps(source("tab5_tuiles_popups.cpp").read_text(encoding="utf-8"),
                   "bool popup_volet_envoyer_position()")
    garde = corps[corps.index("if (ha_injoignable()) {"):corps.index("vol_position_connue(")]
    # La position demandée juste avant la coupure est oubliée aussi.
    assert "volet_doigt_oublier();" in garde and "return false;" in garde
    assert corps.index("ha_injoignable()") < corps.index("s_pv.cible = true;")


def test_volet_sans_retour_garde_son_sens():
    corps = _corps(source("tab5_tuiles.cpp").read_text(encoding="utf-8"),
                   "void envoyer_tuile(int r, int t, const char* action)")
    assert corps.index("if (ha_injoignable()) return;") < corps.index("envoyer(tuile_cle(") < corps.index("e.sens =")


def test_redemarrage_de_ha_non_montre():
    console = (COMPOSANTS / "console_sys.yaml").read_text(encoding="utf-8")
    garde = console.index("&& !ha_injoignable()) {")
    assert garde < console.index('tr("Redémarrage...")') < console.index("esphome.tab5_redemarrage_ha_confirme\n", garde)


def test_absent_des_le_demarrage_de_la_tablette():
    """Après une heure sans HA la tablette redémarre : HA jamais venu compte aussi comme absent."""
    corps = _corps(source("tab5_journal.cpp").read_text(encoding="utf-8"), "bool ha_injoignable()")
    assert re.search(r"#ifdef USE_HOST\n\s*if \(!s_ha_client_venu\) return false;[^\n]*\n#endif", corps)


def test_luminosite_reprend_celle_de_la_lampe():
    corps = _corps(source("tab5_tuiles_popups.cpp").read_text(encoding="utf-8"), "void popup_lumiere_relacher()")
    assert "if (ha_injoignable()) popup_lumiere_arc();" in corps
    popup = (COMPOSANTS / "light_popup.yaml").read_text(encoding="utf-8")
    arc = popup[popup.index("id: arc_light_brightness"):popup.index("id: lbl_light_brightness_val")]
    assert "on_release:" in arc and "popup_lumiere_relacher();" in arc
    bouton = (COMPOSANTS / "light_level_btn.yaml").read_text(encoding="utf-8")
    assert bouton.index("if (ha_injoignable()) return;") < bouton.index("lv_arc_set_value(")


def test_serveur_ia_sans_envoye():
    corps = _corps(source("tab5_serveur_ia.cpp").read_text(encoding="utf-8"),
                   "void serveur_ia_action_touchee(int i)")
    assert corps.index("ha_injoignable()) return;") < corps.index("delai_armer(s_confirmation")
    assert corps.index("ha_injoignable()) return;") < corps.index("delai_armer(s_envoye")


def test_mode_de_l_assistant_inchange():
    texte = source("tab5-assist.yaml").read_text(encoding="utf-8")
    script = texte[texte.index("- id: tab5_set_assist_mode"):]
    garde = script.index("discussion == id(conversation_mode) || !ha_injoignable();")
    assert garde < script.index("id: conversation_mode\n") < script.index("esphome.tab5_mode_assistant")
    assert garde < script.index("highlight_button_border(")
