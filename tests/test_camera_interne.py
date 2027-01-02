# -*- coding: utf-8 -*-
"""Caméra interne du Tab5 (SC2356 / SC202CS via mipi_csi) : réglages HA, détection de
mouvement locale et zéro impact là où elle n'est pas (7B, `tab5_camera_interne: non`)."""
import re

import jinja2
import yaml

from tests.commun import ChargeurBalisesBrutes, lire


CHOIX = re.compile(r"\$\{ ('' if \(tab5_camera_interne .+? else '-absente') \}\.yaml")


def test_camera_interne_sur_le_tab5_seulement():
    """Tab5 : dans le firmware publié, sans option (décision du 02/01/2027). 7B : jamais.
    La fenêtre Réglages suit la même règle que le paquet, sinon sa page manque ou ne fait rien."""
    for chemin in (("tab5-ha-hmi.yaml",), ("Tab5", "ui_components", "reglages_popup.yaml")):
        (choix,) = CHOIX.findall(lire(*chemin))
        suffixe = jinja2.Environment().compile_expression(choix)
        assert suffixe() == "" and suffixe(tab5_carte="tab5") == "", chemin
        assert suffixe(tab5_carte="waveshare-7b") == "-absente", chemin
        assert suffixe(tab5_camera_interne="non") == "-absente", chemin
        assert suffixe(tab5_camera_interne="Oui") == "", chemin
    # Aucune publication ne l'enlève ; le rendu, sans capteur, la refuse lui-même.
    assert "tab5_camera_interne" not in lire(".github", "workflows", "publication.yml")
    assert "\n  tab5_camera_interne: non\n" in lire("tab5-rendu-host.yaml")
    absente = lire("Tab5", "paquets", "tab5-camera-interne-absente.yaml")
    assert "{}" in absente.splitlines()


def test_camera_interne_entites_et_gardes():
    cfg = lire("Tab5", "paquets", "tab5-camera-interne.yaml")
    assert "tab5_camera_reglages: !include tab5-camera-reglages.yaml" in cfg
    cfg += lire("Tab5", "paquets", "tab5-camera-reglages.yaml")
    for ident in (
        "tab5_camera_sc2356",
        "tab5_camera_active",
        "tab5_camera_apercu_local",
        "tab5_camera_mouvement_actif",
        "tab5_camera_reveil_ecran",
        "tab5_camera_sensibilite",
        "tab5_camera_mouvement",
        "tab5_camera_score_mouvement",
    ):
        assert f"id: {ident}" in cfg, ident
    assert "pixel_format: YUV422" in cfg
    assert "default('5 fps')" in cfg
    assert "idle_framerate: 0 fps" in cfg
    assert "economie_sur_batterie()" in cfg
    assert "id(tab5_nuit_ecran).state" in cfg
    assert "cameras_locale_apercu_actif(" in cfg
    assert "cameras_mouvement_tic(" in cfg
    assert "ui_mark_activity()" in cfg


def _fonction(texte, signature):
    debut = texte.index(signature)
    return texte[debut:texte.index("\n}\n", debut)]


def test_camera_coupee_rien_ne_sort():
    """« Tab5 Caméra » coupée : ni aperçu, ni mouvement, ni image servie à HA."""
    cfg = lire("Tab5", "paquets", "tab5-camera-interne.yaml")
    arbre = yaml.load(cfg, Loader=ChargeurBalisesBrutes)
    # L'aperçu : à chacun de ses trois réglages, l'interrupteur général compte.
    appels = re.findall(r"cameras_locale_apercu_actif\((.+)\);", cfg)
    assert len(appels) == 3
    for appel in appels:
        assert "active" in appel and "&&" in appel, appel
    # Le mouvement.
    assert "id(tab5_camera_active).state && id(tab5_camera_mouvement_actif).state" in cfg
    # HA : hors boucle, le composant ne sert plus aucune demande ; arrêté avant son setup() au
    # démarrage (on_boot 200 : après les interrupteurs, 798, avant la caméra, -100).
    boot = {b["priority"]: str(b["then"]) for b in arbre["esphome"]["on_boot"]}
    assert -100 < 200 < 798 and "camera_interne::demarrer(" in boot[200]
    module = lire("Tab5", "ecran", "tab5_camera_interne.h")
    assert "if (!active) cam->disable_loop();" in _fonction(module, "inline void demarrer(")
    assert "VIDIOC_STREAMOFF" in module
    assert "s_cam->disable_loop();" in _fonction(module, "inline void arret_fini(")
    # Capteur en reset tant que rien ne l'en sort : la même broche que reset_pin.
    sortie = arbre["output"][0]["pin"]
    reset = arbre["mipi_csi"]["reset_pin"]
    assert sortie == reset and sortie["allow_other_uses"] is True
    # Autant de tampons rendus au pilote que la caméra en a.
    tampons = re.search(r"kTampons = (\d+);", module)
    assert int(tampons.group(1)) == arbre["mipi_csi"]["frame_buffer_count"]


def test_rallumage_borne_la_balance_des_blancs():
    """Coupée sous une lumière chaude, la caméra ne se rallumait plus (Tab5, 02/01/2027)."""
    module = lire("Tab5", "ecran", "tab5_camera_interne.h")
    relance = _fonction(module, "inline bool flux(bool marche)")
    assert relance.index("borner_couleurs();") < relance.index("VIDIOC_STREAMON")
    borne = _fonction(module, "inline void borner_couleurs()")
    # Rouge = colonne 0, bleu = colonne 2 de la matrice ; le calcul : test_tab5_socle.cpp.
    assert "gain_borne(matrice.matrix, 0, blancs.red_gain, kLimite)" in borne
    assert "gain_borne(matrice.matrix, 2, blancs.blue_gain, kLimite)" in borne
    assert borne.index("gain_borne(") < borne.index("VIDIOC_S_EXT_CTRLS")


def test_detection_arretee_n_est_pas_une_absence():
    """« off » voudrait dire « personne » : une automatisation de HA éteindrait l'écran."""
    cfg = lire("Tab5", "paquets", "tab5-camera-interne.yaml")
    assert "if (id(tab5_camera_mouvement).has_state()) id(tab5_camera_mouvement).invalidate_state();" in cfg
    assert "if (!e.evalue) {" in cfg
    tic = _fonction(lire("Tab5", "ecran", "tab5_cameras.cpp"), "EtatCameraMouvement cameras_mouvement_tic(")
    inactif = tic[tic.index("if (!active || sur_batterie) {"):tic.index("return out;")]
    # L'image d'avant la coupure est jetée, et les premières d'après ne comptent pas.
    assert "camera_charge_prendre_grille(grille);" in inactif and "s_mvt_detecteur.reinitialiser();" in inactif
    # Arrêt, première image et noir : DetecteurMouvement::sait(), éprouvé par test_tab5_socle.cpp.
    assert "out.evalue = s_mvt_detecteur.sait();" in tic
    assert "s_mvt_detecteur.sans_image(now, cfg.sans_image_ms);" in tic
    assert "s_mvt_detecteur.ignorer_pendant(now, kMasqueEcranMs);" in tic[tic.index("if (!s_mvt_en_marche) {"):]


def test_en_tete_de_la_camera_seulement_avec_elle():
    for fichier in ("tab5-ha-hmi.yaml", "tab5-rendu-host.yaml"):
        assert "tab5_camera_interne.h" not in lire(fichier), fichier
    assert "- Tab5/ecran/tab5_camera_interne.h" in lire("Tab5", "paquets", "tab5-camera-interne.yaml")


def test_module_camera_mouvement_inclus_partout():
    for fichier in ("tab5-ha-hmi.yaml", "tab5-rendu-host.yaml"):
        assert "Tab5/socle/tab5_camera_mouvement.h" in lire(fichier), fichier


def test_reduction_coeur0_cameras_externes():
    charge = lire("Tab5", "ecran", "tab5_cameras_charge.cpp")
    cameras = lire("Tab5", "ecran", "tab5_cameras.cpp")
    # Les trois chemins (JPEG en mémoire, flux MJPEG, image fixe) réduisent après décodage.
    assert charge.count("reduire_si_besoin(max_l, max_h, mode)") == 3
    # Moyenne de zone (plus de plus proche voisin) ; vignettes couvrantes, grand contenu.
    assert "reduire_rgb565_moyenne_en_place(" in charge
    assert "reduire_rgb565_en_place(" not in charge
    assert "camera_local::taille_couvrante(" in charge
    assert "camera_charge_lancer_flux(url, max_l, max_h, mode)" in cameras
    assert "camera_charge_lancer(url, max_l, max_h, mode)" in cameras
    assert "mini ? CameraReduction::COUVRIR : CameraReduction::CONTENIR" in cameras
    assert "const int max_h = mini ? kVignetteH : kImageH;" in cameras
    assert "kVignetteL, kVignetteH, CameraReduction::COUVRIR" in cameras
    # La grille de mouvement est extraite sur l'image pleine, avant la réduction.
    memoire = charge[charge.index("if (s_memoire_demande) {"):charge.index("if (s_flux_demande) {")]
    assert memoire.index("extraire_grille_luma_rgb565(") < memoire.index("reduire_si_besoin(")
    # Elle passe d'un cœur à l'autre par BoiteGrille (éprouvée par test_tab5_socle.cpp), calculée
    # dans un tampon à la tâche et copiée des deux côtés sous le même verrou.
    assert memoire.index("s_prete.pas, grille);") < memoire.index("s_boite_grille.deposer(grille);")
    assert "return s_boite_grille.prendre(out);" in charge
    assert "portENTER_CRITICAL(&mux)" in charge and "portEXIT_CRITICAL(&mux)" in charge
    # Journal : taille reçue avant réduction, réduction mesurée à part du décodage.
    assert "image %dx%d -> %dx%d" in charge
    assert "réduction %u µs" in charge
