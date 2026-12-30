"""Accueil au démarrage, météo ou appareils (ADR-0089) : le départ ne change rien, le mode
appareils revient au démarrage, au réveil et sur « Home », avec les alertes."""
import re
from pathlib import Path

RACINE = Path(__file__).resolve().parents[1]


def _lire(*chemin):
    return RACINE.joinpath(*chemin).read_text(encoding="utf-8")


def _fonction(source, signature):
    debut = source.index(signature)
    return source[debut:source.index("\n}\n", debut)]


def test_meteo_au_depart_et_garde_en_memoire():
    bloc = _lire("Tab5", "paquets", "tab5-ha-controls.yaml").split("id: tab5_accueil\n", 1)[1].split("\nswitch:", 1)[0]
    assert 'initial_option: "Weather"' in bloc and "restore_value: true" in bloc
    assert "accueil_regler(i == 1);" in bloc
    assert "bool accueil_appareils = false;" in _lire("Tab5", "ecran", "tab5_central.h")


def test_revient_au_reveil_avant_que_lvgl_reprenne():
    for fichier in ("tab5-hardware.yaml", "carte-waveshare-7b.yaml"):
        allumage = _lire("Tab5", "paquets", fichier).split("on_turn_on:", 1)[1]
        # Juste après le script, qui attend 120 ms avant lvgl.resume (test_dalle_nuit.py).
        assert re.search(r"- script\.execute: tab5_dalle_rallumer\n(\s+#.*\n)*\s+- lambda: 'accueil_reveil\(\);'",
                         allumage), fichier
    tuiles = _lire("Tab5", "ecran", "tab5_tuiles.cpp")
    assert "if (s_charge && g_central_ctx.accueil_appareils)" in _fonction(tuiles, "void accueil_reveil()")


def test_revient_au_demarrage_sans_l_on_boot():
    tuiles = _fonction(_lire("Tab5", "ecran", "tab5_tuiles.cpp"), "void tuiles_appliquer_ui()")
    assert "if (s_accueil_attente && !aucun_appareil()) accueil_montrer(false);" in tuiles
    assert "accueil_" not in _lire("tab5-ha-hmi.yaml")
    # Les panneaux de la carte centrale sont connus avant la première image.
    script = _lire("Tab5", "paquets", "tab5-tuiles.yaml").split("- id: tab5_tuiles_ui\n", 1)[1]
    pose = script.split("u.titre = id(lbl_page_title);", 1)[1].split("u.bouton_ha =", 1)[0]
    # Sans condition : « Appareils » peut être choisi pendant l'attente de Home Assistant.
    assert "if (" not in pose
    on_boot = _lire("tab5-ha-hmi.yaml")
    lignes = [ligne.strip() for ligne in pose.splitlines() if "g_central_ctx." in ligne]
    assert len(lignes) == 8 and all(ligne in on_boot for ligne in lignes)


def test_le_haut_reste_celui_de_l_accueil():
    central = _lire("Tab5", "ecran", "tab5_central.cpp")
    assert "return ctx.ha_mode && ctx.accueil_appareils;" in central
    actifs = _fonction(central, "static bool central_panel_is_active(")
    assert "{!ctx.planning_off, ctx.has_rain, ctx.has_mf_alerts, ctx.has_info," in actifs, "rien ne sort de la carte"
    assert "titre_en_rotation(ctx)};" in actifs
    zone = _fonction(_lire("Tab5", "ecran", "tab5_piece_climat.cpp"), "int piece_montree()")
    assert "if (g_central_ctx.accueil_appareils) return -1;" in zone, "températures de l'accueil"
    # La tuile − / + suit la clim de la pièce, comme en mode appareils (ADR-0040).
    piece = _fonction(_lire("Tab5", "ecran", "tab5_tuiles.cpp"), "int tuiles_piece_mode_ha()")
    assert "accueil_appareils" not in piece
    assert "central_a_l_accueil() && texte.size() > 0" in _lire("Tab5", "paquets", "tab5-assist.yaml")
    scripts = _lire("Tab5", "paquets", "tab5-scripts.yaml")
    assert scripts.count("central_panneaux_a_l_ecran()") == 3, "tour, tap et acquittement"


def test_entree_meteo_du_menu():
    roue = _lire("Tab5", "ecran", "tab5_roue_navigation.cpp")
    assert "if (e == Ecran::METEO) return !zone_absente(Zone::METEO);" in _fonction(roue, "bool propose(")
    # Seulement l'entrée : « Aller à l'écran » ouvre toujours la fenêtre.
    zones = _lire("Tab5", "ecran", "tab5_zones.cpp")
    assert "Zone::METEO" not in _fonction(zones, "bool ecran_sans_zone(")


def test_previsions_perimees_suit_tout_de_suite():
    tick = ("if (g_central_ctx.ha_mode) previsions_fraicheur_tick(id(previsions_perimees), "
            "id(lbl_previsions_perimees));")
    for fichier, avant in (("tab5-ha-controls.yaml", "accueil_regler(i == 1);"),
                           ("tab5-hardware.yaml", "accueil_reveil();"),
                           ("carte-waveshare-7b.yaml", "accueil_reveil();")):
        suite = _lire("Tab5", "paquets", fichier).split(f"- lambda: '{avant}'\n", 1)[1]
        assert re.match(r"(\s+#.*\n)*\s+- lambda: '" + re.escape(tick) + "'", suite), fichier


def test_nom_de_la_piece_avec_l_interface_alertes():
    """Une ligne du tour, en tête : jamais au rythme du rotateur de la carte masquée."""
    interface = _lire("Tab5", "ecran", "tab5_interface.cpp")
    imposee = _fonction(interface, "bool ligne_imposee(")
    assert imposee.index("nom_dans_le_tour()") < imposee.index("lv_obj_is_hidden(u.titre_cadre)")
    assert "{ligne_piece, ligne_pluie, ligne_planning, ligne_info, ligne_vigilance}" in interface
    assert "s_e->suite = 0;" in _fonction(interface, "void interface_page_changee()")
    assert "interface_page_changee();" in _fonction(_lire("Tab5", "ecran", "tab5_tuiles.cpp"), "void accueil_montrer(")
