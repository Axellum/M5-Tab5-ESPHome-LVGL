# -*- coding: utf-8 -*-
"""Popup « Réglages » (06/10/2026) : le contrat numérique entre le YAML et le C++.

Les boutons de Tab5/ui_components/reglages_popup.yaml passent `reglage` (un ReglageId de
Tab5/ecran/tab5_reglages.h, inclus par tab5_custom.h) et `valeur` (l'index d'une option) au script tab5_reglages_choisir ;
tab5_reglages_ouvrir range ces boutons dans les tableaux de ReglagesUI, dimensionnés par
REGLAGES_NB_*. Rien ne compile ce contrat : une option de plus dans un select, une langue
de plus, un bouton oublié ou un numéro faux passent la compilation, et le bouton écrit
la mauvaise entité ou reste sans surbrillance. Ce test relit :

- chaque ReglageId est appelé par le popup et traité par tab5_reglages_choisir ;
- une pastille par option, valeurs 0..n-1 dans l'ordre des options du select, autant que
  REGLAGES_NB_* ; `n` et `cols` d'un choix sont ceux de sa carte (reglage_carte.yaml) ;
- « Le plein écran » (31/12/2026) : un interrupteur par réglage Oui / Non, qui envoie l'inverse
  de ce qu'il montre (reglages_inverse) ; les enfants que lit bascule_peindre sont ceux de
  reglage_bascule.yaml, la piste de peindre_choix celle de reglage_carte.yaml ;
- les flèches du thème et de la langue valent −1 et +1 ; toucher le nom de la langue (0) passe
  par une confirmation, et une langue par fichier de Tab5/lang/ ;
- tab5_reglages_ouvrir pose chaque bouton à son index, chaque interrupteur dans son champ ;
- les fenêtres inscrites au registre (tab5-navigation.yaml) tiennent dans ModalRegistry::MAX ;
- la page Caméra (26/12/2026) n'existe que dans un firmware qui a la caméra interne ;
- quatre pages (08/10/2026), et elle : un nom en bas et un conteneur par ReglagesPage, rangés à
  leur index, et le geste de changement de page qui ne sort pas du popup, n'est pas pris
  à un curseur et rend le lever du doigt muet."""
import pathlib
import re

import yaml
from tests.commun import ChargeurBalisesBrutes as _Chargeur, boites, contrat, fenetre, lire as _lire, source, widgets

REPO = pathlib.Path(__file__).resolve().parent.parent
TAB5 = REPO / "Tab5"
POPUP = TAB5 / "ui_components" / "reglages_popup.yaml"
SCRIPTS = TAB5 / "paquets" / "tab5-reglages.yaml"
# Page Caméra : avec la caméra interne seulement (substitution tab5_camera_interne).
PAGE_CAMERA = TAB5 / "ui_components" / "reglages_camera.yaml"
CAMERA = TAB5 / "paquets" / "tab5-camera-reglages.yaml"
# Les traductions anglaises de l'écran (clé = le texte français du code).
ANGLAIS = yaml.safe_load((TAB5 / "lang" / "en.yaml").read_text(encoding="utf-8"))

BOUTON = re.compile(r"file: reglages_choix_btn\.yaml, vars: \{ id: (\w+), n: (\d+), (?:cols: (\d+), )?"
                    r"reglage: (\d+), valeur: (-?\d+), label_text: \"([^\"]*)\" \}")
BASCULE = re.compile(r"file: reglage_bascule\.yaml, vars: \{ id: (\w+), col: \d, rang: \d, demi: [01], reglage: (\d+), ")
FLECHE = re.compile(r"file: fleche_btn\.yaml, .*appui: \{ script\.execute: \{ id: tab5_reglages_choisir, "
                    r"reglage: (\d+), valeur: (-?\d+) \} \}")
# Champ de ReglagesUI de chaque réglage à choix (le thème et la langue ont leurs flèches et leur
# nom), puis de chaque interrupteur.
CHAMPS = {"REGLAGE_ACCUEIL": "accueil", "REGLAGE_EXTINCTION": "extinction", "REGLAGE_MODE": "mode",
          "REGLAGE_LIMITE_CHARGE": "limite", "REGLAGE_ECONOMIE": "economie",
          "REGLAGE_MODE_CHARGE": "mode_charge",
          "REGLAGE_WIFI_ECO": "wifi_eco", "REGLAGE_ANIMATIONS": "animations",
          "REGLAGE_STYLE_METEO": "style_meteo", "REGLAGE_INTERFACE": "interface"}
OUI_NON = {"REGLAGE_OKAY_NABU": "okay_nabu", "REGLAGE_TAPE": "tape", "REGLAGE_NUIT": "nuit",
           "REGLAGE_BATTERIE_MONTEE": "montee", "REGLAGE_HORLOGE_FOND": "horloge_fond"}
REGLAGES_CAMERA = {"REGLAGE_CAMERA": ("camera", "tab5_camera_active"),
                   "REGLAGE_CAMERA_MOUVEMENT": ("camera_mouvement", "tab5_camera_mouvement_actif"),
                   "REGLAGE_CAMERA_REVEIL": ("camera_reveil", "tab5_camera_reveil_ecran")}
ONGLET = re.compile(r"file: pages_onglet\.yaml, vars: \{ id: (\w+), page: (\d+), choisir: reglages_afficher_page, "
                    r"label_text: \"([^\"]*)\" \}")
# Conteneur de chaque page (reglages_popup.yaml ; la page Système est console_sys.yaml).
PAGES = {"REGLAGES_PAGE_ECRAN": "reglages_page_ecran", "REGLAGES_PAGE_APPARENCE": "reglages_page_apparence",
         "REGLAGES_PAGE_BATTERIE": "reglages_page_batterie", "REGLAGES_PAGE_SYSTEME": "reglages_page_systeme",
         "REGLAGES_PAGE_CAMERA": "reglages_page_camera"}


def _entete():
    return contrat()


def _reglages():
    """{nom: numéro} de l'enum ReglageId."""
    texte = _entete()
    bloc = texte[texte.index("enum ReglageId"):]
    bloc = bloc[:bloc.index("};")]
    trouves = {nom: int(n) for nom, n in re.findall(r"(REGLAGE_\w+) = (\d+)", bloc)}
    assert len(trouves) >= 7, "le motif ne reconnaît plus l'enum ReglageId"
    return trouves


def _nb(nom):
    m = re.search(rf"constexpr int {nom} = (\d+);", _entete())
    assert m, f"{nom} introuvable dans tab5_custom.h et ses en-têtes"
    return int(m.group(1))


def _nom(numero):
    return next(nom for nom, n in _reglages().items() if n == int(numero))


def _boutons():
    """{nom du réglage: [(id, valeur, libellé)]}, dans l'ordre du popup."""
    rangees = {}
    for ident, _n, _cols, reglage, valeur, libelle in BOUTON.findall(_lire(POPUP)):
        rangees.setdefault(_nom(reglage), []).append((ident, int(valeur), libelle))
    assert sum(len(b) for b in rangees.values()) >= 20, "le motif ne reconnaît plus les boutons du popup"
    assert _lire(POPUP).count("file: reglages_choix_btn.yaml") == sum(len(b) for b in rangees.values())
    return rangees


def _bascules(fichier=POPUP):
    """{nom du réglage: id} des interrupteurs."""
    trouves = BASCULE.findall(_lire(fichier))
    assert len(trouves) == _lire(fichier).count("file: reglage_bascule.yaml"), "interrupteur non reconnu"
    return {_nom(reglage): ident for ident, reglage in trouves}


def _options(fichier, ident):
    selects = yaml.load(_lire(source(fichier)), Loader=_Chargeur)["select"]
    return next(s for s in selects if s.get("id") == ident)["options"]


def test_chaque_reglage_est_appele_et_traite():
    reglages = _reglages()
    appeles = set(_boutons()) | set(_bascules()) | set(_bascules(PAGE_CAMERA)) | {_nom(r) for r, _ in FLECHE.findall(_lire(POPUP))}
    assert appeles == set(reglages), f"réglages sans bouton : {sorted(set(reglages) - appeles)}"
    script = _lire(SCRIPTS)
    for nom in reglages:
        assert f"case {nom}:" in script, f"tab5_reglages_choisir ne traite pas {nom}"


def test_une_pastille_par_option_dans_l_ordre_du_select():
    boutons = _boutons()
    for nom, fichier, select, nb in (
            ("REGLAGE_EXTINCTION", "tab5-ha-controls.yaml", "tab5_extinction_auto", "REGLAGES_NB_EXTINCTION"),
            ("REGLAGE_ACCUEIL", "tab5-ha-controls.yaml", "tab5_accueil", "REGLAGES_NB_ACCUEILS"),
            ("REGLAGE_MODE", "tab5-themes.yaml", "tab5_theme_mode", "REGLAGES_NB_MODES"),
            ("REGLAGE_LIMITE_CHARGE", "tab5-sensors-diagnostics.yaml", "tab5_limite_charge",
             "REGLAGES_NB_LIMITES"),
            ("REGLAGE_ECONOMIE", "tab5-economie.yaml", "tab5_economie", "REGLAGES_NB_ECONOMIE"),
            ("REGLAGE_MODE_CHARGE", "tab5-sensors-diagnostics.yaml", "tab5_mode_charge",
             "REGLAGES_NB_MODES_CHARGE"),
            ("REGLAGE_WIFI_ECO", "tab5-sensors-diagnostics.yaml", "tab5_wifi_eco", "REGLAGES_NB_WIFI_ECO"),
            ("REGLAGE_STYLE_METEO", "tab5-meteo.yaml", "tab5_style_meteo", "REGLAGES_NB_STYLES_METEO"),
            ("REGLAGE_INTERFACE", "tab5-interface.yaml", "tab5_interface", "REGLAGES_NB_INTERFACES"),
            ("REGLAGE_ANIMATIONS", "tab5-economie.yaml", "tab5_animations", "REGLAGES_NB_ANIMATIONS")):
        options = _options(fichier, select)
        # Les pastilles sont écrites en français et traduites par tr() ; les options, lues par
        # HA, sont en anglais (ADR-0070, 24/10/2026) : l'écran en anglais et HA disent la même
        # chose, option par option (« Jamais » → « Never »).
        anglais = [ANGLAIS.get(libelle, libelle) for _, _, libelle in boutons[nom]]
        assert anglais == options, f"{nom} : libellés traduits ≠ options de {select}"
        assert [valeur for _, valeur, _ in boutons[nom]] == list(range(len(options))), nom
        assert _nb(nb) == len(options), f"{nb} ≠ {len(options)} options de {select}"


def test_les_choix_d_un_reglage_se_partagent_sa_piste():
    """reglages_choix_btn.yaml calcule la place d'un choix d'après `n` (combien) et `cols` (carte
    d'une ou deux colonnes) : faux, un choix en couvre un autre ou sort de la piste."""
    trouves = {}
    for _id, n, cols, reglage, valeur, _libelle in BOUTON.findall(_lire(POPUP)):
        trouves.setdefault(_nom(reglage), []).append((int(n), int(cols or 1), int(valeur)))
    for nom, choix in trouves.items():
        assert {n for n, _c, _v in choix} == {len(choix)}, nom
        assert len({c for _n, c, _v in choix}) == 1, nom
    # La carte de deux colonnes le dit aussi à ses choix, et elle seule.
    larges = [bloc for bloc in _lire(POPUP).split("file: reglage_carte.yaml")[1:]
              if re.search(r"^\s+cols: 2$", bloc.split("contenu:", 1)[0], re.M)]
    assert len(larges) == 1 and "reglages_extinction_0" in larges[0]
    assert [nom for nom, choix in trouves.items() if choix[0][1] == 2] == ["REGLAGE_EXTINCTION"]


def test_une_langue_par_fichier_derriere_une_confirmation():
    """‹ › montrent une langue sans rien changer ; toucher son nom demande la confirmation, la seule
    porte vers le redémarrage. Autant de langues que de fichiers, dans l'ordre du select."""
    langues = _options("tab5-ha-controls.yaml", "tab5_langue")
    assert len(langues) == len(sorted((TAB5 / "lang").glob("*.yaml"))), "select « Langue » ≠ fichiers de Tab5/lang/"
    cpp, script = _cpp(), _lire(SCRIPTS)
    assert "const int n = static_cast<int>(i18n_language_count());" in _corps(cpp, "void reglages_langue_voisine(")
    donnees = _lire(TAB5 / "socle" / "tab5_i18n_data.h")
    noms = re.search(r"kI18nLangNames\[[^\]]*\]\s*=\s*\{([^}]*)\}", donnees)
    assert noms and re.findall(r'"([^"]+)"', noms.group(1)) == langues, "noms natifs ≠ options du select"
    (nom,) = [p for _t, p in widgets(fenetre("reglages_popup.yaml")) if p.get("id") == "reglages_langue_nom"]
    assert nom["on_short_click"] == [{"script.execute": {"id": "tab5_reglages_choisir",
                                                         "reglage": _reglages()["REGLAGE_LANGUE"], "valeur": 0}}]
    assert re.search(r"case REGLAGE_LANGUE:\s+if \(valeur == 0\) reglages_langue_demander\(\); "
                     r"else reglages_langue_voisine\(valeur\);\s+break;", script)
    assert "ui_hidden(u.confirmation, false);" in _corps(cpp, "void reglages_langue_demander()")
    # Le select n'est écrit que par « Confirmer ».
    assert script.count("id(tab5_langue).make_call()") == 1
    assert "id(tab5_langue).make_call()" in script.split("- id: tab5_reglages_langue_confirmer", 1)[1]


def test_les_fleches_du_theme_et_de_la_langue():
    fleches = {}
    for reglage, valeur in FLECHE.findall(_lire(POPUP)):
        fleches.setdefault(_nom(reglage), []).append(int(valeur))
    assert fleches == {"REGLAGE_THEME": [-1, 1], "REGLAGE_LANGUE": [-1, 1]}


def test_un_interrupteur_envoie_l_inverse_de_ce_qu_il_montre():
    bascules = _bascules()
    assert set(bascules) == set(OUI_NON)
    modele = _lire(TAB5 / "ui_components" / "reglage_bascule.yaml")
    assert "valeur: !lambda 'return reglages_inverse(${reglage});'" in modele
    inverse = _corps(_cpp(), "int reglages_inverse(")
    peindre, script = _corps(_cpp(), "void reglages_peindre("), _lire(SCRIPTS)
    for nom, champ in OUI_NON.items():
        assert f"case {nom}: oui = s_etat.{champ}; break;" in inverse, nom
        assert f"bascule_peindre(u.{champ}, e.{champ});" in peindre, nom
        assert script.count(f"u.{champ} = id({bascules[nom]});") == 1, nom
        # 1 allume, 0 éteint le même interrupteur de HA.
        assert re.search(rf"case {nom}:\s+if \(valeur != 0\) id\((\w+)\)\.turn_on\(\); else id\(\1\)\.turn_off\(\);", script), nom
    assert inverse.count("case REGLAGE_") == len(OUI_NON) + len(REGLAGES_CAMERA) and "return oui ? 0 : 1;" in inverse


def test_les_enfants_d_un_interrupteur_dans_l_ordre_lu_par_bascule_peindre():
    """bascule_peindre lit l'enfant 2 (la piste) et son enfant 0 (le bouton rond), par leur rang : une
    ligne déplacée dans reglage_bascule.yaml peindrait le nom, ou rien."""
    corps = _corps(_cpp(), "void bascule_peindre(")
    rang_piste = int(re.search(r"piste = lv_obj_get_child\(ligne, (\d)\);", corps).group(1))
    rang_rond = int(re.search(r"rond = lv_obj_get_child\(piste, (\d)\);", corps).group(1))
    droite, gauche = map(int, re.search(r"ui_x\(rond, oui \? (\d+) : (\d+)\);", corps).groups())
    (ligne,) = [p for _t, p in widgets(fenetre("reglages_popup.yaml")) if p.get("id") == "reglages_tape"]
    enfants = ligne["widgets"]
    assert [next(iter(w)) for w in enfants] == ["label", "label", "obj"]
    piste = enfants[rang_piste]["obj"]
    rond = piste["widgets"][rang_rond]["obj"]
    assert len(piste["widgets"]) == 1 and int(rond["radius"]) * 2 == int(rond["width"]) == int(rond["height"])
    # Le bouton rond à la même distance de chaque bout de la piste, et en haut comme en bas.
    assert gauche == int(rond["x"]) == int(rond["y"]) == (int(piste["height"]) - int(rond["height"])) // 2
    assert droite + int(rond["width"]) + gauche == int(piste["width"])


def test_la_piste_des_choix_est_le_parent_du_premier():
    """peindre_choix arrondit le parent du premier choix : la piste de reglage_carte.yaml, et leur nom
    est bien le premier enfant de chaque choix (choix_peindre)."""
    assert "piste_arrondir(lv_obj_get_parent(boutons[0]), boutons[0]);" in _corps(_cpp(), "void peindre_choix(")
    vus = 0
    for b in boites("reglages_popup.yaml"):
        if b.type != "button" or not re.fullmatch(r"reglages_(?!onglet)\w+_\d", str(b.props.get("id"))):
            continue
        vus += 1
        assert b.parent.props["styles"] == "style_bg_piste", b.props["id"]
        assert [next(iter(w)) for w in b.props["widgets"]] == ["label"], b.props["id"]
    assert vus == sum(len(b) for b in _boutons().values())


def test_ouvrir_pose_chaque_bouton_a_son_index():
    script = _lire(SCRIPTS)
    peindre = _corps(_cpp(), "void reglages_peindre(")
    for nom, boutons in _boutons().items():
        champ = CHAMPS[nom]
        for ident, valeur, _libelle in boutons:
            ligne = f"u.{champ}[{valeur}] = id({ident});"
            assert script.count(ligne) == 1, f"tab5_reglages_ouvrir : « {ligne} » attendu une fois"
        assert len(re.findall(rf"u\.{champ}\[\d+\] = ", script)) == len(boutons), champ
        assert re.search(rf"peindre_choix\(u\.{champ}, REGLAGES_NB_\w+, e\.{champ}\);", peindre), champ


def test_registre_des_fenetres_assez_grand():
    inscrites = _lire(TAB5 / "paquets" / "tab5-navigation.yaml").count("ModalRegistry::add(")
    m = re.search(r"constexpr int MAX = (\d+);", _lire(TAB5 / "ecran" / "tab5_registry.h"))
    assert m and inscrites > 10, "les motifs ne reconnaissent plus le registre"
    assert inscrites <= int(m.group(1)), f"{inscrites} fenêtres pour ModalRegistry::MAX = {m.group(1)}"



def _pages():
    """{nom: numéro} de l'enum ReglagesPage (sans REGLAGES_NB_PAGES)."""
    texte = _entete()
    bloc = texte[texte.index("enum ReglagesPage"):]
    bloc = bloc[:bloc.index("};")]
    return {nom: int(n) for nom, n in re.findall(r"(REGLAGES_PAGE_\w+) = (\d+)", bloc)}


def _cpp():
    return _lire(TAB5 / "ecran" / "tab5_reglages.cpp").replace("\r\n", "\n")


def _corps(texte, signature):
    """Corps d'une fonction C++ jusqu'à l'accolade fermante en début de ligne."""
    debut = texte.index(signature)
    return texte[debut:texte.index("\n}\n", debut)]


def test_un_nom_et_un_conteneur_par_page():
    pages = _pages()
    nb = re.search(r"REGLAGES_NB_PAGES = (\d+),", _entete())
    assert nb and len(pages) == int(nb.group(1)) == 5, pages
    popup = _lire(POPUP) + _lire(PAGE_CAMERA)
    onglets = ONGLET.findall(popup)
    assert [int(p) for _, p, _ in onglets] == sorted(pages.values()), "un nom par page, dans l'ordre"
    script = _lire(SCRIPTS) + _lire(CAMERA)
    systeme = _lire(TAB5 / "ui_components" / "console_sys.yaml")
    for (ident, page, _), (nom, n) in zip(onglets, sorted(pages.items(), key=lambda kv: kv[1])):
        assert int(page) == n
        assert script.count(f"u.onglet[{nom}] = id({ident});") == 1, ident
        conteneur = PAGES[nom]
        assert f"id: {conteneur}" in popup + systeme, conteneur
        assert script.count(f"u.page[{nom}] = id({conteneur});") == 1, conteneur
    # La page Système (l'ancienne console) est dans le popup, plus à part.
    assert "!include console_sys.yaml" in popup
    assert "console_sys.yaml" not in _lire(TAB5 / "paquets" / "tab5-lvgl.yaml")
    # Engrenage : un tap « auto » ouvre la page Écran (code reglages de kGestesAuto ; les
    # deux gestes passent par tab5_ecran_ouvrir et le registre, tests/test_gestes.py,
    # tests/test_appuis.py).
    zones = _lire(TAB5 / "ecran" / "tab5_zones.cpp").replace("\r\n", "\n")
    auto = zones.split("kGestesAuto[GESTE_NB] = {", 1)[1].split("};", 1)[0]
    assert re.search(r'"reglages",\s+nullptr,\s+// engrenage', auto)


def test_geste_de_page_reste_dans_le_popup():
    cpp = _lire(TAB5 / "ecran" / "tab5_reglages.cpp").replace("\r\n", "\n")
    preparer = _corps(cpp, "void reglages_preparer()")
    # Le geste passe par la brique commune des popups à pages (ADR-0046, tab5_pages.cpp :
    # arrêté au popup, ignoré sur un curseur, lever du doigt sans effet ; détail dans
    # tests/test_pages_popup.py) : quatre pages (cinq avec la caméra), celle affichée, reglages_afficher_page.
    assert "s_pages.popup = u.popup;\n    pages_brancher(&s_pages);" in preparer
    assert "PagesPopup s_pages{nullptr, nombre_pages, page_courante, reglages_afficher_page};" in cpp
    assert ("int nombre_pages() { return g_reglages_ui.page[REGLAGES_PAGE_CAMERA] != nullptr ? REGLAGES_NB_PAGES"
            " : REGLAGES_PAGE_CAMERA; }") in cpp
    # Partout ailleurs, le nombre de pages est celui-là : sans la caméra, aucun nom ni appui pour elle.
    assert cpp.count("nullptr, nombre_pages(), ") == 2 and "page >= nombre_pages()" in cpp
    assert "int page_courante() { return s_page; }" in cpp
    # Plus de geste écrit ici : un seul, celui de la brique.
    assert "LV_EVENT_GESTURE" not in cpp and "lv_indev_wait_release" not in cpp


def test_gardes_de_la_console_par_la_page_systeme():
    """La console et la page Batterie ne coûtent rien tant qu'elles ne sont pas affichées
    (garde #T222)."""
    diag = _lire(TAB5 / "paquets" / "tab5-sensors-diagnostics.yaml")
    assert diag.count("if (!reglages_page_visible(REGLAGES_PAGE_SYSTEME)) return;") == 3
    assert "if (reglages_page_visible(REGLAGES_PAGE_SYSTEME)) {" in diag
    assert "reglages_batterie_peindre();" in diag
    assert "if (reglages_page_visible(REGLAGES_PAGE_SYSTEME))" in _lire(TAB5 / "paquets" / "tab5-themes.yaml")
    cpp = _lire(TAB5 / "ecran" / "tab5_reglages.cpp").replace("\r\n", "\n")
    assert "reglages_page_visible(REGLAGES_PAGE_BATTERIE)" in _corps(cpp, "void reglages_batterie_peindre()")


def test_bouchon_du_rendu_comme_le_vrai_select():
    for ident in ("tab5_limite_charge", "tab5_mode_charge", "tab5_wifi_eco"):
        vrai = _options("tab5-sensors-diagnostics.yaml", ident)
        assert _options("rendu/bouchons.yaml", ident) == vrai, ident


def test_page_camera_seulement_avec_la_camera():
    """Sans la caméra interne (7B) : quatre pages, aucun réglage de caméra."""
    popup = _lire(POPUP)
    assert popup.count("!include reglages_camera${ '' if (tab5_camera_interne | default(") == 1
    idents = {str(p.get("id")) for _t, p in widgets(fenetre("reglages_popup.yaml", "waveshare-7b"))}
    assert "reglages_page_systeme" in idents and not [i for i in idents if "camera" in i]
    assert "reglages_page_camera" in {str(p.get("id")) for _t, p in widgets(fenetre("reglages_popup.yaml"))}
    # Les widgets de la caméra ne sont nommés que par son paquet.
    assert "reglages_camera" not in _lire(SCRIPTS)
    absente = yaml.load(_lire(PAGE_CAMERA.with_name("reglages_camera-absente.yaml")), Loader=_Chargeur)
    assert absente["obj"]["hidden"] is True and "widgets" not in absente["obj"]


def test_page_camera_dans_la_grille():
    """Son calque a l'origine de la fenêtre, sinon son nom en bas et ses cartes seraient décalés ; il
    ne prend pas les appuis des pages dessous. Ses interrupteurs ont chacun leur demi-case."""
    calque = yaml.load(_lire(PAGE_CAMERA), Loader=_Chargeur)["obj"]
    assert (calque["x"], calque["y"], calque["width"], calque["height"], calque["pad_all"]) == (0, 0, "100%", "100%", 0)
    assert calque["clickable"] is False and calque["styles"] == "style_invisible"
    page = calque["widgets"][1]["obj"]
    assert page["id"] == PAGES["REGLAGES_PAGE_CAMERA"] and page["hidden"] is True
    assert (page["y"], page["height"]) == ("${modal_body_y}", "${page_h}")
    places = re.findall(r"col: (\d), rang: (\d), demi: ([01]), reglage: \d+,", _lire(PAGE_CAMERA))
    assert len(places) == len(set(places)) == len(REGLAGES_CAMERA)


def test_reglages_de_la_camera_dans_les_deux_sens():
    """Un interrupteur par réglage, le même pour l'écran et pour HA : l'appui envoie l'inverse de ce
    qui est montré, et un changement (d'où qu'il vienne) repeint le popup."""
    bascules = _bascules(PAGE_CAMERA)
    assert set(bascules) == set(REGLAGES_CAMERA)
    texte = _lire(CAMERA)
    interrupteurs = {s["id"]: s for s in yaml.load(texte, Loader=_Chargeur)["switch"]}
    assert set(interrupteurs) == {ident for _champ, ident in REGLAGES_CAMERA.values()}
    inverse, peindre = _corps(_cpp(), "int reglages_inverse("), _corps(_cpp(), "void reglages_peindre(")
    for nom, (champ, ident) in REGLAGES_CAMERA.items():
        assert {"script.execute": "tab5_reglages_sync_ui"} in interrupteurs[ident]["on_state"], ident
        assert texte.count(f"u.{champ} = id({bascules[nom]});") == 1, nom
        assert f"reglage == {nom}) poser(id({ident}))" in texte, nom
        assert f"e.{champ} = id({ident}).state;" in texte, nom
        assert f"case {nom}: oui = s_etat.{champ}; break;" in inverse, nom
        assert f"bascule_peindre(u.{champ}, e.{champ});" in peindre, nom
    assert interrupteurs["tab5_camera_active"]["restore_mode"] == "RESTORE_DEFAULT_OFF"
    assert interrupteurs["tab5_camera_mouvement_actif"]["restore_mode"] == "RESTORE_DEFAULT_OFF"
    script = _lire(SCRIPTS)
    for crochet in ("camera_poser", "camera_lire", "camera_choisir"):
        assert f"{crochet} != nullptr" in script and f"g_reglages_ui.{crochet} = " in texte, crochet
