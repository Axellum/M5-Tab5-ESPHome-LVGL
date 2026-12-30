# -*- coding: utf-8 -*-
"""Interfaces de l'accueil au choix (ADR-0090) : « Classique », « Alertes » et « Journée ».

Les deux autres ne dupliquent rien : elles déplacent les widgets de l'accueil et posent une
carte à la place de la carte centrale ; « Journée » agrandit en plus la première carte des
prévisions, des heures et des appareils. On vérifie :
- les mêmes interfaces, dans le même ordre, dans l'énumération, le select et les Réglages ;
- chaque widget de la table reçu une fois, du bon type d'id, et déplacé par une des tables ;
- les places : dans l'écran, au-dessus des tuiles, sans chevauchement, sur le Tab5 et la 7B ;
- le retour : tout ce qui est changé passe par changer(), donc est rendu, et la table des
  écritures est assez grande ;
- l'interface classique ne paie rien : panneau vide et masqué, minuteur et objets créés en
  entrant seulement ;
- au repos, rien n'est repeint (empreinte), et rien ne bouge sans le rotateur de la carte
  centrale ;
- les modules dont une cote suit l'interface la lisent ;
- « Journée » : les cartes dans l'écran sans se chevaucher, le rang des enfants lus dans les
  gabarits, la coupe des appareils inchangée, les heures dans l'ordre de lecture."""
import re

import pytest

from tests.commun import TAB5, avec_jetons, geometrie_cpp, jeton, lire, source
from tests.test_themes import _contraste, gen_themes

CPP = lire(TAB5 / "ecran" / "tab5_interface.cpp")
JOURNEE = lire(TAB5 / "ecran" / "tab5_interface_journee.cpp")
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


def _places(table="Alertes"):
    """{widget: (x, y, l, h)}, cotes du Tab5, None = inchangée."""
    corps = re.search(rf"constexpr Place kPlaces{table}\[\] = \{{(.*?)\n\}};", CPP, re.S).group(1)
    lignes = re.findall(r"\{(IW_\w+), ([^}]+)\}", corps)
    return {nom: tuple(None if v.strip() == "kG" else int(v) for v in vals.split(",")) for nom, vals in lignes}


def test_les_memes_interfaces_partout():
    enum = re.search(r"enum class InterfaceAccueil[^{]*\{(.*?)\};", ENTETE, re.S).group(1)
    noms = [n for n in re.findall(r"^\s*([A-Z]+)\b", enum, re.M) if n != "NB"]
    options = re.search(r"options:\n((?:\s+- \"[^\"]+\"\n)+)", PAQUET).group(1).count("- ")
    assert noms == ["CLASSIQUE", "ALERTES", "JOURNEE"]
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
    # La liste de la tuile − / + ne bouge que dans « Alertes », ces trois-là que dans « Journée ».
    propres = {"IW_CLIM_TUILE", "IW_PAGINATION", "IW_PERIMEES"}
    assert set(_places()) == set(widgets) - propres, "un widget de la table sans place, ou l'inverse"
    assert set(_places("Journee")) == set(widgets) - {"IW_REGLABLES"}
    # panneau en dernier : interface_appliquer() ne fait rien tant qu'il est nul.
    champs = re.findall(r"^            u\.(\w+)", PAQUET, re.M)
    assert champs[-1] == "panneau"
    assert "if (g_interface_ui.panneau == nullptr || s_choix == s_montree) return false;" in CPP


def _cotes(carte):
    """Géométrie de la carte, cote_x() et cote_y() (tab5_interface_priv.h)."""
    g = geometrie_cpp(carte)
    L, H = g["kEcranL"], g["kEcranH"]

    def cx(v):
        return -((-v * L + 640) // 1280) if v < 0 else (v * L + 640) // 1280

    def cy(v):
        return -((-v * H + 360) // 720) if v < 0 else (v * H + 360) // 720

    return g, cx, cy


def _rectangles(carte):
    """{nom: (x0, y0, x1, y1)} de ce qui se voit et se touche dans « Alertes », sur `carte`."""
    g, cx, cy = _cotes(carte)
    L, H = g["kEcranL"], g["kEcranH"]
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


def _cartes_journee():
    """Les cinq cartes et la grande quand elle est coupée, cotes du Tab5 dans leur calque."""
    corps = re.search(r"constexpr Rect kCartes\[kPlacesTuiles\] = \{(.*?)\};", JOURNEE, re.S).group(1)
    cartes = [tuple(map(int, r)) for r in re.findall(r"\{(\d+), (\d+), (\d+), (\d+)\}", corps)]
    coupee = tuple(map(int, re.search(r"kGrandeCoupee = \{(\d+), (\d+), (\d+), (\d+)\};", JOURNEE).groups()))
    return cartes, coupee


def _rectangles_journee(carte):
    """Le même relevé pour « Journée », cartes comprises."""
    g, cx, cy = _cotes(carte)
    L, H = g["kEcranL"], g["kEcranH"]
    p = _places("Journee")
    cadre = cy(70) + 2  # cadre_bas_h

    def r(nom, hauteur=None, dx=0, dy=0):
        x, y, w, h = p[nom]
        return dx + cx(x), dy + cy(y), dx + cx(x) + cx(w), dy + cy(y) + (cy(h) if h is not None else hauteur)

    vx, vy = cx(p["IW_VOCAL"][0]), cy(p["IW_VOCAL"][1])
    hx, hy = L // 2 - g["kAccHorlogeL"] // 2 + cx(p["IW_HORLOGE"][0]), cy(p["IW_HORLOGE"][1])
    clim = r("IW_CLIMAT")
    milieu, large = (clim[0] + clim[2]) // 2 + cx(p["IW_CLIM_TUILE"][0]), cx(p["IW_CLIM_TUILE"][2])
    droite = clim[2] + cx(p["IW_TEMP_DROITE"][0])
    rangee = L // 2 + cx(p["IW_RANGEE"][0]), cx(p["IW_RANGEE"][2])
    x_calque = int(re.search(r"kCalqueY = (\d+)", JOURNEE).group(1))
    rect = {
        "maison": r("IW_BOUTON_MAISON"), "reglages": r("IW_BOUTON_REGLAGES"), "manette": r("IW_BOUTON_MANETTE"),
        "domo": r("IW_DOMO", dx=vx, dy=vy), "micro": r("IW_MICRO_APPUI", dx=vx, dy=vy),
        "discu": r("IW_DISCU", dx=vx, dy=vy),
        "bandeau": (cx(161), cy(5), cx(161) + 35 * 6 - 9, cy(5) + 26),
        "horloge": (hx, hy, hx + g["kAccHorlogeL"], cy(p["IW_DATE"][1] + p["IW_DATE"][3])),
        "temp_gauche": (clim[0], clim[1] + cy(12), clim[0] + cx(p["IW_TEMP_GAUCHE"][2]), clim[1] + cy(12) + cy(64)),
        "temp_droite": (droite - cx(p["IW_TEMP_DROITE"][2]), clim[1] + cy(12), droite, clim[1] + cy(12) + cy(64)),
        "clim": (milieu - large // 2, clim[3] - cadre, milieu - large // 2 + large, clim[3]),
        "rangee": (rangee[0] - rangee[1] // 2, cy(13), rangee[0] + rangee[1] // 2, cy(13) + cy(70)),
        "nabu": r("IW_NABU", hauteur=cadre),
        "bande": (cx(576), cy(196), cx(576) + cx(684), cy(196) + cy(84)),
    }
    for i, (x, y, w, h) in enumerate(_cartes_journee()[0]):
        rect[f"carte_{i}"] = (cx(x), cy(x_calque) + cy(y), cx(x) + cx(w), cy(x_calque) + cy(y) + cy(h))
    return L, H, rect


@pytest.mark.parametrize("carte", ["tab5", "waveshare-7b"])
@pytest.mark.parametrize("interface", ["Alertes", "Journee"])
def test_rien_ne_se_chevauche_ni_ne_sort(interface, carte):
    L, H, rect = (_rectangles if interface == "Alertes" else _rectangles_journee)(carte)
    # « Alertes » : les tuiles des prévisions et leurs onglets commencent à y 442 (cote du Tab5).
    bas = (430 * H + 360) // 720 if interface == "Alertes" else H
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


@pytest.mark.parametrize("carte", ["tab5", "waveshare-7b"])
def test_journee_previsions_perimees_entre_la_bande_et_les_cartes(carte):
    """« Prévisions périmées » garde ses 26 px de haut sur chaque carte : il se glisse entre la
    bande et les cartes, sans toucher ni l'une ni les autres (2 px sur les cartes de la 7B)."""
    _, _, r = _rectangles_journee(carte)
    haut = _cotes(carte)[2](_places("Journee")["IW_PERIMEES"][1])
    bas = haut + jeton("acc_perimees_h", carte)
    assert r["bande"][3] <= haut and bas <= r["carte_1"][1] == r["carte_2"][1], (carte, haut, bas)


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
    assert "lv_free(s_e->ecritures);" in quitter and "journee_quitter();" in quitter
    # La place des écritures : les cotes de la table (comptées par nb_cotes()) et le reste.
    reste = (2        # la rangée FLEX de nabu_a et nabu_b
             + 6      # « Journée » : les trois panneaux sous l'horloge et leur rangée FLEX
             + 1 + 1  # polices du micro et d'Ok Nabu
             + 6      # bordure, ombre et contour de l'horloge et de la courbe
             + 2)     # fond de la courbe, au repos et sous le doigt
    marge = int(re.search(r"kAutresEcritures = (\d+);", CPP).group(1))
    assert entrer.count("changer_") == 1 + 1 + 2 + 2 + 2, "une écriture de plus : la compter ici"
    assert _fonction(CPP, "void placer(const Place (&t)[N]) {").count("changer_") == 4
    assert marge >= reste
    # La courbe reprend son rang, juste après zone_vocal dans le YAML.
    assert "lv_obj_get_index(u.widget[IW_VOCAL]) + 1" in quitter
    ids = re.findall(r"^            id: (\w+)$", LVGL, re.M)
    assert ids[ids.index("zone_vocal") + 1] == "zone_graphique"


def test_les_temperatures_gardent_leur_capsule():
    """Quatre thèmes de fête ont, en clair, une page saturée : températures et micro y sont posés
    sur une capsule claire, à leur place dans chaque interface (28/12/2026)."""
    fetes = lire("Tab5", "ecran", "tab5_fetes.cpp")
    appliquer = _fonction(fetes, "void fetes_appliquer(")
    assert "besoin_capsules = clair && fetes_contraste_faible(" in appliquer
    assert "s_decors_actifs = decors_actifs && !interface_grande();" in appliquer
    capsules = _fonction(fetes, "void construire_capsules(")
    assert capsules.index("if (interface_journee()) {") < capsules.index("if (interface_grande()) {")
    assert capsules.index("if (interface_grande()) {") < capsules.index("pill(855, 132, 405, 84, 16);")
    decors = lire("Tab5", "paquets", "tab5-interface.yaml").split("- id: tab5_interface_decors", 1)[1]
    assert "fetes_appliquer(" in decors.split("- id: tab5_interface_ui", 1)[0], "rejouée au changement d'interface"


@pytest.mark.parametrize("carte", ["tab5", "waveshare-7b"])
@pytest.mark.parametrize("interface", ["Alertes", "Journee"])
def test_les_capsules_suivent_les_places(interface, carte):
    """Une place changée dans kPlaces… sans sa capsule laisserait un cadre vide à côté du texte."""
    g, cx, cy = _cotes(carte)
    L, H = g["kEcranL"], g["kEcranH"]
    corps = _fonction(lire(TAB5 / "ecran" / "tab5_fetes.cpp"), "void construire_capsules(")
    bloc = corps.split({"Alertes": "if (interface_grande()) {", "Journee": "if (interface_journee()) {"}[interface], 1)[1]
    bloc = bloc.split("return;", 1)[0]
    # sx() et sy() de tab5_fetes.cpp : la division entière du C.
    micro, temp = ((x * L // 1280, y * H // 720, x * L // 1280 + w * L // 1280, y * H // 720 + h * H // 720)
                   for x, y, w, h, _ in (map(int, m) for m in re.findall(r"pill\((\d+), (\d+), (\d+), (\d+), (\d+)\);", bloc)))
    rect = (_rectangles if interface == "Alertes" else _rectangles_journee)(carte)[2]
    appui = rect["micro"]
    for i in (0, 1):  # centrée sur la zone d'appui du micro, sans en sortir
        assert abs((micro[i] + micro[i + 2]) - (appui[i] + appui[i + 2])) <= 6, (carte, micro, appui)
        assert micro[i] >= appui[i] - 1 and micro[i + 2] <= appui[i + 2] + 1, (carte, micro, appui)
    p = _places(interface)
    _, y, _, h = p["IW_CLIMAT"]
    axe = cy(y) + cy(h) // 2 + cy(p["IW_RANGEE_SALON"][1])  # LEFT_MID de climate_card
    assert abs((temp[1] + temp[3]) // 2 - axe) <= 3, (carte, temp, axe)
    if interface == "Alertes":
        assert (temp[0], temp[2]) == pytest.approx((rect["clim"][0], rect["clim"][2]), abs=5)
    else:
        assert temp[0] < rect["temp_gauche"][0] and temp[2] > rect["temp_droite"][2], (carte, temp)
    # 11 px : la rangée des plantes commence par du vide (« Journée »).
    voisins = {n: r for n, r in rect.items() if n not in ("micro", "horloge", "clim", "temp_gauche", "temp_droite")}
    for c in (micro, temp):
        for nom, r in voisins.items():
            assert min(c[2], r[2]) - max(c[0], r[0]) <= 11 or min(c[3], r[3]) <= max(c[1], r[1]), (carte, nom, c, r)


def test_le_texte_des_alertes_se_lit_dans_tous_les_themes():
    """encre_sur() : page, texte ou, si aucun ne se lit, texte de la grande carte (28/12/2026 :
    l'alerte rouge de Saint-Nicolas en clair, foncée sur rouge)."""
    corps = _fonction(CPP, "uint32_t encre_sur(uint32_t fond) {")
    assert "lu < kContrasteGros && couleur_contraste(UIBandeau.TEXT_PRIMARY, fond) > lu" in corps
    gros = float(re.search(r"kContrasteGros = ([\d.]+)f;", lire(TAB5 / "socle" / "tab5_core.h")).group(1))
    secours = set()
    for theme in gen_themes.charger():
        for mode, p in theme.modes.items():
            carte = theme.modes["sombre"] if "bandeau" in theme.zones else p
            jaune = sum(((p["ALERT_YELLOW"] >> d & 255) + (p["ALERT_ORANGE"] >> d & 255)) // 2 << d for d in (0, 8, 16))
            for fond in (p["ERROR"], p["ALERT_ORANGE"], jaune):
                lu = max(_contraste(p["BG"], fond), _contraste(p["TEXT_PRIMARY"], fond))
                if lu < gros:
                    secours.add((theme.fichier, mode))
                    lu = max(lu, _contraste(carte["TEXT_PRIMARY"], fond))
                assert lu >= gros, (theme.fichier, mode, f"{fond:06X}", round(lu, 1))
    assert secours, "plus aucun thème n'en a besoin : retirer ce cas de encre_sur()"


def test_l_interface_classique_ne_paie_rien():
    bloc = LVGL.split("id: interface_panneau", 1)[1].split("- obj:", 1)[0]
    assert "hidden: true" in bloc and "widgets:" not in bloc
    entrer = _fonction(CPP, "bool entrer() {")
    assert CPP.count("lv_timer_create(") == 1 == entrer.count("lv_timer_create(")
    assert "Etat* s_e = nullptr;" in CPP and CPP.count("lv_malloc_zeroed(") == 1 == entrer.count("lv_malloc_zeroed(")
    assert CPP.count("lv_malloc(") == 1 == entrer.count("lv_malloc("), "la liste des écritures"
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


# ─── « Journée » : les cartes (tab5_interface_journee.cpp) ─────────────────────────────────


def _cotes_de(nom):
    corps = re.search(rf"constexpr Cote {nom}\[\] = \{{(.*?)\}};", JOURNEE, re.S).group(1)
    return re.findall(r"\{(\w+), ([^}]+)\}", corps)


def test_journee_les_ecritures_sont_comptees():
    """kEcritures = ce que jour(), heure(), appareil() et cellule() écrivent vraiment."""
    def ecrit(nom):
        return sum(v.strip() != "kG" for _, vals in _cotes_de(nom) for v in vals.split(","))

    # cellule : x et y de la cellule, taille de la cellule et du corps.
    cellule = 2 + 2 * 2
    # heure : y du corps, sa police, et deux onglets sans fond, bordure ni ombre.
    # la grande carte des jours, celle des heures : largeur et hauteur gardées sous le doigt.
    # appareil : y et taille ; largeur et rayon de la pastille ; deux polices ou deux alignements.
    attendu = (3 * 2
               + ecrit("kJourGrand") + cellule + 3 + 2 + 4 * (ecrit("kJourPetit") + cellule + 1)
               + ecrit("kHeureGrand") + cellule + 1 + 2 + 6 + 2 + 4 * (ecrit("kHeurePetit") + cellule + 1 + 1 + 6)
               + ecrit("kAppareilGrand") + 3 + 2 + 2 + 4 * (ecrit("kAppareilPetit") + 3 + 2 + 2))
    parts = dict(re.findall(r"constexpr int kEcritures(\w*) = (.*?);", JOURNEE))
    formule = re.sub(r"kEcritures(\w+)", lambda m: f"({parts[m.group(1)]})", parts[""]).replace("kPetites", "4")
    formule = re.sub(r"nb\((\w+)\)", lambda m: str(ecrit(m.group(1))), formule)
    assert eval(formule, {"__builtins__": {}}) == attendu  # noqa: S307
    # Et rien d'autre n'est écrit directement sur un widget de l'accueil, sauf l'y du premier
    # jour (hauteur_jour, déjà noté par kJourGrand).
    entrer = _fonction(JOURNEE, "void journee_entrer() {")
    assert entrer.count("changer_num(") == 2
    # Démarrage directement en « Journée » : les boutons verre repérés avant de rendre la courbe
    # et la carte du climat transparentes au doigt.
    assert entrer.index("boutons_verre_marquer(page);") < entrer.index("traverser(true);")
    for grande in ("void jour(int p) {", "void heure(int p) {"):
        assert _fonction(JOURNEE, grande).count("sans_retrait(") == 1
    assert {"ICONE_1", "ICONE_2", "BOUTON", "BAS"} <= {q for q, _ in _cotes_de("kJourGrand")}


def test_journee_le_rang_des_enfants_est_celui_des_gabarits():
    ui = TAB5 / "ui_components"
    # enfant(bas, 2) : la zone d'appui des températures d'un jour, après ses deux labels.
    temp = lire(ui / "forecast_day_temp_tab.yaml").split("widgets:", 1)[1]
    assert re.findall(r"^    - (\w+):", temp, re.M) == ["label", "label", "button"]
    # enfant(bas, 0) : la goutte d'une heure.
    heure = lire(ui / "forecast_hour_card.yaml")
    assert heure.index("id: h${idx}_p_icon") < heure.index("id: h${idx}_prob") < heure.index("id: h${idx}_temp")
    # Une carte d'appareil n'a qu'un objet pressable, sa pastille : pas de bouton à agrandir avec elle.
    carte = lire(ui / "switch_card.yaml").split("widgets:", 1)[1]
    assert re.findall(r"^    - (\w+):", carte, re.M) == ["obj"]
    assert "BOUTON" not in {q for nom in ("kAppareilGrand", "kAppareilPetit") for q, _ in _cotes_de(nom)}
    assert "enfant(bas, 2)" in JOURNEE and "enfant(bas, 0)" in JOURNEE and "enfant(carte" not in JOURNEE
    # Les trois panneaux sous l'horloge, premiers enfants de rangee_capteurs.
    assert "lv_obj_get_child(u.widget[IW_RANGEE], i)" in CPP


def test_journee_la_grande_carte_coupee_laisse_le_nom_de_la_piece():
    cartes, coupee = _cartes_journee()
    x, y, w, h = cartes[0]
    assert (coupee[0], coupee[2]) == (x, w) and coupee[1] + coupee[3] == y + h
    assert coupee[1] == cartes[1][1], "alignée sur les petites cartes"
    peindre = _fonction(JOURNEE, "void journee_peindre(")
    centre = int(re.search(r"cote_y\((\d+)\) - h / 2", peindre).group(1))
    assert 0 < centre < coupee[1] - 20


def test_journee_garde_la_coupe_des_appareils():
    """ADR-0066 : la même disposition, dans des places d'une autre taille."""
    tuiles, cases = lire(source("tab5_tuiles.cpp")), lire(source("tab5_tuiles_cases.cpp"))
    assert "disposition::disposer(" not in JOURNEE
    assert "interface_carte(p, !entiere, q);" in tuiles and "cases_peindre_place(p, pl, q, r);" in tuiles
    # L'accueil classique passe ses propres cotes, laissées telles quelles.
    assert "CartePlace q{x, kAccTuileY, kAccTuileL, kAccTuileH};" in tuiles
    assert "if (!interface_journee() || p < 0 || p >= kPlacesTuiles) return;" in _fonction(JOURNEE, "void interface_carte(")
    # Une place qui change de taille refait la mise en page de ses cases.
    assert "pc.coupe != pl.coupe || pc.l != q.l || pc.h != q.h" in cases


def test_journee_la_prochaine_heure_en_grand():
    """Le bouton, les épaules et le titre de la place p sont ceux de la carte de g_hour_slots[p]."""
    slots = re.findall(r"g_hour_slots\[(\d)\] = \{id\(h(\d)_time\)", lire("tab5-ha-hmi.yaml"))
    assert len(slots) == 5
    tuiles = lire(source("tab5-tuiles.yaml"))
    for place, h in slots:
        assert f"u.heure_bouton[{place}] = id(btn_h{h}_action);" in tuiles
        assert f"u.heure_titre[{place}] = id(h{h}_time);" in tuiles
    # Le slot 0, la prochaine heure, est la carte de gauche de l'accueil classique.
    heures = lire(TAB5 / "ui_components" / "forecast_hourly.yaml")
    assert re.findall(r'idx: "(\d)", tuile: "(\d)"', heures) == [(h, place) for place, h in slots]
    assert "g_tuiles_ui.heure_bouton[p]" in _fonction(JOURNEE, "void heure(int p) {")


def test_journee_rend_la_courbe_et_ses_objets():
    quitter = _fonction(JOURNEE, "void journee_quitter() {")
    assert "lv_obj_set_parent(courbe, page);" in quitter and "traverser(false);" in quitter
    assert "lv_obj_delete(*o);" in quitter and "{&s_barre, &s_piece}" in quitter
    # Le trait « maintenant » de la courbe s'en va avec l'interface.
    gauche = lire(source("tab5_zone_gauche.cpp"))
    assert "lv_obj_delete(s_g.trait);" in gauche
    # La page changée se voit tout de suite, sans attendre la relecture.
    assert lire(source("tab5_central.cpp")).count("interface_page_changee();") == 2
