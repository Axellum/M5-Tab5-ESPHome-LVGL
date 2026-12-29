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
    assert bouton.index("!appui_parti() && !ha_injoignable()") < bouton.index("lv_arc_set_value(")


def test_serveur_ia_sans_envoye():
    corps = _corps(source("tab5_serveur_ia.cpp").read_text(encoding="utf-8"),
                   "void serveur_ia_action_touchee(int i)")
    assert corps.index("ha_injoignable()) return;") < corps.index("delai_armer(s_confirmation")
    assert corps.index("ha_injoignable()) return;") < corps.index("delai_armer(s_envoye")


def test_mode_de_l_assistant_inchange():
    texte = source("tab5-assist.yaml").read_text(encoding="utf-8")
    script = texte[texte.index("- id: tab5_set_assist_mode"):]
    garde = script.index("discussion == id(conversation_mode) || !ha_injoignable() || zone_absente(Zone::DISCUSSION);")
    assert garde < script.index("id: conversation_mode\n") < script.index("esphome.tab5_mode_assistant")
    assert garde < script.index("highlight_button_border(")


def test_clim_et_tuile_moins_plus_ne_bougent_pas():
    clim = source("tab5_clim.cpp").read_text(encoding="utf-8")
    assert 'bool vue_sans_ordre() { return champ_vue(ChampClim::MODE) == "unavailable" || ha_injoignable(); }' in clim
    for signature in ("void ordre_vue(ChampClim c, const std::string& v)", "void consigne_geste(float t)"):
        corps = _corps(clim, signature)
        assert corps.index("if (vue_sans_ordre()) return;") < corps.index("ordre_donner(")
    corps = _corps(clim, "void clim_ref_pas(const ClimRef& ref, int sens)")
    assert corps.index("if (ha_injoignable()) return;") < corps.index("ordre_donner(")
    # Rien du tout, débounce compris : rendre la même consigne en faisait encore un ordre, et
    # démarré sans Home Assistant l'écran affichait les 20 ° par défaut (29/12/2026).
    corps = _corps(clim, "void clim_carte_pas(int sens)")
    assert corps.index("ha_injoignable()) return;") < corps.index("blueprint_consigne_ordre(t);") < corps.index("debounce_blueprint();")
    assert "popup_consigne_ui(vue_consigne(), false);" in _corps(clim, "void clim_popup_relacher()")
    popup = (COMPOSANTS / "climate_popup.yaml").read_text(encoding="utf-8")
    assert popup.index("clim_popup_consigne(x);") < popup.index("on_release:") < popup.index("clim_popup_relacher();")
    # Le volume de la tablette, lui, se règle sans Home Assistant.
    corps = _corps(source("tab5_reglables.cpp").read_text(encoding="utf-8"), "void reglables_pas(int sens)")
    assert corps.index("Sorte::TABLETTE") < corps.index("if (en.sorte != Sorte::HA || ha_injoignable()) return;")
    assert corps.index("ha_injoignable()") < corps.index("s_ordres[en.i].donner(")


def test_la_demo_se_presente_comme_home_assistant():
    """Sinon, sur une vraie tablette, un appui pendant la démo ne ferait plus rien."""
    demo = (REPO / "tools" / "demo" / "demo_pusher.py").read_text(encoding="utf-8")
    assert 'noise_psk=key, client_info="Home Assistant (demo Tab5)")' in demo
    # Mais l'adresse des pochettes et des caméras reste celle du vrai Home Assistant.
    api = (REPO / "Tab5" / "paquets" / "tab5-api-logic.yaml").read_text(encoding="utf-8")
    garde = api.index('client_info.find("demo Tab5") == std::string::npos')
    assert garde < api.index("lecteur_hote_ha(client_address)") < api.index("cameras_hote_ha(client_address)")
