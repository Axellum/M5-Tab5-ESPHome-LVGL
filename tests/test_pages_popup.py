# -*- coding: utf-8 -*-
"""Popup à pages (ADR-0046, 09/10/2026) : la brique commune des popups à plusieurs pages
(Tab5/ecran/tab5_pages.cpp), lue dans le vrai C++.

On vérifie :
- le geste : arrêté au popup (GESTURE_BUBBLE retiré), ignoré quand il part d'un curseur,
  d'un arc ou d'un rouleau, sans effet sous deux pages, lever du doigt muet, page voisine en boucle ;
  branché sans doublon (le rappel retiré avant d'être ajouté) ;
- les onglets (« Le plein écran », 31/12/2026) : en bas, centrés dans leur piste
  (pages_piste.yaml, posée juste avant le premier) ; leur calcul refait (tests/commun.py,
  `onglets`) avec les vrais noms de chaque fenêtre, dans les sept langues et sur chaque carte :
  aucun nom coupé, tout dans le corps ; des noms de l'utilisateur trop longs raccourcissent sans
  rien faire déborder ;
- toutes les fenêtres à pages passent par la brique ;
- les boutons de vue d'un graphique (24 h, 7 jours…) ont la même piste, posée juste avant le
  premier (vue_piste.yaml), que vues_peindre() étire autour d'eux ;
- un seul geste de page dans le firmware hors carrousel des clims (à brancher plus tard) :
  plus aucune copie dans les Réglages."""
import re

import pytest

import ecrans  # noqa: F401
from scenarios import PIECES  # noqa: E402  (tools/demo, chemin ajouté par ecrans)
from tests.commun import (CARTES, FENETRES, LANGUES, TAB5, boites, constantes_cpp, fenetre, jeton, largeur_texte,
                          lire, onglets, textes, widgets)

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


# Les onglets de Musique sont dans son calque (musique_calques.yaml), inclus dans sa fenêtre.
A_PAGES = tuple(f for f in FENETRES if f == "lecteur_popup.yaml" or "file: pages_onglet.yaml" in lire(TAB5 / "ui_components" / f))


def _noms(motif: str, fichier: str) -> list[str]:
    noms = re.findall(r'"([^"]+)"', re.search(motif, lire(TAB5 / "ecran" / fichier), re.S).group(1))
    assert len(noms) >= 4, (fichier, noms)
    return noms


def _noms_du_yaml(fichier: str) -> list[str]:
    return re.findall(r'file: pages_onglet\.yaml, vars: \{ [^}]*label_text: "([^"]+)" \}', lire(TAB5 / "ui_components" / fichier))


def _pages() -> dict[str, list[str]]:
    """Les vrais noms des pages de chaque fenêtre, en français (la clé de tr()) ; ceux que donne
    l'utilisateur : les pièces de la maison de démo."""
    pieces = [p.nom for p in PIECES.values()]
    return {
        "alarm_popup.yaml": _noms_du_yaml("alarm_popup.yaml"),
        "meteo_popup.yaml": _noms_du_yaml("meteo_popup.yaml"),
        "reglages_popup.yaml": _noms_du_yaml("reglages_popup.yaml") + _noms_du_yaml("reglages_camera.yaml"),
        "energie_popup.yaml": _noms(r"kNomsPages\[\w*\] = \{(.*?)\};", "tab5_energie.cpp"),
        "voitures_popup.yaml": _noms(r"kPages\[\w*\] = \{(.*?)\n\};", "tab5_voitures.cpp"),
        "maison_popup.yaml": ["Pièces %d à %d"] * 4,
        "light_popup.yaml": pieces, "volet_popup.yaml": pieces, "historique_popup.yaml": pieces,
        "tv_remote_popup.yaml": ["Télécommande"] * 4,
        "lecteur_popup.yaml": ["lecteur|Lecture", "Playlists", "Pièces", "Bibliothèque"],
    }


def _dans_la_langue(noms: list[str], langue: str) -> list[str]:
    """Les noms affichés ; « Pièces %d à %d » et « Télécommande n » remplis comme le C++."""
    traduits = [textes(nom)[langue] for nom in noms]
    if noms[0] == "Pièces %d à %d":  # vingt pièces au plus : des nombres de deux chiffres
        return [mot % (4 * i + 13, 4 * i + 16) for i, mot in enumerate(traduits)]
    return [f"{mot} {i + 1}" for i, mot in enumerate(traduits)] if noms[0] == "Télécommande" else traduits


def test_chaque_fenetre_a_pages_a_ses_vrais_noms_ici():
    assert set(_pages()) == set(A_PAGES), "fenêtre à pages sans noms à vérifier"
    for fichier, noms in _pages().items():
        assert 4 <= len(noms) <= sum("_onglet_" in str(p.get("id")) for _t, p in widgets(fenetre(fichier))), fichier
    assert len(_pages()["reglages_popup.yaml"]) == 5, "la page Caméra compte sur le Tab5"


@pytest.mark.parametrize("fichier", A_PAGES)
def test_la_piste_est_posee_juste_avant_le_premier_onglet(fichier):
    """pages_onglets() prend pour piste le frère qui précède le premier onglet : ailleurs, elle
    élargirait et cacherait autre chose. Les onglets se suivent, pages 0, 1, 2… dans l'ordre,
    chacun appelant sa page ; une seule piste par fenêtre."""
    rangees = [props["widgets"] for _t, props in widgets(fenetre(fichier)) if isinstance(props.get("widgets"), list)]

    def est_onglet(w):
        # La page Caméra (Tab5) pose son onglet dans son propre calque, après les autres.
        ident = str(w.get("button", {}).get("id"))
        return "_onglet_" in ident and ident != "reglages_onglet_camera"

    def est_piste(w):
        obj = w.get("obj") or {}
        return obj.get("styles") == "style_bg_piste" and str(obj.get("y")) == str(jeton("onglets_y"))

    (freres,) = [r for r in rangees if any(est_onglet(w) for w in r)]
    premier = next(i for i, w in enumerate(freres) if est_onglet(w))
    assert premier > 0 and est_piste(freres[premier - 1]), (fichier, "la piste juste avant le premier onglet")
    assert sum(est_piste(w) for r in rangees for w in r) == 1, fichier
    nb = sum(est_onglet(w) for w in freres)
    assert all(est_onglet(w) for w in freres[premier:premier + nb]), (fichier, "les onglets se suivent")
    appels = [w["button"]["on_short_click"][0]["lambda"] for w in freres[premier:premier + nb]]
    fonctions, pages = zip(*(re.fullmatch(r"if \(!appui_parti\(\)\) (\w+)\((\d+)\);", a).groups() for a in appels))
    assert len(set(fonctions)) == 1 and [int(p) for p in pages] == list(range(nb)), (fichier, appels)


def test_le_calcul_refait_est_celui_du_cpp():
    """`onglets` de tests/commun.py n'a de sens que si pages_onglets() fait encore ce calcul."""
    corps = _corps(_cpp(), "void pages_onglets(")
    for ligne in (
            "n = n < 2 ? 0 : std::min({n, max, kOngletsMax});",
            "lv_obj_get_child(lv_obj_get_parent(onglets[0]), lv_obj_get_index(onglets[0]) - 1);",
            "largeur[i] = ui_largeur_texte(l, nom(i)) + 2 * kOngletAir;",
            "largeur[i] += ui_largeur_texte(l, suffixes[i]);",
            "plafond = std::max(plafond, largeur[i]);",
            "const int32_t place = kCorpsW - 2 * kPisteMarge - (n - 1) * kOngletEcart;",
            "s += std::min(largeur[i], plafond);",
            "while (somme() > place) plafond--;",
            "const int32_t total = somme() + 2 * kPisteMarge + (n - 1) * kOngletEcart;",
            "lv_obj_set_width(piste, total);",
            "int32_t x = (kCarteL - total) / 2 + kPisteMarge;",
            "const int32_t w = std::min(largeur[i], plafond);",
            "x += w + kOngletEcart;",
            "w - 2 * kOngletAirMin,",
            "choix_peindre(onglets, n, courante);"):
        assert ligne in corps, ligne
    # Sous deux pages : ni onglets, ni piste.
    assert "ui_hidden(piste, n == 0);" in corps and "ui_hidden(onglets[i], i >= n);" in corps


@pytest.mark.parametrize("fichier", A_PAGES)
@pytest.mark.parametrize("carte", CARTES)
def test_noms_des_pages_entiers_dans_les_sept_langues(carte, fichier):
    """Chaque fenêtre, avec ses vrais noms : aucun coupé (« Aujourd'… », « Producti… » l'étaient sur
    la 7B, 09/11/2026), la piste dans le corps, centrée, les onglets à 4 px l'un de l'autre. Un nom
    que l'utilisateur ou le nombre de pièces allonge a le droit d'être raccourci, pas de déborder."""
    c = constantes_cpp(_cpp(), carte)
    corps_x, corps_w = 24, jeton("corps_w", carte)
    for langue in LANGUES:
        noms = _dans_la_langue(_pages()[fichier], langue)
        places = onglets(noms, carte)
        assert len(places) == len(noms), (fichier, langue)
        debut, fin = places[0][0] - c["kPisteMarge"], places[-1][0] + places[-1][1] + c["kPisteMarge"]
        assert corps_x <= debut and fin <= corps_x + corps_w, (fichier, carte, langue, debut, fin)
        assert abs(debut + fin - jeton("modal_card_w", carte)) <= 1, (fichier, "centrés")
        assert {b[0] - a[0] - a[1] for a, b in zip(places, places[1:])} == {c["kOngletEcart"]}
        for nom, (_x, l) in zip(noms, places):
            assert largeur_texte(nom) + 2 * c["kOngletAirMin"] <= l, (fichier, carte, langue, nom, l)


@pytest.mark.parametrize("carte", CARTES)
def test_des_noms_trop_longs_ne_debordent_pas(carte):
    """Dix pièces au nom interminable (l'utilisateur les nomme) : la piste s'arrête aux bords du
    corps et chaque onglet garde une largeur qu'un doigt atteint ; un nom court, au milieu de longs,
    reste entier ; une seule page : pas d'onglet."""
    corps_w, c = jeton("corps_w", carte), constantes_cpp(_cpp(), carte)
    places = onglets(["Chambre des parents au premier étage"] * 10, carte)
    assert places[-1][0] + places[-1][1] + c["kPisteMarge"] <= 24 + corps_w and places[0][0] >= 24 + c["kPisteMarge"]
    assert min(l for _x, l in places) >= 80, carte
    places = onglets(["Salon"] + ["Chambre des parents au premier étage"] * 6, carte)
    assert places[0][1] == largeur_texte("Salon") + 2 * c["kOngletAir"], carte
    assert onglets(["Salon"], carte) == []


@pytest.mark.parametrize("carte", CARTES)
def test_onglets_dans_leur_piste_en_bas(carte):
    """L'onglet est dans la hauteur de la piste, 5 px autour (kPisteMarge) ; la piste
    sous la page et dans l'écran (son arrondi : piste_arrondir)."""
    marge = _constante("kPisteMarge")
    for fichier in A_PAGES:
        piste = next(b for b in boites(fichier, carte) if b.props.get("styles") == "style_bg_piste"
                     and str(b.props.get("y")) == str(jeton("onglets_y", carte)))
        onglet = next(b for b in boites(fichier, carte) if "_onglet_" in str(b.props.get("id")))
        assert (onglet.y - piste.y, piste.bas - onglet.bas) == (marge, marge), (fichier, carte)
        assert piste.y >= jeton("modal_body_y", carte) + jeton("page_h", carte) and piste.bas < jeton("modal_card_h", carte)


@pytest.mark.parametrize("carte", CARTES)
def test_vues_d_un_graphique_dans_leur_piste(carte):
    """vues_peindre() prend pour piste le frère qui précède le premier bouton de vue et l'étire du
    premier au dernier, kVueMarge de plus de chaque côté : elle doit être là (sinon c'est le titre
    qui serait étiré), les boutons se suivre sans se toucher et tenir en hauteur dans la piste."""
    corps = _corps(_cpp(), "void vues_peindre(")
    assert "lv_obj_get_index(boutons[0]) - 1);" in corps and "droite - gauche + 2 * kVueMarge" in corps
    marge = _constante("kVueMarge")
    groupes = {}
    for fichier in FENETRES:
        toutes = boites(fichier, carte)
        for b in toutes:
            m = re.fullmatch(r"(\w+)_vue_(\d)", str(b.props.get("id")))
            if m:
                groupes.setdefault((fichier, m.group(1)), []).append((int(m.group(2)), b))
    assert {prefixe for _f, prefixe in groupes} == {"historique", "energie", "energie_bilan"}
    for (fichier, prefixe), rang in groupes.items():
        assert [n for n, _b in rang] == list(range(len(rang))), prefixe
        parent = rang[0][1].parent
        avant = next(i for i, w in enumerate(parent.props["widgets"])
                     if w.get("button", {}).get("id") == f"{prefixe}_vue_0") - 1
        piste = next(b for b in boites(fichier, carte) if b.parent is parent and b.props is parent.props["widgets"][avant].get("obj"))
        assert piste.props["styles"] == "style_bg_piste", (fichier, prefixe, "la piste juste avant le premier bouton")
        # Le quatrième bouton du Bilan (« Voitures ») se range par le C++ : tests/test_energie.py.
        trois = [b for _n, b in rang[:3]]
        assert all(b.x - a.droite >= marge for a, b in zip(trois, trois[1:])), (carte, prefixe)
        assert all(piste.y + marge <= b.y and b.bas <= piste.bas - marge for b in trois), (carte, prefixe)
        assert trois[0].x - marge >= parent.x and trois[-1].droite + marge <= parent.droite, (carte, prefixe)


def test_toutes_les_fenetres_a_pages_par_la_brique():
    """Une seule place et un seul dessin pour les onglets : chaque fenêtre qui a une piste est peinte
    par pages_onglets(), et aucune ne calcule plus la sienne."""
    appels = {f.name for f in (TAB5 / "ecran").glob("*.cpp")
              if f.name != "tab5_pages.cpp" and "pages_onglets(" in lire(f)}
    assert appels == {"alarm_render.cpp", "tab5_energie.cpp", "tab5_historique.cpp", "tab5_maison.cpp", "tab5_meteo.cpp",
                      "tab5_musique.cpp", "tab5_reglages.cpp", "tab5_telecommande.cpp", "tab5_tuiles_popups.cpp", "tab5_voitures.cpp"}
    for f in (TAB5 / "ecran").glob("*.cpp"):
        if f.name == "tab5_pages.cpp":
            continue
        assert not re.search(r"\bconstexpr int32_t kOnglet(L|Ecart|sX|sDebut|sFin)\w*", lire(f)), f.name


def test_reglages_par_la_brique():
    cpp = lire(TAB5 / "ecran" / "tab5_reglages.cpp")
    assert "pages_brancher(&s_pages);" in cpp
    # Les choix d'un réglage : la même recette que les onglets (le remplissage d'accent, la piste).
    peindre = _corps(cpp.replace("\r\n", "\n"), "void peindre_choix(")
    assert "piste_arrondir(lv_obj_get_parent(boutons[0]), boutons[0]);" in peindre
    assert "choix_peindre(boutons, n, actif);" in peindre
    # Le geste n'est écrit qu'une fois (le carrousel des clims, ADR-0038, a encore le sien :
    # à brancher sur la brique par une PR à part).
    for f in (TAB5 / "ecran").glob("*.cpp"):
        if f.name in ("tab5_pages.cpp", "tab5_clim.cpp"):
            continue
        assert not re.search(r"lv_obj_add_event_cb\([^;]*LV_EVENT_GESTURE", lire(f)), f.name


def test_temperature_par_la_brique():
    """Popup Température (ADR-0047) : son geste et ses onglets par la brique. Plus de pages que
    d'onglets (dix pièces, ADR-0066) : une fenêtre de sept noms autour de la page
    affichée, le glissement les parcourt toutes."""
    cpp = lire(TAB5 / "ecran" / "tab5_historique.cpp").replace("\r\n", "\n")
    assert "pages_brancher(&s_pages);" in cpp
    assert "PagesPopup s_pages{nullptr, nombre_pages, rang_courant, afficher_page};" in cpp
    assert "pages_onglets(u.onglet, kOngletsMax, ptr, n, rang_courant() - s_premier_onglet);" in cpp
    assert "constexpr int kOngletsMax = 7;" in cpp and "int s_onglets[NB_CLES] = {};" in cpp
    assert "montrer_cle(s_onglets[page]);" in _corps(cpp, "void historique_onglet(")
    assert "void peindre_onglet(" not in cpp, "la couleur de l'onglet : choix_peindre"


def test_reveil_par_la_brique():
    """Popup Réveil (09/10/2026) : son geste et ses noms (ceux du YAML, traduits au démarrage) par la
    brique."""
    cpp = lire(TAB5 / "ecran" / "alarm_render.cpp").replace("\r\n", "\n")
    assert "PagesPopup s_pages{nullptr, nombre_pages, page_courante, reveil_afficher_page};" in cpp
    assert "s_pages.popup = u.popup;\n    pages_brancher(&s_pages);" in cpp
    afficher = _corps(cpp, "void reveil_afficher_page(")
    assert "pages_onglets(u.onglet, REVEIL_NB_PAGES, nullptr, REVEIL_NB_PAGES, page);" in afficher
