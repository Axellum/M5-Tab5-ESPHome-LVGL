"""Palettes, catalogue des thèmes et styles de rôle (thèmes, ADR-0029).

La palette (`struct Palette`, Tab5/socle/tab5_tokens.h) est la seule source des couleurs de
l'interface. Trois listes doivent rester d'accord, et le compilateur n'en surveille
aucune : un champ omis dans une palette vaut 0x000000 sans un mot (initialiseurs
désignés), et un style de rôle qui lirait le mauvais champ compilerait aussi.

Lot 2 : les palettes viennent de Tab5/themes/<thème>.yaml, écrites dans THEMES[] par
tools/gen_themes.py (avec les options du select « Thème » et la repeinture des styles,
Tab5/paquets/tab5-themes.yaml) ; chaque mode doit rester lisible (contrastes minimaux).
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

import yaml
from tests.commun import sources as _sources

REPO = Path(__file__).resolve().parent.parent
TAB5 = REPO / "Tab5"
TOKENS = TAB5 / "socle" / "tab5_tokens.h"
THEMES_DATA = TAB5 / "socle" / "tab5_themes_data.h"
STYLES = TAB5 / "paquets" / "tab5-styles.yaml"
THEMES_YAML = TAB5 / "paquets" / "tab5-themes.yaml"
sys.path.insert(0, str(REPO / "tools"))

import gen_themes  # noqa: E402
RE_LAMBDA = re.compile(r"^return lv_color_hex\(UIColor\.(\w+)\);$")
# Lot 3 : le bandeau central et l'horloge lisent la palette de leur zone.
RE_LAMBDA_ZONE = re.compile(r"^return lv_color_hex\((UIColor|UIBandeau|UIHorloge)\.(\w+)\);$")
RE_ROLE = re.compile(r"^style_(text|bg|border|arc)_(\w+)$")
RE_ZONE = re.compile(r"^style_(bandeau|horloge)_(text|bg|border|arc)_(\w+)$")


class _Chargeur(yaml.SafeLoader):
    pass


def _etiquette(loader, suffix, node):
    return loader.construct_scalar(node) if isinstance(node, yaml.ScalarNode) else None


_Chargeur.add_multi_constructor("!", _etiquette)


def _champs() -> list[str]:
    corps = re.search(r"struct Palette \{(.*?)\n\};", TOKENS.read_text(encoding="utf-8"), re.S).group(1)
    return re.findall(r"^\s*uint32_t (\w+);", corps, re.M)


def _valeurs(texte: str) -> list[tuple[str, str]]:
    return re.findall(r"^\s*\.(\w+)\s*=\s*(0x[0-9A-Fa-f]{6}),", texte, re.M)


def _palettes() -> dict[str, list[tuple[str, str]]]:
    """Chaque palette écrite dans THEMES[] (tab5_themes_data.h), « Thème (mode) » → rôles.
    Le premier thème reprend PALETTE_SOMBRE (tab5_tokens.h) pour son mode sombre."""
    sombre = re.search(r"inline constexpr Palette PALETTE_SOMBRE = \{\n(.*?)\n\};",
                       TOKENS.read_text(encoding="utf-8").replace("\r\n", "\n"), re.S).group(1)
    texte = THEMES_DATA.read_text(encoding="utf-8").replace("\r\n", "\n")
    bloc = re.search(r"inline constexpr Theme THEMES\[\] = \{(.*?)\n\};", texte, re.S).group(1)
    palettes = {}
    for nom, corps in re.findall(r'\{tr_noop\("([^"]+)"\),[^\n]*\n(.*?)\n     \}\},', bloc, re.S):
        if re.match(r"\s*PALETTE_SOMBRE,", corps):
            palettes[f"{nom} (sombre)"] = _valeurs(sombre)
        for mode, valeurs in re.findall(r"\{  // (sombre|clair)\n(.*?)(?:\n     \}|\Z)", corps, re.S):
            palettes[f"{nom} ({mode})"] = _valeurs(valeurs)
    return palettes


def _lvgl() -> dict:
    return yaml.load(STYLES.read_text(encoding="utf-8"), Loader=_Chargeur)["lvgl"]


def _champ_du_role(role: str) -> str:
    return {"dim": "TEXT_DIM", "soft": "TEXT_SOFT", "on_accent": "TEXT_ON_ACCENT"}.get(role, role.upper())


def test_chaque_palette_donne_tous_les_roles_dans_l_ordre():
    champs = _champs()
    assert len(champs) > 40, "le motif ne lit plus struct Palette"
    assert len(set(champs)) == len(champs)
    palettes = _palettes()
    assert len(palettes) == 2 * len(gen_themes.charger()), "le motif ne lit plus THEMES[]"
    for nom, valeurs in palettes.items():
        assert [c for c, _ in valeurs] == champs, f"{nom} : rôle manquant, en trop ou hors de l'ordre de struct Palette"


def test_vigilance_officielle_dans_toutes_les_palettes():
    for nom, valeurs in _palettes().items():
        v = {c: x.upper() for c, x in valeurs}
        assert (v["ALERT_YELLOW"], v["ALERT_RED"]) == ("0XFFFF00", "0XFF0000"), f"{nom} : vigilance Météo-France modifiée"


def test_toute_couleur_des_styles_lit_la_palette():
    """Styles partagés, thème des widgets et fond : une lambda qui lit un champ de Palette."""
    champs = set(_champs())
    lvgl = _lvgl()

    def visite(noeud, ou):
        for cle, val in noeud.items():
            if cle.endswith("_color"):
                m = RE_LAMBDA_ZONE.match(str(val).strip())
                assert m and m.group(2) in champs, (
                    f"{ou}.{cle} = {val!r} : lire `UIColor.X` (ou UIBandeau / UIHorloge), X champ de Palette")
            elif isinstance(val, dict):
                visite(val, f"{ou}.{cle}")

    for style in lvgl["style_definitions"]:
        visite(style, style["id"])
    visite(lvgl.get("theme") or {}, "theme")
    visite({"bg_color": lvgl["bg_color"]}, "lvgl")


def test_styles_de_role_une_seule_couleur_et_le_bon_champ():
    rayon_bouton = next(s["radius"] for s in _lvgl()["style_definitions"] if s["id"] == "style_clim_btn")
    roles = {s["id"]: s for s in _lvgl()["style_definitions"] if RE_ROLE.match(s["id"])}
    assert len(roles) >= 30, "le motif ne trouve plus les styles de rôle"
    for sid, style in roles.items():
        prop, role = RE_ROLE.match(sid).groups()
        props = {k: v for k, v in style.items() if k != "id"}
        if sid == "style_bg_piste":
            assert props.pop("radius") == rayon_bouton + 5, "la piste suit ses boutons (theme_piste)"
        assert list(props) == [f"{prop}_color"], f"{sid} : une seule propriété, {prop}_color"
        m = RE_LAMBDA.match(str(props[f"{prop}_color"]).strip())
        assert m and m.group(1) == _champ_du_role(role), f"{sid} doit lire UIColor.{_champ_du_role(role)}"


def test_le_bandeau_suit_les_tuiles_meteo():
    """Choix de l'auteur (29/12/2026) : le fond de la carte centrale est celui des tuiles météo,
    dans tous les thèmes et les deux modes. Les alertes gardent leurs couleurs."""
    compiles = gen_themes.styles_compiles()
    for theme in gen_themes.charger():
        assert "bandeau" not in theme.zones, theme.fichier
        for mode, formes in gen_themes.formes_resolues(theme, compiles).items():
            bandeau, tuiles = (dict(formes.get(s, {})) for s in ("style_bandeau_page", "style_meteo_card_page"))
            if theme.fichier == "beton_brut":  # son ombre dure cachait les points de page
                assert bandeau.pop("shadow_width", ("nombre", 0))[1] == 0
                tuiles.pop("shadow_width")
            assert bandeau == tuiles, (theme.fichier, mode)


def test_vigilance_et_pluie_se_lisent_sur_la_carte_claire():
    """29/12/2026 : la carte centrale est claire en mode clair, même sur une page foncée (Art Déco,
    Chalet d'hiver, Conte victorien, Saint-Nicolas). palette_claire() juge donc la carte, et la
    piste des barres de pluie est assez pâle pour les quatre intensités."""
    jetons = TOKENS.read_text(encoding="utf-8")
    corps = jetons.split("constexpr bool palette_claire(const Palette& p) {")[1].split("\n}")[0]
    assert "p.GLASS_HI_PAGE" in corps and "p.BG" not in corps
    services = (TAB5 / "ecran" / "tab5_services.cpp").read_text(encoding="utf-8")
    assert "couleur_lisible_sur(UIBandeau.TEXT_PRIMARY, &c, 1, kContrasteGros)" in services
    assert "palette_claire(UIBandeau) ? UIBandeau.ARC_TRACK : UIBandeau.BAR_INACTIVE" in services
    for theme in gen_themes.charger():
        for mode, p in theme.modes.items():
            c = p["GLASS_HI_PAGE"]
            y = 299 * (c >> 16 & 255) + 587 * (c >> 8 & 255) + 114 * (c & 255)
            assert (y > 127500) == (mode == "clair"), (theme.fichier, mode)
        clair = theme.modes["clair"]
        for role in ("RAIN_LIGHT", "RAIN_MODERATE", "RAIN_HEAVY", "RAIN_EXTREME"):
            assert _contraste(clair[role], clair["ARC_TRACK"]) >= 1.3, (theme.fichier, role)


def test_styles_de_zone_lisent_la_palette_de_leur_zone():
    """style_bandeau_<prop>_<rôle> lit UIBandeau, style_horloge_<prop>_<rôle> UIHorloge ;
    les cartes du bandeau et de l'horloge aussi. Une couleur d'UIColor dans le bandeau
    resterait claire sur le bandeau sombre d'un thème à `zones_sombres:`."""
    palettes = {"bandeau": "UIBandeau", "horloge": "UIHorloge"}
    styles = {s["id"]: s for s in _lvgl()["style_definitions"]}
    zones = {sid: s for sid, s in styles.items() if RE_ZONE.match(sid)}
    assert len(zones) >= 6, "le motif ne trouve plus les styles de zone"
    for sid, style in zones.items():
        zone, prop, role = RE_ZONE.match(sid).groups()
        props = {k: v for k, v in style.items() if k != "id"}
        assert list(props) == [f"{prop}_color"], f"{sid} : une seule propriété, {prop}_color"
        m = RE_LAMBDA_ZONE.match(str(props[f"{prop}_color"]).strip())
        assert m and m.groups() == (palettes[zone], _champ_du_role(role)), \
            f"{sid} doit lire {palettes[zone]}.{_champ_du_role(role)}"
    for sid, zone in (("style_bandeau_page", "bandeau"), ("style_horloge_page", "horloge")):
        lues = {RE_LAMBDA_ZONE.match(str(v).strip()).group(1) for k, v in styles[sid].items() if k.endswith("_color")}
        assert lues == {palettes[zone]}, f"{sid} doit lire {palettes[zone]}, lu {lues}"


def test_chaque_style_de_role_sert():
    """Pas de style mort : chaque style de rôle est posé par au moins un widget."""
    sources = [p for p in _sources("*.yaml") + list((TAB5 / "ui_components").glob("*.yaml"))
               if p.name != "tab5-styles.yaml"]
    # Sans les commentaires : un style cité seulement dans un commentaire n'est posé nulle part.
    corpus = "\n".join(l for p in sources for l in p.read_text(encoding="utf-8").splitlines()
                       if not l.lstrip().startswith("#"))
    for style in _lvgl()["style_definitions"]:
        if RE_ROLE.match(style["id"]) or RE_ZONE.match(style["id"]) or style["id"].startswith("style_police_"):
            assert re.search(rf"\b{style['id']}\b", corpus), f"{style['id']} n'est posé par aucun widget"


def _reglettes(noeud, genre: str = "slider") -> list[dict]:
    """Chaque `slider:` (ou `bar:`) d'un YAML d'écran, à toute profondeur."""
    if isinstance(noeud, list):
        return [r for n in noeud for r in _reglettes(n, genre)]
    if not isinstance(noeud, dict):
        return []
    return ([noeud[genre]] if isinstance(noeud.get(genre), dict) else []) + _reglettes(list(noeud.values()), genre)


def test_chaque_reglette_prend_les_couleurs_du_theme():
    """Une réglette sans ces trois styles garde le bleu d'usine de LVGL dans tous les thèmes
    (volume de l'Assistant, 27/12/2026). Sa partie vide est `style_reglette`, jamais un style de
    rôle seul : le thème de LVGL la laisserait à 20 %, invisible (Musique 31/12/2026, puis les
    Réglages, le Réveil et l'Assistant le 01/01/2027)."""
    trouvees = {}
    for p in sorted((TAB5 / "ui_components").glob("*.yaml")):
        for r in _reglettes(yaml.load(p.read_text(encoding="utf-8"), Loader=_Chargeur)):
            trouvees[f"{p.name} : {r.get('id')}"] = (
                r.get("styles"), (r.get("indicator") or {}).get("styles"), (r.get("knob") or {}).get("styles"))
            assert not {"bg_opa", "bg_color", "border_width", "border_opa"} & set(r), f"{r.get('id')} défait style_reglette"
    assert "assistant_popup.yaml : slider_assist_volume" in trouvees
    attendu = ("style_reglette", "style_bg_accent", "style_bg_soft")
    assert {nom: s for nom, s in trouvees.items() if s != attendu} == {}


def test_la_partie_vide_d_une_reglette_se_voit_partout():
    """Sur la page d'une fenêtre, sur une carte et sur un bouton, formes du thème comprises : le
    fond ou le trait se détache. Le fond seul ne suffit pas (Pixel sombre : 1,00 sur un bouton)."""
    style = next(s for s in _lvgl()["style_definitions"] if s["id"] == "style_reglette")
    assert style["bg_opa"] == "100%" and style["border_width"] >= 1
    opa = round(int(style["border_opa"].rstrip("%")) * 255 / 100)
    fond, trait = (RE_LAMBDA.match(style[c].strip()).group(1) for c in ("bg_color", "border_color"))
    compiles = gen_themes.styles_compiles()
    faibles = {}
    for theme in gen_themes.charger():
        formes = gen_themes.formes_resolues(theme, compiles)
        for mode, p in theme.modes.items():
            dessous = {p["PAGE"]}
            for sid in ("style_glass_card", "style_clim_btn"):
                props = {**compiles[sid], **formes[mode].get(sid, {})}
                dessous |= {v if isinstance(v, int) else p[v]
                            for v in (props["bg_color"][1], props["bg_grad_color"][1])}
            vu = gen_themes.melange(p[trait], p[fond], opa)
            pire = min(max(_contraste(p[fond], d), _contraste(vu, d)) for d in dessous)
            if pire < 1.5:
                faibles[theme.fichier, mode] = round(pire, 2)
    assert faibles == {}


def test_la_partie_vide_d_une_barre_se_voit():
    """Une `bar:` sans `bg_opa` garde les 20 % du thème de LVGL : invisible. Celle du petit
    lecteur (4 px, sans place pour un trait) se détache de sa carte et de la partie lue."""
    barres = {r["id"]: r for p in sorted((TAB5 / "ui_components").glob("*.yaml"))
              for r in _reglettes(yaml.load(p.read_text(encoding="utf-8"), Loader=_Chargeur), "bar")}
    assert {"bar_sys_sram", "bar_sys_psram", "lecteur_zone_barre"} <= set(barres)
    assert [i for i, r in barres.items() if "bg_opa" not in r] == []
    barre = barres["lecteur_zone_barre"]
    assert (barre["styles"], barre["indicator"]["styles"]) == ("style_bg_dim", "style_bg_accent")
    opa = round(int(barre["bg_opa"].rstrip("%")) * 255 / 100)
    compiles = gen_themes.styles_compiles()
    faibles = {}
    for theme in gen_themes.charger():
        formes = gen_themes.formes_resolues(theme, compiles)
        for mode, p in theme.modes.items():
            props = {**compiles["style_clim_btn_page"], **formes[mode].get("style_clim_btn_page", {})}
            for v in (props["bg_color"][1], props["bg_grad_color"][1]):
                carte = v if isinstance(v, int) else p[v]
                vide = gen_themes.melange(p["TEXT_DIM"], carte, opa)
                lus = round(_contraste(vide, carte), 2), round(_contraste(vide, p["ACCENT"]), 2)
                if lus[0] < 1.5 or lus[1] < 1.8:
                    faibles[theme.fichier, mode] = lus
    assert faibles == {}


def test_chaque_role_de_la_palette_est_lu():
    """DO-12 (audit du 07/10/2026) : un rôle que rien ne lit coûte une valeur dans chaque
    mode de chaque thème sans rien changer à l'écran (ICON_MUTED, retiré le 08/10/2026).
    Lecteurs : le C++ (`UIColor.X`, `&Palette::X`, `PALETTE_SOMBRE.X`…), les lambdas et
    styles YAML, les formes d'un thème (`formes:`, couleur par nom de rôle) et le verre
    calculé (gen_themes.DERIVES)."""
    sources = [p for p in _sources("*.cpp", "*.h")
               if p.name not in ("tab5_tokens.h", "tab5_themes_data.h")]
    sources += _sources("*.yaml") + list((TAB5 / "ui_components").glob("*.yaml"))
    corpus = "\n".join(p.read_text(encoding="utf-8") for p in sources)
    formes = "\n".join(yaml.safe_dump(yaml.safe_load(p.read_text(encoding="utf-8")).get("formes") or {})
                       for p in (TAB5 / "themes").glob("*.yaml") if not p.name.startswith("_"))
    derives = {r for v in gen_themes.DERIVES.values() for r in v[:2]}
    morts = [r for r in _champs()
             if r not in derives and not re.search(rf"[.:]\s*{r}\b", corpus) and not re.search(rf"\b{r}\b", formes)]
    assert not morts, f"rôle(s) de struct Palette lus nulle part : {morts}"


def test_catalogue_a_jour():
    """THEMES[], les options du select « Thème » et la repeinture des styles suivent
    Tab5/themes/ et tab5-styles.yaml (`python tools/gen_themes.py`)."""
    assert gen_themes.main(["--check"]) == 0


# Propriétés de couleur sans drapeau de mise en page, de zone de dessin ni de calque dans
# LVGL 9.5 (table des drapeaux de src/misc/lv_style.c : 0, ou INHERITABLE pour text_color).
# Les opacités d'ombre et de contour n'y sont pas : elles changent la zone de dessin.
COULEURS_SANS_GEOMETRIE = {"bg_color", "bg_grad_color", "border_color", "outline_color", "shadow_color",
                           "text_color", "arc_color", "line_color", "image_recolor"}


def test_bascule_rapide_ne_coupe_le_rafraichissement_que_pour_des_couleurs():
    """tab5_theme_repeindre repose les couleurs rafraîchissement des styles coupé, puis
    redessine l'écran une fois (3,2 s → ~0,2 s, mesuré le 07/10/2026). Une propriété de
    taille, de place ou de zone de dessin posée pendant la coupure resterait sans effet :
    le bloc généré ne doit y changer que des couleurs, et rallumer puis redessiner."""
    assert set(gen_themes.PROPS_COULEUR) <= COULEURS_SANS_GEOMETRIE
    texte = THEMES_YAML.read_text(encoding="utf-8")
    bloc = re.search(r"# >>> styles[^\n]*\n(.*?)# <<< styles", texte, re.S).group(1)
    assert bloc.count("lv_obj_enable_style_refresh(false);") == 1
    assert bloc.count("lv_obj_enable_style_refresh(true);") == 1
    coupe, apres = bloc.split("lv_obj_enable_style_refresh(false);", 1)[1].split(
        "lv_obj_enable_style_refresh(true);", 1)
    assert "lv_obj_invalidate(lv_screen_active());" in apres.split("- lambda:", 1)[0], \
        "l'écran doit être redessiné juste après la coupure"
    poses = re.findall(r"lv_style_set_(\w+)\(", coupe)
    assert poses, "aucune couleur reposée"
    assert set(poses) <= COULEURS_SANS_GEOMETRIE, sorted(set(poses) - COULEURS_SANS_GEOMETRIE)
    # Rien d'autre que des couleurs, et rien d'asynchrone (un delay ou un wait_until
    # laisserait LVGL dessiner, rafraîchissement coupé) : seules actions admises, une lambda
    # (lv_style_set_* seulement) et lvgl.theme.update (couleurs seulement).
    for ligne in coupe.splitlines():
        ligne = ligne.strip()
        if not ligne or ligne.startswith("//") or ligne.startswith("lv_style_set_"):
            continue
        if ligne.startswith("- "):
            assert ligne in ("- lambda: |-", "- lvgl.theme.update:"), f"pendant la coupure : {ligne}"
            continue
        if re.fullmatch(r"\w+:", ligne):  # widget de lvgl.theme.update
            continue
        prop = re.match(r"(\w+): !lambda 'return lv_color_hex\(\w+\.\w+\);'$", ligne)
        assert prop and prop.group(1) in COULEURS_SANS_GEOMETRIE, f"pendant la coupure : {ligne}"


def test_bascule_sans_invalidation_jamais_coupee_pendant_une_attente():
    """theme_bascule_debut() coupe l'invalidation de LVGL jusqu'à theme_bascule_fin()
    (tab5_theme.cpp, 17/10/2026). Une attente entre les deux (wait_until au démarrage,
    delay, script lancé qui attendrait) laisserait LVGL dessiner sans rien invalider :
    chaque début est suivi de sa fin avant toute action autre qu'une lambda, et le script
    finit hors de la coupure. Le début précède les couleurs générées (il invalide tout
    l'écran avant elles)."""
    texte = THEMES_YAML.read_text(encoding="utf-8")
    script = re.search(r"- id: tab5_theme_repeindre\n(.*?)(?:\n  - id: |\Z)", texte, re.S).group(1)
    assert script.count("theme_bascule_debut();") == script.count("theme_bascule_fin();") == 2
    assert script.index("theme_bascule_debut();") < script.index("# >>> styles")
    dedans = False
    for ligne in script.splitlines():
        if "theme_bascule_debut();" in ligne:
            assert not dedans, "deux débuts de suite"
            dedans = True
        elif "theme_bascule_fin();" in ligne:
            assert dedans, "une fin sans début"
            dedans = False
        elif dedans and re.match(r"\s*- (?!lambda:)", ligne):
            assert ligne.strip() == "- lvgl.theme.update:", f"pendant la coupure : {ligne.strip()}"
    assert not dedans, "le script finit avec l'invalidation coupée"


def test_premier_theme_sombre_est_la_palette_des_jeux():
    texte = TOKENS.read_text(encoding="utf-8")
    assert "inline constexpr Palette PALETTE_SOMBRE = {" in texte
    assert "inline Palette UIColor = PALETTE_SOMBRE;" in texte, "l'écran naît dans la palette sombre"
    premier = re.search(r"inline constexpr Theme THEMES\[\] = \{\r?\n[^\n]*\n([^\n]*)",
                        THEMES_DATA.read_text(encoding="utf-8")).group(1)
    assert premier.strip().startswith("PALETTE_SOMBRE,"), "THEMES[0].sombre doit reprendre PALETTE_SOMBRE"
    assert dict(_palettes()["Ardoise (sombre)"]) == {
        r: f"0x{v:06X}" for r, v in gen_themes.charger()[0].modes["sombre"].items()}


def test_catalogue_hors_des_jetons():
    """Les ~2 900 lignes du catalogue vivent dans tab5_themes_data.h (audit du 07/10/2026,
    DO-3) : tab5_tokens.h, inclus par presque toutes les unités et par les jeux, n'en garde
    rien ; seuls tab5_theme.cpp et tab5_reglages.cpp l'incluent, et les deux configurations
    (tablette, rendu hors tablette) le copient dans le build (`includes:`)."""
    jetons = TOKENS.read_text(encoding="utf-8")
    assert "THEMES[]" not in re.sub(r"//[^\n]*", "", jetons), "THEMES[] est revenu dans tab5_tokens.h"
    assert len(jetons.splitlines()) < 400, "tab5_tokens.h regrossit : les tables vont dans tab5_themes_data.h"
    inclus = sorted(p.name for p in _sources("*.cpp", "*.h")
                    if '#include "tab5_themes_data.h"' in p.read_text(encoding="utf-8"))
    assert inclus == ["tab5_reglages.cpp", "tab5_theme.cpp"], inclus
    for config in ("tab5-ha-hmi.yaml", "tab5-rendu-host.yaml"):
        texte = (REPO / config).read_text(encoding="utf-8")
        assert re.search(r"^\s+- Tab5/socle/tab5_themes_data\.h\s*$", texte, re.M), f"{config} : includes:"


def test_tables_du_theme_liees_a_theme_count():
    """DO-13 (audit du 07/10/2026) : les tables de tab5_theme.cpp lues par index de thème
    sont liées à THEME_COUNT par des static_assert générés ; une table périmée ne compile
    plus au lieu d'être lue hors de ses bornes au premier changement de thème."""
    texte = (TAB5 / "ecran" / "tab5_theme.cpp").read_text(encoding="utf-8")
    bloc = re.search(r"// >>> formes[^\n]*\n(.*?)// <<< formes", texte, re.S).group(1)
    assert "static_assert(sizeof(kPolices) / sizeof(kPolices[0]) == THEME_COUNT" in bloc
    assert "static_assert(sizeof(kFormesDebut) / sizeof(kFormesDebut[0]) == 2 * THEME_COUNT + 1" in bloc
    assert "static_assert(kFormesDebut[2 * THEME_COUNT] + 1 == sizeof(kFormes) / sizeof(kFormes[0])" in bloc
    assert f"static_assert(THEME_COUNT == {len(gen_themes.charger())}," in THEMES_DATA.read_text(encoding="utf-8")


def test_etat_compile_des_formes_couvre_chaque_forme_d_un_theme():
    """theme_formes() ne rafraîchit que les porteurs d'un style dont la géométrie change, et
    compare pour cela les propriétés de kFormesDefaut avant et après (17/10/2026) : chaque
    (style, propriété) qu'un thème pose doit y être, sinon un changement passerait inaperçu
    (et la propriété resterait au thème suivant)."""
    texte = (TAB5 / "ecran" / "tab5_theme.cpp").read_text(encoding="utf-8")

    def paires(nom: str) -> set[tuple[str, str]]:
        bloc = re.search(rf"static constexpr Forme {nom}\[\] = \{{(.*?)\n\}};", texte, re.S).group(1)
        return {(s, p) for s, p in re.findall(r"\{(\d+), (LV_STYLE_\w+), FORME_", bloc)}

    formes, defaut = paires("kFormes"), paires("kFormesDefaut")
    assert formes and formes <= defaut, sorted(formes - defaut)


def test_options_du_select_dans_l_ordre_des_themes():
    """La tablette garde l'INDEX du thème choisi : l'ordre des options ne bouge jamais."""
    texte = THEMES_YAML.read_text(encoding="utf-8")
    bloc = re.search(r"# >>> themes[^\n]*\n(.*?)# <<< themes", texte, re.S).group(1)
    options = re.findall(r'- "([^"]+)"', bloc)
    # Une option est le nom anglais du thème (`nom_ha`, lu par HA, ADR-0070) ; l'écran montre `nom` traduit.
    assert options == [t.nom_ha for t in gen_themes.charger()]


def test_nom_a_l_ecran_en_anglais_celui_de_ha():
    """L'écran traduit le nom du thème (tr(), tab5_reglages.cpp) : en anglais, il dit le
    même mot que le select de Home Assistant (`nom_ha`, ADR-0070)."""
    en = yaml.safe_load((Path(__file__).resolve().parents[1] / "Tab5/lang/en.yaml").read_text(encoding="utf-8"))
    ecarts = [(t.nom, en.get(t.nom), t.nom_ha) for t in gen_themes.charger() if en.get(t.nom) != t.nom_ha]
    assert not ecarts, f"Tab5/lang/en.yaml : nom du thème ≠ nom_ha : {ecarts}"


def test_theme_par_defaut_existe():
    """initial_option du select « Thème » : une option du catalogue (sinon ESPHome refuse
    la configuration, et on ne le verrait qu'à la compilation)."""
    texte = (REPO / "Tab5" / "paquets" / "tab5-themes.yaml").read_text(encoding="utf-8")
    bloc = re.split(r"id: tab5_theme\r?\n", texte, maxsplit=1)[1].split("on_value:", 1)[0]
    m = re.search(r'initial_option: "([^"]+)"', bloc)
    themes = gen_themes.charger()
    assert m and m.group(1) in [t.nom_ha for t in themes]
    # Le défaut d'une tablette neuve reste « Relief doux » (choix d'Axel, 05/10/2026).
    assert next(t.nom for t in themes if t.nom_ha == m.group(1)) == "Relief doux"


def _luminance(c: int) -> float:
    def canal(v: int) -> float:
        v = v / 255
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    return 0.2126 * canal((c >> 16) & 0xFF) + 0.7152 * canal((c >> 8) & 0xFF) + 0.0722 * canal(c & 0xFF)


def _contraste(a: int, b: int) -> float:
    claire, sombre = sorted((_luminance(a), _luminance(b)), reverse=True)
    return (claire + 0.05) / (sombre + 0.05)


# Minimums WCAG sur les surfaces des cartes (tableau de bord et popups) : texte courant
# 7:1 (AAA), texte secondaire 4,5:1 (AA), couleurs sémantiques (icônes, gros chiffres)
# 3:1 (contenu non textuel, 1.4.11).
SURFACES = ("GLASS_HI_PAGE", "GLASS_LO_PAGE", "GLASS_HI_MODAL", "GLASS_LO_MODAL")
MINIMUMS = {
    "TEXT_PRIMARY": 7.0, "TEXT_SOFT": 7.0, "TEXT_DIM": 4.5,
    "ACCENT": 3.0, "SUCCESS": 3.0, "WARNING": 3.0, "ERROR": 3.0, "INFO": 3.0, "GOLD": 3.0, "POWER_GRID": 3.0,
    "TEMP_MAX": 3.0, "TEMP_MIN": 3.0, "EARLY": 3.0,
}


def test_chaque_mode_reste_lisible():
    trop_faibles = []
    for theme in gen_themes.charger():
        for mode, p in theme.modes.items():
            for role, minimum in MINIMUMS.items():
                for surface in SURFACES:
                    r = _contraste(p[role], p[surface])
                    if r < minimum:
                        trop_faibles.append(f"{theme.nom} ({mode}) : {role} sur {surface} = {r:.2f} < {minimum}")
    assert not trop_faibles, "\n".join(trop_faibles)


# Fenêtres plein écran (31/12/2026) : leurs textes sont posés sur la page (rôle PAGE), sans carte, et
# les onglets et les choix sur une piste (rôle PISTE), deux rôles calculés par tools/gen_themes.py.
FENETRE_MINIMUMS = (("TEXT_SOFT", "PAGE", 4.5), ("TEXT_SOFT", "PISTE", 4.5), ("TEXT_DIM", "PAGE", 3.0),
                    ("TEXT_PRIMARY", "PAGE", 4.5), ("PISTE", "PAGE", 1.15))


def test_page_et_piste_des_fenetres_lisibles_dans_chaque_mode():
    """Sur chaque thème, dans les deux modes : titres et textes se lisent sur la page, les noms des
    onglets sur la piste, et la piste se voit sur la page."""
    themes = gen_themes.charger()
    assert len(themes) >= 32 and all(set(t.modes) == {"sombre", "clair"} for t in themes)
    trop_faibles = [f"{t.nom} ({mode}) : {dessus} sur {fond} = {_contraste(p[dessus], p[fond]):.2f} < {minimum}"
                    for t in themes for mode, p in t.modes.items()
                    for dessus, fond, minimum in FENETRE_MINIMUMS if _contraste(p[dessus], p[fond]) < minimum]
    assert not trop_faibles, "\n".join(trop_faibles)


def _melange(a: int, b: int, opa: int) -> int:
    """lv_color_mix(a, b, opa)."""
    return sum((((a >> s & 255) * opa + (b >> s & 255) * (255 - opa)) // 255) << s for s in (16, 8, 0))


def test_cases_du_calendrier_lisibles_dans_chaque_mode():
    """Relecture du 31/12/2026 : les cases étaient mêlées au fond de l'accueil (BG), foncé dans quatre
    thèmes clairs dont la page (PAGE) est claire : chiffres foncés sur cases foncées, 1,1:1."""
    code = (TAB5 / "ecran" / "tab5_calendar.cpp").read_text(encoding="utf-8")
    assert "lv_color_mix(lv_color_hex(teinte), lv_color_hex(UIColor.PAGE), opa)" in code
    cases = (("GLASS_RIM", 51, "TEXT_SOFT", 4.5), ("GLASS_RIM", 51, "TEXT_DIM", 3.0),    # jour, week-end
             ("GLASS_RIM", 25, "TEXT_DIM", 3.0),                                         # jour passé
             ("ACCENT_ALT", 76, "TEXT_SOFT", 4.5), ("ACCENT_ALT", 76, "TEXT_DIM", 2.8))  # vacances
    trop_faibles = [f"{t.nom} ({mode}) : {texte} sur {teinte} à {opa} = {c:.2f} < {minimum}"
                    for t in gen_themes.charger() for mode, p in t.modes.items() for teinte, opa, texte, minimum in cases
                    if (c := _contraste(p[texte], _melange(p[teinte], p["PAGE"], opa))) < minimum]
    assert not trop_faibles, "\n".join(trop_faibles)


def test_une_fenetre_ne_prend_pas_le_fond_de_l_accueil():
    """Le fond d'une fenêtre est PAGE ; BG, celui de l'accueil, est foncé sous la page claire de quatre
    thèmes. Seuls le lisent l'accueil, le démarrage, les fêtes, les tuiles, le choix des couleurs et
    les vitres de la voiture dessinée."""
    lisent = {p.name for p in (TAB5 / "ecran").glob("*.cpp")
              if re.search(r"UIColor\.BG\b", re.sub(r"//.*", "", p.read_text(encoding="utf-8")))}
    assert lisent == {"tab5_barre_demarrage.cpp", "tab5_fetes.cpp", "tab5_interface.cpp", "tab5_interface_journee.cpp",
                      "tab5_style_jours.cpp", "tab5_style_meteo.cpp", "tab5_theme.cpp", "tab5_tuiles.cpp",
                      "tab5_voitures_etat.cpp"}


def _lab(c: int) -> tuple[float, float, float]:
    """Couleur 0xRRGGBB en CIE L*a*b* (sRGB, D65)."""
    def lin(v: int) -> float:
        v /= 255
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4

    r, g, b = lin((c >> 16) & 0xFF), lin((c >> 8) & 0xFF), lin(c & 0xFF)
    x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047
    y = 0.2126 * r + 0.7152 * g + 0.0722 * b
    z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883

    def f(t: float) -> float:
        return t ** (1 / 3) if t > 0.008856 else 7.787 * t + 16 / 116

    return 116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z))


def _ecart_teinte(a: int, b: int) -> float:
    """Écart de couleur CIE76 : au-dessus de 20, deux aplats voisins se distinguent d'un coup d'œil."""
    return sum((p - q) ** 2 for p, q in zip(_lab(a), _lab(b))) ** 0.5


# Les couleurs que le réseau côtoie sur l'écran : le soleil, la batterie (le Flux les met côte à côte et
# colle leurs parts sur un même anneau), la charge ou la vente, la maison et les voitures.
VOISINES_DU_RESEAU = ("GOLD", "ACCENT_ALT", "SUCCESS", "INFO")


def _teinte(c: int) -> float:
    """Teinte HSL en degrés (0 = rouge, 120 = vert, 240 = bleu)."""
    import colorsys
    h, _, _ = colorsys.rgb_to_hls(((c >> 16) & 0xFF) / 255, ((c >> 8) & 0xFF) / 255, (c & 0xFF) / 255)
    return h * 360


def test_reseau_violet_et_distinct_dans_chaque_mode():
    """Retour d'Axel (09/11/2026), sur son Tab5 : « le jaune est trop proche, on ne reconnaît pas
    le soleil et le réseau » (page Charges, puis page Flux). Le réseau avait WARNING, un jaune-orange
    à 0-35 de GOLD (0 dans « Pixel »). Il a choisi le violet, pour les deux pages : le rôle
    POWER_GRID, une valeur par thème et par mode. Chacune est un violet (teinte 240 à 280), à 30
    d'écart au moins de GOLD, ACCENT_ALT, SUCCESS et INFO (les couleurs qui l'entourent sur le Flux ;
    ACCENT_ALT est la batterie, et dans Ardoise le même violet) et tient 3:1 sur le verre
    (MINIMUMS). Le Flux et la page Charges le lisent, plus WARNING ni ACCENT_ALT."""
    cpp = (TAB5 / "ecran" / "tab5_energie.cpp").read_text(encoding="utf-8").replace("\r\n", "\n")
    # Charges : la barre (réseau derrière) et la pastille de la légende.
    assert "soleil ? UIColor.POWER_GRID : UIColor.ARC_TRACK" in cpp
    assert "marques[kChLegendes] = {UIColor.SUCCESS, UIColor.GOLD, UIColor.POWER_GRID};" in cpp
    # Flux : le cercle, les trois traits (maison, batterie, voitures) et les parts d'anneau.
    assert "r.etat < 0 ? UIColor.SUCCESS : UIColor.POWER_GRID);" in cpp
    assert "f.reseau_maison, UIColor.POWER_GRID);" in cpp
    assert "achat_batterie ? UIColor.POWER_GRID : UIColor.SUCCESS" in cpp
    assert "rv[j], UIColor.POWER_GRID);" in cpp
    assert cpp.count("360, UIColor.POWER_GRID);") == 2, "la part du réseau des anneaux (maison et voiture)"
    assert "r.etat > 0 ? UIColor.POWER_GRID" in cpp
    assert "A_RESEAU" in cpp and "A_RESEAU], a2 > 360 ? 360 : a2, 360, UIColor.WARNING" not in cpp
    confus, pas_violets = [], []
    for theme in gen_themes.charger():
        for mode, p in theme.modes.items():
            for autre in VOISINES_DU_RESEAU:
                ecart = _ecart_teinte(p["POWER_GRID"], p[autre])
                if ecart < 30.0:
                    confus.append(f"{theme.nom} ({mode}) : POWER_GRID / {autre} = {ecart:.1f}")
            h = _teinte(p["POWER_GRID"])
            if not 240.0 <= h <= 280.0:
                pas_violets.append(f"{theme.nom} ({mode}) : POWER_GRID {p['POWER_GRID']:06X} a la teinte {h:.0f}")
    assert not confus, "\n".join(confus)
    assert not pas_violets, "\n".join(pas_violets)


def test_console_lisible_dans_chaque_mode():
    """Retour d'Axel (05/10/2026) : en clair, la console système gardait les valeurs
    blanches et les libellés gris de la console sombre sur le verre clair du popup, et ses
    encadrés de confirmation restaient noirs sous un texte foncé. Libellés 4,5:1
    sur le verre des popups en clair ; dans les deux modes, celui des
    confirmations (TEXT_SOFT, TEXT_DIM) se lit sur le fond de la page."""
    trop_faibles = []
    for theme in gen_themes.charger():
        for mode, p in theme.modes.items():
            exigences = [("TEXT_SOFT", "PAGE", 7.0), ("TEXT_DIM", "PAGE", 4.5)]
            if mode == "clair":
                exigences += [("CONSOLE_LABEL", s, 4.5) for s in ("GLASS_HI_MODAL", "GLASS_LO_MODAL")]
            for role, surface, minimum in exigences:
                r = _contraste(p[role], p[surface])
                if r < minimum:
                    trop_faibles.append(f"{theme.nom} ({mode}) : {role} sur {surface} = {r:.2f} < {minimum}")
    assert not trop_faibles, "\n".join(trop_faibles)


def test_renvoi_de_role_pris_dans_le_theme_qui_herite():
    """`CONSOLE_LABEL: TEXT_DIM` (ardoise.yaml, clair) : chaque thème clair y met son
    propre TEXT_DIM, pas celui d'Ardoise."""
    for theme in gen_themes.charger():
        p = theme.modes["clair"]
        assert p["CONSOLE_LABEL"] == p["TEXT_DIM"], theme.nom


def test_texte_sur_l_accent_lisible_en_clair():
    """Les pastilles accent pleines (Tester, Parler, OK) : en sombre, le texte d'avant ce
    rôle (choix d'origine de l'écran) ; en clair, 4,5:1 au moins."""
    for theme in gen_themes.charger():
        p = theme.modes["clair"]
        assert _contraste(p["TEXT_ON_ACCENT"], p["ACCENT"]) >= 4.5, theme.nom
