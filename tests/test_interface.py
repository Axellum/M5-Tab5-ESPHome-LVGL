# -*- coding: utf-8 -*-
"""Interfaces de l'accueil au choix (ADR-0090) : « Classique » et « Alertes ».

L'interface « Alertes » ne duplique rien : elle déplace les widgets de l'accueil et pose une
grande carte à la place de l'horloge et de la carte centrale. On vérifie :
- les mêmes interfaces, dans le même ordre, dans l'énumération, le select et les Réglages ;
- chaque widget de la table reçu une fois, du bon type d'id, et déplacé par kPlaces ;
- les places : dans l'écran, au-dessus des tuiles, sans chevauchement, sur le Tab5 et la 7B ;
- le retour : tout ce qui est changé passe par changer(), donc est rendu, et la table des
  écritures est assez grande ;
- l'interface classique ne paie rien : panneau vide et masqué, minuteur et objets créés en
  entrant seulement ;
- au repos, rien n'est repeint (empreinte), et rien ne bouge sans le rotateur de la carte
  centrale ;
- les modules dont une cote suit l'interface la lisent."""
import re

import pytest

from tests.commun import TAB5, avec_jetons, geometrie_cpp, lire, source

CPP = lire(TAB5 / "ecran" / "tab5_interface.cpp")
ENTETE = lire(TAB5 / "ecran" / "tab5_interface.h")
PAQUET = lire(TAB5 / "paquets" / "tab5-interface.yaml")
LVGL = lire(TAB5 / "paquets" / "tab5-lvgl.yaml")
REGLAGES = lire(TAB5 / "ecran" / "tab5_reglages.h")


def _fonction(texte, debut):
    corps = texte[texte.index(debut):]
    return corps[:corps.index("\n}\n")]


def _widgets():
    corps = re.search(r"enum InterfaceWidget[^{]*\{(.*?)\n\};", ENTETE, re.S).group(1)
    return [n for n in re.findall(r"^\s*(IW_\w+)", corps, re.M) if n != "IW_NB"]


def _places():
    """{widget: (x, y, l, h)}, cotes du Tab5, None = inchangée."""
    corps = re.search(r"constexpr Place kPlaces\[\] = \{(.*?)\n\};", CPP, re.S).group(1)
    lignes = re.findall(r"\{(IW_\w+), ([^}]+)\}", corps)
    return {nom: tuple(None if v.strip() == "kG" else int(v) for v in vals.split(",")) for nom, vals in lignes}


def test_les_memes_interfaces_partout():
    enum = re.search(r"enum class InterfaceAccueil[^{]*\{(.*?)\};", ENTETE, re.S).group(1)
    noms = [n for n in re.findall(r"^\s*([A-Z]+)\b", enum, re.M) if n != "NB"]
    options = re.search(r"options:\n((?:\s+- \"[^\"]+\"\n)+)", PAQUET).group(1).count("- ")
    assert noms == ["CLASSIQUE", "ALERTES"]
    assert options == len(noms)
    assert f"REGLAGES_NB_INTERFACES = {len(noms)};" in REGLAGES
    # L'accueil de toujours au départ, et un index inconnu y ramène.
    assert 'initial_option: "Classic"' in PAQUET and "restore_value: true" in PAQUET
    assert ": InterfaceAccueil::CLASSIQUE;" in _fonction(CPP, "bool interface_choisir(")


def test_chaque_widget_est_pose_et_deplace():
    widgets = _widgets()
    poses = re.findall(r"u\.widget\[(IW_\w+)\] = id\((\w+)\);", PAQUET)
    assert [n for n, _ in poses] == widgets, "le script pose chaque widget une fois, dans l'ordre"
    declares = "\n".join(lire(f) for d in ("paquets", "ui_components") for f in (TAB5 / d).glob("*.yaml"))
    for nom, ident in poses:
        assert re.search(rf"\bid: \"?{ident}\b", declares) or "rangee_pastilles.yaml" in declares and ident.endswith(
            "_pastilles"), ident
    assert set(_places()) == set(widgets), "un widget de la table sans place, ou l'inverse"
    # panneau en dernier : interface_appliquer() ne fait rien tant qu'il est nul.
    champs = re.findall(r"^            u\.(\w+)", PAQUET, re.M)
    assert champs[-1] == "panneau"
    assert "if (g_interface_ui.panneau == nullptr || s_choix == s_montree) return false;" in CPP


def _rectangles(carte):
    """{nom: (x0, y0, x1, y1)} de ce qui se voit et se touche dans « Alertes », sur `carte`."""
    g = geometrie_cpp(carte)
    L, H = g["kEcranL"], g["kEcranH"]

    def cx(v):
        return -((-v * L + 640) // 1280) if v < 0 else (v * L + 640) // 1280

    def cy(v):
        return -((-v * H + 360) // 720) if v < 0 else (v * H + 360) // 720

    p = _places()
    hx, hy = L // 2 - g["kAccHorlogeL"] // 2 + cx(p["IW_HORLOGE"][0]), cy(p["IW_HORLOGE"][1])
    lignel = g["kAccLigneL"]
    rx = L // 2 - lignel // 2 + cx(p["IW_RANGEE"][0])
    bouton_l, bouton_h, cadre = cx(125), cy(90), cy(72)

    def r(nom, largeur=None, hauteur=None, dx=0, dy=0):
        x, y, w, h = p[nom]
        w = cx(w) if w is not None else largeur
        h = cy(h) if h is not None else hauteur
        return dx + cx(x), dy + cy(y), dx + cx(x) + w, dy + cy(y) + h

    vx, vy = cx(p["IW_VOCAL"][0]), cy(p["IW_VOCAL"][1])
    icones = 5 if carte != "tab5" else 6  # la batterie de la tablette : le Tab5 seulement
    bandeau_x = L - g["kAccMarge"] - 35 * icones + 9
    return L, H, {
        "horloge": (hx, hy, hx + g["kAccHorlogeL"], cy(p["IW_DATE"][1] + p["IW_DATE"][3])),
        "clim": r("IW_CLIMAT", largeur=g["kAccColL"]),
        "carte": (cx(440), cy(20), cx(440) + cx(680), cy(20) + cy(308)),
        "maison": r("IW_BOUTON_MAISON", bouton_l, bouton_h),
        "reglages": r("IW_BOUTON_REGLAGES", bouton_l, bouton_h),
        "manette": r("IW_BOUTON_MANETTE", bouton_l, bouton_h),
        "domo": r("IW_DOMO", dx=vx, dy=vy),
        "micro": r("IW_MICRO_APPUI", dx=vx, dy=vy),
        "discu": r("IW_DISCU", dx=vx, dy=vy),
        "nabu": r("IW_NABU", hauteur=cadre),
        "rangee": (rx, cy(p["IW_RANGEE"][1]), rx + lignel, cy(p["IW_RANGEE"][1]) + cy(70)),
        "bandeau": (bandeau_x, cy(364), bandeau_x + 35 * icones - 9, cy(364) + 26),
    }


@pytest.mark.parametrize("carte", ["tab5", "waveshare-7b"])
def test_rien_ne_se_chevauche_ni_ne_sort(carte):
    L, H, rect = _rectangles(carte)
    # Les tuiles des prévisions et leurs onglets commencent à y 442 (cote du Tab5).
    bas = (430 * H + 360) // 720
    noms = list(rect)
    for nom, (x0, y0, x1, y1) in rect.items():
        assert x0 >= 0 and y0 >= 0 and x1 <= L and y1 <= bas, (carte, nom, rect[nom])
    for i, a in enumerate(noms):
        for b in noms[i + 1:]:
            ax0, ay0, ax1, ay1 = rect[a]
            bx0, by0, bx1, by1 = rect[b]
            # 3 px de jeu : l'arrondi de deux cotes ramenées à la carte.
            commun = min(ax1, bx1) - max(ax0, bx0) > 3 and min(ay1, by1) - max(ay0, by0) > 3
            assert not commun, (carte, a, rect[a], b, rect[b])


def test_les_boutons_du_haut_a_droite_alignes_sur_la_carte():
    _, _, r = _rectangles("tab5")
    carte = r["carte"]
    assert r["maison"][1] == carte[1] and r["manette"][3] == carte[3] == r["clim"][3]
    assert {r[n][2] for n in ("maison", "reglages", "manette")} == {1260}


def test_tout_ce_qui_change_est_rendu():
    entrer = _fonction(CPP, "bool entrer() {")
    # Aucune propriété posée directement sur un widget de l'accueil : seulement par changer().
    assert not re.search(r"lv_obj_set_(?:style_\w+|x|y|pos|size|width|height)\(u\.(?:widget|centrale|lbl_nabu)", entrer)
    assert "lv_obj_get_local_style_prop(o, prop, &e.avant" in _fonction(CPP, "void changer(lv_obj_t* o")
    quitter = _fonction(CPP, "void quitter() {")
    assert "--s_e->nb_ecritures" in quitter, "rendu dans l'ordre inverse"
    assert "lv_obj_remove_local_style_prop(e.o, e.prop, etat(e.appui));" in quitter
    assert "ui_hidden(u.centrale, false);" in quitter and "lv_obj_clean(u.panneau);" in quitter
    assert "lv_timer_delete(s_e->minuteur);" in quitter and "lv_free(s_e);" in quitter
    # La place des écritures : les cotes de kPlaces (comptées par nb_cotes()) et le reste.
    reste = (2        # la rangée FLEX de nabu_a et nabu_b
             + 1 + 1  # polices du micro et d'Ok Nabu
             + 4      # bordure et ombre de l'horloge et de la courbe
             + 2)     # fond de la courbe, au repos et sous le doigt
    marge = int(re.search(r"kEcrituresMax = nb_cotes\(\) \+ (\d+);", CPP).group(1))
    assert entrer.count("changer_") == 4 + 1 + 2 + 2 + 2, "une écriture de plus : la compter ici"
    assert marge >= reste
    # La courbe reprend son rang, juste après zone_vocal dans le YAML.
    assert "lv_obj_get_index(u.widget[IW_VOCAL]) + 1" in quitter
    ids = re.findall(r"^            id: (\w+)$", LVGL, re.M)
    assert ids[ids.index("zone_vocal") + 1] == "zone_graphique"


def test_l_interface_classique_ne_paie_rien():
    bloc = LVGL.split("id: interface_panneau", 1)[1].split("- obj:", 1)[0]
    assert "hidden: true" in bloc and "widgets:" not in bloc
    entrer = _fonction(CPP, "bool entrer() {")
    assert CPP.count("lv_timer_create(") == 1 == entrer.count("lv_timer_create(")
    assert "Etat* s_e = nullptr;" in CPP and CPP.count("lv_malloc_zeroed(") == 1 == entrer.count("lv_malloc_zeroed(")
    assert _fonction(CPP, "void peindre(bool tour) {").count("if (s_e == nullptr) return;") == 1
    # Juste sous la carte centrale dans l'ordre de dessin : les fenêtres passent devant.
    ids = re.findall(r"^            id: (\w+)$", avec_jetons(LVGL), re.M)
    assert ids.index("central_card") < ids.index("interface_panneau") < ids.index("pagination_container")


def test_au_repos_rien_n_est_repeint():
    peindre = _fonction(CPP, "void peindre(bool tour) {")
    avant, apres = peindre.split("if (e == s_e->empreinte) return;", 1)
    assert "peindre_bande(" not in avant and "peindre_ligne(" not in avant and "peindre_bande(" in apres
    assert "std::memset(static_cast<void*>(&v), 0, sizeof(v));" in avant, "empreinte sur des octets connus"
    # Le minuteur relit, il ne fait pas tourner : les tours suivent la carte centrale.
    assert "peindre(false);" in _fonction(CPP, "void sur_minuteur(")
    scripts = lire(source("tab5-scripts.yaml"))
    rotateur = scripts.split("id: tab5_central_rotator_auto\n", 1)[1].split("\n  - id:", 1)[0]
    assert "- lambda: 'interface_tour();'" in rotateur


def test_les_modules_dont_une_cote_suit_l_interface():
    appliquer = _fonction(CPP, "bool interface_appliquer() {")
    for appel in ("zones_bandeau_placer();", "horloge_fond_rejouer();", "zone_gauche_redimensionnee();",
                  "rangee_rejouer_theme();", "lecteur_rejouer_theme();", "zone_gauche_appliquer();"):
        assert appel in appliquer, appel
    for fichier in ("tab5_zones.cpp", "tab5_anim.cpp", "tab5_zone_gauche.cpp", "tab5_rangee.cpp", "tab5_lecteur.cpp",
                    "tab5_fetes.cpp"):
        assert "interface_grande()" in lire(source(fichier)), fichier
    assert "interface_ancre()" in lire(source("tab5_roue_navigation.cpp"))
    assert "interface_rejouer_theme();" in lire(source("tab5_theme.cpp"))
    zones = lire(source("tab5-zones.yaml"))
    assert zones.index("zone_gauche_appliquer();") < zones.index("- script.execute: tab5_interface_ui")


def test_les_gestes_de_la_grande_carte():
    entrer, quitter = _fonction(CPP, "bool entrer() {"), _fonction(CPP, "void quitter() {")
    # Le rond marque lue l'alerte vue quand le doigt s'est posé, pas celle qui l'a remplacée.
    rond = _fonction(CPP, "void sur_rond(")
    assert "s_e->appuyee = s_e->cle[" in rond and "g_interface_ui.lue(s_e->appuyee);" in rond
    assert "{LV_EVENT_PRESSED, LV_EVENT_SHORT_CLICKED}" in entrer
    # Une vigilance sans identifiant ne se marque pas lue : pas de rond.
    assert "b.sans_rond = u.vigilance_id != nullptr && u.vigilance_id->empty();" in CPP
    assert "u.vigilance_id = &id(info_meteo_dismiss_id);" in PAQUET
    # Appui long sur la courbe : la roue, seulement ici (l'interface classique n'en a pas).
    assert "u.widget[IW_COURBE], sur_courbe, LV_EVENT_LONG_PRESSED" in entrer
    assert "lv_obj_remove_event_cb(u.widget[IW_COURBE], sur_courbe);" in quitter
    # Glissé sur la grande carte : page suivante ou pièce suivante.
    geste = _fonction(lire(source("tab5_central.cpp")), "void handle_swipe_gesture(")
    assert "if (pt_y < FORECAST_SWIPE_Y_MIN && !interface_sous_le_doigt()) return;" in geste
    sous_le_doigt = _fonction(CPP, "bool interface_sous_le_doigt() {")
    assert "if (!interface_grande() || indev == nullptr) return false;" in sous_le_doigt
    # Une fenêtre ouverte par-dessus : son glissé n'est pas pour la carte derrière elle.
    assert "if (ModalRegistry::any_popup_visible()) return false;" in sous_le_doigt
    # Sous le doigt, la courbe reste sans fond ; l'interface classique retrouve le sien.
    assert "changer_appui(u.widget[IW_COURBE], LV_STYLE_BG_OPA, LV_OPA_TRANSP);" in entrer
