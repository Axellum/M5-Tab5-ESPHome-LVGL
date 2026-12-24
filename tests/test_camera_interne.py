# -*- coding: utf-8 -*-
"""Caméra interne optionnelle (SC2356 / SC202CS via mipi_csi) : réglages HA,
détection de mouvement locale et zéro impact lorsque `tab5_camera_interne: non`."""
from tests.commun import lire


def test_camera_interne_absente_par_defaut():
    racine = lire("tab5-ha-hmi.yaml")
    assert "tab5_camera_interne | default('non')" in racine
    absente = lire("Tab5", "paquets", "tab5-camera-interne-absente.yaml")
    assert "{}" in absente.splitlines()


def test_camera_interne_entites_et_gardes():
    cfg = lire("Tab5", "paquets", "tab5-camera-interne.yaml")
    for ident in (
        "tab5_camera_sc2356",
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


def test_module_camera_mouvement_inclus_partout():
    for fichier in ("tab5-ha-hmi.yaml", "tab5-rendu-host.yaml"):
        assert "Tab5/socle/tab5_camera_mouvement.h" in lire(fichier), fichier


def test_reduction_coeur0_cameras_externes():
    charge = lire("Tab5", "ecran", "tab5_cameras_charge.cpp")
    cameras = lire("Tab5", "ecran", "tab5_cameras.cpp")
    # Les trois chemins (JPEG en mémoire, flux MJPEG, image fixe) réduisent après décodage.
    assert charge.count("reduire_si_besoin(max_l, max_h, mode)") == 3
    # PPA matériel (SRM), la moyenne de zone en repli (plus de plus proche voisin) ;
    # vignettes couvrantes, grand contenu : le choix est celui du socle, testé sur PC.
    assert "ppa_register_client(" in charge
    assert "ppa_do_scale_rotate_mirror(" in charge
    assert "PPA_TRANS_MODE_BLOCKING" in charge
    assert "reduire_rgb565_moyenne_en_place(" in charge
    assert "reduire_rgb565_en_place(" not in charge
    assert charge.count("camera_local::choisir_reduction(s_prete.largeur") == 2   # le choix, puis le repli
    reduire = charge[charge.index("Reduite reduire_si_besoin("):]
    reduire = reduire[:reduire.index("\n}\n")]
    assert reduire.index("reduire_ppa(") < reduire.index("reduire_moyenne(")
    # Le tampon de sortie du PPA est rendu avec les autres à la fermeture du popup.
    liberer = charge[charge.index("bool camera_charge_liberer()"):]
    assert "tampon_rendre(s_ppa_sortie)" in liberer[:liberer.index("\n}\n")]
    assert "camera_charge_lancer_flux(url, max_l, max_h, mode)" in cameras
    assert "camera_charge_lancer(url, max_l, max_h, mode)" in cameras
    assert "mini ? CameraReduction::COUVRIR : CameraReduction::CONTENIR" in cameras
    assert "const int max_h = mini ? kVignetteH : kImageH;" in cameras
    assert "kVignetteL, kVignetteH, CameraReduction::COUVRIR" in cameras
    # La grille de mouvement est extraite sur l'image pleine, avant la réduction.
    memoire = charge[charge.index("if (s_memoire_demande) {"):charge.index("if (s_flux_demande) {")]
    assert memoire.index("extraire_grille_luma_rgb565(") < memoire.index("reduire_si_besoin(")
    # Journal : taille reçue avant réduction, réduction mesurée à part du décodage.
    assert "image %dx%d -> %dx%d" in charge
    assert "réduction %u µs" in charge
    assert "réduction des images : PPA matériel" in charge
