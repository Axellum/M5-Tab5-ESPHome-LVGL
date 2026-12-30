# -*- coding: utf-8 -*-
"""Roue de navigation (ADR-0042, 09/10/2026) : l'appui long de la carte centrale ouvre la
roue d'actions rapides (ADR-0036) sur les écrans de la tablette. Aucun compilateur ne
vérifie ce qui suit ; ce fichier lit le C++ et le YAML, comme les autres tests statiques :

- tables : chaque page de la demande d'Axel a son bouton ou son choix, chaque destination
  est une valeur d'Ecran ouverte par la routine unique, aucune famille trop longue ;
- branchements : panneaux de la carte centrale et titre d'une page → la roue, ancre posée
  par tab5-roue.yaml, fichier inclus dans les deux configurations, garde du swipe ;
- géométrie : les deux anneaux tiennent dans l'écran au-dessus de la carte centrale, sans
  chevauchement, pour toutes les tailles que la maison peut donner (8 choix au plus depuis
  le 10/10/2026 : Musique et TV dans Appareils) ; les mots d'Appareils, dans chaque langue,
  ne se recouvrent pas et ne touchent aucun autre bouton ;
- rien en NVS, rien vers Home Assistant ; ADR présente.
"""
import math
import re
from pathlib import Path

import ecrans
import pytest
from fontTools.ttLib import TTFont
from tests.commun import CARTES, geometrie, REPO, charger, contrat, lire, source

FICHIER = "tab5_roue_navigation.cpp"


def _nav():
    return lire(source(FICHIER))


def _k(texte, nom):
    m = re.search(rf"constexpr [^=;]*?\b{nom}\b\s*=\s*([^;]+);", texte)
    assert m, nom
    return int(m.group(1))


def _choix_max():
    return _k(contrat(), "kRoueChoix")


def _table(nom):
    m = re.search(rf"constexpr Destination {nom}\[\] = \{{(.*?)\n\}};", _nav(), re.S)
    assert m, nom
    return re.findall(r"\{Ecran::(\w+), RoueIcone::(\w+), tr_noop\(\"([^\"]+)\"\)\}", m.group(1))


def _premier():
    m = re.search(r"constexpr Premier kPremier\[\] = \{(.*?)\n\};", _nav(), re.S)
    assert m
    return [ligne.strip() for ligne in m.group(1).strip().splitlines()]


def _enum(fichier, nom):
    m = re.search(rf"enum class {nom} : uint8_t \{{(.*?)\}};", lire(source(fichier)), re.S)
    assert m, nom
    corps = re.sub(r"//[^\n]*", "", m.group(1))
    return [v.strip() for v in corps.split(",") if v.strip()]


# ─────────────────────────────────────────────────────────────────────────────
# Tables
# ─────────────────────────────────────────────────────────────────────────────


def test_premier_anneau():
    lignes = _premier()
    assert [re.search(r'tr_noop\("([^"]+)"\)', ligne).group(1) for ligne in lignes] == [
        "Alertes", "Pièces", "Appareils", "Agenda", "Tablette", "Assistant"]
    assert lignes[0].startswith("{Genre::ECRAN, RoueIcone::ALERTES") and "Ecran::ALERTES" in lignes[0]
    assert lignes[1].startswith("{Genre::PIECES, RoueIcone::PIECES")
    assert lignes[2].startswith("famille(RoueIcone::APPAREILS") and lignes[2].endswith("kAppareils),")
    assert lignes[3].startswith("famille(RoueIcone::AGENDA") and lignes[3].endswith("kAgenda),")
    assert lignes[4].startswith("famille(RoueIcone::TABLETTE") and lignes[4].endswith("kTablette),")
    assert lignes[5].startswith("{Genre::ECRAN, RoueIcone::ASSISTANT") and "Ecran::ASSISTANT" in lignes[5]
    # Le rendu touche les boutons d'une roue de cette taille, à cette ancre.
    assert ecrans.ROUE_NAVIGATION == len(lignes)


def test_chaque_page_de_la_demande_a_sa_place():
    """« alertes, jeux, discussions, paramètres, pages des pièces, des lumières, des
    clims, des températures, météo, calendrier, réveil, volets » (Axel, 09/10/2026). Les
    pièces : le bouton Pièces ; la météo : en tête de kAgenda (popup Météo, ADR-0043)."""
    ecrans_nav = {e for nom in ("kAppareils", "kAgenda", "kTablette") for e, _, _ in _table(nom)}
    ecrans_nav |= set(re.findall(r"Genre::ECRAN, RoueIcone::\w+, tr_noop\(\"[^\"]+\"\), Ecran::(\w+)", _nav()))
    assert ecrans_nav == {"ALERTES", "ARCADE", "ASSISTANT", "REGLAGES", "LUMIERES", "CLIM", "TEMPERATURE",
                          "CALENDRIER", "REVEIL", "VOLET", "ENERGIE", "PLANTES", "CONSOLE", "METEO",
                          "MUSIQUE", "TV", "CAMERAS", "FROID", "SERVEUR_IA"}
    # Caméras (ADR-0049, demande d'Axel du 09/10/2026) : à la fin d'Agenda, Appareils est plein.
    # Froid (ADR-0055, demande d'Axel du 10/10/2026) : après elles, Appareils et le premier
    # anneau étant pleins. Serveur IA (ADR-0059) : après lui, pour la même raison.
    assert _table("kAgenda")[-3] == ("CAMERAS", "CAMERAS", "Caméras")
    assert _table("kAgenda")[-2] == ("FROID", "FROID", "Frigos")
    assert _table("kAgenda")[-1] == ("SERVEUR_IA", "SERVEUR_IA", "Serveur IA")
    assert "Genre::PIECES" in _nav()
    assert _table("kAgenda")[0] == ("METEO", "METEO", "Météo")


def test_musique_et_tv_dans_appareils():
    """« ajoute musique et tv dans appareils » (Axel, 10/10/2026) : au bout de l'éventail,
    avec l'icône de l'en-tête de leur fenêtre (popup Musique, télécommande TV). La TV ne
    s'offre qu'avec sa zone ; Musique, comme la zone à gauche de l'horloge, tant que HA n'a
    pas dit qu'aucun lecteur n'est choisi (son geste et « Aller à l'écran » l'ouvrent
    toujours). Depuis l'ADR-0056, la télécommande s'offre aussi sans la TV du blueprint
    quand HA a poussé des télécommandes (une Apple TV seule, par exemple)."""
    table = _table("kAppareils")
    assert table[0][0] == "TEMPERATURE"
    assert table[-2:] == [("MUSIQUE", "MUSIQUE", "Musique"), ("TV", "TV", "TV")]
    assert len(table) == _choix_max() == 8
    zones = lire(source("tab5_zones.cpp"))
    assert "case Ecran::TV: return zone_absente(Zone::TV) && !telecommandes_connues();" in zones
    assert "case Ecran::MUSIQUE:" not in zones.split("bool ecran_sans_zone(Ecran e) {", 1)[1].split("\n}", 1)[0]
    propose = _nav().split("bool propose(Ecran e) {", 1)[1].split("\n}", 1)[0]
    assert "if (!ecran_disponible(e)) return false;" in propose
    assert "return e != Ecran::MUSIQUE || lecteur_zone_disponible();" in propose
    assert ("bool lecteur_zone_disponible() { return !(s_recu && s_e.lu.etat == LecteurEtat::AUCUN); }"
            in lire(source("tab5_lecteur.cpp")))
    # Les mêmes glyphes que l'en-tête de leur fenêtre.
    roue = lire(source("tab5_roue.cpp"))
    assert 'case RoueIcone::MUSIQUE: return "\\U000F075A";' in roue
    assert 'case RoueIcone::TV: return "\\U000F07C0";' in roue
    assert 'case Ecran::MUSIQUE: return "\\U000F075A";' in zones
    assert 'icon: "\\U000F07C0"' in lire("Tab5", "ui_components", "tv_remote_popup.yaml")


def test_destinations_valeurs_d_ecran_et_icones_connues():
    ecran = _enum("tab5_zones.h", "Ecran")
    icones = _enum("tab5_internal.h", "RoueIcone")
    for nom in ("kAppareils", "kAgenda", "kTablette"):
        table = _table(nom)
        assert 2 <= len(table) <= _choix_max(), nom
        for e, icone, _ in table:
            assert e in ecran and e not in ("AUCUN", "ACCUEIL", "NB"), (nom, e)
            assert icone in icones, (nom, icone)
    for icone in re.findall(r"RoueIcone::(\w+)", "\n".join(_premier())):
        assert icone in icones, icone


def test_familles_vides_omises_et_ecrans_disponibles():
    nav = _nav()
    # Un écran sans rien à montrer dans cette maison n'est pas proposé ; une famille vide
    # disparaît (les boutons se resserrent) ; Pièces sans pièce occupée aussi.
    assert "if (!propose(d.ecran)) continue;" in nav
    assert "if (p.genre == Genre::ECRAN && !ecran_disponible(p.ecran)) continue;" in nav
    assert "if (choix_de(p, c, cible) == 0) continue;" in nav
    assert "if (n == 0) return 0;  // Maison seule : aucune pièce, aucune famille" in nav
    # Les trois écrans nouveaux ont leur règle de disponibilité.
    zones = lire(source("tab5_zones.cpp"))
    for e in ("LUMIERES", "VOLET", "TEMPERATURE"):
        assert f"case Ecran::{e}" in zones, e


def test_un_toucher_ouvre_par_la_routine_unique():
    nav = _nav()
    # Un écran : tab5_ecran_ouvrir (RoueUI::ouvrir_ecran) ; une pièce : le mode HA sur elle.
    assert "g_roue_ui.ouvrir_ecran(cible)" in nav
    assert "tuiles_aller_piece(-1 - cible)" in nav
    assert "lv_obj_clear_flag" not in nav and "lv_obj_add_flag" not in nav
    # Rien en NVS, rien vers Home Assistant (ADR-0025 : la roue ne fait que montrer).
    for interdit in ("global_preferences", "Preferences", "fire_event", "tab5_evenement", "homeassistant"):
        assert interdit not in nav, interdit


# ─────────────────────────────────────────────────────────────────────────────
# Branchements
# ─────────────────────────────────────────────────────────────────────────────


def test_appui_long_de_la_carte_centrale_et_du_titre():
    bouton = lire("Tab5", "ui_components", "central_bouton.yaml")
    assert re.search(r"on_long_press:\s*\n\s*- lambda: 'roue_navigation_ouvrir\(\);'", bouton)
    lvgl = lire("Tab5", "paquets", "tab5-lvgl.yaml")
    titre = lvgl.split("id: btn_page_title_tap", 1)[1].split("\n                    - ", 1)[0]
    assert "roue_navigation_ouvrir();" in titre
    # Plus aucun panneau n'ouvre l'historique directement : il est le premier bouton.
    assert "roue_navigation_ouvrir" in lire(source("tab5_roue.h"))
    # Un appui long au bout d'un swipe n'ouvre rien.
    corps = _nav().split("void roue_navigation_ouvrir() {", 1)[1]
    assert corps.lstrip().startswith("// Un appui long") and "if (ui_appui_glisse()) return;" in corps


def test_ancre_posee_et_fichier_inclus():
    assert "roue.carte_centrale = id(central_card);" in lire("Tab5", "paquets", "tab5-roue.yaml")
    assert "lv_obj_t* carte_centrale" in lire(source("tab5_roue.h"))
    for config in ("tab5-ha-hmi.yaml", "tab5-rendu-host.yaml"):
        texte = lire(config)
        roue = texte.index("- Tab5/ecran/tab5_roue.cpp")
        assert texte.index(f"- Tab5/ecran/{FICHIER}") > roue, config


def test_geste_roue():
    zones = lire(source("tab5_zones.cpp"))
    assert '{"roue", Ecran::AUCUN, GesteAction::ROUE},' in zones
    navigation = lire("Tab5", "paquets", "tab5-navigation.yaml")
    assert re.search(r"GesteAction::ROUE\)\s*\{\s*roue_navigation_ouvrir\(\);", navigation)


# ─────────────────────────────────────────────────────────────────────────────
# Géométrie
# ─────────────────────────────────────────────────────────────────────────────


def test_deux_anneaux_au_dessus_de_la_carte_centrale():
    """Toutes les tailles que la maison peut donner : 2 à 6 boutons au premier anneau
    (familles vides omises), 2 à kRoueChoix (8) choix par famille (Appareils : huit
    écrans, des écrans absents en moins). Mesuré le 10/10/2026 : 100 px au moins entre
    deux choix (28 px d'air), 109,6 px entre un choix et un bouton du premier anneau."""
    xa, ya = ecrans.CARTE_CENTRALE
    r1, r2 = ecrans.ROUE_DIAMETRE // 2, ecrans.ROUE_DIAMETRE2 // 2
    assert not ecrans.roue_dessous(ya)
    for n in range(2, 7):
        premier = ecrans.roue_centres(xa, ya, n)
        for x, y in premier:
            assert ecrans.ROUE_MARGE + r1 <= x <= 1280 - ecrans.ROUE_MARGE - r1, n
            assert ecrans.ROUE_MARGE + r1 <= y < ya, n
        for i in range(n - 1):
            (x1, y1), (x2, y2) = premier[i], premier[i + 1]
            assert math.hypot(x2 - x1, y2 - y1) >= ecrans.ROUE_DIAMETRE, (n, i)
        for famille in range(n):
            for m in range(2, _choix_max() + 1):
                second = ecrans.roue_choix_centres(xa, ya, n, famille, m)
                for x, y in second:
                    assert ecrans.ROUE_MARGE + r2 <= x <= 1280 - ecrans.ROUE_MARGE - r2, (n, famille, m)
                    assert ecrans.ROUE_MARGE + r2 <= y, (n, famille, m)
                for i, (x1, y1) in enumerate(second):
                    for (x2, y2) in second[i + 1:]:
                        assert math.hypot(x2 - x1, y2 - y1) >= ecrans.ROUE_DIAMETRE2 + 28, (n, famille, m)
                for (x1, y1) in premier:
                    for (x2, y2) in second:
                        assert math.hypot(x2 - x1, y2 - y1) >= r1 + r2, (n, famille, m)


def test_mots_du_premier_anneau_mesures():
    """Mode « mots » : chaque mot dans l'axe de son bouton, à une distance mesurée sur sa
    largeur (jamais sur le bouton voisin), les mots d'une rangée coupés entre eux."""
    roue = lire(source("tab5_roue.cpp"))
    assert "mot_recul(" in roue and "largeurs_libres(" in roue
    assert "tete.mots = true;" in _nav()


def test_chaque_mot_sur_sa_pastille():
    """Un mot de la roue tombait sur l'heure ou sur une carte et ne se lisait plus (27/12/2026) :
    il a un fond opaque de la couleur du verre, à sa taille, et la marge cède avant le mot. Le
    voile plein écran ne revient pas (ADR-0036, 09/11/2026)."""
    actions = lire("Tab5", "ui_components", "roue_actions.yaml")
    nom = actions.split("id: roue_nom\n", 1)[1]
    for gabarit in (lire("Tab5", "ui_components", "roue_legende.yaml"), nom):
        assert "bg_opa: COVER\n" in gabarit and "radius: 14\n" in gabarit
    roue = lire(source("tab5_roue.cpp"))
    assert "legende(u.nom, tete.nom, s.xa, nom_y, std::clamp(droite - gauche, kMotMin, kNomL), gauche, droite);" in roue
    assert "std::abs(s.cy[i] - nom_y) < kIconeDemi + kLegendeH / 2 ? kIconeDemi : 0;" in roue
    # Le nom reste entre les icônes de sa rangée : opaque, il les cacherait.
    assert "droite = std::min(droite, s.cx[i] - demi);" in roue
    assert "gauche = std::max(gauche, s.cx[i] + demi);" in roue
    assert "ui_x(lbl, std::clamp(x - l / 2, gauche, std::max(gauche, droite - l)));" in roue
    legende = lire(source("tab5_roue.cpp")).split("void legende(", 1)[1].split("\n}\n", 1)[0]
    assert "LV_STYLE_BG_COLOR, UIColor.GLASS_HI" in legende
    assert "std::clamp((largeur - ui_largeur_texte(lbl, txt)) / 2, kMotPadMin, kMotPad)" in legende
    assert 'modal_scrim.yaml, vars: { scrim_opa: "0",' in actions


def _largeur_texte(police, texte):
    """Largeur d'un texte en roboto_22 (Tab5/fonts/roboto_700.ttf, 22 px) : la somme des
    avances, comme lv_text_get_size sans crénage."""
    cmap, hmtx = police.getBestCmap(), police["hmtx"]
    return round(sum(hmtx[cmap[ord(c)]][0] for c in texte) * 22 / police["head"].unitsPerEm)


def _mots_du_second_anneau(xa, ya, n, famille, mots, police, k, ecran=(1280, 720)):
    """Pastilles (x1, y1, x2, y2) des mots des choix et centres des choix : mot_recul,
    largeurs_libres et legende() de tab5_roue.cpp refaits (texte centré dans son label de
    kLegendeL px, coupé à la largeur libre)."""
    ech, sin5 = ecrans._roue_echelle, ecrans._roue_sin5
    dessous = ecrans.roue_dessous(ya)
    a_f = ecrans._roue_disposer(xa, ya, n, ecrans.ROUE_RAYON, ecrans.ROUE_PAS_ANGLE, 90,
                                ecrans.ROUE_DIAMETRE // 2, dessous, ecran)[famille][2]
    choix = ecrans._roue_disposer(xa, ya, len(mots), ecrans.ROUE_RAYON2, ecrans.ROUE_PAS_ANGLE2, a_f,
                                  ecrans.ROUE_DIAMETRE2 // 2, dessous, ecran)
    l_max, h = k["kLegendeL"], k["kLegendeH"]
    largeurs = [_largeur_texte(police, m) + 2 * k["kMotPad"] for m in mots]
    mx, my = [], []
    for (_, _, a), larg in zip(choix, largeurs):
        recul = (k["kDiametre"] // 2 + k["kMotEcart"] + ech(min(l_max, larg) // 2, abs(sin5(a + 90)))
                 + ech(h // 2, abs(sin5(a))))
        r = ecrans.ROUE_RAYON2 + recul
        dy = ech(r, sin5(a))
        mx.append(xa + ech(r, sin5(a + 90)))
        my.append(ya + dy if dessous else ya - dy)
    cys = [min(max(y, h // 2), ecran[1] - h // 2) for y in my]
    boites = []
    for i, larg in enumerate(largeurs):
        libre = l_max
        for j in range(len(mots)):
            if j != i and abs(cys[i] - cys[j]) < h:
                part = abs(mx[i] - mx[j]) - k["kEcartMots"]
                libre = min(libre, part + max(0, part - min(l_max, largeurs[j])))
        libre = max(libre, k["kMotMin"])
        t = min(larg, libre)
        cx = min(max(mx[i] - t // 2, 0), ecran[0] - t) + t // 2
        boites.append((cx - t / 2, cys[i] - h / 2, cx + t / 2, cys[i] + h / 2))
    return boites, [(x, y) for x, y, _ in choix]


def _ancres_d_un_lien(carte):
    """(écran, x, y, boutons, rangs des liens, air) des roues qui ont « Maison » ou « Détails » : une
    ligne d'un popup (Maison, Lumières, Volets), partout dans l'écran, « Détails » seul et cinq
    boutons au plus ; une clim ou un volet, au point bas de clim_ancre_basse ; une tuile ou une case,
    en bas. Au bas de l'écran, dans un coin, les boutons se serrent et le mot remonte : il peut y
    effleurer le bord d'un bouton, jamais son icône (mdi_font_36)."""
    rayon, icone = ecrans.ROUE_DIAMETRE // 2, 36 // 2
    ecran = tuple(int(geometrie(carte)[c]) for c in ("carte_ecran_l", "carte_ecran_h"))
    largeur, hauteur = ecran
    for x in range(96, largeur - 95, 12):
        for y in range(100, hauteur - 40, 12):
            for n in range(2, 6):
                yield ecran, x, y, n, (n - 1,), rayon
    for x in range(40, largeur - 39, 12):
        for y in range(440 * hauteur // 720, hauteur - 24, 12):
            for n in range(3, 7):
                yield ecran, x, y, n, (0, n - 1), icone
    for x in range(480 * largeur // 1280, 800 * largeur // 1280 + 1, 12):
        for n in range(3, 7):
            yield ecran, x, 460 * hauteur // 720, n, (0, n - 1), rayon


@pytest.mark.parametrize("carte", CARTES)
def test_mot_d_un_lien_loin_des_autres_boutons(carte):
    """La pastille d'un mot est opaque : celle de « Maison » ou de « Détails » ne mord sur aucun
    autre bouton ni sur la jauge, dans les sept langues, que la roue soit au-dessus ou au-dessous
    de son ancre. Posé sous son bouton dans les deux cas, « Ayrıntılar » entrait de 14 px dans l'icône
    voisine (roue de cinq boutons sous une ligne du popup Maison)."""
    roue = lire(source("tab5_roue.cpp"))
    k = {nom: _k(roue, nom) for nom in ("kLegendeL", "kLegendeH", "kDiametre", "kMotPad", "kJauge", "kEcartMots")}
    # lien_mot_y : les deux signes viennent du C++, le reste du calcul est refait.
    corps = roue.split("int32_t lien_mot_y(int32_t cy, bool dessous) {", 1)[1].split("\n}", 1)[0]
    assert "constexpr int32_t d = kDiametre / 2 + kLegendeH / 2 + 2;" in corps
    signes = re.search(r"return mot_y\(dessous \? cy ([+-]) d : cy ([+-]) d\);", corps).groups()
    assert "my[i] = lien_mot_y(s.cy[i], s.dessous);" in roue
    ecart = k["kDiametre"] // 2 + k["kLegendeH"] // 2 + 2
    h = k["kLegendeH"]
    police = TTFont(Path(REPO) / "Tab5" / "fonts" / "roboto_700.ttf")
    largeurs = set()   # (« Maison », « Détails ») de chaque langue
    for langue in ("fr", "de", "en", "es", "it", "nl", "tr"):
        table = {} if langue == "fr" else charger(Path(REPO) / "Tab5" / "lang" / f"{langue}.yaml")
        largeurs.add(tuple(_largeur_texte(police, table.get(m) or m) + 2 * k["kMotPad"] for m in ("Maison", "Détails")))
    assert max(map(max, largeurs)) <= k["kLegendeL"]

    def air(boite, x, y):
        return math.hypot(x - min(max(x, boite[0]), boite[2]), y - min(max(y, boite[1]), boite[3]))

    dessous_vus = set()
    for ecran, xa, ya, n, liens, reste in _ancres_d_un_lien(carte):
        dessous = ecrans.roue_dessous(ya)
        dessous_vus.add(dessous)
        centres = ecrans.roue_centres(xa, ya, n, ecran)
        signe = 1 if signes[0 if dessous else 1] == "+" else -1
        for paire in largeurs:
            boites = []
            for i in liens:
                (x, y), larg = centres[i], paire[0 if i == 0 else 1]
                y = min(max(y + signe * ecart, h // 2), ecran[1] - h // 2)
                gauche = min(max(x - larg // 2, 0), ecran[0] - larg)
                boite = (gauche, y - h // 2, gauche + larg, y + h // 2)
                boites.append(boite)
                ici = (carte, xa, ya, n, i, paire)
                for j, centre in enumerate(centres):
                    # Au bord de l'écran, le mot remonte sur son propre bouton : jamais sur son icône.
                    assert air(boite, *centre) >= (reste if j != i else 36 // 2), (*ici, j)
                if reste == k["kDiametre"] // 2:
                    assert air(boite, xa, ya) >= k["kJauge"] // 2, ici
            # Deux liens : aucun des deux mots n'est coupé par l'autre (largeurs_libres).
            if len(boites) == 2 and abs(boites[0][1] - boites[1][1]) < h:
                assert max(boites[1][0] - boites[0][2], boites[0][0] - boites[1][2]) >= k["kEcartMots"], (xa, ya, n)
    assert dessous_vus == {False, True}


def test_un_mot_long_prend_la_place_d_un_voisin_court():
    """Sur la 7B, la roue d'Appareils s'ouvre sous la carte centrale : « Températures » et « Clims »
    y sont sur la même rangée. Coupé à la moitié de leur écart, le premier finissait par « … »."""
    roue = lire(source("tab5_roue.cpp"))
    assert "part + std::max(int32_t{0}, part - mot_largeur(lbl[j], mot[j]))" in roue
    assert "std::abs(mot_y(y[i]) - mot_y(y[j])) >= kLegendeH" in roue
    assert "largeurs_libres(u.legende, " in roue and "largeurs_libres(u.choix_legende, " in roue


def test_mots_de_la_7b_sans_recouvrement():
    """Sur la 7B, la roue de navigation s'ouvre vers le bas et ses derniers mots sont ramenés dans
    l'écran : deux noms de pièces longs, sur deux rangées avant, s'y recouvraient de 30 px. Et
    « Températures » y tient en entier, dans chaque langue."""
    roue = lire(source("tab5_roue.cpp"))
    k = {nom: _k(roue, nom) for nom in ("kLegendeL", "kLegendeH", "kDiametre", "kMotEcart", "kEcartMots", "kMotMin",
                                   "kMotPad", "kMotPadMin")}
    police = TTFont(Path(REPO) / "Tab5" / "fonts" / "roboto_700.ttf")
    ecran = tuple(int(geometrie("waveshare-7b")[c]) for c in ("carte_ecran_l", "carte_ecran_h"))
    ancre = (ecrans.CARTE_CENTRALE[0] * ecran[0] // 1280, (ecrans.CARTE_CENTRALE[1] * ecran[1] + 360) // 720)
    assert ecran == (1024, 600) and ecrans.roue_dessous(ancre[1])

    def boites(famille, mots):
        b, _ = _mots_du_second_anneau(*ancre, ecrans.ROUE_NAVIGATION, famille, mots, police, k, ecran)
        for i, c in enumerate(b):
            assert c[0] >= 0 and c[2] <= ecran[0] and c[1] >= 0 and c[3] <= ecran[1], mots[i]
            for d in b[i + 1:]:
                air = max(d[0] - c[2], c[0] - d[2], d[1] - c[3], c[1] - d[3])
                assert air >= k["kEcartMots"] - 1, (mots, mots[i], air)   # 1 : demi-largeurs entières
        return b

    noms = ("Salle à manger", "Chambre parentale", "Bureau", "Salon", "Cuisine", "Chambre d'amis")
    for a in noms:
        for c in noms:
            boites(ecrans.NAV_PIECES, ["Maison", a, c, "Entrée", "Jardin", "Garage"])
    appareils = [mot for _, _, mot in _table("kAppareils") if mot != "Énergie"]
    for langue in ("fr", "de", "en", "es", "it", "nl", "tr"):
        table = {} if langue == "fr" else charger(Path(REPO) / "Tab5" / "lang" / f"{langue}.yaml")
        mots = [table.get(m) or m for m in appareils]
        for mot, c in zip(mots, boites(ecrans.NAV_APPAREILS, mots)):
            assert c[2] - c[0] >= _largeur_texte(police, mot) + 2 * k["kMotPadMin"], (langue, mot)


def test_mots_d_appareils_sans_recouvrement():
    """Appareils à huit choix (10/10/2026), dans chaque langue de l'écran, pour toutes les
    places que la famille peut prendre au premier anneau : les mots ne se recouvrent pas
    (12 px d'air au moins entre deux textes, kEcartMots entre deux pastilles ; 30 px mesurés en
    français), aucun n'est coupé par la marge de sa pastille, ils restent dans l'écran et ne
    touchent aucun autre bouton du second anneau ni du premier."""
    roue = lire(source("tab5_roue.cpp"))
    k = {nom: _k(roue, nom) for nom in ("kLegendeL", "kLegendeH", "kDiametre", "kMotEcart", "kEcartMots", "kMotMin",
                                   "kMotPad", "kMotPadMin")}
    police = TTFont(Path(REPO) / "Tab5" / "fonts" / "roboto_700.ttf")
    assert 'file: "Tab5/fonts/roboto_700.ttf"\n    id: roboto_22\n' in lire("Tab5", "paquets", "tab5-styles.yaml")
    assert "text_font: roboto_22" in lire("Tab5", "ui_components", "roue_legende.yaml")
    francais = [mot for _, _, mot in _table("kAppareils")]
    langues = {"fr": francais}
    for fichier in sorted((Path(REPO) / "Tab5" / "lang").glob("*.yaml")):
        if fichier.stem != "fr":
            table = charger(fichier)
            langues[fichier.stem] = [table.get(mot) or mot for mot in francais]
    xa, ya = ecrans.CARTE_CENTRALE
    r1 = ecrans.ROUE_DIAMETRE // 2
    marge = 2 * k["kMotPadMin"]
    for langue, mots in langues.items():
        assert max(_largeur_texte(police, m) for m in mots) + marge <= k["kLegendeL"], langue
        for n in range(2, 7):
            premier = ecrans.roue_centres(xa, ya, n)
            for famille in range(n):
                boites, choix = _mots_du_second_anneau(xa, ya, n, famille, mots, police, k)
                for i, b in enumerate(boites):
                    assert b[0] >= 0 and b[2] <= 1280 and b[1] >= 0 and b[3] <= 720, (langue, n, famille, mots[i])
                    for c in boites[i + 1:]:
                        air = max(c[0] - b[2], b[0] - c[2], c[1] - b[3], b[1] - c[3])
                        assert air >= k["kEcartMots"] and air + marge >= 12, (langue, n, famille, mots[i], air)
                    autres = [p for j, p in enumerate(choix) if j != i] + premier
                    for x, y in autres:
                        px, py = min(max(x, b[0]), b[2]), min(max(y, b[1]), b[3])
                        assert math.hypot(x - px, y - py) >= r1, (langue, n, famille, mots[i])


# ─────────────────────────────────────────────────────────────────────────────
# Documentation
# ─────────────────────────────────────────────────────────────────────────────


def test_adr_et_notice():
    adr = lire("docs", "decisions", "0042-navigation-wheel.md")
    assert "roue_navigation_ouvrir" in adr and "0036" in adr
    assert "[0042](0042-navigation-wheel.md)" in lire("docs", "decisions", "README.md")
    assert "roue_navigation_ouvrir" in lire("Tab5", "ecran", "AGENTS.md")
    notice = lire("docs", "notice", "home.md")
    assert "navigation wheel" in notice and "roue de navigation" in notice
