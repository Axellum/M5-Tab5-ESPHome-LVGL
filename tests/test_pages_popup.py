# -*- coding: utf-8 -*-
"""Popup à pages (ADR-0046, 09/10/2026) : la brique commune des popups à plusieurs pages
(Tab5/ecran/tab5_pages.cpp) — Réglages, Lumières, Volets, Température et Réveil — lue dans
le vrai C++.

On vérifie :
- le geste : arrêté au popup (GESTURE_BUBBLE retiré), ignoré quand il part d'un curseur,
  d'un arc ou d'un rouleau, sans effet sous deux pages, lever du doigt muet, page voisine en boucle ;
  branché sans doublon (le rappel retiré avant d'être ajouté) ;
- la géométrie des onglets : quatre pages tombent sur les noms des Réglages, cinq tiennent
  entre le titre et la croix ; à cinq pages, un popup à titre court (Énergie) étend la bande
  jusque sous le titre sur une carte étroite (7B : les noms n'y sont plus coupés) ;
- un seul geste de page dans le firmware hors carrousel des clims (à brancher plus tard) :
  plus aucune copie dans les Réglages."""
import re

import pytest

from tests.commun import CARTES, TAB5, geometrie_cpp, jeton, lire

PAGES = TAB5 / "ecran" / "tab5_pages.cpp"


def _cpp() -> str:
    return lire(PAGES).replace("\r\n", "\n")


def _corps(texte: str, signature: str) -> str:
    debut = texte.index(signature)
    i = texte.index("{", debut)
    profondeur = 0
    for j in range(i, len(texte)):
        profondeur += {"{": 1, "}": -1}.get(texte[j], 0)
        if profondeur == 0:
            return texte[i:j + 1]
    raise AssertionError(signature)


def _constante(nom: str) -> int:
    return int(re.search(rf"constexpr int32_t {nom} = (-?\d+);", _cpp()).group(1))


def test_geste_arrete_au_popup_et_branche_une_fois():
    brancher = _corps(_cpp(), "void pages_brancher(")
    assert "lv_obj_set_gesture_bubble(p->popup, false);" in brancher
    retire = "lv_obj_remove_event_cb_with_user_data(p->popup, geste_rappel, p);"
    ajoute = "lv_obj_add_event_cb(p->popup, geste_rappel, LV_EVENT_GESTURE, p);"
    assert retire in brancher and ajoute in brancher
    assert brancher.index(retire) < brancher.index(ajoute), "sans doublon : retiré avant d'être ajouté"


def test_geste_dans_une_confirmation_ne_tourne_pas_la_page():
    """Les confirmations des Réglages sont dans leur popup : un bouton touché en glissant
    changeait de page et refermait la question, sans réponse (28/12/2026)."""
    geste = _corps(_cpp(), "void geste_rappel(")
    # Dans la boucle qui s'arrête AVANT le popup, lui-même une fenêtre inscrite.
    boucle = geste.split("o != nullptr && o != p->popup;", 1)[1].split("const int n =", 1)[0]
    assert "if (ModalRegistry::est_fenetre(o)) return;" in boucle
    inscrites = lire(TAB5 / "paquets" / "tab5-navigation.yaml")
    for fenetre in ("overlay_confirm_ha", "overlay_confirm_reboot", "reglages_confirmation"):
        assert re.search(rf"add\(id\({fenetre}\),\s+nullptr,\s+ModalRegistry::SUBWINDOW\)", inscrites), fenetre


def test_geste_curseur_arc_et_lever_du_doigt():
    geste = _corps(_cpp(), "void geste_rappel(")
    assert "dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT" in geste
    # Un curseur ou un arc glissé de côté règle sa valeur ; sous deux pages, rien ; le
    # lever du doigt qui suit ne déclenche rien. Dans cet ordre.
    assert "lv_obj_check_type(o, &lv_slider_class) || lv_obj_check_type(o, &lv_arc_class)" in geste
    # Un rouleau (lv_roller, popup Réveil) se glisse de haut en bas ; en biais, LVGL y voit
    # aussi un geste gauche / droite : c'est son réglage (09/10/2026).
    assert "if (lv_obj_check_type(o, &lv_roller_class)) return;" in geste
    assert "if (n < 2) return;" in geste
    assert (geste.index("lv_arc_class") < geste.index("lv_roller_class") < geste.index("if (n < 2) return;")
            < geste.index("lv_indev_wait_release(indev);") < geste.index("p->afficher("))
    assert "reglages_page_voisine(p->courante(), n, dir == LV_DIR_LEFT)" in geste
    # Transitions instantanées : aucune animation dans la brique.
    assert "lv_anim" not in _cpp()


def _echelle(v: int, g: dict) -> int:
    """onglet_echelle() de tab5_geometrie.h, pour la carte de `g`."""
    zone = g["kOngletsFin"] - g["kOngletsDebutTab5"]
    if zone >= g["kOngletsZoneTab5"]:
        return v
    return (v * zone + g["kOngletsZoneTab5"] // 2) // g["kOngletsZoneTab5"]


def _x_onglets(n: int, carte: str = "tab5", titre_court: bool = False) -> tuple[list[int], int]:
    """Places et largeur des onglets de n pages (pages_onglets), sur la carte."""
    g = geometrie_cpp(carte)
    fin = g["kOngletsFinTab5"]
    etroite = g["kOngletsFin"] - g["kOngletsDebutTab5"] < g["kOngletsZoneTab5"]  # kCarteEtroite
    debut = g["kOngletsDebutTab5"] if titre_court and etroite else _constante("kOngletsDebut")
    ecart, largeur = _constante("kOngletEcart"), _constante("kOngletL")
    w5 = min(largeur, (fin - debut - (n - 1) * ecart) // n)
    xs5 = [fin - (n - i) * w5 - (n - 1 - i) * ecart for i in range(n)]
    return [g["kOngletsFin"] - _echelle(fin - x, g) for x in xs5], _echelle(w5, g)


def test_onglets_a_la_place_des_noms_des_reglages():
    """Quatre pages : les x des quatre noms des Réglages (reglages_popup.yaml) ; cinq
    pièces : entre la fin du titre (x 318) et la croix (8 px avant elle)."""
    popup = lire(TAB5 / "ui_components" / "reglages_popup.yaml")
    reglages = [int(x) for x in re.findall(r"file: reglages_onglet\.yaml, vars: \{ prefixe: reglages, id: \w+, x: (\d+),", popup)]
    xs, w = _x_onglets(4)
    assert xs == reglages and w == 200
    # Largeur par défaut de reglages_onglet.yaml (le Réveil passe la sienne, `w`).
    largeur = int(re.search(r"\n  width: \$\{ \(\(w \| default\((\d+)\) \| int\)",
                            lire(TAB5 / "ui_components" / "reglages_onglet.yaml")).group(1))
    assert largeur == w
    xs, w = _x_onglets(5)
    assert xs[0] >= _constante("kOngletsDebut") and xs[-1] + w == geometrie_cpp("tab5")["kOngletsFin"]
    assert w >= 150, "cinq noms de pièce lisibles"


# Le plus large des cinq noms du popup Énergie dans les sept langues : « Produzione » et
# « Producción » (roboto_700 à 22 px, somme des avances : 113 px ; le rendu de la 7B mesure
# « Aujourd'hui » à 110 px de texte pour 112 de métrique).
NOM_ENERGIE_LE_PLUS_LARGE = 113


def test_onglets_titre_court_cinq_pages():
    """Page Charges (ADR-0077), 7B : cinq onglets à partir de x 318 ne laissaient que 100 px
    de nom (« Aujourd'… », « Producti… » au rendu du 09/11/2026). Un popup à titre court
    (Énergie) étend la bande jusqu'à x 196, comme le Réveil : le plus large nom y tient.
    Sur le Tab5, et à quatre pages ou moins, rien ne bouge."""
    cpp = _cpp()
    assert "constexpr bool kCarteEtroite = onglet_echelle(kOngletsZoneTab5) < kOngletsZoneTab5;" in cpp
    corps = _corps(cpp, "void pages_onglets(")
    assert "titre_court && kCarteEtroite ? kOngletsDebutTab5 : kOngletsDebut;" in corps
    marge = _constante("kOngletMarge")
    for carte in CARTES:
        g = geometrie_cpp(carte)
        for n in (2, 3, 4):
            assert _x_onglets(n, carte, True) == _x_onglets(n, carte), (carte, n)
        xs, w = _x_onglets(5, carte, True)
        if carte == "tab5":
            assert (xs, w) == _x_onglets(5, carte), "le Tab5 garde ses 158 px"
            assert w == 158
            continue
        assert w - 2 * marge >= NOM_ENERGIE_LE_PLUS_LARGE, (carte, w)
        # Avant : le même nom était coupé (c'est ce que la correction répare).
        assert _x_onglets(5, carte)[1] - 2 * marge < NOM_ENERGIE_LE_PLUS_LARGE, carte
        # Toujours dans la carte : après le début de la bande du Réveil, jusqu'à la croix.
        debut = g["kOngletsFin"] - _echelle(g["kOngletsFinTab5"] - g["kOngletsDebutTab5"], g)
        assert xs[0] >= debut and xs[-1] + w == g["kOngletsFin"], carte
        assert all(xs[i] + w <= xs[i + 1] for i in range(4)), "onglets sans recouvrement"


def test_titre_court_reserve_a_l_energie():
    """Seul le popup Énergie passe `titre_court` : les noms de pièces, de télécommandes et de
    groupes sont à l'utilisateur, leur bande garde sa place (aucun écran existant ne bouge)."""
    avec = []
    for f in (TAB5 / "ecran").glob("*.cpp"):
        if f.name == "tab5_pages.cpp":  # la définition de la brique
            continue
        for appel in re.findall(r"\bpages_onglets\([^;]*;", lire(f).replace("\r\n", "\n")):
            if "titre_court" in appel or appel.rstrip().endswith("true);"):
                avec.append(f.name)
    assert avec == ["tab5_energie.cpp"], avec


@pytest.mark.parametrize("carte", CARTES)
def test_onglets_dans_la_carte(carte):
    """Sur chaque carte (ADR-0061), les onglets finissent 8 px avant la croix (modal_header.yaml :
    80 px à 10 px du bord droit de la carte) et ne passent pas sous le titre (x 196 au
    moins sur le Tab5, réduit comme eux) ; sur le Tab5, rien ne bouge."""
    g = geometrie_cpp(carte)
    assert g["kOngletsFin"] == g["kCarteL"] - 10 - 80 - 12
    debut = g["kOngletsFin"] - _echelle(g["kOngletsFinTab5"] - g["kOngletsDebutTab5"], g)
    for n in (2, 3, 4, 5):
        xs, w = _x_onglets(n, carte)
        assert xs[-1] + w <= g["kOngletsFin"], (carte, n)
        assert xs[0] >= debut, (carte, n)
        assert w >= 100, (carte, n, "nom lisible")
    if carte == "tab5":
        assert g["kOngletsFin"] == g["kOngletsFinTab5"]
    # Le YAML fait le même calcul (reglages_onglet.yaml : onglets_fin, onglets_zone).
    assert jeton("onglets_fin", carte) == g["kOngletsFin"]
    assert jeton("onglets_zone", carte) == min(g["kOngletsFin"] - g["kOngletsDebutTab5"], g["kOngletsZoneTab5"])


def test_reglages_par_la_brique():
    cpp = lire(TAB5 / "ecran" / "tab5_reglages.cpp")
    assert "pages_brancher(&s_pages);" in cpp
    assert "constexpr auto peindre_choix = &choix_peindre;" in cpp
    # Le geste n'est écrit qu'une fois (le carrousel des clims, ADR-0038, a encore le sien :
    # à brancher sur la brique par une PR à part).
    for f in (TAB5 / "ecran").glob("*.cpp"):
        if f.name in ("tab5_pages.cpp", "tab5_clim.cpp"):
            continue
        assert not re.search(r"lv_obj_add_event_cb\([^;]*LV_EVENT_GESTURE", lire(f)), f.name


def test_temperature_par_la_brique():
    """Popup Température (ADR-0047) : son geste et la couleur de l'onglet affiché par la
    brique ; la place de ses onglets (après le titre, jusqu'à sept) reste la sienne. Plus de
    pages que d'onglets (dix pièces, ADR-0066) : une fenêtre de sept noms autour de la page
    affichée, le glissement les parcourt toutes."""
    cpp = lire(TAB5 / "ecran" / "tab5_historique.cpp").replace("\r\n", "\n")
    assert "pages_brancher(&s_pages);" in cpp
    assert "PagesPopup s_pages{nullptr, nombre_pages, rang_courant, afficher_page};" in cpp
    assert "choix_peindre(u.onglet, n, rang_courant() - s_premier_onglet);" in cpp
    assert "constexpr int kOngletsMax = 7;" in cpp and "int s_onglets[NB_CLES] = {};" in cpp
    assert "montrer_cle(s_onglets[page]);" in _corps(cpp, "void historique_onglet(")
    assert "void peindre_onglet(" not in cpp, "la couleur de l'onglet : choix_peindre"


def test_reveil_par_la_brique():
    """Popup Réveil (09/10/2026) : son geste et la couleur du nom de la page affichée par la
    brique ; la place de ses noms reste celle du YAML (alarm_popup.yaml), pas pages_onglets."""
    cpp = lire(TAB5 / "ecran" / "alarm_render.cpp").replace("\r\n", "\n")
    assert "PagesPopup s_pages{nullptr, nombre_pages, page_courante, reveil_afficher_page};" in cpp
    assert "s_pages.popup = u.popup;\n    pages_brancher(&s_pages);" in cpp
    afficher = _corps(cpp, "void reveil_afficher_page(")
    assert "choix_peindre(u.onglet, REVEIL_NB_PAGES, page);" in afficher
    assert "pages_onglets(" not in cpp
