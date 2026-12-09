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
