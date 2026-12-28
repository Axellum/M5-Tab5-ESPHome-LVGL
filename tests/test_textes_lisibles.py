# -*- coding: utf-8 -*-
"""Textes presque invisibles (analyse du 27/12/2026) : l'état « Hors ligne », le pourcentage
d'une lampe et le total de pluie se lisent dans tous les thèmes ; le réveil ne parle pas d'un
interrupteur que l'écran ne montre pas. Le calcul des couleurs et la coupe des noms sont testés
sur PC avec le vrai C++ : tools/test_tab5_socle.cpp (test_couleurs_lisibles, test_noms_longs)."""
import re

import yaml
from tests.commun import REPO, lire
from tests.test_themes import _contraste, gen_themes


def _apres(texte: str, debut: str, fin: str) -> str:
    return texte.split(debut, 1)[1].split(fin, 1)[0]


def test_hors_ligne_dans_le_gris_des_textes():
    tuiles = lire("Tab5", "ecran", "tab5_tuiles.cpp")
    bloc = _apres(tuiles, '} else if (est(s, "unavailable")', 'tr("Hors ligne")')
    assert "c_ligne = couleur_lisible_carte(UIColor.TEXT_DIM);" in bloc
    volet = lire("Tab5", "ecran", "tab5_tuiles_popups.cpp")
    assert "couleur = couleur_lisible_carte(UIColor.TEXT_DIM);" in _apres(volet, "if (etat_indisponible(e.brut)) {", 'tr("Hors ligne")')


def test_couleurs_de_lampe_et_de_pluie_rendues_lisibles():
    assert "couleur_lisible_carte(e.couleur)" in lire("Tab5", "ecran", "tab5_tuiles.cpp")
    meteo = lire("Tab5", "ecran", "tab5_meteo.cpp")
    for texte in ("pluie_total", "pluie_phrase"):
        for ligne in re.findall(rf"ui_text_color\(u\.{texte}, (.*)\);", meteo):
            if "couleur_" in ligne:
                assert "couleur_lisible_carte(" in ligne, ligne


def test_textes_poses_sur_la_page_nue():
    """Rangée sous l'horloge, date et icônes du haut à gauche : sur la page, pas sur une carte.
    Quatre thèmes de fête ont, en clair, l'une sombre et l'autre claire."""
    rangee = lire("Tab5", "ecran", "tab5_rangee.cpp")
    assert "couleur_lisible_page(e[i].couleur, cible)" in rangee
    assert "couleur_lisible_page(e[i].couleur_texte, kContrasteTexte)" in rangee
    assert "const bool page = d.z == RANGEE_HORLOGE;" in rangee
    # La couleur de la lampe y repart de l'état : celle de la vue est déjà ajustée pour une carte.
    assert re.search(r"if \(z == RANGEE_HORLOGE && type == Type::LUM && [^\n]*\) out\.couleur = e\.couleur;",
                     lire("Tab5", "ecran", "tab5_tuiles.cpp"))
    assert "lv_color_hex(couleur_lisible_horloge(col_date))" in lire("Tab5", "ecran", "tab5_services.cpp")
    # Plantes, batterie, soleil, PC, réveil : par set_icon_page_ui, jamais la couleur brute.
    cartes, zones = lire("Tab5", "ecran", "tab5_cards.cpp"), lire("Tab5", "ecran", "tab5_zones.cpp")
    assert ("color == UIColor.INACTIVE ? color : couleur_lisible_page(color, kContrasteGros)"
            in _apres(cartes, "void set_icon_page_ui(lv_obj_t* icon, uint32_t color) {", "\n}"))
    assert "set_icon_page_ui(slots[s].icon_lbl," in cartes and "set_icon_page_ui(icon_pc," in cartes
    assert "set_icon_page_ui(icone, batterie_couleur());" in zones
    assert "set_icon_page_ui(icone, solaire_couleur(s_solaire));" in zones
    assert "set_icon_page_ui(icon, armed" in lire("Tab5", "ecran", "alarm_render.cpp")
    paquets = "".join(p.read_text(encoding="utf-8") for p in sorted((REPO / "Tab5" / "paquets").glob("*.yaml")))
    appels = re.findall(r"(set_icon_\w+)\(id\(icon_phone\)", paquets)
    assert appels and set(appels) == {"set_icon_page_ui"}
    assert re.findall(r"(\w+)\(id\(icon_wifi\)", paquets) == ["liaison_peindre_ui"] * 2
    assert "set_icon_page_ui(icon, " in _apres(cartes, "void liaison_peindre_ui(lv_obj_t* icon, bool wifi) {", "\n}")


def test_icone_de_liaison_dit_que_home_assistant_ne_repond_pas():
    """Wi-Fi présent, Home Assistant arrêté : l'icône restait verte (27/12/2026). Elle change de
    dessin en plus de la couleur, pour rester lisible sans distinguer le vert de l'orange."""
    cartes = lire("Tab5", "ecran", "tab5_cards.cpp")
    corps = _apres(cartes, "void liaison_peindre_ui(lv_obj_t* icon, bool wifi) {", "\n}")
    assert "const bool sans_ha = wifi && ha_injoignable();" in corps
    assert "!wifi ? UIColor.INACTIVE : (sans_ha ? UIColor.WARNING : UIColor.SUCCESS)" in corps
    assert "ui_text(icon, glyphe_liaison(sans_ha));" in corps
    # wifi-alert quand Home Assistant ne répond pas, wifi sinon : pas l'inverse.
    glyphe = _apres(cartes, "const char* glyphe_liaison(bool sans_ha) {", "\n}")
    assert re.findall(r'(if \(sans_ha\) )?return "(.+)";', glyphe) == [
        ("if (sans_ha) ", "\\U000F16B5"), ("", "\\U000F05A9")]


def test_le_fond_de_l_horloge_repeint_l_heure():
    """Sans fond, l'heure est sur la page : changer le réglage change la palette, donc repeint."""
    reglage = _apres(lire("Tab5", "paquets", "tab5-ha-controls.yaml"), "id: tab5_horloge_fond", "- platform:")
    assert "if (theme_horloge_fond(x)) id(tab5_theme_repeindre).execute();" in reglage
    theme = lire("Tab5", "ecran", "tab5_theme.cpp")
    assert theme.count("UIHorloge = palette_horloge(THEMES[s_theme], s_clair, s_horloge_fond);") == 2
    reglage_cpp = _apres(theme, "bool theme_horloge_fond(bool fond) {", "\n}")
    # Le nouveau réglage d'abord, la palette ensuite : à l'envers, l'heure garde l'ancienne.
    assert reglage_cpp.index("s_horloge_fond = fond;") < reglage_cpp.index("UIHorloge = palette_horloge(")
    assert "return s_clair;" in reglage_cpp
    assert "return s_horloge_fond ? c : couleur_lisible_page(c, kContrasteGros);" in theme


def test_en_sombre_le_fond_de_l_horloge_ne_change_aucune_couleur():
    """theme_horloge_fond() ne repeint pas en sombre : vrai tant que la date et l'alerte de froid
    s'y lisent sur la page sans correction."""
    roles = ("SUCCESS", "ALERT_DATE_YELLOW", "ALERT_DATE_ORANGE", "ALERT_DATE_RED", "TEXT_DIM", "ERROR")
    faibles = []
    for theme in gen_themes.charger():
        sombre = theme.modes["sombre"]
        faibles += [f"{theme.nom} : {role}" for role in roles
                    if _contraste(sombre[role], sombre["BG"]) < 3.2]
    assert not faibles, faibles


def test_l_horloge_avec_son_fond_se_lit():
    """En clair, sur la tuile que le thème dessine (`formes:`) : l'heure, la date, l'alerte de froid."""
    compiles = gen_themes.styles_compiles()
    faibles = []
    for theme in gen_themes.charger():
        zone = theme.modes["sombre" if "horloge" in theme.zones else "clair"]
        forme = gen_themes.formes_resolues(theme, compiles)["clair"].get("style_horloge_page", {})
        for prop, role in (("bg_color", "GLASS_HI_PAGE"), ("bg_grad_color", "GLASS_LO_PAGE")):
            valeur = forme[prop][1] if prop in forme else role
            fond = valeur if isinstance(valeur, int) else zone[valeur]
            for texte, minimum in (("TEXT_SOFT", 4.5), ("SUCCESS", 3.0), ("ERROR", 3.0)):
                if _contraste(zone[texte], fond) < minimum:
                    faibles.append(f"{theme.nom} : {texte} sur {fond:06X}")
    assert not faibles, faibles


def test_l_alerte_de_froid_suit_l_horloge():
    froid = lire("Tab5", "ecran", "tab5_froid.cpp")
    assert "couleur_lisible_horloge(UIHorloge.ERROR)" in froid
    assert "couleur_alerte();" in _apres(froid, "void froid_rejouer_theme() {", "\n}")
    assert "couleur_alerte();" in _apres(froid, "void peindre_alerte() {", "\n}")


def test_les_etages_de_maison_suivent_la_bordure_tracee():
    """Un thème peut ne tracer que deux côtés : la largeur de bordure décalerait « ⋯ » et l'état."""
    etages = _apres(lire("Tab5", "ecran", "tab5_maison.cpp"), "void placer_etages(lv_obj_t* ligne) {", "\n}")
    for cote in ("left", "top", "right"):
        assert f"lv_obj_get_style_space_{cote}(ligne, LV_PART_MAIN)" in etages
    assert "border_width" not in etages


def test_le_reveil_nomme_le_bouton_montre():
    """La phrase cite le bouton par le mot qu'il affiche, dans les sept langues."""
    bouton, phrase = "Réveil éteint", "Touchez « Réveil éteint » pour l'activer"
    c_brut = lire("Tab5", "socle", "alarm_clock.cpp").encode().decode("unicode_escape").encode("latin-1", "ignore")
    assert phrase in c_brut.decode("utf-8", "ignore") and bouton in phrase
    for langue in sorted((REPO / "Tab5" / "lang").glob("*.yaml")):
        if langue.stem == "fr":  # la source : la phrase et le bouton sont les clés
            continue
        textes = yaml.safe_load(langue.read_text(encoding="utf-8"))
        assert textes[bouton] in textes[phrase], langue.name


def test_un_seul_mot_pour_un_volet_qui_bouge():
    """La liste des volets disait « Mouvement » et le grand état, à côté, « En mouvement »."""
    textes = "".join(p.read_text(encoding="utf-8") for p in sorted((REPO / "Tab5" / "ecran").glob("tab5_tuiles*.cpp")))
    mots = re.findall(r'\btr\("([^"\n]*[Mm]ouvement[^"\n]*)"\)', textes)
    assert len(mots) >= 3 and set(mots) == {"Mouvement"}
