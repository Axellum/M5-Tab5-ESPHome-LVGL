# -*- coding: utf-8 -*-
"""Extinction automatique de l'écran (06/10/2026, discussion #278).

Le select « Tab5 Extinction auto de l'écran » (Tab5/paquets/tab5-ha-controls.yaml) choisit un
délai sans toucher ; un interval l'applique en éteignant le rétroéclairage comme HA.
Rien ne compile ces règles hors tablette : ce fichier relit le YAML.

- le défaut est « Jamais » (rien ne change pour qui ne choisit rien) et la table des
  délais de l'interval suit l'ordre des options (la tablette garde l'INDEX choisi) ;
- l'écran ne s'éteint jamais pendant le réveil qui sonne, l'assistant vocal, un jeu
  ou une mise à jour, ni avant la fin du démarrage ;
- le délai repart du dernier allumage, posé par `on_turn_on` du light `backlight` :
  LVGL est en pause écran éteint, sans ça un rallumage par HA ou par la tape
  laisserait une inactivité ancienne et l'écran se rééteindrait aussitôt ;
- les globals lus existent, et chaque `ota:` pose et lève `ota_en_cours`."""
import pathlib
import re

import yaml
from tests.commun import ChargeurBalisesBrutes as _Chargeur, source

REPO = pathlib.Path(__file__).resolve().parent.parent
TAB5 = REPO / "Tab5"
# En anglais, lues par HA (ADR-0070 ; « Jamais » avant le 24/10/2026).
OPTIONS = ["Never", "1 min", "2 min", "5 min", "10 min", "30 min"]


def _yaml(nom):
    return yaml.load(source(nom).read_text(encoding="utf-8"), Loader=_Chargeur)


def _select():
    return next(s for s in _yaml("tab5-ha-controls.yaml")["select"] if s.get("id") == "tab5_extinction_auto")


def _interval():
    """L'entrée d'interval dont l'action éteint le rétroéclairage."""
    for entree in _yaml("tab5-ha-controls.yaml")["interval"]:
        texte = yaml.safe_dump(entree, allow_unicode=True)
        if "light.turn_off" in texte and "tab5_extinction_auto" in texte:
            return entree
    raise AssertionError("interval de l'extinction auto introuvable dans tab5-ha-controls.yaml")


def _condition():
    entree = _interval()
    si = entree["then"][0]["if"]
    return si["condition"]["lambda"], si["then"]


def _sans_commentaires(code):
    return re.sub(r"//[^\n]*", "", code)


def test_select_options_et_defaut_jamais():
    s = _select()
    assert s["name"] == "Tab5 Extinction auto de l'écran"
    assert s["options"] == OPTIONS
    assert s["initial_option"] == "Never", "défaut : comportement d'avant inchangé"
    assert s["restore_value"] is True and s["optimistic"] is True
    assert s["entity_category"] == "config"


def test_delais_dans_l_ordre_des_options():
    code, _ = _condition()
    m = re.search(r"DELAIS_MIN\[\]\s*=\s*\{([^}]*)\}", code)
    assert m, "table DELAIS_MIN introuvable"
    delais = [int(v) for v in m.group(1).split(",")]
    attendus = [0] + [int(o.split()[0]) for o in OPTIONS[1:]]
    assert delais == attendus, f"{delais} ≠ {attendus} (options {OPTIONS})"
    assert re.search(r"\*choix\s*!=\s*0", code), "« Jamais » (index 0) ne donne aucun délai"


def test_exclusions():
    code = _sans_commentaires(_condition()[0])
    for motif, raison in [
        (r"id\(alarm_ringing\)", "réveil qui sonne"),
        (r"id\(va\)->is_running\(\)", "pipeline vocal en cours"),
        (r"id\(va_stop_armed\)", "réponse vocale pas finie"),
        (r"GameRegistry::any_open\(\)", "jeu de l'Arcade ouvert"),
        (r"id\(ota_en_cours\)", "mise à jour du firmware"),
        (r"id\(boot_complete\)", "démarrage pas fini"),
        (r"remote_values\.is_on\(\)", "écran déjà éteint"),
    ]:
        assert re.search(motif, code), f"exclusion manquante : {raison} ({motif})"


def test_eteint_comme_ha_et_compte_depuis_l_allumage():
    code, actions = _condition()
    code = _sans_commentaires(code)
    assert {"light.turn_off": "backlight"} in actions
    assert "ui_idle_ms()" in code and "id(ecran_allume_ms)" in code
    assert re.search(r"std::min\(ui_idle_ms\(\),", code), "le plus récent des deux instants"
    lumiere = next(l for l in _yaml("tab5-hardware.yaml")["light"] if l.get("id") == "backlight")
    allumage = yaml.safe_dump(lumiere["on_turn_on"], allow_unicode=True)
    assert "id(ecran_allume_ms) = millis();" in allumage
    # LVGL reprend par le script qui rallume la dalle (tab5_dalle.cpp), lancé en premier.
    assert lumiere["on_turn_on"][0] == {"script.execute": "tab5_dalle_rallumer"}
    rallumer = next(x for x in _yaml("tab5-hardware.yaml")["script"] if x["id"] == "tab5_dalle_rallumer")
    assert "lvgl.resume" in yaml.safe_dump(rallumer, allow_unicode=True)


def test_nuit_tenue_par_ha():
    """« Tab5 Nuit (écran éteint) » (16/10/2026) : tenu par HA d'après « Tab5 · night screen off », éteint au démarrage (HA le renvoie à la connexion). Allumé, 1 min sans toucher
    éteint l'écran même sur « Jamais » ou sur secteur, avec les mêmes exceptions ; l'écran
    éteint par la nuit se rallume quand elle finit."""
    s = next(s for s in _yaml("tab5-ha-controls.yaml")["switch"] if s.get("id") == "tab5_nuit_ecran")
    assert s["name"] == "Tab5 Nuit (écran éteint)"
    assert s["restore_mode"] == "ALWAYS_OFF" and s["optimistic"] is True
    fin = yaml.safe_dump(s["on_turn_off"], allow_unicode=True)
    assert "id(ecran_eteint_par_nuit)" in fin and "light.turn_on: backlight" in fin
    code, actions = _condition()
    code = _sans_commentaires(code)
    assert re.search(r"NUIT_MIN\s*=\s*1;", code)
    nuit = code.index("id(tab5_nuit_ecran).state")
    assert code.index("economie_sur_batterie()") < nuit, "la nuit passe après « sur batterie seulement »"
    assert code.index("if (!permise) return false;") < nuit, "la nuit garde les exceptions"
    assert any("id(ecran_eteint_par_nuit) = true" in str(a) for a in actions)
    ids = {g["id"]: g for g in _yaml("tab5-globals.yaml")["globals"]}
    assert ids["ecran_eteint_par_nuit"]["restore_value"] is False


def test_geste_eteindre_l_ecran():
    """« Éteindre l'écran » au choix sur un bouton (28/12/2026) : la même extinction que l'auto,
    une fois sorti de l'événement LVGL et le doigt levé (sinon l'`on_release` de la dalle le
    rallume). Joué sur la tablette virtuelle : scénario eteindre_bouton de tools/comportement/."""
    s = next(s for s in _yaml("tab5-ha-controls.yaml")["script"] if s["id"] == "tab5_ecran_eteindre")
    assert s["mode"] == "restart"
    delai, attente, si = s["then"]
    assert "delay" in delai
    assert attente == {"wait_until": {"condition": {"lambda": "return !ui_doigt_pose();"}, "timeout": "10s"}}
    for motif in (r"!ui_doigt_pose\(\)", r"remote_values\.is_on\(\)", r"!id\(alarm_ringing\)", r"!ModalRegistry::any_popup_visible\(\)"):
        assert re.search(motif, si["if"]["condition"]["lambda"]), motif
    assert si["if"]["then"][-1] == {"light.turn_off": "backlight"}
    assert any("id(tab5_nuit_ecran).state) id(ecran_eteint_par_nuit) = true" in str(a) for a in si["if"]["then"])


def test_un_doigt_pose_pendant_le_fondu_ne_commande_rien():
    """Levé écran éteint, il restait « pressé » pour LVGL en pause : oublié juste avant la pause."""
    for fichier in ("tab5-hardware.yaml", "carte-waveshare-7b.yaml"):
        lumiere = next(l for l in _yaml(fichier)["light"] if l.get("id") == "backlight")
        assert lumiere["on_turn_off"][-2:] == [{"lambda": "ui_doigt_ignorer();"}, {"lvgl.pause": None}], fichier


def test_un_toucher_rallume_toujours():
    """Aucun réglage ne coupe le rallumage au toucher : un écran éteint d'un bouton se rallume
    toujours. « Tab5 Tap-to-Wake » ne règle que la tape sur le boîtier (tab5-imu.yaml)."""
    for fichier in ("tab5-hardware.yaml", "carte-waveshare-7b.yaml"):
        dalle = next(t for t in _yaml(fichier)["touchscreen"] if t["id"] == "touch")
        assert dalle["on_release"]["then"] == [
            {"if": {"condition": {"lambda": "return !id(backlight).remote_values.is_on();"},
                    "then": [{"lambda": "ui_doigt_ignorer();"}, {"light.turn_on": "backlight"}]}}], fichier


def test_globals_declares():
    ids = {g["id"]: g for g in _yaml("tab5-globals.yaml")["globals"]}
    for nom in ("ecran_allume_ms", "ota_en_cours", "alarm_ringing", "va_stop_armed", "boot_complete"):
        assert nom in ids, f"global {nom} absent de tab5-globals.yaml"
    assert ids["ota_en_cours"].get("restore_value") is False


def test_okay_nabu_rallume_l_ecran_seulement_au_demarrage_du_pipeline():
    """« Okay Nabu » rallume l'écran éteint si l'interrupteur est allumé (défaut), et
    seulement dans la branche START_PIPELINE : ni « Stop », ni mot de réveil ignoré."""
    s = next(s for s in _yaml("tab5-ha-controls.yaml")["switch"] if s.get("id") == "tab5_ecran_okay_nabu")
    assert s["name"] == "Tab5 Rallumer l'écran à Okay Nabu"
    assert s["restore_mode"] == "RESTORE_DEFAULT_ON" and s["entity_category"] == "config"
    script = next(x for x in _yaml("tab5-assist.yaml")["script"] if x["id"] == "tab5_wake_word_dispatch")
    branches = {b["if"]["condition"]["lambda"]: b["if"]["then"] for b in script["then"] if "if" in b}
    demarre = next(v for k, v in branches.items() if "WakeWord::START_PIPELINE" in k)
    allume = demarre[0]["if"]
    assert allume["condition"] == {"and": [{"switch.is_on": "tab5_ecran_okay_nabu"},
                                           {"lambda": "return !id(backlight).remote_values.is_on();"}]}
    assert allume["then"] == [{"light.turn_on": "backlight"}]
    assert "voice_assistant.start" in demarre[1], "l'écran se rallume avant que l'écoute démarre"
    for cle, actions in branches.items():
        if "START_PIPELINE" not in cle:
            assert "tab5_ecran_okay_nabu" not in yaml.safe_dump(actions, allow_unicode=True), cle


def test_chaque_ota_pose_et_leve_ota_en_cours():
    for fichier in ("tab5-hardware.yaml", "publication-commune.yaml"):
        for ota in _yaml(fichier)["ota"]:
            for declencheur, valeur in (("on_begin", "true"), ("on_abort", "false"), ("on_error", "false")):
                actions = ota.get(declencheur) or []
                assert {"globals.set": {"id": "ota_en_cours", "value": valeur}} in actions, \
                    f"{fichier} ({ota['platform']}) : {declencheur} ne pose pas ota_en_cours à {valeur}"


def test_sur_batterie_seulement():
    """« Tab5 Extinction auto sur batterie seulement » (13/10/2026, discussion #278) :
    éteint par défaut ; allumé, sur secteur l'écran ne s'éteint pas. Le test vient après
    `ecran_veille_permise`, que le mode économie lit telle quelle."""
    s = next(s for s in _yaml("tab5-ha-controls.yaml")["switch"] if s.get("id") == "tab5_extinction_sur_batterie")
    assert s["name"] == "Tab5 Extinction auto sur batterie seulement"
    assert s["restore_mode"] == "RESTORE_DEFAULT_OFF" and s["entity_category"] == "config"
    code = _sans_commentaires(_condition()[0])
    # Sur secteur : aucun délai du select (la nuit peut en redonner un, test_nuit_tenue_par_ha).
    garde = re.search(r"id\(tab5_extinction_sur_batterie\)\.state\s*&&\s*!economie_sur_batterie\(\)\)\s*delai_min\s*=\s*0;", code)
    assert garde, "garde « sur batterie seulement » absente de l'extinction auto"
    assert code.index("id(ecran_veille_permise) = permise") < garde.start()
