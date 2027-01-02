# -*- coding: utf-8 -*-
"""Géométrie écrite deux fois, en YAML et en C++ (le C++ ne lit pas les substitutions
ESPHome) : ce test la tient égale des deux côtés (audit des conteneurs du 01/10/2026).

- Largeur des panneaux de la carte centrale : ${central_w} (Tab5/paquets/tab5-ui-tokens.yaml)
  et kPanneauCentralL (tab5_geometrie.h ; kLargeurPanneauCentral de tab5_central.cpp,
  réponse vocale longue).
- Colonnes du calendrier : les en-têtes « Lun »…« Dim » de calendar_popup.yaml (jetons
  cal_col_*) et les cases construites par cal_grid_build() (kCalColX0, kCalColPas, kCalColW
  de tab5_geometrie.h). Un écart décale les noms des jours de leurs cases.
- Géométrie partagée du C++ (Tab5/socle/tab5_geometrie.h, lot L5 de l'audit du 07/10/2026) :
  carte modale égale aux jetons, corps des popups Énergie et Température égal à leur
  YAML, et aucune copie locale de ces constantes ni des littéraux 1280 / 1250.
- Une taille d'écran par carte (ADR-0061) : l'écran et la carte modale du C++ (drapeaux
  -DTAB5_… de chaque carte) égaux aux jetons calculés pour cette carte, pour CHAQUE carte ;
  les défauts de l'en-tête sont ceux du Tab5. Depuis le lot 2 du portage, ce que les popups
  ont en commun (corps, graphique, demi-cartes, onglets, colonnes du calendrier, lignes des
  pièces, panneaux de la carte centrale) suit la carte : égal des deux côtés et dans la carte,
  carte par carte ; sur le Tab5, les valeurs au pixel.
- « Le plein écran » (31/12/2026) : la fenêtre prend l'écran ; une fenêtre à onglets a un corps
  moins haut (page_h, kPageH), en YAML (`corps_h: "${page_h}"` à son inclusion) comme en C++
  (hauteur_page). Chaque fenêtre est posée à l'écran, carte par carte (tests/commun.py,
  `boites`) : aucun widget ne dépasse de celui qui le tient, chaque texte écrit d'un bouton y
  tient dans les sept langues, et les cartes des Réglages, des Volets et des Lumières ne se
  couvrent pas.
"""
import os
import re

import yaml
import pytest
from tests.commun import (CARTES, DRAPEAUX_CARTE, FENETRES, LANGUES, ChargeurSansBalises as _Chargeur,
                          _jetons as jetons_resolus, boite, boites, charger, constantes_cpp, contrat, fenetre, geometrie,
                          geometrie_cpp, jeton, jetons_fenetre, largeur_texte as _largeur_roboto_22, lire as _lire,
                          resoudre, source, sources, taille_police, textes, widgets)

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
JOURS = ["Lun", "Mar", "Mer", "Jeu", "Ven", "Sam", "Dim"]


def _resolu(valeur, carte="tab5"):
    """Une valeur YAML (littéral ou `${jeton}`), calculée pour la carte."""
    v = resoudre(valeur, jetons_resolus(carte))
    return int(v) if isinstance(v, str) and re.fullmatch(r"-?\d+", v) else v


# Tab5/socle/tab5_geometrie.h : constantes entières, éventuellement calculées des précédentes.
GEOMETRIE = "tab5_geometrie.h"
GEOMETRIE_NOMS = ("kEcranL", "kEcranH", "kCarteL", "kCarteH", "kCorpsY", "kCorpsX", "kCorpsW", "kCorpsH",
                  "kCartesEcart", "kGraphiqueL", "kAxeLibelleL", "kDemiL", "kDemiX", "kPiecesMax", "kTuilesMax",
                  "kPlacesTuiles", "kAccCaseEcart",
                  "kLecteurPochette", "kLecteurColX", "kLecteurColL", "kMusiqueGrilleY", "kMusiqueGrilleH",
                  "kMusiquePieceL", "kMusiquePieceH", "kMusiqueCadre", "kMusiqueElementL", "kMusiqueElementH", "kPageMarge", "kOngletsH", "kOngletsY", "kPageAirBas",
                  "kPageH", "kPageHTab5", "kMeteoHautH", "kCalColPas", "kCalColW", "kCalColX0",
                  "kPieceLignePas", "kPieceLigneH", "kCentralCarteL", "kPanneauCentralL",
                  "kCorpsWTab5", "kCorpsHTab5", "kPieceLigneL", "kPieceLigneTexteX")
# Le même nombre, jeton YAML (tab5-ui-tokens.yaml) ↔ constante C++, sur chaque carte.
JETONS_CPP = {"corps_w": "kCorpsW", "corps_h": "kCorpsH", "graphique_l": "kGraphiqueL", "demi_w": "kDemiL",
              "demi_x": "kDemiX", "page_marge": "kPageMarge", "onglets_h": "kOngletsH",
              "lecteur_pochette_c": "kLecteurPochette", "lecteur_col_x": "kLecteurColX", "lecteur_col_l": "kLecteurColL",
              "musique_grille_y": "kMusiqueGrilleY", "musique_piece_l": "kMusiquePieceL",
              "musique_piece_h": "kMusiquePieceH", "musique_cadre": "kMusiqueCadre", "musique_element_l": "kMusiqueElementL",
              "onglets_y": "kOngletsY", "page_h": "kPageH", "meteo_haut_h": "kMeteoHautH", "cal_col_pas": "kCalColPas",
              "cal_col_w": "kCalColW", "cal_col_x0": "kCalColX0", "piece_ligne_pas": "kPieceLignePas",
              "piece_ligne_h": "kPieceLigneH", "central_carte_w": "kCentralCarteL", "central_w": "kPanneauCentralL",
              "piece_ligne_l": "kPieceLigneL", "piece_ligne_texte_x": "kPieceLigneTexteX",
              # Accueil (lot 3 du portage).
              "acc_marge": "kAccMarge", "acc_col_l": "kAccColL", "acc_horloge_l": "kAccHorlogeL",
              "acc_horloge_h": "kAccHorlogeH", "acc_ligne_l": "kAccLigneL", "acc_centrale_y": "kAccCentraleY",
              "acc_tuile_l": "kAccTuileL", "acc_tuile_pas": "kAccTuilePas",
              "acc_tuile_h": "kAccTuileH", "acc_tuile_cell_y": "kAccTuileY",
              "police_pct": "kPolicePct", "hor_dx": "kHorlogeDx", "hor_dy": "kHorlogeDy"}
# Valeurs du Tab5, au pixel : la marge, le corps et les onglets sont ceux du plein écran
# (31/12/2026), le reste n'a pas bougé depuis avant le lot 2 du portage.
TAB5_AU_PIXEL = {"kPageMarge": 39, "kCarteL": 1250, "kCarteH": 720, "kCorpsY": 88, "kCorpsW": 1202, "kCorpsH": 598,
                 "kOngletsY": 640, "kOngletsH": 60, "kPageH": 536, "kPageHTab5": 536, "kMeteoHautH": 134,
                 "kGraphiqueL": 1166, "kDemiL": 589, "kDemiX": 637,
                 "kCalColPas": 172, "kCalColW": 168, "kCalColX0": 25, "kCentralCarteL": 1240, "kPanneauCentralL": 1180,
                 "kPieceLignePas": 89, "kPieceLigneH": 77, "kPieceLigneL": 360, "kPieceLigneTexteX": 87}
# Fichiers qui s'en servent : aucun ne doit les redéfinir.
GEOMETRIE_UTILISATEURS = ("tab5_energie.cpp", "tab5_historique.cpp", "tab5_maison.cpp", "tab5_zones.cpp",
                          "tab5_tuiles.cpp", "tab5_tuiles_popups.cpp", "tab5_tuiles_roue.cpp", "tab5_tuiles_cases.cpp",
                          "tab5_tuiles_priv.h", "tab5_roue.cpp", "tab5_clim.cpp", "tab5_lecteur.cpp",
                          "tab5_calendar.cpp", "tab5_central.cpp", "tab5_pages.cpp", "tab5_musique.cpp")


def _geometrie(carte=None):
    """Constantes de tab5_geometrie.h : défauts de l'en-tête, ou drapeaux de la carte."""
    return geometrie_cpp(carte)


def _widgets(liste):
    for entree in liste or []:
        if not isinstance(entree, dict):
            continue
        for type_, props in entree.items():
            props = props or {}
            yield type_, props
            yield from _widgets(props.get("widgets"))


@pytest.mark.parametrize("carte", CARTES)
def test_jetons_communs_egaux_au_cpp_et_dans_la_carte(carte):
    g = _geometrie(carte)
    for nom, cpp in JETONS_CPP.items():
        assert jeton(nom, carte) == g[cpp], (carte, nom, cpp)
    if carte == "tab5":
        assert {k: g[k] for k in TAB5_AU_PIXEL} == TAB5_AU_PIXEL
    # Corps sous le titre, dans l'écran ; deux demi-cartes côte à côte.
    assert g["kCorpsX"] + g["kCorpsW"] + g["kCorpsX"] == g["kCarteL"]
    assert g["kCorpsY"] + g["kCorpsH"] < g["kCarteH"]
    assert g["kDemiX"] + g["kDemiL"] <= g["kCorpsX"] + g["kCorpsW"]
    # Une page finit au-dessus de ses onglets, eux-mêmes au-dessus du bord bas de l'écran.
    assert g["kCorpsY"] + g["kPageH"] + g["kPageAirBas"] == g["kOngletsY"] and g["kPageAirBas"] >= 12
    assert g["kOngletsY"] + g["kOngletsH"] + 12 <= g["kEcranH"] and g["kOngletsH"] >= 48
    # Lignes d'une pièce : les cinq au-dessus de « Tout éteindre », au bas de la page.
    assert 4 * g["kPieceLignePas"] + g["kPieceLigneH"] + 12 <= g["kPageH"] - jeton("volet_tout_h", carte)
    assert g["kPieceLigneH"] >= 56, "une ligne garde sa pastille et ses deux textes"
    # Carte centrale : à la marge de l'accueil des bords de l'écran (20 px sur le Tab5).
    assert g["kCentralCarteL"] + 2 * g["kAccMarge"] == g["kEcranL"]


@pytest.mark.parametrize("carte", CARTES)
def test_mise_en_page_des_popups_ramenee_au_corps(carte):
    """Lot 4 du portage : un littéral de la mise en page d'un popup (dessinée pour le corps du
    Tab5, 1202 × 598) est ramené au corps de la carte, en YAML par l'expression Jinja
    `${ v * (corps_w | int) // 1202 }` et en C++ par largeur_carte() / hauteur_carte() :
    les deux donnent le même nombre sur chaque carte, et sur le Tab5 le nombre lui-même."""
    g = _geometrie(carte)
    assert (g["kCorpsWTab5"], g["kCorpsHTab5"]) == (1202, 598)
    entete = _lire(source(GEOMETRIE))
    assert "v * kCorpsW / kCorpsWTab5" in entete and "v * kCorpsH / kCorpsHTab5" in entete
    jetons = jetons_resolus(carte)
    for v in (0, 1, 22, 56, 386, 456, 598, 1202):
        l = v * g["kCorpsW"] // g["kCorpsWTab5"]
        h = v * g["kCorpsH"] // g["kCorpsHTab5"]
        assert resoudre(f"${{ {v} * (corps_w | int) // 1202 }}", jetons) == l
        assert resoudre(f"${{ {v} * (corps_h | int) // 598 }}", jetons) == h
        assert resoudre(f"${{ 0 - {v} * (corps_h | int) // 598 }}", jetons) == -h
        if carte == "tab5":
            assert l == h == v
        assert l <= v and h <= v, "jamais plus grand que sur le Tab5"


def test_largeur_des_panneaux_centraux():
    assert "kLargeurPanneauCentral = kPanneauCentralL;" in _lire(source("tab5_central.cpp"))
    # Plus de 1180 écrit en clair dans le YAML : tout passe par le jeton.
    # Bouton des panneaux : central_bouton.yaml depuis le 08/10/2026 (audit YML-4).
    for chemin in (("Tab5", "paquets", "tab5-lvgl.yaml"), ("Tab5", "ui_components", "central_bouton.yaml")):
        texte = _lire(*chemin)
        assert "${central_w}" in texte, "/".join(chemin)
        assert not re.search(r"^\s*width: (1180|1240)\s*$", texte, re.M), "/".join(chemin)


# ─── Chaque fenêtre posée à l'écran, carte par carte (« Le plein écran », 31/12/2026) ────

# Placés par le C++ à l'ouverture : la place du YAML n'est jamais montrée.
PLACES_PAR_LE_CPP = {"serveur_ia_tps_carte": "tab5_serveur_ia.cpp", "voitures_etat_bas_0": "tab5_voitures_etat.cpp",
                     "voitures_etat_bas_1": "tab5_voitures_etat.cpp"}
# L'image de la pochette passe exprès sous l'anneau de son cadre (2 px).
# Une question à confirmer couvre aussi l'ombre des cartes de sa page (ombre_bouton_max).
DEBORDE_VOULU = {"lecteur_pochette_img": 2,
                 **dict.fromkeys(("reglages_confirmation", "overlay_confirm_ha", "overlay_confirm_reboot"), 13)}


@pytest.mark.parametrize("fichier", FENETRES)
@pytest.mark.parametrize("carte", CARTES)
def test_rien_ne_depasse_de_sa_fenetre(carte, fichier):
    """Chaque widget de taille écrite tient dans l'intérieur de celui qui le tient, jusqu'à
    l'écran : une carte, un bouton ou une piste coupés par le bord se voient ici."""
    vus, dehors = 0, []
    for b in boites(fichier, carte):
        ident = b.props.get("id")
        if b.parent is None or ident in PLACES_PAR_LE_CPP:
            continue
        vus += 1
        gauche, haut, droite, bas = b.parent.interieur
        j = DEBORDE_VOULU.get(ident, 0)
        # Un conteneur transparent peut dépasser de sa marge (la place de l'ombre de ses boutons) :
        # c'est ce qu'il tient qui compte.
        x1, y1, x2, y2 = b.interieur if b.props.get("styles") == "style_transparent" else (b.x, b.y, b.droite, b.bas)
        if x1 < gauche - j or y1 < haut - j or x2 > droite + j or y2 > bas + j:
            dehors.append((ident or b.type, b[2:6], b.parent.interieur))
    assert vus >= 5, "aucun widget posé : le déplieur ne lit plus cette fenêtre"
    assert not dehors, f"{fichier} ({carte}) : {dehors}"


def test_les_places_du_cpp_le_sont_toujours():
    for ident, cpp in PLACES_PAR_LE_CPP.items():
        texte = _lire(source(cpp))
        assert re.search(r"ui_poser\((c, kCorpsX, kBasY|k\.bas, )", texte), (ident, cpp)


def _taille(label, carte):
    """Taille en px de la police d'un label (roboto_22 si rien n'est dit), None si ce n'est pas
    Roboto (icônes, polices posées par un style de thème)."""
    m = re.fullmatch(r"roboto_(\d+)(_b)?", str(label.get("text_font", "roboto_22")))
    if not m:
        return None
    n = int(m.group(1))
    return n if n == 22 else taille_police(f"${{ ({n} * (carte_police_echelle | float)) | round | int }}", carte)


@pytest.mark.parametrize("carte", CARTES)
def test_chaque_texte_de_bouton_tient_dans_les_sept_langues(carte):
    """Un bouton rétrécit avec la carte, son texte (roboto_22) non : dans chaque langue, chaque
    texte écrit d'un bouton garde 3 px d'air de chaque côté, l'icône posée devant lui comprise
    (« Schließen », « Alle schließen », « Classique », « Warnungen », « 100 % » ont été coupés sur la
    7B). Les onglets, larges de leur nom, sont vérifiés par tests/test_pages_popup.py."""
    vus, coupes = set(), []
    for fichier in FENETRES:
        for b in boites(fichier, carte):
            if b.type != "button" or "_onglet_" in str(b.props.get("id")):
                continue
            labels = [p for type_, p in widgets(b.props.get("widgets") or []) if type_ == "label" and p.get("text")]
            mots = [p for p in labels if re.search(r"\w", str(p["text"])) and str(p["text"]).isprintable()
                    and not re.search("[\U000F0000-\U000FFFFF]", str(p["text"]))]
            rangee = b.props.get("layout") or {}
            devant = 32 + int(rangee.get("pad_column", 0)) if rangee.get("flex_flow") == "ROW" and len(labels) > len(mots) else 0
            for p in mots:
                taille = _taille(p, carte)
                if taille is None:
                    continue
                vus.add(p["text"])
                for langue, mot in textes(p["text"]).items():
                    large = _largeur_roboto_22(mot, taille) + devant
                    if large + 6 > b.l:
                        coupes.append((fichier, langue, mot, large, b.l))
    # Le motif lit toujours les boutons de chaque fenêtre refaite.
    attendus = {"Ouvrir", "Stop", "Fermer", "Tout ouvrir", "Tout fermer", "Tout éteindre", "100 %", "Chaud", "Froid",
                "Essentielles", "Sur batterie", "Appareils", "Jamais", "Recharger autos", "Reboot tablette",
                "Annuler", "Confirmer", "Aujourd'hui"}
    assert attendus <= vus, attendus - vus
    assert not coupes, f"texte plus large que son bouton ({carte}) : {coupes}"


# Les fenêtres refaites, page par page : (fichier, conteneur ou None pour la fenêtre entière).
PAGES_SANS_CHEVAUCHEMENT = (("volet_popup.yaml", None), ("light_popup.yaml", None),
                            ("reglages_popup.yaml", "reglages_page_ecran"),
                            ("reglages_popup.yaml", "reglages_page_apparence"),
                            ("reglages_popup.yaml", "reglages_page_batterie"),
                            ("reglages_popup.yaml", "reglages_page_systeme"))


@pytest.mark.parametrize("fichier, page", PAGES_SANS_CHEVAUCHEMENT)
@pytest.mark.parametrize("carte", CARTES)
def test_les_cartes_d_une_page_ne_se_couvrent_pas(carte, fichier, page):
    """Boutons, cartes et commandes d'une page : aucun sous un autre (les confirmations, qui
    couvrent la page, et ce que le C++ montre à la demande à part), tous au-dessus des onglets."""
    toutes = boites(fichier, carte)
    parent = next(b for b in toutes if (b.props.get("id") == page if page else b.props.get("styles") == "style_fenetre"))
    enfants = [b for b in toutes if b.parent is parent and "_onglet_" not in str(b.props.get("id"))
               and "confirm" not in str(b.props.get("id")) and b.props.get("styles") != "style_bg_piste"]
    assert len(enfants) >= 6, [b.props.get("id") for b in enfants]
    couverts = [(a.props.get("id"), a[2:6], b.props.get("id"), b[2:6])
                for i, a in enumerate(enfants) for b in enfants[i + 1:]
                if a.couvre(b) and "bar" not in (a.type, b.type)]  # une barre est dans la ligne de sa valeur
    assert not couverts, (carte, couverts)
    g = _geometrie(carte)
    assert max(b.bas for b in enfants) <= g["kCorpsY"] + g["kPageH"], carte


@pytest.mark.parametrize("carte", CARTES)
def test_volet_du_salon_entier(carte):
    """« Volet du salon » (roboto_32_b, qui suit la carte) en entier entre ses deux flèches, et
    « Lampe du salon » dans la liste des Lumières ; le nom du premier volet était coupé avant son
    dernier mot sur la 7B jusqu'au 28/12/2026."""
    g = _geometrie(carte)
    popups = constantes_cpp(_lire(source("tab5_tuiles_popups.cpp")), carte)
    assert popups["kLigneTexte"] == g["kPieceLigneL"] - g["kPieceLigneTexteX"] - 12
    assert _lire("Tab5", "ui_components", "piece_ligne.yaml").count('x: "${piece_ligne_texte_x}"') == 2
    taille = taille_police("${ (32 * (carte_police_echelle | float)) | round | int }", carte)
    assert _largeur_roboto_22("Volet du salon", taille) <= popups["kVoletNomLargeur"], carte
    assert _largeur_roboto_22("Lampe du salon", taille) <= popups["kLigneTexte"], carte
    # Le nom et l'état d'une lampe commencent après sa pastille.
    ligne = next(b for b in boites("light_popup.yaml", carte) if b.props.get("id") == "btn_light_sel_0")
    pastille = next(b for b in boites("light_popup.yaml", carte) if b.parent is ligne)
    assert 6 <= g["kPieceLigneTexteX"] - (pastille.droite - ligne.x) <= 20, carte
    if carte == "tab5":
        assert (popups["kLigneTexte"], popups["kVoletNomLargeur"]) == (261, 409)


@pytest.mark.parametrize("carte", CARTES)
def test_volet_dessine_et_commandes_aux_memes_marges(carte):
    """Volets : le volet dessiné à la marge gauche de la page, les commandes à la marge droite, de
    l'air entre eux, le même bas ; le nom entre ses flèches et la lecture au milieu de la colonne ;
    trois commandes de même taille, également espacées, d'un bord à l'autre de la colonne."""
    def b(ident):
        return boite("volet_popup.yaml", ident, carte)

    page = next(x for x in boites("volet_popup.yaml", carte) if x.props.get("styles") == "style_fenetre")
    cadre, lecture = b("volet_cadre"), b("volet_lecture")
    gauche, droite = page.x + 24, page.droite - 24
    colonne = [b("volet_precedent"), b("volet_suivant")]
    cmd = [b(f"volet_cmd_{n}") for n in ("ouvrir", "stop", "fermer")]
    tout = [b(f"volet_tout_{n}") for n in ("ouvrir", "fermer")]
    assert cadre.x == gauche and cadre.y == colonne[0].y == page.y + jeton("modal_body_y", carte)
    assert colonne[0].x - cadre.droite >= 20
    for rangee in (colonne, cmd, tout, [lecture]):
        assert rangee[0].x == colonne[0].x and rangee[-1].droite == droite, (carte, rangee[0].props.get("id"))
        assert len({(x.y, x.l, x.h) for x in rangee}) == 1, (carte, rangee[0].props.get("id"))
    ecarts = {cmd[1].x - cmd[0].droite, cmd[2].x - cmd[1].droite}
    assert max(ecarts) - min(ecarts) <= 1 and min(ecarts) >= 14, (carte, ecarts)
    assert tout[1].x - tout[0].droite >= 14 and tout[0].y - cmd[0].bas >= 14, carte
    assert tout[0].bas == cadre.bas, (carte, "même bas à gauche et à droite")
    assert lecture.y == colonne[0].bas and lecture.bas == cmd[0].y, carte
    # Le nom : au milieu de la colonne, sur la ligne des flèches, sans les toucher.
    nom = next(p for t, p in widgets(page.props["widgets"]) if p.get("id") == "volet_nom")
    x, l = int(nom["x"]) + page.x, int(nom["width"])
    assert x >= colonne[0].droite + 6 and x + l <= colonne[1].x - 6 and nom["text_align"] == "CENTER"
    assert abs(2 * x + l - (colonne[0].x + droite)) <= 1, carte
    assert colonne[0].y <= int(nom["y"]) and int(nom["y"]) + jeton("ligne_roboto_32_b", carte) <= colonne[0].bas


@pytest.mark.parametrize("carte", CARTES)
def test_musique_pochette_et_colonne(carte):
    """Musique, page Lecture : la pochette, carrée, de la marge gauche et du haut de la page à 24 px
    des pastilles ; la colonne du morceau 32 px à sa droite, jusqu'à la marge droite et au bas de la
    pochette ; les cinq commandes centrées dans la colonne, à pas égal, chacune touchable."""
    def b(ident):
        return boite("lecteur_popup.yaml", ident, carte)

    page = next(x for x in boites("lecteur_popup.yaml", carte) if x.props.get("styles") == "style_fenetre")
    pochette, colonne, puce = b("lecteur_pochette_img").parent, b("lecteur_lecture"), b("lecteur_puce_0")
    haut = page.y + jeton("modal_body_y", carte)
    assert pochette.l == pochette.h and pochette.l % 4 == 0 and pochette.y == haut and pochette.x == page.x + 24
    assert 24 <= puce.y - pochette.bas < 28 and puce.bas == haut + jeton("page_h", carte), carte
    assert colonne.x - pochette.droite == 32 and colonne.droite == page.droite - 24 and abs(colonne.bas - pochette.bas) <= 1
    rangee = [b(f"lecteur_btn_{n}") for n in (3, 1, 0, 2, 4)]
    milieux = [x.x + x.l // 2 for x in rangee]
    pas = {b_ - a for a, b_ in zip(milieux, milieux[1:])}
    assert max(pas) - min(pas) <= 1 and abs(milieux[2] - (colonne.x + colonne.l // 2)) <= 1, (carte, milieux)
    assert len({x.y + x.h // 2 for x in rangee}) == 1 and all(x.l == x.h >= 64 for x in rangee), carte
    assert all(d.x - g.droite >= 12 for g, d in zip(rangee, rangee[1:])), carte
    muet, volume = b("lecteur_btn_5"), b("lecteur_volume")
    assert abs((volume.y + volume.bas) - (muet.y + muet.bas)) <= 1, (carte, "le curseur au milieu du bouton muet")
    assert muet.x == colonne.x and volume.x - muet.droite == 20 and muet.y - rangee[2].bas >= 20
    assert colonne.droite - volume.droite >= _largeur_roboto_22("100 %") + 12, (carte, "la valeur à droite du curseur")


@pytest.mark.parametrize("carte", CARTES)
@pytest.mark.parametrize("langue", LANGUES)
def test_musique_categories_entieres(langue, carte):
    """Les sept catégories de la Bibliothèque, dans leur piste, à côté des deux flèches : chaque nom
    en entier dans les sept langues, l'air autour d'eux rétréci s'il le faut (peindre_rangee)."""
    cpp = _lire(source("tab5_musique.cpp"))
    c = {**_geometrie(carte), **constantes_cpp(contrat() + cpp, carte)}
    noms = re.findall(r'tr_noop\("([^"]+)"\)', cpp.split("kCategoriesNoms[kMusiqueCategories] = {", 1)[1].split("};", 1)[0])
    assert len(noms) == 7
    largeurs = [_largeur_roboto_22(textes(n)[langue]) for n in noms]
    place = c["kRangeeL"] - c["kFlechesL"] - c["kFlechesEcart"] - 2 * c["kCategoriePiste"] - 6 * c["kCategorieEcart"]
    air = min(c["kCategorieMarge"], (place - sum(largeurs)) // 14)
    assert air >= c["kCategorieMargeMin"], (carte, langue, air)
    assert sum(max(c["kCategorieMinL"], l + 2 * air) for l in largeurs) <= place, (carte, langue, "partager() couperait")
    assert "(place - noms_l) / (2 * kMusiqueCategories), kCategorieMargeMin, kCategorieMarge);" in cpp


@pytest.mark.parametrize("carte", CARTES)
def test_musique_grilles_entre_la_rangee_et_les_onglets(carte):
    """Pièces, Bibliothèque et Playlists : la rangée du haut, puis deux rangées de cartes ou de
    pochettes qui finissent au bas de la page ; la pochette, plus petite que l'image reçue (160 px)
    seulement où la place manque ; le nom et la 2e ligne dessous, dans leur case."""
    g = _geometrie(carte)
    piece = boite("lecteur_popup.yaml", "musique_piece_0", carte)
    fenetre_y = next(x for x in boites("lecteur_popup.yaml", carte) if x.props.get("styles") == "style_fenetre").y
    rangee = boite("lecteur_popup.yaml", "musique_btn_0", carte)
    assert 8 <= piece.y - rangee.bas <= 12 and rangee.y == fenetre_y + g["kCorpsY"]
    assert (piece.l, piece.h) == (g["kMusiquePieceL"], g["kMusiquePieceH"]) and 4 * piece.l + 36 <= g["kCorpsW"]
    assert 0 <= g["kCorpsY"] + g["kPageH"] - (g["kMusiqueGrilleY"] + 2 * piece.h + 12) <= 1, carte
    trois = [boite("lecteur_popup.yaml", f"musique_piece_btn_0_{n}", carte) for n in range(3)]
    assert len({(x.y, x.l, x.h) for x in trois}) == 1 and piece.bas - trois[0].bas == trois[0].x - piece.x == 14
    assert 0 <= piece.droite - 14 - trois[-1].droite <= 2 and {b.x - a.droite for a, b in zip(trois, trois[1:])} == {10}
    element = boite("lecteur_popup.yaml", "musique_element_0", carte)
    cadre = next(x for x in boites("lecteur_popup.yaml", carte) if x.parent is element)
    assert cadre.l == cadre.h == g["kMusiqueCadre"] <= 160 and cadre.l < element.l and element.h == g["kMusiqueElementH"]
    assert 5 * element.l + 48 <= g["kCorpsW"] and 2 * element.h <= g["kMusiqueGrilleH"]
    if carte == "tab5":
        assert (g["kLecteurPochette"], g["kLecteurColL"], piece.l, piece.h, cadre.l) == (456, 714, 291, 227, 160)


@pytest.mark.parametrize("carte", CARTES)
def test_lumieres_trois_colonnes(carte):
    """Lumières : lampes, luminosité et couleurs côte à côte, 20 px d'air au moins entre elles, de
    la marge gauche à la marge droite ; « Tout éteindre » et les quatre niveaux sur une même ligne,
    au bas de la page ; l'arc rond au-dessus d'eux ; douze couleurs rondes, chacune au milieu de
    la colonne d'un blanc."""
    toutes = boites("light_popup.yaml", carte)
    page = next(b for b in toutes if b.props.get("styles") == "style_fenetre")
    enfants = [b for b in toutes if b.parent is page]
    j = {n: jeton(n, carte) for n in ("lum_col_l", "lum_mil_x", "lum_mil_l", "lum_droite_x", "lum_arc", "volet_tout_h",
                                      "corps_w", "modal_body_y", "page_h")}
    assert 24 + j["lum_col_l"] + 20 <= j["lum_mil_x"]
    assert j["lum_mil_x"] + j["lum_mil_l"] + 20 <= j["lum_droite_x"]
    assert j["lum_droite_x"] + j["lum_col_l"] == 24 + j["corps_w"]
    bas = page.y + j["modal_body_y"] + j["page_h"]
    en_bas = sorted((b for b in enfants if b.type == "button" and b.bas == bas and b.x < page.x + j["lum_droite_x"]),
                    key=lambda b: b.x)
    assert len(en_bas) == 5 and {b.h for b in en_bas} == {j["volet_tout_h"]}, carte
    niveaux = en_bas[1:]
    assert niveaux[0].x == page.x + j["lum_mil_x"] and niveaux[-1].droite <= page.x + j["lum_mil_x"] + j["lum_mil_l"]
    assert niveaux[-1].droite >= page.x + j["lum_mil_x"] + j["lum_mil_l"] - 3, (carte, "les niveaux couvrent la colonne")
    assert all(b.x - a.droite >= 6 for a, b in zip(niveaux, niveaux[1:])), carte
    arc = boite("light_popup.yaml", "arc_light_brightness", carte)
    assert arc.l == arc.h == j["lum_arc"] and arc.bas + 6 <= niveaux[0].y, carte
    droite = [b for b in enfants if b.x >= page.x + j["lum_droite_x"] and b.type == "button"]
    blancs, ronds = [b for b in droite if b.l != b.h], [b for b in droite if b.l == b.h]
    assert (len(blancs), len(ronds)) == (3, 12), carte
    milieux = [2 * b.x + b.l for b in blancs]
    for i, rond in enumerate(ronds):
        assert abs(2 * rond.x + rond.l - milieux[i % 3]) <= 1, (carte, i)
        assert int(rond.props["radius"]) == rond.l // 2 and rond.l >= 44, (carte, i)


@pytest.mark.parametrize("fichier", FENETRES)
def test_une_fenetre_a_onglets_a_le_corps_d_une_page(fichier):
    """Une fenêtre à onglets reçoit `corps_h` = `page_h` à son inclusion (tab5-lvgl.yaml), une autre
    non : sinon ses cartes passent sous les onglets, ou laissent un vide en bas."""
    piste = any(p.get("styles") == "style_bg_piste" and str(p.get("y")) == str(jeton("onglets_y"))
                for _t, p in widgets(fenetre(fichier)))
    for carte in CARTES:
        corps = int(jetons_fenetre(fichier, carte)["corps_h"])
        assert corps == jeton("page_h" if piste else "corps_h", carte), (fichier, carte)


def test_le_cpp_d_une_fenetre_a_onglets_compte_en_pages():
    """Le même choix en C++ : un fichier qui pose des onglets (pages_onglets) mesure avec kPageH
    et hauteur_page(), jamais avec le corps des fenêtres sans onglets. À part :
    la brique elle-même et la page d'un appareil (kAppareil…, sans onglets, à côté des Volets et
    des Lumières)."""
    vus = set()
    for chemin in sources("*.cpp"):
        code = "\n".join(l.split("//", 1)[0] for l in re.sub(r"/\*.*?\*/", "", _lire(chemin), flags=re.S).splitlines())
        if not re.search(r"\bpages_onglets\(", code) or chemin.name == "tab5_pages.cpp":
            continue
        vus.add(chemin.name)
        fautes = [l.strip() for l in code.splitlines()
                  if re.search(r"\b(?:kCorpsH|hauteur_carte|taille_carte)\b", l) and "kAppareil" not in l]
        assert not fautes, (chemin.name, fautes)
    assert {"tab5_energie.cpp", "tab5_historique.cpp", "tab5_maison.cpp", "tab5_meteo.cpp", "tab5_voitures.cpp",
            "tab5_tuiles_popups.cpp", "tab5_musique.cpp"} <= vus, vus


@pytest.mark.parametrize("carte", CARTES)
def test_en_tetes_du_calendrier_sur_les_colonnes_des_cases(carte):
    g = _geometrie(carte)
    x0, pas, w = g["kCalColX0"], g["kCalColPas"], g["kCalColW"]
    popup = yaml.load(_lire("Tab5", "ui_components", "calendar_popup.yaml"), Loader=_Chargeur)
    en_tetes = {props["text"]: props for type_, props in _widgets([popup])
                if type_ == "label" and props.get("text") in JOURS}
    assert sorted(en_tetes, key=JOURS.index) == JOURS
    for c, jour in enumerate(JOURS):
        props = en_tetes[jour]
        assert props["align"] == "TOP_LEFT", jour
        assert _resolu(props["x"], carte) == x0 + c * pas, f"« {jour} » décalé de sa colonne ({carte})"
        assert _resolu(props["width"], carte) == w, f"« {jour} » plus large ou plus étroit que sa case ({carte})"


@pytest.mark.parametrize("carte", CARTES)
def test_en_tete_du_calendrier_sans_chevauchement(carte):
    """‹, le mois, › et « Aujourd'hui » côte à côte sur la ligne du titre, sans se couvrir :
    sur la 7B, › était caché sous « Aujourd'hui » (rendu du 18/10/2026). Sur le Tab5 : 278
    et 420, comme avant."""
    page = next(b for b in boites("calendar_popup.yaml", carte) if b.props.get("styles") == "style_fenetre")
    mois = next(p for _t, p in widgets(page.props["widgets"]) if p.get("id") == "lbl_cal_month")
    assert mois["align"] == "TOP_MID"
    x = page.x + (page.l - int(mois["width"])) // 2 + int(mois.get("x", 0))
    ordre = [(b.x, b.droite) for b in (boite("calendar_popup.yaml", n, carte) for n in (
        "btn_cal_prev", "btn_cal_next", "btn_cal_today", "btn_cal_close"))]
    ordre.insert(1, (x, x + int(mois["width"])))
    for (g1, d1), (g2, d2) in zip(ordre, ordre[1:]):
        assert d1 + 16 <= g2, f"en-tête du calendrier : {ordre} ({carte})"
    # Le titre, dans la police des titres du thème (style_police_date, plus large que roboto_32_b).
    taille = taille_police("${ (45 * (carte_police_echelle | float)) | round | int }", carte)
    titre = max(_largeur_roboto_22(t, taille) for t in textes("Calendrier").values())
    assert ordre[0][0] >= page.x + 24 + titre + 12, f"‹ trop près du titre « Calendrier » ({carte})"
    if carte == "tab5":
        assert (jeton("cal_nav_x"), jeton("cal_mois_l")) == (278, 420)


def _reglages(carte, page):
    parent = boite("reglages_popup.yaml", page, carte)
    return parent, [b for b in boites("reglages_popup.yaml", carte) if b.parent is parent]


@pytest.mark.parametrize("carte", CARTES)
@pytest.mark.parametrize("page", ["reglages_page_ecran", "reglages_page_apparence", "reglages_page_batterie"])
def test_reglages_deux_colonnes_trois_rangs(carte, page):
    """Réglages (« Le plein écran », 31/12/2026) : chaque réglage est une case de la même grille,
    deux colonnes et trois rangs, 16 px entre elles, de la marge gauche à la marge droite et du
    haut au bas de la page ; un interrupteur est une demi-case."""
    parent, enfants = _reglages(carte, page)
    l, h = jeton("reglage_l", carte), jeton("reglage_h", carte)
    corps_w, page_h = jeton("corps_w", carte), jeton("page_h", carte)
    cases = [b for b in enfants if b.props.get("styles") == "style_clim_btn"]
    assert len(cases) >= 5, carte
    for b in cases:
        x, y = b.x - parent.x - 24, b.y - parent.y
        assert x in (0, l + 16) and b.l == (corps_w if b.l > l else l), (carte, b[2:6])
        demi = (h - 16) // 2
        assert (y % (h + 16), b.h) in ((0, h), (0, demi), (demi + 16, demi)), (carte, b[2:6])
    assert 0 <= page_h - (3 * h + 32) <= 2 and 0 <= corps_w - (2 * l + 16) <= 1, carte


@pytest.mark.parametrize("carte", CARTES)
def test_reglages_choix_dans_leur_piste(carte):
    """Les choix d'un réglage remplissent leur piste : 5 px autour, 4 px au moins entre deux, et
    ils finissent à 5 px du bord droit (au plus un pixel par choix d'arrondi). Le nom du réglage
    tient au-dessus d'elle, dans chaque langue."""
    pistes = {}
    for b in boites("reglages_popup.yaml", carte):
        if b.type == "button" and b.parent and b.parent.props.get("styles") == "style_bg_piste":
            pistes.setdefault(id(b.parent.props), (b.parent, []))[1].append(b)
    assert len(pistes) >= 10, "le motif ne reconnaît plus les pistes"
    for piste, choix in pistes.values():
        ident = choix[0].props["id"]
        assert choix[0].x - piste.x == 5 and {b.y - piste.y for b in choix} == {5} == {piste.bas - b.bas for b in choix}, ident
        assert {b.x - a.droite for a, b in zip(choix, choix[1:])} == {4}, ident
        assert 5 <= piste.droite - choix[-1].droite <= 5 + len(choix), (ident, carte)
        carte_ = piste.parent
        nom = carte_.props["widgets"][1]["label"]
        assert int(nom["y"]) + 27 <= piste.y - carte_.y, (ident, "le nom passe sous la piste", carte)
        for langue, mot in textes(nom["text"]).items():
            assert int(nom["x"]) + _largeur_roboto_22(mot) + 12 <= carte_.l, (langue, mot, carte)


@pytest.mark.parametrize("carte", CARTES)
def test_reglages_libelles_devant_leur_commande(carte):
    """Interrupteurs, page Batterie et page Système : chaque libellé écrit finit avant ce qui le
    suit sur sa ligne, dans les sept langues."""
    bascules = [b for b in boites("reglages_popup.yaml", carte)
                if b.type == "button" and len(b.props.get("widgets") or []) == 3 and "obj" in b.props["widgets"][2]]
    assert len(bascules) == {"tab5": 8, "waveshare-7b": 5}[carte], "un interrupteur par réglage (trois pour la caméra)"
    for b in bascules:
        piste = b.props["widgets"][2]["obj"]
        nom, fin = b.props["widgets"][1]["label"], b.l + int(piste["x"]) - int(piste["width"])
        for langue, mot in textes(nom["text"]).items():
            assert int(nom["x"]) + _largeur_roboto_22(mot) + 12 <= fin, (langue, mot, carte)
    mesures = [b for b in boites("reglages_popup.yaml", carte)
               if "layout" in b.props and b.parent.props.get("id") == "reglages_page_batterie"]
    assert len(mesures) == 3
    for b in mesures:
        for langue, mot in textes(b.props["widgets"][2]["label"]["text"]).items():
            assert _largeur_roboto_22(mot) + 4 <= b.l, (langue, mot, carte)
    # Page Système : le libellé, puis la valeur à droite (la plus longue écrite : un SSID de 200 px
    # au moins ; « 768.0 KB » dans une demi-ligne) et, pour la SRAM et la PSRAM, la barre entre les deux.
    _parent, lignes = _reglages(carte, "reglages_page_systeme")
    libelles = [b for b in lignes if b.type == "obj" and b.props.get("styles") == "style_transparent"]
    barres = [b for b in lignes if b.type == "bar"]
    assert len(libelles) == 13 and len(barres) == 2
    for b in libelles:
        barre = next((x for x in barres if x.couvre(b)), None)
        fin = barre.x - 8 if barre else b.droite - (_largeur_roboto_22("768.0 KB") if b.l < jeton("reglage_l", carte) - 40 else 200)
        for langue, mot in textes(b.props["widgets"][0]["label"]["text"]).items():
            assert b.x + _largeur_roboto_22(mot) <= fin, (langue, mot, carte)
        if barre:
            # Les plus longues valeurs de update_console_diagnostics_ui : 768 Ko de SRAM, 32 Mo de
            # PSRAM (« 100% », même, n'arrive pas : la tablette aurait planté avant).
            for valeur in ("99% (768.0 KB)", "99% (32.00 MB)"):
                assert b.droite - barre.droite >= _largeur_roboto_22(valeur) + 4, carte


@pytest.mark.parametrize("carte", CARTES)
def test_confirmations_entieres(carte):
    """confirmation.yaml couvre la page : question et phrase entières dans les sept langues,
    au-dessus de ses deux boutons."""
    vues = [b for b in boites("reglages_popup.yaml", carte) if "confirm" in str(b.props.get("id"))]
    assert {b.props["id"] for b in vues} == {"reglages_confirmation", "overlay_confirm_ha", "overlay_confirm_reboot"}
    taille = taille_police("${ (32 * (carte_police_echelle | float)) | round | int }", carte)
    for b in vues:
        # Toute la page, marges comprises : l'ombre des cartes de dessous n'en dépasse pas.
        assert (b.l, b.h) == (b.parent.l, jeton("page_h", carte) + jeton("ombre_bouton_max", carte))
        assert b.props["bg_opa"] == "100%"
        titre, phrase = (w["label"] for w in b.props["widgets"][:2])
        for langue, mot in textes(titre["text"]).items():
            assert _largeur_roboto_22(mot, taille) + 40 <= b.l, (langue, mot, carte)
        for langue, mot in textes(phrase["text"]).items():
            assert _largeur_roboto_22(mot) <= int(phrase["width"]), (langue, mot, carte)
        boutons = [x for x in boites("reglages_popup.yaml", carte) if x.parent is b and x.type == "button"]
        assert len(boutons) == 2 and not boutons[0].couvre(boutons[1])
        assert b.y + b.h // 2 + int(phrase["y"]) + 14 < boutons[0].y


@pytest.mark.parametrize("carte", CARTES)
def test_grille_du_calendrier_centree_dans_la_carte(carte):
    g = _geometrie(carte)
    x0, pas, w = g["kCalColX0"], g["kCalColPas"], g["kCalColW"]
    assert pas > w, "les cases se chevauchent"
    droite = g["kCarteL"] - (x0 + 6 * pas + w)
    assert abs(droite - x0) <= 1, f"grille décentrée : {x0} px à gauche, {droite} px à droite ({carte})"
    if carte == "tab5":
        assert droite == x0


@pytest.mark.parametrize("carte", CARTES)
def test_phrase_du_reveil_dans_sa_carte(carte):
    """Réveil, sous les chiffres : une ligne, à 22 px des bords et dans la hauteur de la carte,
    dans les sept langues (sur la 7B, la phrase touchait les deux bords jusqu'au 27/12/2026)."""
    j = jetons_resolus(carte)
    ligne = next(li for li in _lire("Tab5", "ui_components", "alarm_popup.yaml").splitlines() if '"Glisser les chiffres' in li)
    phrase = re.search(r'text: "([^"]+)"', ligne).group(1)
    champ = {c: _resolu(re.search(rf'\b{c}: (?:"([^"]+)"|(\d+))', ligne).group(1) or "22", carte) for c in ("y", "width")}
    assert champ["width"] == int(j["demi_w"]) - 44 and " x: 22," in ligne
    for langue in LANGUES:
        texte = phrase if langue == "fr" else charger("Tab5", "lang", f"{langue}.yaml")[phrase]
        assert _largeur_roboto_22(texte) + 8 <= champ["width"], (langue, texte, carte)
    chiffres = 60 * int(j["corps_h"]) // 598 + 3 * int(j["ligne_roboto_130_b"])
    assert champ["y"] >= chiffres and champ["y"] + 27 <= int(j["corps_h"]) - 8, (champ, chiffres, carte)


# ─── Géométrie partagée du C++ (lot L5) ──────────────────────────────────────

def test_geometrie_partagee_egale_aux_jetons_et_aux_popups():
    g = _geometrie()
    assert set(GEOMETRIE_NOMS) <= set(g), set(GEOMETRIE_NOMS) - set(g)
    assert g == _geometrie("tab5"), "défauts de tab5_geometrie.h ≠ Tab5/paquets/geometrie-tab5.yaml"
    # Corps des popups à cartes et zone de leur graphique, comme leur YAML.
    for popup, zone in (("energie_popup.yaml", "energie_zone"), ("historique_popup.yaml", "historique_zone")):
        widgets = list(_widgets([yaml.load(_lire("Tab5", "ui_components", popup), Loader=_Chargeur)]))
        corps = [p for _t, p in widgets if p.get("x") == g["kCorpsX"] and _resolu(p.get("width")) == g["kCorpsW"]]
        assert corps, f"{popup} : pas de corps x {g['kCorpsX']}, largeur {g['kCorpsW']}"
        zones = [p for _t, p in widgets if p.get("id") == zone]
        assert len(zones) == 1 and _resolu(zones[0].get("width")) == g["kGraphiqueL"], f"{popup} : {zone}"
    # Pièces : dix au plus depuis l'ADR-0066 (lot A), cinq sans « pn », cinq pages de météo ;
    # éléments d'une pièce : vingt (lot B), sur cinq places coupées en deux ou en quatre ;
    # moitiés de 230 × 135 et quarts de 113 × 135 sur le Tab5 (disposition::case_rect, 4 px
    # d'écart).
    assert g["kPiecesMax"] == 10 and g["kPiecesDefaut"] == g["kPagesMeteo"] == g["kPlacesTuiles"] == 5
    assert g["kTuilesMax"] == 20
    assert g["kAccCaseEcart"] == 4
    assert ((g["kAccTuileH"] - g["kAccCaseEcart"]) // 2, (g["kAccTuileL"] - g["kAccCaseEcart"]) // 2) == (135, 113)


@pytest.mark.parametrize("carte", CARTES)
def test_ecran_et_carte_modale_egaux_aux_jetons_de_chaque_carte(carte):
    g = _geometrie(carte)
    assert (g["kEcranL"], g["kEcranH"]) == (int(geometrie(carte)["carte_ecran_l"]), int(geometrie(carte)["carte_ecran_h"]))
    assert (g["kCarteL"], g["kCarteH"], g["kCorpsY"]) == (
        jeton("modal_card_w", carte), jeton("modal_card_h", carte), jeton("modal_body_y", carte))
    # La fenêtre prend toute la hauteur de l'écran ; centrée, son x 24 est à la marge de la page.
    assert g["kCarteH"] == g["kEcranH"] and (g["kEcranL"] - g["kCarteL"]) // 2 + g["kCorpsX"] == g["kPageMarge"]
    # La croix et les options d'en-tête, au milieu de la bande du titre, jamais sous le corps.
    croix, y = jeton("modal_croix", carte), jeton("modal_option_y", carte)
    assert y + croix <= g["kCorpsY"] and abs(2 * y + croix - g["kCorpsY"]) <= 1 and croix >= 48
    assert -jeton("modal_option_x", carte) - 24 - croix >= 12, "de l'air entre une option et la croix"
    # La grille du calendrier finit au-dessus de sa légende, au bas de l'écran.
    assert jeton("cal_grid_y", carte) + jeton("cal_grid_h", carte) == g["kCarteH"] - 60


def test_drapeaux_de_la_carte_dans_les_deux_configurations():
    """Le C++ ne voit la carte que par ses -DTAB5_… : les deux configurations (tablette et
    rendu hors tablette) les passent, chacun égal à sa substitution `carte_*`."""
    for config in ("tab5-ha-hmi.yaml", "tab5-rendu-host.yaml"):
        texte = _lire(config)
        for drapeau, substitution in DRAPEAUX_CARTE.items():
            assert texte.count(f"-D{drapeau}=") == 1 and f"- -D{drapeau}=${{{substitution}}}" in texte, (config, drapeau)
    entete = _lire(source(GEOMETRIE))
    for drapeau in DRAPEAUX_CARTE:
        assert re.search(rf"#ifndef {drapeau}\s+#define {drapeau} -?\d+\s+#endif", entete), drapeau


def test_aucune_copie_locale_de_la_geometrie():
    for fichier in GEOMETRIE_UTILISATEURS:
        cpp = _lire(source(fichier))
        assert '#include "tab5_geometrie.h"' in cpp, fichier
        for nom in GEOMETRIE_NOMS:
            assert not re.search(r"constexpr\s+\w+\s+%s\s*=" % nom, cpp), f"{nom} redéfini dans {fichier}"
        sans_blocs = re.sub(r"/\*.*?\*/", "", cpp, flags=re.S)
        code = "\n".join(l.split("//", 1)[0] for l in sans_blocs.splitlines())
        for litteral in ("1280", "1250", "1202", "1166"):
            assert not re.search(r"\b%s\b" % litteral, code), f"{litteral} en dur dans {fichier}"


# ─── Accueil à la taille de la carte (lot 3 du portage 1024×600) ─────────────────────────

# Valeurs du Tab5 d'avant le lot 3 : chaque jeton de l'accueil les redonne au pixel.
ACCUEIL_TAB5 = {
    "acc_marge": 20, "acc_gout": 15, "acc_bouton_l": 125, "acc_col_l": 405, "acc_droite_x": 855, "acc_discu_x": 300, "acc_sys_x": 995, "acc_tv_x": 1135,
    "acc_horloge_l": 401, "acc_horloge_x": 440, "acc_milieu": 640, "acc_haut_y": 20, "acc_bouton_h": 90,
    "acc_horloge_h": 210, "acc_bandeau_y": 10, "ligne_zone_h": 70, "cadre_bas_h": 72, "acc_cadre_bas": 308,
    "acc_cadre_y": 236, "acc_ligne_l": 401, "acc_rangee_y": 244, "acc_pastilles_y": 319, "acc_zone_y": 42,
    "acc_zone_h": 184, "acc_vocal_h": 230, "acc_micro_x": 162, "acc_micro_y": 78, "acc_micro_l": 120,
    "acc_domo_y": 90, "acc_clim_y": 110, "acc_clim_h": 198, "acc_temp_x": 14, "acc_temp_ecart": 8, "acc_temp_y": -36,
    "acc_temp_zone_y": 31, "acc_temp_zone_h": 64, "acc_serre_x": -6, "acc_serre_l": 200, "acc_salon_x": 4,
    "acc_salon_l": 192, "acc_pas_x": 13, "acc_pas_l": 52, "acc_pas_rayon": 12, "acc_consigne_l": 200, "acc_reglables_x": 740, "acc_reglables_l": 520, "acc_reglable_h": 52,
    "acc_mini_vignette": 56, "acc_mini_texte_x": 76, "acc_mini_titre_y": 10, "acc_mini_artiste_y": 38,
    "acc_lect_btn": 52, "acc_lect_lecture": 60, "central_carte_w": 1240, "central_w": 1180,
    "acc_centrale_y": 333, "acc_centrale_h": 84, "acc_centrale_bouton_h": 80, "acc_pluie_h": 50,
    "acc_pluie_5mn_l": 25, "acc_pluie_10mn_l": 55, "acc_pluie_ecart": 15,
    "acc_pluie_pad": 15, "acc_pluie_pad_val": 10,
    "acc_pagination_x": 480, "acc_pagination_y": 420, "acc_pagination_l": 310, "acc_perimees_x": 800,
    "acc_perimees_y": 416, "acc_perimees_l": 455, "acc_perimees_h": 26, "acc_tuiles_y": 430, "acc_tuiles_h": 290,
    "acc_tuile_l": 230, "acc_tuile_pas": 250, "acc_tuile_x0": 25, "acc_tuile_x1": 275, "acc_tuile_x2": 525,
    "acc_tuile_x3": 775, "acc_tuile_x4": 1025, "acc_tuile_h": 275, "acc_tuile_cell_y": 5, "acc_t_onglet_y": 7,
    "acc_t_onglet_l": 130, "acc_t_onglet_h": 46, "acc_t_temp_l": 140, "acc_t_bas_h": 51, "acc_t_epaule_x": 10,
    "acc_t_epaule_y": 9, "acc_t_bouton_l": 140, "acc_t_bouton_l4": 130, "acc_t_bouton_h": 130, "acc_t_max_x": -25,
    "acc_t_min_x": 35, "acc_t_texte_y": -7, "acc_t_volet_h": 60, "acc_h_carte_y": 35, "acc_h_carte_h": 205,
    "acc_h_bas_l": 210, "acc_h_goutte_x": 5, "acc_h_goutte_y": -14, "acc_h_pluie_x": 34, "acc_h_temp_x": -5,
    "acc_sw_pastille_y": 26, "acc_sw_pastille": 130, "acc_sw_rayon": 65, "acc_sw_nom_y": 166, "acc_sw_nom_l": 214, "acc_sw_nom_h": 40,
    "acc_sw_etat_y": 210, "police_pct": 100, "hor_dx": 0, "hor_dy": 0, "hor_cadre_y": 17, "hor_cadre_l": 75,
    "hor_cadre_h": 104, "hor_label_y": -23, "hor_h10_x": 27, "hor_h1_x": 102, "hor_m10_x": 222, "hor_m1_x": 297,
    "hor_dp_x": 181, "hor_dp_y": -6, "hor_date_y": 135, "hor_coupe_y": 158, "hor_heures_l": 200,
    "hor_minutes_l": 201, "hor_chiffres_h": 138, "hor_date_h": 72, "hor_froid_x": 806,
}


def test_accueil_du_tab5_au_pixel():
    """Sur le Tab5, chaque jeton de l'accueil redonne la valeur d'avant le lot 3, et la liste
    ci-dessus les connaît tous (un jeton acc_* ou hor_* de plus = sa valeur du Tab5 ici)."""
    jetons = jetons_resolus("tab5")
    assert {k: int(jetons[k]) for k in ACCUEIL_TAB5} == ACCUEIL_TAB5
    nouveaux = {k for k in jetons if k.startswith(("acc_", "hor_"))} - set(ACCUEIL_TAB5)
    assert not nouveaux, f"jetons de l'accueil sans valeur du Tab5 dans ACCUEIL_TAB5 : {sorted(nouveaux)}"


@pytest.mark.parametrize("carte", CARTES)
def test_accueil_tient_dans_l_ecran_de_chaque_carte(carte):
    """La grille de l'accueil tient dans l'écran de la carte, sans chevauchement : colonnes
    et horloge côte à côte, rangées du haut vers le bas, cinq tuiles entières."""
    j = {k: int(v) for k, v in jetons_resolus(carte).items() if re.fullmatch(r"-?\d+", str(v))}
    l, h = j["carte_ecran_l"], j["carte_ecran_h"]
    # Horizontal : colonne gauche | horloge | colonne droite, les marges aux bords.
    assert j["acc_marge"] + j["acc_col_l"] < j["acc_horloge_x"]
    assert j["acc_horloge_x"] + j["acc_horloge_l"] < j["acc_droite_x"]
    assert j["acc_droite_x"] + j["acc_col_l"] + j["acc_marge"] == l
    assert j["acc_discu_x"] + j["acc_bouton_l"] == j["acc_marge"] + j["acc_col_l"]
    assert j["acc_ligne_l"] <= j["acc_horloge_l"] and j["acc_ligne_l"] <= j["acc_col_l"] - 4
    # Vertical : boutons du haut, cadres du bas (Ok Nabu, − / +) alignés, carte centrale,
    # tuiles jusqu'au bas de l'écran.
    assert j["acc_haut_y"] + j["acc_bouton_h"] <= j["acc_clim_y"]
    assert j["acc_clim_y"] + j["acc_clim_h"] == j["acc_cadre_y"] + j["cadre_bas_h"] == j["acc_cadre_bas"]
    assert j["acc_zone_y"] + j["acc_zone_h"] < j["acc_cadre_y"]
    assert j["acc_haut_y"] + j["acc_horloge_h"] <= j["acc_rangee_y"]
    assert j["acc_rangee_y"] + j["ligne_zone_h"] < j["acc_pastilles_y"] < j["acc_centrale_y"]
    assert j["acc_centrale_y"] + j["acc_centrale_h"] <= j["acc_pagination_y"] < j["acc_tuiles_y"] + j["acc_tuile_cell_y"]
    assert j["acc_tuiles_y"] + j["acc_tuiles_h"] == h
    assert j["acc_tuile_cell_y"] + j["acc_tuile_h"] <= j["acc_tuiles_h"]
    # Cinq tuiles entières, centrées, sans se toucher.
    assert j["acc_tuile_pas"] > j["acc_tuile_l"]
    assert j["acc_tuile_x0"] >= 0 and j["acc_tuile_x4"] + j["acc_tuile_l"] <= l
    assert abs((l - j["acc_tuile_x4"] - j["acc_tuile_l"]) - j["acc_tuile_x0"]) <= 1
    # Horloge : les quatre cadres et le « : » dans la tuile, sans se chevaucher ; la coupe des
    # zones tactiles dans la tuile.
    interieur = j["acc_horloge_l"] - 2
    xs = [j["hor_h10_x"], j["hor_h1_x"], j["hor_m10_x"], j["hor_m1_x"]]
    assert xs[0] >= 0 and xs[3] + j["hor_cadre_l"] <= interieur
    assert xs[0] + j["hor_cadre_l"] <= xs[1] and xs[1] + j["hor_cadre_l"] <= j["hor_dp_x"] < xs[2]
    assert j["hor_cadre_y"] >= 0 and j["hor_cadre_y"] + j["hor_cadre_h"] < j["hor_coupe_y"] - j["acc_haut_y"]
    assert j["acc_haut_y"] < j["hor_coupe_y"] < j["acc_haut_y"] + j["acc_horloge_h"]
    assert j["hor_froid_x"] + 34 <= j["acc_horloge_x"] + j["acc_horloge_l"]
