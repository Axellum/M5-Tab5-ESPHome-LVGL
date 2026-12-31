# -*- coding: utf-8 -*-
"""Les huit garde-fous de contenu, joués par pytest (donc par la CI) :

- habillage « plein écran » (ADR-0009, 31/12/2026) sur chaque popup de Tab5/ui_components/ ;
- registre unique des consoles et des fenêtres modales (ADR-0013) : aucune
  liste recopiée dans un YAML, aucun jeu ni popup oublié (les fenêtres plein écran, sans
  carte `style_modal_card`, sont cherchées ici) ;
- règles de code (ADR-0006) : snprintf partout, aucun lv_* dans le contrat API
  ni dans le fichier matériel, aucun global orphelin, … et la règle 7 (icônes
  MDI), falsifiée sur une copie mutée du firmware (glyphe manquant, glyphe
  mort, icône C++ non rattachée), comme les règles 9 à 14 du lot L6 (LVGL et
  `static` dans le YAML, copies de chaîne, fonctions publiques sans appelant,
  `nullptr` et tags de journal, accents des textes de l'écran) ;
- les 6 salles de « Fil d'Or » sont traversables et tout le loot atteignable ;
- les 10 niveaux de « Coureur d'Or » sont jouables jusqu'à la sortie ;
- les 8 niveaux d'« Arcanoïde » sont complets et finissables (aucune brique
  emmurée), et la banque de « Trial Poursuite » n'a ni entrée manquante ni
  question vide ou en double (une entrée oubliée compile en C++) ;
- les comptes de lignes de CARTOGRAPHIE_TAB5.md restent à 20 % du réel.

Chaque script reste lançable seul (`python tools/check_*.py`) ; ici on ne fait
que relire son verdict. Ils lisent le C++/YAML réel du dépôt : une salle ou une
map cassée fait échouer la suite avant tout flash."""
import shutil

import pytest
from tests.commun import FENETRES, fenetre, sources


from tools import (  # noqa: E402
    cartographie_counts,
    check_arkanoid_levels,
    check_lode_levels,
    check_marble_rooms,
    check_tab5_code_rules,
    check_tab5_modal_chrome,
    check_tab5_registry,
    check_trivia_questions,
)


def test_modal_chrome_adr_0009():
    assert check_tab5_modal_chrome.scan() == []


# L'habillage d'une fenêtre, tel que l'écrit Tab5/ui_components/ ; chaque cas témoin n'en
# change qu'une ligne.
_POPUP = """obj:
  id: essai_popup
  widgets:
    - !include { file: modal_scrim.yaml, vars: { scrim_opa: "100" } }
    - obj:
        id: essai_fenetre
        width: ${modal_card_w}
        height: ${modal_card_h}
        styles: style_fenetre
        widgets:
          - !include { file: modal_header.yaml, vars: { title: "Essai", popup_id: essai_popup } }
          - button: { id: essai_option, align: TOP_RIGHT, y: "${modal_option_y}", width: 150, height: "${modal_croix}" }
          - label: { text: "", y: "${modal_body_y}", width: 1230 }
"""
# Une petite fenêtre encadrée, sur un voile qui la ferme (le détail d'un jour).
_PETITE = """obj:
  id: calendar_popup
  widgets:
    - !include { file: modal_scrim.yaml, vars: { scrim_opa: "70", popup_id: calendar_popup } }
    - obj:
        id: essai_carte
        width: ${petite_carte_w}
        height: ${petite_carte_h}
        styles: style_modal_card
        widgets:
          - !include { file: modal_header.yaml, vars: { title: "Essai", popup_id: calendar_popup } }
          - label: { text: "", y: 4, width: 900 }
"""
_LARGEUR, _HAUTEUR = "        width: ${modal_card_w}\n", "        height: ${modal_card_h}\n"
_PETITE_LARGEUR, _PETITE_HAUTEUR = "        width: ${petite_carte_w}\n", "        height: ${petite_carte_h}\n"
_ENTETE = '          - !include { file: modal_header.yaml, vars: { title: "Essai", popup_id: essai_popup } }\n'
_ENTETE_PETITE = _ENTETE.replace("essai_popup", "calendar_popup")


def _chaque_ecart(tmp_path, fichier, conforme, ancien, nouveau, attendu):
    popup = tmp_path / fichier
    popup.write_text(conforme, encoding="utf-8")
    assert check_tab5_modal_chrome.scan(tmp_path, fenetres_min=1) == []
    assert ancien in conforme
    popup.write_text(conforme.replace(ancien, nouveau), encoding="utf-8")
    problemes = check_tab5_modal_chrome.scan(tmp_path, fenetres_min=1)
    assert len(problemes) == 1 and attendu in problemes[0], problemes


def _formes(style):
    """Un style seul, dans une liste, dans une liste à tirets (22/12/2026 : les listes passaient)."""
    return [f"styles: {style}\n", f"styles: [{style}, style_autre]\n",
            f"styles:\n          - style_autre\n          - {style}\n"]


@pytest.mark.parametrize("ancien, nouveau, attendu", [
    (_LARGEUR, "        width: 900\n", "width de la fenêtre (essai_fenetre) = 900"),
    (_LARGEUR, "        width: 1250\n", "width de la fenêtre (essai_fenetre) = 1250"),
    (_LARGEUR, "        width: ${petite_carte_w}\n", "width de la fenêtre (essai_fenetre) = ${petite_carte_w}"),
    (_LARGEUR, "", "width de la fenêtre (essai_fenetre) = None"),
    (_HAUTEUR, "        height: 690\n", "height de la fenêtre (essai_fenetre) = 690"),
    (_ENTETE, "", "fenêtre (essai_fenetre) sans include modal_header.yaml"),
    ('{ scrim_opa: "100" }', "{ }", "include modal_scrim.yaml sans var scrim_opa"),
    ('scrim_opa: "100"', 'scrim_opa: "70"', "le fond d'une fenêtre plein écran est opaque et ne ferme rien"),
    ('scrim_opa: "100"', 'scrim_opa: "100", popup_id: essai_popup', "le fond d'une fenêtre plein écran"),
    ('scrim_opa: "100"', 'scrim_opa: "100", close_lambda: "x();"', "le fond d'une fenêtre plein écran"),
    ('y: "${modal_option_y}"', "y: 4", "option d'en-tête (essai_option) hors de la ligne de la croix"),
    ('height: "${modal_croix}"', "height: 44", "option d'en-tête (essai_option) hors de la ligne de la croix"),
    ('title: "Essai"', 'title: "\\U000F0156"', "croix de fermeture inline"),
])
@pytest.mark.parametrize("styles", _formes("style_fenetre"))
def test_plein_ecran_voit_chaque_ecart(tmp_path, styles, ancien, nouveau, attendu):
    """Chaque règle de la fenêtre plein écran, falsifiée une à une. Un enfant de la fenêtre, lui,
    a la largeur qu'il veut."""
    conforme = _POPUP.replace("styles: style_fenetre\n", styles)
    _chaque_ecart(tmp_path, "essai_popup.yaml", conforme, ancien, nouveau, attendu)


@pytest.mark.parametrize("ancien, nouveau, attendu", [
    (_PETITE_LARGEUR, "        width: 900\n", "width de la carte modale (essai_carte) en dur (900)"),
    (_PETITE_LARGEUR, '        width: "${ 1100 }"\n', "width de la carte modale (essai_carte) en dur (${ 1100 })"),
    (_PETITE_LARGEUR, "", "width de la carte modale (essai_carte) en dur (None)"),
    (_PETITE_HAUTEUR, "        height: 600\n", "height de la carte modale (essai_carte) en dur (600)"),
    (_ENTETE_PETITE, "", "fenêtre (essai_carte) sans include modal_header.yaml"),
    ('scrim_opa: "70", ', "", "include modal_scrim.yaml sans var scrim_opa"),
    ('title: "Essai"', 'title: "\\U000F0156"', "croix de fermeture inline"),
])
@pytest.mark.parametrize("styles", _formes("style_modal_card") + _formes("style_modal_card_verre"))
def test_petite_fenetre_voit_chaque_ecart(tmp_path, styles, ancien, nouveau, attendu):
    """La petite fenêtre encadrée (le détail d'un jour) garde les règles d'avant."""
    conforme = _PETITE.replace("styles: style_modal_card\n", styles)
    _chaque_ecart(tmp_path, "calendar_popup.yaml", conforme, ancien, nouveau, attendu)


def test_plus_de_carte_encadree_ailleurs(tmp_path):
    (tmp_path / "essai_popup.yaml").write_text(_PETITE, encoding="utf-8")
    problemes = check_tab5_modal_chrome.scan(tmp_path, fenetres_min=1)
    assert len(problemes) == 1 and "carte encadrée (essai_carte)" in problemes[0], problemes


def test_modal_chrome_sans_popup_n_est_pas_conforme(tmp_path):
    """Dossier vide, ou popups que la garde ne reconnaît plus (style renommé)."""
    assert ["0 fenêtre(s)" in p for p in check_tab5_modal_chrome.scan(tmp_path)] == [True]
    (tmp_path / "essai_popup.yaml").write_text(_POPUP.replace("style_fenetre", "style_renomme"), encoding="utf-8")
    assert ["0 fenêtre(s)" in p for p in check_tab5_modal_chrome.scan(tmp_path)] == [True]


def test_chaque_fenetre_est_inscrite_au_registre():
    """tools/check_tab5_registry.py cherche les fenêtres par leur style (`style_fenetre`, `style_modal_card`) :
    ici, chaque *_popup.yaml de l'écran, quel que soit son style."""
    inscrites = check_tab5_registry.registered_modals()
    oubliees = [f for f in FENETRES if fenetre(f)["obj"]["id"] not in inscrites]
    assert len(FENETRES) >= 20 and not oubliees, oubliees


def test_registry_adr_0013():
    assert check_tab5_registry.scan() == []


def test_code_rules_adr_0006():
    assert check_tab5_code_rules.scan() == []


def _firmware_copy(tmp_path):
    """Copie des sources du firmware (sans TTF ni médias), mutable sans risque."""
    src = check_tab5_code_rules.TAB5
    dst = tmp_path / "Tab5"
    (dst / "ui_components").mkdir(parents=True)
    # Même rangement que Tab5/ : socle/, ecran/, jeux/, paquets/ et la racine.
    for path in sources("*.yaml", "*.cpp", "*.h", tab5=src):
        cible = dst / path.relative_to(src)
        cible.parent.mkdir(exist_ok=True)
        shutil.copy2(path, cible)
    for path in (src / "ui_components").glob("*.yaml"):
        shutil.copy2(path, dst / "ui_components" / path.name)
    # Tablette virtuelle : ses lambdas appellent aussi des fonctions publiques (règle 12).
    (dst / "rendu").mkdir()
    for path in (src / "rendu").glob("*.yaml"):
        shutil.copy2(path, dst / "rendu" / path.name)
    shutil.copy2(src.parent / "tab5-rendu-host.yaml", tmp_path / "tab5-rendu-host.yaml")
    entry = tmp_path / check_tab5_code_rules.ENTRY.name
    shutil.copy2(check_tab5_code_rules.ENTRY, entry)
    return dst, entry


def _ajouter(path, texte):
    with open(path, "a", encoding="utf-8") as f:
        f.write(texte)


def _remplacer(path, ancien, nouveau):
    texte = path.read_text(encoding="utf-8")
    assert ancien in texte, f"{ancien!r} absent de {path.name}"
    path.write_text(texte.replace(ancien, nouveau, 1), encoding="utf-8")


# ─── Règles 9 à 14 (lot L6 de l'audit du 07/10/2026) : chacune échoue sur un cas témoin ───

def test_regle_9_lvgl_dans_le_yaml(tmp_path):
    """Un nouvel appel lv_* dans une lambda YAML, un de plus dans un fichier toléré, un de
    moins (plafond à abaisser) ; lv_color_hex() reste libre."""
    tab5, entry = _firmware_copy(tmp_path)
    assert check_tab5_code_rules.lvgl_yaml(tab5, entry) == []
    _ajouter(tab5 / "ui_components" / "alarm_popup.yaml",
             "\nessai:\n  - lambda: |-\n      lv_obj_set_width(id(x), 10);\n"
             "      auto c = lv_color_hex(UIColor.TEXT_DIM);\n")
    _ajouter(tab5 / "ui_components" / "console_sys.yaml",
             "\nessai:\n  - lambda: 'lv_obj_set_hidden(id(overlay_confirm_ha), true);'\n")
    _remplacer(tab5 / "paquets" / "tab5-calendar.yaml", "lv_obj_set_hidden(id(cal_day_popup), true);",
               "cal_fermer();")
    problems = check_tab5_code_rules.lvgl_yaml(tab5, entry)
    assert any(p.startswith("alarm_popup.yaml:") and "lv_obj_set_width() ×1 (toléré ×0)" in p for p in problems), problems
    assert not any("lv_color_hex" in p for p in problems), problems
    assert any("console_sys.yaml:" in p and "lv_obj_set_hidden() ×9 (toléré ×8)" in p for p in problems), problems
    assert any("tab5-calendar.yaml n'a plus que 3 lv_obj_set_hidden()" in p for p in problems), problems


def test_regle_10_static_dans_une_lambda(tmp_path):
    tab5, entry = _firmware_copy(tmp_path)
    assert check_tab5_code_rules.static_lambdas(tab5, entry) == []
    _ajouter(tab5 / "paquets" / "tab5-scripts.yaml",
             "\nessai:\n  - lambda: |-\n      static bool arme = false;\n"
             "      static const int kMax = 3;\n      static constexpr float kPas = 0.5f;\n")
    problems = check_tab5_code_rules.static_lambdas(tab5, entry)
    assert len(problems) == 1 and problems[0].startswith("tab5-scripts.yaml:"), problems
    assert ": arme ×1 (toléré ×0) — `static` modifiable dans une lambda" in problems[0], problems


def test_regle_11_copie_de_chaine_dans_un_chemin_chaud(tmp_path):
    tab5, entry = _firmware_copy(tmp_path)
    assert check_tab5_code_rules.chemins_chauds(tab5, entry) == []
    _ajouter(tab5 / "paquets" / "tab5-imu.yaml",
             "\nessai:\n  - platform: template\n    on_value:\n      - lambda: |-\n"
             "          const std::string &ok = x;\n          std::string copie = x;\n"
             "          auto t = to_string(x);\n  - id: suivant\n    lambda: 'std::string libre = x;'\n")
    _ajouter(tab5 / "ecran" / "tab5_internal.h", "\nvoid essai_copie(int a, std::string nom);\n")
    problems = check_tab5_code_rules.chemins_chauds(tab5, entry)
    assert sum("tab5-imu.yaml:" in p and "`on_value:`" in p for p in problems) == 2, problems
    assert any(p.startswith("tab5_internal.h:") and "par valeur" in p for p in problems), problems
    assert len(problems) == 3, problems


def test_regle_12_fonction_publique_sans_appelant(tmp_path):
    tab5, entry = _firmware_copy(tmp_path)
    assert check_tab5_code_rules.appelants_publics(tab5, entry) == []
    _ajouter(tab5 / "ecran" / "tab5_custom.h", "\nvoid essai_orpheline(int n);\nvoid essai_appelee();\n")
    _ajouter(tab5 / "ecran" / "tab5_cards.cpp", "\nvoid essai_orpheline(int n) { (void) n; }\n"
                                      "void essai_appelee() { essai_orpheline(1); }\n")
    _ajouter(tab5 / "paquets" / "tab5-scripts.yaml", "\nessai:\n  - lambda: 'essai_appelee(); clim_eco_actif(preset);'\n")
    problems = check_tab5_code_rules.appelants_publics(tab5, entry)
    assert any("`essai_orpheline()` (tab5_cards.cpp) n'est appelée ni par un YAML" in p for p in problems), problems
    assert not any("essai_appelee" in p for p in problems), problems
    assert any("`clim_eco_actif()` a maintenant un appelant" in p for p in problems), problems
    # Appel par gabarit : `${prefixe}_choisir_vue` vaut energie_ et historique_choisir_vue.
    _remplacer(tab5 / "ui_components" / "historique_popup.yaml", "prefixe: historique", "prefixe: autre")
    _remplacer(tab5 / "ui_components" / "historique_popup.yaml", "prefixe: historique", "prefixe: autre")
    _remplacer(tab5 / "ui_components" / "historique_popup.yaml", "prefixe: historique", "prefixe: autre")
    problems = check_tab5_code_rules.appelants_publics(tab5, entry)
    assert any("`historique_choisir_vue()`" in p for p in problems), problems
    assert not any("`energie_choisir_vue()`" in p for p in problems), problems


def test_regle_13_nullptr_et_tags_de_journal(tmp_path):
    tab5, entry = _firmware_copy(tmp_path)
    assert check_tab5_code_rules.conventions_cpp(tab5, entry) == []
    _ajouter(tab5 / "ecran" / "tab5_anim.cpp", '\nstatic void essai() {\n    lv_obj_t* o = NULL;\n'
                                     '    ESP_LOGI("TAB5", "essai %p", o);\n    ESP_LOGI("tab5.anim", "ok");\n}\n')
    _ajouter(tab5 / "jeux" / "chess_game.cpp", '\nstatic void essai() { ESP_LOGI("chess", "un jeu garde son nom"); }\n')
    _ajouter(tab5 / "ecran" / "tab5_zones.cpp", '\nstatic void essai() { ESP_LOGI("TAB5", "un de plus"); }\n')
    _ajouter(tab5 / "ecran" / "tab5_alertes.cpp", '\nstatic void essai() { payload_refuse("TAB5", "x", 1); '
                                        'payload_trop_long("tab5.alertes", 1); }\n')
    problems = check_tab5_code_rules.conventions_cpp(tab5, entry)
    assert any(p.startswith("tab5_anim.cpp:") and "`NULL`" in p for p in problems), problems
    assert sum(p.startswith("tab5_anim.cpp:") and "tag de journal" in p for p in problems) == 1, problems
    assert not any("chess_game.cpp" in p for p in problems), problems
    assert sum(p.startswith("tab5_zones.cpp:") for p in problems) == 1, problems
    # Tag relayé à payload_refuse() / payload_trop_long() : un « TAB5 » refusé, un tab5.<module> accepté.
    assert sum(p.startswith("tab5_alertes.cpp:") for p in problems) == 1, problems
    assert not any("TAGS_RELAYES" in p for p in problems), problems


def test_regle_14_accents_des_textes_de_l_ecran(tmp_path):
    regle = check_tab5_code_rules
    assert regle.accents_ecran({"Température": ["a"], "Annule le dernier coup": ["b"],
                                "energie|Énergie": ["c"], "Mise à jour": ["d"]}) == []
    fautes = regle.accents_ecran({"Ecran eteint": ["x.cpp:1"], "Etat de la piece": ["y.yaml:2"],
                                  "Mise a jour": ["z.cpp:3"]})
    assert [f.split(" : ")[0] for f in fautes] == ["x.cpp:1", "y.yaml:2", "y.yaml:2", "z.cpp:3"], fautes
    # Sur une copie du firmware : un tr() et un texte YAML d'écran fautifs.
    tab5, entry = _firmware_copy(tmp_path)
    assert regle.accents_ecran(regle.textes_ecran(tab5, entry)) == []
    _ajouter(tab5 / "ecran" / "tab5_anim.cpp", '\nstatic const char* essai() { return tr("Temperature du salon"); }\n')
    _ajouter(tab5 / "ui_components" / "alarm_popup.yaml", '\n          - label: { text: "Deja vu" }\n')
    problems = regle.accents_ecran(regle.textes_ecran(tab5, entry))
    assert any(p.startswith("Tab5/ecran/tab5_anim.cpp:") and "« Temperature »" in p for p in problems), problems
    assert any(p.startswith("Tab5/ui_components/alarm_popup.yaml:") and "« Deja »" in p for p in problems), problems
    assert len(problems) == 2, problems


def _edit_font(styles, font_id, old, new):
    """Remplace `old` par `new` dans l'entrée `font_id` de tab5-styles.yaml seulement."""
    text = styles.read_text(encoding="utf-8")
    start = text.index(f"id: {font_id}\n")
    end = text.find("- file:", start)
    section = text[start:end]
    assert old in section, f"{old!r} absent de {font_id}"
    styles.write_text(text[:start] + section.replace(old, new, 1) + text[end:], encoding="utf-8")


def test_mdi_rule_7_catches_missing_glyph(tmp_path):
    """Le bug réel du 25/09/2026 : la cloche barrée absente de mdi_font_45."""
    tab5, entry = _firmware_copy(tmp_path)
    assert check_tab5_code_rules.mdi_glyph_coverage(tab5, entry) == []
    _edit_font(tab5 / "paquets" / "tab5-styles.yaml", "mdi_font_45", '      - "\\U000F0023"  # alarm-off\n', "")
    problems = check_tab5_code_rules.mdi_glyph_coverage(tab5, entry)
    assert any("U+F0023 absente de `mdi_font_45`" in p for p in problems), problems


def test_mdi_rule_7_catches_dead_glyph(tmp_path):
    tab5, entry = _firmware_copy(tmp_path)
    _edit_font(tab5 / "paquets" / "tab5-styles.yaml", "mdi_font_70", "    glyphs:\n", '    glyphs:\n      - "\\U000F0026"\n')
    problems = check_tab5_code_rules.mdi_glyph_coverage(tab5, entry)
    assert any("`mdi_font_70` embarque 1 glyphe(s) jamais affiché(s) : U+F0026" in p for p in problems), problems


def test_mdi_rule_7_catches_untracked_cpp_icon(tmp_path):
    """Une icône posée depuis une fonction C++ inconnue ne passe pas en silence."""
    tab5, entry = _firmware_copy(tmp_path)
    with open(tab5 / "ecran" / "tab5_cards.cpp", "a", encoding="utf-8") as f:
        f.write('\nvoid nouvelle_icone(lv_obj_t* o) {\n    lv_label_set_text(o, "\\U000F0020");\n}\n')
    problems = check_tab5_code_rules.mdi_glyph_coverage(tab5, entry)
    assert any("nouvelle_icone" in p and "MDI_CODE_TARGETS" in p for p in problems), problems


def test_palette_rule_8_catches_frozen_colors(tmp_path):
    """Règle 8 (thèmes) : une couleur posée en dur sur un widget, une couleur de jeu dans
    l'interface, un jeu qui lit la palette active, l'interface qui lit la palette sombre fixe
    ou une couleur littérale."""
    tab5, entry = _firmware_copy(tmp_path)
    assert check_tab5_code_rules.palette_colors(tab5, entry) == []
    popup = tab5 / "ui_components" / "alarm_popup.yaml"
    text = popup.read_text(encoding="utf-8")
    assert "styles: style_text_dim }" in text
    popup.write_text(text.replace("styles: style_text_dim }", "text_color: white }", 1), encoding="utf-8")
    with open(tab5 / "ui_components" / "climate_card.yaml", "a", encoding="utf-8") as f:
        f.write("\nessai:\n  - obj: { bg_color: color_marble_void }\n")
    with open(tab5 / "jeux" / "marble_game.cpp", "a", encoding="utf-8") as f:
        f.write("\nstatic uint32_t teinte() { return UIColor.TEXT_DIM; }\n")
    with open(tab5 / "ecran" / "tab5_cards.cpp", "a", encoding="utf-8") as f:
        f.write("\nstatic lv_color_t a() { return lv_color_hex(PALETTE_SOMBRE.TEXT_DIM); }\n"
                "static lv_color_t b() { return lv_color_hex(0x94A3B8); }\n")
    problems = check_tab5_code_rules.palette_colors(tab5, entry)
    assert any("alarm_popup.yaml" in p and "`text_color: white`" in p for p in problems), problems
    assert any("climate_card.yaml" in p and "`color_marble_void` est une couleur de jeu" in p for p in problems), problems
    assert any("marble_game.cpp" in p and "PALETTE_SOMBRE" in p for p in problems), problems
    assert any("tab5_cards.cpp" in p and "`PALETTE_SOMBRE` hors jeux" in p for p in problems), problems
    assert any("tab5_cards.cpp" in p and "couleur littérale" in p for p in problems), problems


def test_marble_rooms_all_traversable(capsys):
    assert check_marble_rooms.main() == 0, capsys.readouterr().out


def test_lode_levels_all_playable(capsys):
    assert check_lode_levels.main() == 0, capsys.readouterr().out


def test_arkanoid_levels_complete_and_winnable():
    assert check_arkanoid_levels.scan() == []


def test_arkanoid_guard_catches_missing_value_and_walled_brick():
    """Falsifiabilité : une valeur oubliée, puis une brique emmurée par des indestructibles."""
    text = check_arkanoid_levels.GAME.read_text(encoding="utf-8")
    manque = text.replace("    {0,1,1,1,1,1,1,1,1,1,1,0},", "    {0,1,1,1,1,1,1,1,1,1,1},", 1)
    assert any("LVL2" in p and "valeurs" in p for p in check_arkanoid_levels.scan(manque))
    # LVL1, coin haut gauche : la brique (1, 1) a un indestructible à droite et un dessous.
    emmure = text.replace(
        "    {1,1,1,1,1,1,1,1,1,1,1,1},\n    {1,1,1,1,1,1,1,1,1,1,1,1},",
        "    {1,3,1,1,1,1,1,1,1,1,1,1},\n    {3,1,1,1,1,1,1,1,1,1,1,1},", 1)
    problems = check_arkanoid_levels.scan(emmure)
    assert any("LVL1" in p and "(1, 1)" in p for p in problems), problems


def test_trivia_bank_complete():
    assert check_trivia_questions.scan() == []


def test_trivia_guard_catches_missing_and_bad_entries():
    """Falsifiabilité : une question supprimée (le C++ compilerait une entrée nulle), un leurre identique."""
    text = check_trivia_questions.BANK.read_text(encoding="utf-8")
    ligne = '    {0,0,"Quelle est la capitale de la France ?","Paris","Lyon","Marseille","Bordeaux"},\n'
    assert ligne in text
    assert any("QUESTIONS_GEO : 119 questions" in p for p in check_trivia_questions.scan(text.replace(ligne, "", 1)))
    leurre = ligne.replace('"Lyon"', '"paris"')
    assert any("leurres" in p for p in check_trivia_questions.scan(text.replace(ligne, leurre, 1)))


def test_cartographie_line_counts():
    rows = cartographie_counts.scan(cartographie_counts.CARTO.read_text(encoding="utf-8"),
                                    cartographie_counts.tracked())
    assert len(rows) > 40, "le motif ne reconnaît plus les tableaux de la cartographie"
    assert cartographie_counts.drifts(rows) == [],         "lancer `python tools/cartographie_counts.py --write`"


def test_cartographie_drift_is_detected():
    """Falsifiabilité : un compte faux de 50 % doit être signalé."""
    assert cartographie_counts.drifts([(1, "x.cpp", 150, 100)]) != []
    assert cartographie_counts.drifts([(1, "x.cpp", 110, 100)]) == []


def test_cartographie_format_entre_parentheses():
    """`| `fichier` (NL) |` (tableau sans colonne « Lignes ») est vérifié aussi depuis le
    08/10/2026 : `tab5-ha-hmi.yaml (211L)` pour 400 lignes était passé inaperçu."""
    fichiers = cartographie_counts.tracked()
    rows = cartographie_counts.scan(cartographie_counts.CARTO.read_text(encoding="utf-8"), fichiers)
    assert any(r[1] == "tab5-ha-hmi.yaml" for r in rows), "le format (NL) n'est plus reconnu"
    faux = "| `tab5-ha-hmi.yaml` (211L) | point d'entrée |\n"
    assert cartographie_counts.drifts(cartographie_counts.scan(faux, fichiers)) != []
    reecrit = cartographie_counts.write(faux, fichiers)
    assert cartographie_counts.drifts(cartographie_counts.scan(reecrit, fichiers)) == []
    assert reecrit.endswith(") | point d'entrée |\n")
