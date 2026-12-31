# -*- coding: utf-8 -*-
"""Popup Caméras (ADR-0049, ADR-0057) : le YAML a autant de puces, de pastilles et de cases
de mosaïque que le C++ en attend.

tab5_cameras.cpp ne nomme ni les puces, ni les pastilles, ni les cases : cameras_ouvrir()
lit les enfants de leur conteneur, dans l'ordre. Un `!include` de moins laisse un pointeur
nul (une puce ou une case jamais montrée), un de plus un widget jamais peint. Les
static_assert du C++ ne comparent que ses constantes entre elles ; ce test relie le YAML.

Sur chaque carte (lot 4 du portage 1024×600, ADR-0061) : l'image se demande à Home Assistant
en huitièmes de 1920 × 1080, la plus grande qui tient dans le corps de la carte avec le nom,
l'heure et les pastilles dessous. Le YAML (cameras_huitiemes, cameras_cadre_l / _h de
tab5-ui-tokens.yaml, cameras_popup.yaml, cameras_vignette.yaml, cameras_puce.yaml) et
tab5_cameras.cpp (kImageHuitiemes, kCadreL, kCaseL…) font le même calcul : les derniers tests
vérifient, carte par carte, que les deux côtés donnent les mêmes nombres, que tout tient dans
la carte et que le Tab5 garde ses valeurs."""
import re

import pytest
import yaml

from tests.commun import (CARTES, ChargeurBalisesBrutes, boite, constantes_cpp, fenetre, jetons_fenetre, largeur_texte, lire,
                          resoudre, source, textes, widgets)


def _constante(nom: str) -> int:
    m = re.search(rf"constexpr int {nom} = (\d+);", source("tab5_cameras.h").read_text(encoding="utf-8"))
    assert m, f"{nom} introuvable dans tab5_cameras.h"
    return int(m.group(1))


POPUP = lire("Tab5", "ui_components", "cameras_popup.yaml").replace("\r\n", "\n")
VIGNETTE = lire("Tab5", "ui_components", "cameras_vignette.yaml").replace("\r\n", "\n")
PUCE = lire("Tab5", "ui_components", "cameras_puce.yaml").replace("\r\n", "\n")
CPP = lire(source("tab5_cameras.cpp"))


def _includes(fichier: str) -> list[int]:
    return [int(n) for n in re.findall(rf"file: {re.escape(fichier)}, vars: \{{ n: (\d+) \}}", POPUP)]


def test_puces():
    assert _includes("cameras_puce.yaml") == list(range(_constante("kCamerasPuces")))


def test_cases_de_la_mosaique():
    assert _includes("cameras_vignette.yaml") == list(range(_constante("kCamerasVignettes")))


def test_pastilles():
    bloc = POPUP.split("id: cameras_pastilles", 1)[1]
    assert len(re.findall(r"^\s+- obj: \{ width: \d+, height: 4,", bloc, re.M)) == _constante("kCamerasPastilles")


def test_une_pastille_par_camera():
    entete = source("tab5_parse.h").read_text(encoding="utf-8")
    m = re.search(r"constexpr int kCamerasMax = (\d+);", entete)
    assert m, "kCamerasMax introuvable dans tab5_parse.h"
    assert int(m.group(1)) == _constante("kCamerasPastilles")


@pytest.mark.parametrize("carte", CARTES)
def test_image_et_cadre_egaux_au_cpp(carte):
    jetons = jetons_fenetre("cameras_popup.yaml", carte)
    k = constantes_cpp(CPP, carte)
    corps_w, corps_h, carte_l = int(jetons["corps_w"]), int(jetons["corps_h"]), int(jetons["modal_card_w"])
    assert int(jetons["cameras_huitiemes"]) == k["kImageHuitiemes"]
    assert (k["kImageL"], k["kImageH"]) == (240 * k["kImageHuitiemes"], 135 * k["kImageHuitiemes"])
    cadre, pieces = (boite("cameras_popup.yaml", i, carte) for i in ("cameras_cadre", "cameras_pieces"))
    body_y, ombre = int(jetons["modal_body_y"]), int(jetons["ombre_bouton_max"])
    cadre_x = cadre.x - cadre.parent.x
    assert (cadre.l, cadre.h) == (k["kCadreL"], k["kImageH"] + 4)
    assert cadre_x == k["kCadreXCentre"]
    # Le cadre, le nom, l'heure et les pastilles dans le corps (le nom et l'heure n'ont pas de
    # hauteur écrite : lus dans l'arbre, pas dans les boîtes).
    assert k["kImageH"] + 58 <= corps_h and cadre.l <= corps_w
    libres = {w["id"]: w for _, w in widgets(fenetre("cameras_popup.yaml", carte)) if "id" in w}
    nom, heure, pastilles = (libres[i] for i in ("cameras_nom", "cameras_heure", "cameras_pastilles"))
    assert int(nom["y"]) == int(heure["y"]) == body_y + cadre.h + 10
    assert int(nom["x"]) == cadre_x and int(heure["x"]) == -cadre_x
    assert int(nom["width"]) + 24 + int(heure["width"]) == cadre.l, "le nom et l'heure côte à côte"
    # « Touchez une image pour l'agrandir » sur une ligne, dans les sept langues.
    assert int(heure["width"]) >= max(map(largeur_texte, textes("Touchez une image pour l'agrandir").values()))
    assert int(pastilles["y"]) + 4 <= body_y + corps_h
    # La colonne des pièces à gauche du cadre placé à droite : la marge de la page de chaque côté,
    # 16 px entre les puces et le cadre ; l'ombre des puces tient dans la colonne, qui défile.
    colonne_x = pieces.x - pieces.parent.x
    assert colonne_x == k["kMarge"] == carte_l - k["kCadreXColonne"] - k["kCadreL"]
    assert int(pieces.props["pad_right"]) == ombre <= 16
    assert colonne_x + pieces.l - ombre + 16 == k["kCadreXColonne"]
    assert pieces.h == cadre.h
    if carte == "tab5":
        assert (cadre_x, cadre.l, cadre.h, pieces.l - ombre) == (143, 964, 544, 222)
        assert (nom["y"], pastilles["y"], nom["width"], heure["width"]) == (642, 682, 580, 360)
        assert (k["kCadreXColonne"], k["kImageL"], k["kImageH"]) == (262, 960, 540)


@pytest.mark.parametrize("carte", CARTES)
def test_cases_de_la_mosaique_egales_au_cpp(carte):
    jetons = jetons_fenetre("cameras_popup.yaml", carte)
    k = constantes_cpp(CPP, carte)
    m = re.search(r"^  width: (.+)\n  height: (.+)\n", VIGNETTE, re.M)
    w, h = (int(resoudre(v.strip(), jetons)) for v in m.groups())
    assert (w, h) == (k["kCaseL"], k["kCaseH"])
    assert 2 * w + k["kCaseEcart"] <= k["kImageL"] and 2 * h + k["kCaseEcart"] <= k["kImageH"]
    assert (k["kVignetteL"], k["kVignetteH"]) == (w + 4, h + 4)
    if carte == "tab5":
        assert (w, h, k["kVignetteL"], k["kVignetteH"]) == (476, 266, 480, 270)


@pytest.mark.parametrize("carte", CARTES)
def test_puce_dans_sa_colonne(carte):
    jetons = jetons_fenetre("cameras_popup.yaml", carte)
    pieces = boite("cameras_popup.yaml", "cameras_pieces", carte)
    colonne = pieces.interieur[2] - pieces.interieur[0]
    m = re.search(r'align: LEFT_MID, x: 16, width: "(.+?)"', PUCE)
    nom_l = int(resoudre(m.group(1), jetons))
    # Le nom (x 16) puis le nombre (40 px, à 16 px du bord droit) : la même place que sur
    # le Tab5, où le nombre, aligné à droite, laisse son début vide.
    assert nom_l == colonne - 70
    assert nom_l >= max(map(largeur_texte, textes("Toutes").values())), "la première puce en entier"
    if carte == "tab5":
        assert nom_l == 152


def _scripts() -> dict:
    brut = yaml.load(source("tab5-cameras.yaml").read_text(encoding="utf-8"), Loader=ChargeurBalisesBrutes)
    return {s["id"]: s for s in brut["script"]}


def test_une_sonnette_allume_l_ecran_eteint():
    """27/12/2026 : « Go to screen → Cameras » écran éteint ouvrait le popup dans le noir."""
    actions = _scripts()["tab5_cameras_ouvrir"]["then"]
    assert "cameras_ouvrir();" in actions[0]["lambda"]
    si = actions[1]["if"]
    assert si["condition"]["lambda"] == "return !id(backlight).remote_values.is_on();"
    # La nuit est lue avant l'allumage, qui la remet à faux.
    assert si["then"] == [{"script.execute": {"id": "tab5_cameras_rendormir",
                                              "par_nuit": "return id(ecran_eteint_par_nuit);"}}]


def test_une_seconde_sonnette_rallume_l_ecran():
    """28/12/2026 : écran éteint par-dessus « Cameras » encore ouverte (la nuit, HA), une autre
    sonnette sortait sans rien faire. Même chemin que la première, la nuit lue avant l'allumage."""
    brut = yaml.load(source("tab5-navigation.yaml").read_text(encoding="utf-8"), Loader=ChargeurBalisesBrutes)
    ouvrir = str(next(s for s in brut["script"] if s["id"] == "tab5_ecran_ouvrir"))
    deja = ouvrir.split("if (target != nullptr && !lv_obj_is_hidden(target)) {", 1)[1].split("return;", 1)[0]
    assert "if (e == Ecran::CAMERAS && !id(backlight).remote_values.is_on())" in deja
    assert "id(tab5_cameras_rendormir).execute(id(ecran_eteint_par_nuit));" in deja


def test_l_ecran_se_rendort_apres_la_sonnette():
    """« Jamais » (extinction auto par défaut) laisserait allumé un écran que HA avait éteint."""
    script = _scripts()["tab5_cameras_rendormir"]
    assert script["mode"] == "restart"
    allumage, attente, fin = [e for e in script["then"] if "logger.log" not in e]
    assert allumage == {"light.turn_on": "backlight"}
    assert attente["while"]["then"] == [{"delay": "1s"}]
    # Le bandeau d'un rappel se lit jusqu'au bout ; un réveil garde l'écran allumé.
    assert " ".join(attente["while"]["condition"]["lambda"].split()) == (
        "return !id(alarm_ringing) && "
        "(ModalRegistry::any_popup_visible() || id(is_showing_vocal_response));")
    # Popup refermé seul, et les exceptions de l'extinction auto (tests/test_extinction_auto.py).
    assert " ".join(fin["if"]["condition"]["lambda"].split()) == (
        "return id(backlight).remote_values.is_on() && ui_idle_ms() >= UIIdle::POPUP_MS && "
        "!id(alarm_ringing) && "
        "!(id(va)->is_running() || id(va)->is_continuous() || id(va_stop_armed)) && "
        "!GameRegistry::any_open() && !id(ota_en_cours) && "
        "(!par_nuit || id(tab5_nuit_ecran).state);")
    # Le drapeau de la nuit avant l'extinction : HA rallume alors l'écran à la fin de la nuit.
    assert [e for e in fin["if"]["then"] if "logger.log" not in e] == [
        {"lambda": "if (par_nuit) id(ecran_eteint_par_nuit) = true;"}, {"light.turn_off": "backlight"}]
