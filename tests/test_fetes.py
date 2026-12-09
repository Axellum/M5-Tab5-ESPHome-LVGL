"""Gardes des 11 thèmes festifs (5 Noël, 5 Nouvel An, 1 Anniversaire), des décors animés
et de la rotation automatique Home Assistant (15 déc. → 2 janv. + anniversaires)."""
from __future__ import annotations

import sys
from pathlib import Path

import yaml

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))

import gen_themes  # noqa: E402


FESTIFS = (
    "saint_nicolas", "sucre_d_orge", "chalet_epices", "givre_polaire", "conte_victorien",
    "minuit_champagne", "art_deco_gala", "feu_d_artifice", "gala_miroir", "cuvee_rosee",
    "anniversaire",
)
FONDS_JOUR_SATURES = {"saint_nicolas", "chalet_epices", "conte_victorien", "art_deco_gala"}


def _luminance(c: int) -> float:
    def canal(v: int) -> float:
        v /= 255.0
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    return 0.2126 * canal((c >> 16) & 0xFF) + 0.7152 * canal((c >> 8) & 0xFF) + 0.0722 * canal(c & 0xFF)


def _contraste(a: int, b: int) -> float:
    hi, lo = sorted((_luminance(a), _luminance(b)), reverse=True)
    return (hi + 0.05) / (lo + 0.05)


def test_onze_themes_festifs_en_fin_de_catalogue():
    themes = gen_themes.charger()
    assert len(themes) == 32
    assert tuple(t.fichier for t in themes[21:]) == FESTIFS
    assert [t.ordre for t in themes[21:]] == list(range(22, 33))


def test_lisibilite_sur_fond_bg_et_capsules():
    """Hors les 4 fonds de jour volontairement saturés (qui reçoivent des capsules verre
    automatiques dans tab5_fetes.cpp), le texte courant et secondaire reste lisible
    directement sur BG dans les deux modes."""
    themes = {t.fichier: t for t in gen_themes.charger()}
    for stem in FESTIFS:
        t = themes[stem]
        for mode in ("sombre", "clair"):
            p = t.modes[mode]
            c_soft = _contraste(p["TEXT_SOFT"], p["BG"])
            c_dim = _contraste(p["TEXT_DIM"], p["BG"])
            if mode == "clair" and stem in FONDS_JOUR_SATURES:
                assert c_soft < 5.0, f"{stem} (clair) devait déclencher les capsules (< 5:1)"
            else:
                assert c_soft >= 7.0, f"{stem} ({mode}) : TEXT_SOFT sur BG = {c_soft:.2f} < 7.0"
                assert c_dim >= 4.5, f"{stem} ({mode}) : TEXT_DIM sur BG = {c_dim:.2f} < 4.5"


def test_rotation_auto_fetes_ha():
    paquet = yaml.safe_load((REPO / "HomeAssistant_Config" / "packages" / "tab5_themes_fetes.yaml").read_text(encoding="utf-8"))
    assert "tab5_theme_fetes_auto" in paquet["input_boolean"]
    assert "tab5_theme_hors_fetes" in paquet["input_text"]
    assert "tab5_dates_anniversaire" in paquet["input_text"]
    assert "initial" not in paquet["input_text"]["tab5_dates_anniversaire"]
    auto = paquet["automation"][0]
    assert auto["id"] == "tab5_themes_fetes_auto"
    vars0 = auto["actions"][0]["variables"]
    noel = vars0["themes_noel"]
    an = vars0["themes_an"]
    assert len(noel) == 5 and len(an) == 5
    # 25 décembre → Saint Nicholas ; 31 décembre → Fireworks ; 1er janvier → Midnight champagne
    assert noel[(25 - 15) % 5] == "Saint Nicholas"
    assert an[(31 - 26) % 5] == "Fireworks"
    assert an[(5 + 1) % 5] == "Midnight champagne"
    # Toutes les options citées existent dans le catalogue des thèmes
    connus = {t.nom_ha for t in gen_themes.charger()}
    assert set(vars0["tous_fetes"]) <= connus


def test_logique_neige_cyclique_et_decors_noel():
    """Vérifie le cycle d'intensité neigeuse, l'accumulation/fonte des congères, les
    5 styles de coins de Noël et l'absence de couleur littérale dans tab5_fetes.cpp."""
    logique = (REPO / "Tab5" / "socle" / "tab5_fetes_logique.h").read_text(encoding="utf-8")
    cpp = (REPO / "Tab5" / "ecran" / "tab5_fetes.cpp").read_text(encoding="utf-8")

    # 1. Les 5 thèmes de Noël ont chacun leur style de coin distinct
    for style in ("GLACE", "HOUX_GIVRE", "SUCRE_GLACE", "VITRE_CHALET", "FILIGRANE_OR"):
        assert f"StyleCoinNoel::{style}" in logique
        assert f"StyleCoinNoel::{style}" in cpp

    # 2. Aucune couleur codée en dur (règle 8), pas de lv_canvas (non compilé)
    assert "lv_color_hex(0x" not in cpp
    assert "lv_color_make(" not in cpp
    assert "lv_canvas_" not in cpp

    # 3. Miroir Python exact de FetesCycleNeige : les tas grossissent en phase intense
    #    et diminuent en phase calme, de façon cyclique et bornée.
    import re
    cos_m = re.search(r"kFetesCos64\[64\]\s*=\s*\{([^}]+)\}", logique)
    assert cos_m is not None
    cos64 = [int(x) for x in re.findall(r"\d+", cos_m.group(1))]
    assert len(cos64) == 64

    periode = 1200
    seuil = 142
    tas_min = 42 << 8
    tas_max = 250 << 8
    accum = 112 << 8
    niveaux = []
    intensites = []
    paliers_tas = set()
    paliers_givre = set()
    for t in range(1, periode * 2 + 1):
        ph1 = ((t % periode) * 64) // periode
        ph3 = ((t % (periode // 3)) * 64) // (periode // 3)
        base = cos64[(ph1 + 54) & 63]
        mod = cos64[(ph3 + 34) & 63]
        brute = (base * 210 + mod * 45) // 255
        intensite = min(255, 28 + (brute * 227) // 255)
        if intensite > seuil:
            accum = min(tas_max, accum + (intensite - seuil) * 2)
        elif intensite < seuil:
            delta = (seuil - intensite) * 2
            accum = accum - delta if accum > tas_min + delta else tas_min
        niv = accum >> 8
        niveaux.append(niv)
        intensites.append(intensite)
        paliers_tas.add((niv * 14 + 127) // 255)
        paliers_givre.add((niv * 5 + 127) // 255)

    assert min(intensites) < 50 and max(intensites) > 235
    assert min(niveaux) <= 50 and max(niveaux) >= 240
    # Vérifie que le tas grossit puis diminue puis regrossit sur 2 cycles
    pic1 = niveaux.index(max(niveaux[:periode]))
    creux1 = pic1 + niveaux[pic1:periode].index(min(niveaux[pic1:periode]))
    assert niveaux[pic1] > niveaux[0] + 80
    assert niveaux[creux1] < niveaux[pic1] - 120
    assert max(niveaux[periode:]) >= 240
    # Paliers fins et bornés (invalidations LVGL espacées)
    assert len(paliers_tas) >= 10
    assert len(paliers_givre) >= 4

    # 4. Feux d'artifice pyrotechniques aléatoires sur Anniversaire et les 5 thèmes Nouvel An
    assert "fetes_nb_gerbes" in logique and "kFetesDir16" in logique and "fetes_tirer_slot" in logique
    assert "fetes_niveau_final" in logique and "fetes_slots_actifs" in logique
    assert "draw_artifice_cb" in cpp and "lv_obj_invalidate_area" in cpp and "couleur_pyro" in cpp
    for t_art in (
        "CHRYSANTHEME", "SAULE_PLEUREUR", "ANNEAU_DOUBLE", "CRACKLING",
        "DOUBLE_ECLAT", "TOURBILLON", "FONTAINE_SOL",
    ):
        assert f"TypeArtifice::{t_art}" in logique
        assert f"TypeArtifice::{t_art}" in cpp
    for theme_art in ("ARTIFICE", "ANNIVERSAIRE", "CHAMPAGNE", "ART_DECO", "MIROIR", "CUVEE_ROSEE"):
        assert f"DecorFete::{theme_art}" in logique

    # 5. Boule à neige interactive Saint-Nicolas pilotée par l'IMU BMI270
    imu_yaml = (REPO / "Tab5" / "paquets" / "tab5-imu.yaml").read_text(encoding="utf-8")
    reg_cpp = (REPO / "Tab5" / "ecran" / "tab5_registry.cpp").read_text(encoding="utf-8")
    assert "struct FetesBouleNeige" in logique and "struct FetesRebordNeige" in logique
    assert "calculer_verticale" in logique and "relacher_pente" in logique
    assert "est_haut" in logique and "idx_haut" in logique and "reserve_haut" in logique
    assert "kMaxCopeaux = 48" in logique and "kNbPermanents = 24" in logique
    assert "fetes_imu_echantillon" in imu_yaml and "fetes_besoin_imu" in reg_cpp
    assert "draw_rebords_boule_cb" in cpp and "draw_copeaux_boule_cb" in cpp
    assert cpp.count("construire_boule_neige(s_decors);") == 5 and "rb.est_haut" in cpp
    assert "s_givre_horloge_g" in cpp and "s_givre_horloge_d" in cpp



