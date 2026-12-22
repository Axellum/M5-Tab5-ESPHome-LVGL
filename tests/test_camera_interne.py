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
    assert charge.count("reduire_si_besoin(max_l, max_h);") == 3
    assert "camera_charge_lancer_flux(url, max_l, max_h)" in cameras
    assert "camera_charge_lancer(url, max_l, max_h)" in cameras
