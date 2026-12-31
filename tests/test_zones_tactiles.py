# -*- coding: utf-8 -*-
"""Zones sensibles plus grandes que le dessin (28/12/2026) : croix, onglets, − et + de l'accueil,
« ⋯ » de Maison, curseurs de Musique.

Le comportement est essayé au doigt virtuel (tools/comportement/, scénario doigt_imprecis). Ici,
la géométrie : une zone n'atteint jamais le dessin ni la zone du voisin, sur chaque carte et dans
les trois accueils (ADR-0090). Depuis « Le plein écran » (31/12/2026), les onglets sont en bas et la
croix au milieu de la bande du titre."""
import re

import pytest

from tests.commun import CARTES, FENETRES, TAB5, boites, constantes_cpp, contrat, jeton, lire
from tests.test_interface import _cotes, _places
from tests.test_nabu import _formes_du_cadre

UI = TAB5 / "ui_components"
ONGLETS = ("pages_onglet.yaml",)
ANIM = lire(TAB5 / "ecran" / "tab5_anim.cpp")


def _zone(nom: str) -> tuple[int, int, int, int]:
    """(gauche, haut, droite, bas) d'une constante de tab5_anim.cpp."""
    return tuple(int(v) for v in re.search(rf"ZoneTactile {nom} = {{(\d+), (\d+), (\d+), (\d+)}};", ANIM).groups())


def _nombre(texte: str, cle: str) -> int:
    return int(re.search(rf"^\s*{cle}: (-?\d+)$", texte, re.M).group(1))


def _curseur(fichier: str, ident: str) -> tuple[int, int]:
    """(haut, bas) du dessin d'un curseur, dans son parent."""
    bloc = lire(UI / fichier).split(f"id: {ident}\n", 1)[1]
    assert bloc.split("align: ", 1)[1].startswith("TOP_LEFT\n"), "zone_curseur() lit sa place telle quelle"
    y = _nombre(bloc, "y")
    return y, y + _nombre(bloc, "height")


def test_seuls_la_croix_et_les_onglets_sont_marques():
    """zones_entete_poser() donne une zone de croix ou d'onglet à tout bouton marqué d'une fenêtre
    (LVGL marque aussi ses images : elles ne comptent pas)."""
    marques = {f.name for f in TAB5.rglob("*.yaml") if re.search(r"^\s*adv_hittest: true", lire(f), re.M)}
    assert marques == {"modal_header.yaml", *ONGLETS}
    assert "lv_obj_check_type(o, &lv_button_class) && lv_obj_is_adv_hittest(o)" in ANIM
    assert "zone_tactile(o, croix ? kZoneCroix : (titre ? kZoneOngletTitre : kZoneOnglet));" in ANIM
    assert "zones_entete_poser(obj);" in lire(TAB5 / "ecran" / "tab5_registry.cpp")


@pytest.mark.parametrize("carte", CARTES)
def test_zones_de_la_croix_et_des_onglets(carte):
    """Dans chaque fenêtre : la zone de la croix reste dans sa bande, où LVGL la cherche (rien au-delà
    du premier parent), et loin des autres boutons du titre ; celle d'un onglet ne prend rien à la
    page au-dessus ni à son voisin, et va jusqu'au bord de l'écran."""
    g_o, h_o, d_o, b_o = _zone("kZoneOnglet")
    g_c, h_c, d_c, b_c = _zone("kZoneCroix")
    assert (g_o, d_o) == (0, 0) and g_c == 0, "rien sur les côtés, sauf à droite de la croix"
    assert (g_o, h_o, d_o, b_o) != (0, 0, 0, 0) and min(h_c, b_c, d_c) >= 16 and min(h_o, b_o) >= 14
    a_onglets = 0
    for fichier in FENETRES:
        toutes = boites(fichier, carte)
        for croix in (b for b in toutes if b.type == "button" and b.props.get("adv_hittest") and "_onglet_" not in str(b.props.get("id"))):
            bande = croix.parent
            haut, bas = croix.y - h_c, croix.bas + b_c
            assert haut <= bande.y and bas >= bande.bas, (fichier, carte, "toute la hauteur de la bande")
            assert croix.droite + d_c >= bande.droite, (fichier, carte, "jusqu'au bord")
            corps = [b for b in toutes if b.parent is bande.parent and b.y >= croix.bas and b.type in ("button", "obj")]
            assert all(min(bas, bande.bas) <= b.y for b in corps), (fichier, carte, "le corps garde ses touchers")
        onglets = [b for b in toutes if "_onglet_" in str(b.props.get("id")) and fichier != "lecteur_popup.yaml"]
        if not onglets:
            continue
        a_onglets += 1
        page_bas = jeton("modal_body_y", carte) + jeton("page_h", carte)
        assert {(b.y, b.h) for b in onglets} == {(onglets[0].y, onglets[0].h)}
        assert onglets[0].y - h_o >= page_bas, (fichier, carte, "la page garde ses touchers")
        assert onglets[0].bas + b_o >= jeton("modal_card_h", carte) - 5, (fichier, carte, "jusqu'au bord de l'écran")
    assert a_onglets >= 9


@pytest.mark.parametrize("carte", CARTES)
def test_onglets_de_musique_sur_la_ligne_du_titre(carte):
    """Musique, petite fenêtre : onglets, puce « + n » et application au milieu de la bande du titre,
    comme la croix. Leur zone va du haut de la carte à la page dessous ; au-dessus de la carte, le
    voile leur rend 20 px de plus, sinon un onglet raté de peu fermait la fenêtre."""
    lecteur, calques = lire(UI / "lecteur_popup.yaml"), lire(UI / "musique_calques.yaml")
    bande = int(re.search(r"modal_header\.yaml, vars: \{ hdr_h: (\d+)", lecteur).group(1))
    onglets = re.findall(r"id: musique_onglet_\d, .*?y: (\d+), h: (\d+) \}", calques)
    assert len(onglets) == 4 and len(set(onglets)) == 1
    (y, h), = {(int(a), int(b)) for a, b in onglets}
    assert 2 * y + h == bande <= jeton("modal_body_y", carte) and y < constantes_cpp(lire(TAB5 / "socle" / "tab5_geometrie.h"), carte)["kCorpsY"]
    for texte, ident in ((calques, "musique_groupe"), (lecteur, "lecteur_app")):
        bloc = texte.split(f"id: {ident}\n", 1)[1]
        assert 2 * _nombre(bloc, "y") + _nombre(bloc, "height") == bande, ident
    assert _zone("kZoneOngletTitre") == (0, y, 0, bande - y - h), "du haut de la carte à la page"
    assert _zone("kZoneOngletVoile") == (0, y + 20, 0, 0)
    titre_x = int(re.search(r"align: LEFT_MID\n\s+x: (\d+)", lire(UI / "modal_header.yaml")).group(1))
    assert f"constexpr int32_t kTitreX = {titre_x};" in lire(TAB5 / "ecran" / "tab5_musique.cpp"), "la puce suit le nom"


def test_le_voile_demande_d_abord_aux_onglets():
    assert "if (!voile_onglet_touche()) {" in lire(UI / "modal_scrim.yaml")
    assert "if (!dans_zone(o, kZoneOngletVoile, p)) continue;" in ANIM


def test_un_appui_dans_la_marge_d_une_fenetre_ne_change_rien():
    """Le fond d'une fenêtre est un bouton (il protège l'accueil dessous) : le thème LVGL l'assombrissait
    en entier tant que le doigt restait dans la marge."""
    assert 'pressed:\n    recolor_opa: ${ "0%" if (scrim_opa | int) == 100 else "14%" }\n' in lire(UI / "modal_scrim.yaml")


def test_la_croix_repond_seule():
    """La bande du titre a toute la hauteur de la zone (test plus haut) : plus besoin qu'elle réponde
    à la place de la croix (barre_rappel, jusqu'au 31/12/2026). Un doigt qui se pose sur elle la
    presse comme n'importe quel bouton : LVGL ne ferme que si l'appui est parti d'elle."""
    poser = ANIM.split("static void zones_marques_poser(", 1)[1].split("\n}\n", 1)[0]
    assert "barre_rappel" not in ANIM and "zone_tactile(o, croix ? kZoneCroix : (" in poser
    assert "if (!croix) s_onglets.push_back(o);" in poser


def _lignes(f) -> list[str]:
    return [li for li in lire(f).splitlines() if li.strip() and not li.lstrip().startswith("#")]


def _retraits(lignes: list[str], *modeles: str) -> list[int]:
    """Le retrait de chaque inclusion d'un de ces modèles : deux frères ont le même."""
    motif = re.compile(rf"( +)- !include (?:{{ file: )?(?:{'|'.join(map(re.escape, modeles))})\b")
    return [len(m.group(1)) for li in lignes if (m := motif.match(li))]


def test_la_barre_de_titre_est_le_premier_enfant_de_sa_carte():
    """zones_marques_poser() reconnaît la croix à cela."""
    vues = 0
    for f in sorted(UI.glob("*.yaml")):
        lignes = _lignes(f)
        for i, li in enumerate(lignes):
            if li.lstrip().startswith("- !include { file: modal_header.yaml"):
                vues += 1
                assert lignes[i - 1].strip() == "widgets:", f.name
    assert vues >= 20


def test_un_onglet_n_est_jamais_dans_un_premier_enfant():
    """Sinon zones_marques_poser() le prendrait pour une croix. Les onglets sont des enfants directs
    de la carte, après la barre de titre, et le voile passe avant la carte."""
    a_onglets = {f.name for f in TAB5.rglob("*.yaml") if _retraits(_lignes(f), *ONGLETS)}
    # Musique, et la page Caméra des Réglages : leurs onglets sont dans un calque, inclus dans la
    # carte après la barre de titre.
    calques = {"musique_calques.yaml": ("lecteur_popup.yaml", "musique_calques.yaml"),
               "reglages_camera.yaml": ("reglages_popup.yaml", "reglages_camera${")}
    assert set(calques) <= a_onglets and len(a_onglets) >= 11
    for nom in sorted(a_onglets):
        fenetre, *modeles = calques.get(nom, (nom, *ONGLETS))
        lignes = _lignes(UI / fenetre)
        premier = lignes[lignes.index("  widgets:") + 1]
        assert premier.startswith("    - !include { file: modal_scrim.yaml"), (fenetre, "le voile d'abord")
        (barre,) = _retraits(lignes, "modal_header.yaml")
        assert barre > 4 and set(_retraits(lignes, *modeles)) == {barre}, (fenetre, "des frères de la barre de titre")


def test_une_zone_ne_prend_rien_pour_un_bouton_qu_on_ne_voit_pas():
    """« ⋯ » transparent garde sa seule place ; un curseur caché ou fixe laisse la sienne à ce qui
    est derrière (essayé aussi au doigt virtuel, glissements_imprecis)."""
    zone = ANIM.split("static void zone_rappel(", 1)[1].split("\n}\n", 1)[0]
    assert "transparent = lv_obj_get_style_opa(o, LV_PART_MAIN) == LV_OPA_TRANSP;" in zone
    assert "info->res = dans_zone(o, transparent ? ZoneTactile{} : z, *info->point);" in zone
    curseur = ANIM.split("static void curseur_rappel(", 1)[1].split("\n}\n", 1)[0]
    assert "->res = !lv_obj_is_hidden(curseur) && lv_obj_is_clickable(curseur);" in curseur
    # La transparence de « ⋯ » est bien celle que lit zone_rappel : opa, pas bg_opa.
    assert "lv_obj_set_style_opa(plus, opa, LV_PART_MAIN)" in lire(TAB5 / "ecran" / "tab5_maison.cpp")


def _tuile_moins_plus(carte: str, interface: str | None) -> tuple[int, int, int]:
    """(largeur de la tuile, largeur de − et de +, marge ajoutée vers la valeur) dans un accueil."""
    _, cx, cy = _cotes(carte)
    places = _places(interface) if interface else {}

    def largeur(widget: str, sinon: int) -> int:
        voulue = places.get(widget, (None,) * 4)[2]
        return sinon if voulue is None else cx(voulue)

    corps = lire(TAB5 / "ecran" / "tab5_reglables.cpp").split("void reglables_zones_poser() {", 1)[1].split("\n}\n", 1)[0]
    x, h, retrait, marge = map(int, re.search(
        r"kPasX = acc_x\((\d+)\), kPasL = acc_y\((\d+)\) - (\d+), kPasMarge = acc_x\((\d+)\);", corps).groups())
    assert (cx(x), cy(h) - retrait) == (jeton("acc_pas_x", carte), jeton("acc_pas_l", carte)), "les cotes du YAML"
    assert "std::clamp<int32_t>(kPasMarge - large, 0, kPasMarge)" in corps
    assert "zone_tactile(u.moins, {kPasX, 10, valeur, 10});" in corps
    assert "zone_tactile(u.plus, {valeur, 10, kPasX, 10});" in corps
    bouton = largeur("IW_MOINS", jeton("acc_pas_l", carte))
    assert bouton == largeur("IW_PLUS", jeton("acc_pas_l", carte)), "la zone de + se calcule sur la largeur de −"
    return (largeur("IW_CLIM_TUILE", jeton("acc_col_l", carte)), bouton,
            min(max(cx(marge) - (bouton - jeton("acc_pas_l", carte)), 0), cx(marge)))


@pytest.mark.parametrize("carte", CARTES)
@pytest.mark.parametrize("interface", [None, "Alertes", "Journee"])
def test_moins_et_plus_dans_les_trois_accueils(interface, carte):
    """Entre − et +, la valeur ouvre une fenêtre : la marge de l'un et de l'autre s'arrête avant
    elle, quelle que soit la bordure du thème. Tout tient dans la tuile, où LVGL cherche."""
    tuile, bouton, marge = _tuile_moins_plus(carte, interface)
    x, valeur = jeton("acc_pas_x", carte), jeton("acc_consigne_l", carte)
    for theme, (_, bordure) in _formes_du_cadre("style_clim_carte_page", 3).items():
        interieur = tuile - 2 * bordure
        debut = (interieur - valeur) // 2
        assert marge == 0 or x + bouton + marge <= debut, (theme, "− sur la valeur")
        assert marge == 0 or interieur - x - bouton - marge >= debut + valeur, (theme, "+ sur la valeur")
        assert 2 * (x + bouton + marge) < interieur, (theme, "− et + l'un sur l'autre")


def test_moins_et_plus_suivent_l_accueil():
    """Leur largeur change avec l'accueil : la zone se repose à chaque changement."""
    appliquer = lire(TAB5 / "ecran" / "tab5_interface.cpp").split("bool interface_appliquer() {", 1)[1].split("\n}\n", 1)[0]
    assert appliquer.index("if (interface_grande() && !entrer())") < appliquer.index("reglables_zones_poser();")
    poses = lire(TAB5 / "paquets" / "tab5-reglables.yaml")
    assert poses.index("u.plus = id(btn_clim_plus);") < poses.index("reglables_zones_poser();")


def test_un_glissement_ne_regle_rien():
    """Parti de − ou de +, ou d'à côté : les deux branches de chaque bouton le demandent."""
    boutons = lire(UI / "climate_card.yaml").split("id: btn_clim_minus\n", 1)[1]
    assert boutons.count("return !appui_parti() && reglables_clim_choisie();") == 2
    assert boutons.count("if (!appui_parti()) reglables_pas(") == 2


@pytest.mark.parametrize("carte", CARTES)
def test_plus_de_maison_sous_le_nom(carte):
    """« ⋯ » reste dans sa ligne, sous le nom : le reste de la ligne commande l'appareil."""
    maison = lire(TAB5 / "ecran" / "tab5_maison.cpp")
    c = constantes_cpp(contrat() + maison, carte)
    tab5, etroite = re.search(r"kPlusZone = kMiseEnPageTab5 \? ZoneTactile{(.+?)} : ZoneTactile{(.+?)};", maison).groups()
    gauche, haut, _, bas = (8 if v == "kPlusX" else int(v) for v in (tab5 if carte == "tab5" else etroite).split(", "))
    hauteur, air, y = c["kLigneH"], c["kLigneAir"], c["kEtageY"] + (c["kPastille"] - 36) // 2
    assert air + 26 <= y - haut and y + 36 + bas <= hauteur
    colonne = (c["kCarteL"] - 2 * c["kMarge"] - 4 * c["kEcart"]) // 5
    assert gauche + 36 + 8 <= 0.35 * colonne


def test_curseurs_de_musique():
    """Entre un curseur et les boutons d'au-dessous ou d'au-dessus, 4 px au moins."""
    lecteur, musique = lire(TAB5 / "paquets" / "tab5-lecteur.yaml"), lire(TAB5 / "paquets" / "tab5-musique.yaml")

    def zone(texte: str, objet: str) -> tuple[int, int]:
        return tuple(int(v) for v in re.search(rf"zone_curseur\({objet}, {{7, (\d+), 7, (\d+)}}\);", texte).groups())

    haut, bas = zone(lecteur, r"u\.position")
    y1, y2 = _curseur("lecteur_popup.yaml", "lecteur_barre")
    assert y1 - haut >= 0 and y2 + bas <= 64 - 4  # lecture / pause, y 64 à 160
    haut, bas = zone(lecteur, r"u\.volume")
    y1, y2 = _curseur("lecteur_popup.yaml", "lecteur_volume")
    assert y1 - haut >= 160 + 4 and y2 + bas <= 232
    haut, bas = zone(musique, "volume")
    y1, y2 = _curseur("musique_piece.yaml", "musique_piece_volume_${n}")
    assert y1 - haut >= 54 + 26 and y2 + bas <= 126 - 4  # l'état au-dessus, les boutons au-dessous
