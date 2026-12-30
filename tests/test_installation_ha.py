# -*- coding: utf-8 -*-
"""Job « installation dans un HA neuf » (.github/workflows/installation-ha.yml) : ce qui se
vérifie sans conteneur ni tablette.

- preparer_config.py écrit une installation complète : configuration.yaml avec la ligne des
  packages de docs/installation.md, TOUS les packages publics tels quels (ADR-0024 : aucun
  placeholder, aucun `!secret`), le blueprint tel quel ; les optionnels seulement sur demande ;
- chaque entité `…tab5_…` que lisent les packages est définie par un package (listes
  « Tab5 · … », miroirs, capteurs) : son entity_id vient de son NOM, une faute ne se
  verrait qu'à l'exécution ;
- les entrées données au blueprint par verifier_installation.py en sont bien des entrées, et la
  chaîne « Zones masquées » attendue est celle que la tablette écrira ;
- la tablette virtuelle porte le nom de la vraie (préfixe des actions des packages) ;
- les fonctions pures de verifier_installation.py (clé, traces, horodatages)."""
import json
import os
import re
import sys
from pathlib import Path

import pytest
import yaml
from tests.commun import ChargeurSansBalises as _Chargeur, lire as _lire

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))

import preparer_config as preparer  # noqa: E402
import verifier_installation as verifier  # noqa: E402


def test_preparer_ecrit_une_installation_complete(tmp_path):
    sortie = tmp_path / "config"
    preparer.preparer(sortie)
    config = (sortie / "configuration.yaml").read_text(encoding="utf-8")
    assert "packages: !include_dir_named packages" in config  # docs/installation.md, étape 4
    assert "automation: !include automations.yaml" in config  # l'API des automatisations écrit là
    publics = sorted(p.name for p in (preparer.HA_DIR / "packages").glob("*.yaml"))
    installes = sorted(p.name for p in (sortie / "packages").glob("*.yaml"))
    assert installes == sorted(publics + ["ci_donnees_test.yaml"])
    for source in (preparer.HA_DIR / "packages").glob("*.yaml"):
        assert (sortie / "packages" / source.name).read_bytes() == source.read_bytes(), source.name
    assert (sortie / "custom_templates" / "tab5_calendar.jinja").exists()
    # La fausse intégration Vigie : son domaine, et le fichier de panne que pose le vérificateur.
    vigie = sortie / "custom_components" / "vigie"
    assert json.loads((vigie / "manifest.json").read_text(encoding="utf-8"))["domain"] == "vigie"
    assert f'PANNE = "{Path(verifier.PANNE_VIGIE).name}"' in (vigie / "__init__.py").read_text(encoding="utf-8")
    # Le package que le vérificateur retire avant ce redémarrage.
    assert f"/config/{(sortie / 'packages' / 'ci_donnees_test.yaml').relative_to(sortie).as_posix()}" == verifier.DONNEES_TEST
    copie = sortie / "blueprints" / "automation" / preparer.CHEMIN_BLUEPRINT
    assert copie.read_bytes() == preparer.BLUEPRINT.read_bytes()
    assert (sortie / "automations.yaml").read_text(encoding="utf-8").strip() == "[]"
    # Package optionnel (volet à course simulée) : pas par défaut, le volet choisi dans
    # sa liste passerait par son script (variables volet_suivi, volet_par_package).
    assert not (sortie / "packages" / "volet_serre_tracking.yaml").exists()


def test_preparer_avec_les_optionnels(tmp_path):
    sortie = tmp_path / "config"
    preparer.preparer(sortie, optionnels=True)
    for source in (preparer.HA_DIR / "optionnel").glob("*.yaml"):
        assert (sortie / "packages" / source.name).read_bytes() == source.read_bytes()


def test_installation_sans_rien_remplir(tmp_path):
    """ADR-0024 : ni placeholder ni `!secret` dans ce qu'on installe. Un `!secret` sans
    sa ligne dans secrets.yaml fait refuser à HA TOUTE sa configuration (tab5_tv.yaml,
    vu par le job le 28/09/2026) ; un placeholder ferait charger une entité « VOTRE_… »."""
    sortie = tmp_path / "config"
    preparer.preparer(sortie, optionnels=True)
    restes, secrets = [], []
    for fichier in list((sortie / "packages").glob("*.yaml")) + list((sortie / "custom_templates").iterdir()):
        for n, ligne in enumerate(fichier.read_text(encoding="utf-8").splitlines(), 1):
            code = ligne.split("#", 1)[0] if fichier.suffix == ".yaml" else ligne
            if "VOTRE_" in code:
                restes.append(f"{fichier.name}:{n}")
            if re.search(r"!secret\b", code):
                secrets.append(f"{fichier.name}:{n}")
    assert not restes, f"placeholders : {restes[:10]}"
    assert not secrets, f"!secret : {secrets[:10]}"
    assert "tab5" not in (sortie / "secrets.yaml").read_text(encoding="utf-8")


def test_donnees_de_test_et_configuration_se_lisent():
    for nom in ("donnees_test.yaml", "configuration.yaml"):
        yaml.load(_lire("tools", "installation_ha", nom), Loader=_Chargeur)


def _slug(nom: str) -> str:
    """entity_id tiré d'un nom par Home Assistant (util.slugify : accents retirés,
    ponctuation en « _ »)."""
    import unicodedata

    texte = unicodedata.normalize("NFKD", nom).encode("ascii", "ignore").decode().lower()
    return re.sub(r"[^a-z0-9]+", "_", texte).strip("_")


def _definies() -> set[str]:
    """entity_id des entités définies par les packages et les optionnels."""
    definies = set()
    fichiers = sorted((preparer.HA_DIR / "packages").glob("*.yaml")) + sorted((preparer.HA_DIR / "optionnel").glob("*.yaml"))
    for fichier in fichiers:
        paquet = yaml.load(fichier.read_text(encoding="utf-8"), Loader=_Chargeur) or {}
        for domaine in ("input_text", "input_select", "input_boolean", "script", "rest_command"):
            definies |= {f"{domaine}.{cle}" for cle in (paquet.get(domaine) or {})}
        for bloc in paquet.get("template") or []:
            for domaine in ("sensor", "binary_sensor", "select", "weather", "number"):
                for entite in bloc.get(domaine) or []:
                    # default_entity_id fixe l'entity_id (noms bilingues, 29/09/2026) ;
                    # sans lui, HA le tire du nom.
                    fixe = entite.get("default_entity_id")
                    if fixe:
                        assert fixe.split(".", 1)[0] == domaine, fixe
                    definies.add(fixe or f"{domaine}.{_slug(entite['name'])}")
    return definies


def test_entites_modeles_fixent_leur_entity_id():
    """Chaque entité modèle des packages fixe son entity_id par default_entity_id : sans lui,
    une installation neuve le tirerait du NOM, et les packages, le blueprint et le tableau
    de bord ne la trouveraient plus. Depuis le 24/10/2026, les noms sont en anglais
    (« Tab5 · work calendar ») et les entity_id d'avant restent (décision d'Axel : noms et
    options en anglais, identifiants gardés) : aucun ne dérive plus de son nom."""
    fichiers = sorted((preparer.HA_DIR / "packages").glob("*.yaml")) + sorted((preparer.HA_DIR / "optionnel").glob("*.yaml"))
    fixes = {}
    for fichier in fichiers:
        paquet = yaml.load(fichier.read_text(encoding="utf-8"), Loader=_Chargeur) or {}
        for bloc in paquet.get("template") or []:
            for domaine, entites in bloc.items():
                if not isinstance(entites, list):
                    continue
                for entite in entites:
                    if isinstance(entite, dict) and "name" in entite:
                        assert entite.get("default_entity_id"), f"{fichier.name} : {entite['name']}"
                        fixes[entite["default_entity_id"]] = entite["name"]
    # Des entity_id d'avant, lus partout, aux noms anglais.
    assert fixes["select.tab5_agenda_de_travail"] == "Tab5 · work calendar"
    assert fixes["sensor.tab5_signature_du_froid"] == "Tab5 · cold storage signature"
    assert fixes["sensor.tab5_pluie_dans_l_heure"] == "Tab5 Rain in the next hour"
    assert {"select.tab5_agenda_de_travail", "select.tab5_source_des_previsions", "select.tab5_tv_samsung",
            "select.tab5_telephone", "select.tab5_capteur_de_presence", "sensor.tab5_tablette",
            "sensor.tab5_meteo", "sensor.tab5_vigilance", "binary_sensor.tab5_connectee",
            "select.tab5_agenda_des_vacances_scolaires", "select.tab5_pipeline_de_discussion"} <= set(fixes)


def test_entites_tab5_lues_sont_definies():
    """Les packages se lisent entre eux par entity_id (listes « Tab5 · … », miroirs de
    tab5_reglages.yaml, capteurs météo). Celui d'un modèle vient de son NOM : une faute
    (« select.tab5_agenda_travail » pour « Tab5 · work calendar ») ne se verrait
    qu'à l'exécution, en silence."""
    definies = _definies()
    fichiers = sorted((preparer.HA_DIR / "packages").glob("*.yaml")) + sorted((preparer.HA_DIR / "optionnel").glob("*.yaml"))
    lues = set()
    for fichier in fichiers:
        # Hors commentaires YAML (ils citent d'anciens noms, pour mémoire).
        texte = "\n".join(ligne for ligne in fichier.read_text(encoding="utf-8").splitlines()
                          if not ligne.lstrip().startswith("#"))
        lues |= set(re.findall(r"\b((?:sensor|binary_sensor|select|input_text|input_select|input_boolean)\.tab5_[a-z0-9_]+)", texte))
    assert lues, "aucune entité tab5_ lue"
    assert not lues - definies, sorted(lues - definies)
    assert set(verifier.SOURCES) <= definies
    assert {e for e, _ in verifier.DEDUITS} <= definies


def test_entrees_du_blueprint_et_zones_attendues():
    blueprint = yaml.load(_lire("HomeAssistant_Config", "blueprints", "automation", "tab5",
                                "tab5_emplacements.yaml"), Loader=_Chargeur)
    entrees = {}
    for section in blueprint["blueprint"]["input"].values():
        entrees.update(section.get("input", {}))
    choisies = verifier.entrees_blueprint()
    assert set(choisies) <= set(entrees), set(choisies) - set(entrees)
    # Zones de l'écran (cles_zones du blueprint) : une zone est absente si son entrée
    # n'est pas choisie. Nom de l'entrée → clé de zone.
    vers_zone = {"salon_temperature": "salon", "serre_temperature": "serre", "agenda_travail": "planning"}
    presentes = {vers_zone.get(e, e) for e in choisies}
    # « discussion » n'est pas une entrée (29/09/2026) : absente quand la liste « Tab5 · chat pipeline » vaut « Aucun », présente sans cette liste. Tant qu'aucun
    # package ne la définit, le HA neuf du job ne l'a pas : la zone reste. Une fois la
    # liste livrée, un HA neuf n'a choisi aucun pipeline (« Aucun ») : ZONES_ABSENTES de
    # verifier_installation.py doit alors finir par « discussion ».
    if "select.tab5_pipeline_de_discussion" not in _definies():
        presentes.add("discussion")
    # « meteo » non plus (27/12/2026) : le HA neuf du job a une entité météo.
    presentes.add("meteo")
    kcles = re.search(r"kCles\[kNbZones\] = \{(.*?)\};", _lire("Tab5", "ecran", "tab5_zones.cpp"), re.S).group(1)
    ordre = re.findall(r'"(\w+)"', kcles)
    assert ordre == blueprint["variables"]["cles_zones"]
    assert verifier.ZONES_ABSENTES == ", ".join(z for z in ordre if z not in presentes)


def test_pieces_du_job_et_protocole():
    """Pièces (ADR-0023) : le job configure au moins deux pièces, la pièce 1 vide (accueil
    depuis les entrées 3.x), et lit le protocole comme le blueprint."""
    remplies = [k for k, v in verifier.PIECES.items() if k.endswith("_tuiles") and v]
    assert len(remplies) >= 2 and "piece_1_tuiles" not in verifier.PIECES
    assert any(len(v) > 5 for k, v in verifier.PIECES.items() if k.endswith("_tuiles")), "la limite de 5 est éprouvée"
    blueprint = yaml.load(_lire("HomeAssistant_Config", "blueprints", "automation", "tab5",
                                "tab5_emplacements.yaml"), Loader=_Chargeur)
    assert verifier.TYPES_PAR_DOMAINE == blueprint["variables"]["types_par_domaine"]
    assert verifier.icones_du_blueprint(_lire("HomeAssistant_Config", "blueprints", "automation", "tab5",
                                              "tab5_emplacements.yaml")) == blueprint["variables"]["icones_mdi"]
    for version, attendu in (("3.1.0 (ESPHome 2026.9.0)", 1), ("3.2.0-rendu (ESPHome 2026.9.0)", 2),
                             ("rendu (ESPHome 2026.9.0)", 1), (None, 1), ("3.10.0", 2)):
        assert verifier.protocole_de(version) == attendu, version
    cles = [c for c, _ in verifier.tuiles_attendues()]
    # ADR-0066 : la sixième place (t15) et les clés à lettre (t5a) partent ; une pièce
    # au-delà du nombre de pièces, jamais.
    assert cles[:5] == ["t00", "t01", "t02", "t03", "t04"] and {"t15", "t59", "t5a"} <= set(cles)
    nombre = verifier.nombre_de_pieces()
    assert 5 < nombre < 10 and verifier.PIECES.get(f"piece_{nombre + 1}_tuiles"), "une pièce au-delà du nombre"
    assert not [c for c in cles if int(c[1]) >= nombre]


def test_ce_que_le_job_attend_est_ce_que_calcule_le_blueprint():
    """Le blueprint, rendu ici (tests/test_tuiles_blueprint.py) avec les entrées du job
    et des états imitant l'intégration demo, donne exactement ce que
    verifier_installation.py attend : un écart se voit avant la CI."""
    sys.path.insert(0, os.path.join(REPO, "tests"))
    import test_tuiles_blueprint as tuiles

    attributs = {
        "light.kitchen_lights": {"supported_color_modes": ["color_temp", "hs"]},
        "light.office_rgbw_lights": {"supported_color_modes": ["rgbw"]},
        "light.bed_light": {"supported_color_modes": ["color_temp", "hs"]},
        "light.ceiling_lights": {"supported_color_modes": ["color_temp", "hs"]},
        "sensor.outside_temperature": {"unit_of_measurement": "°C", "device_class": "temperature"},
        "sensor.serre_ci_temperature": {"unit_of_measurement": "°C", "device_class": "temperature"},
        "sensor.telephone_ci_batterie": {"unit_of_measurement": "%", "device_class": "battery"},
        "binary_sensor.movement_backyard": {"device_class": "motion"},
    }
    etats = []
    for entite in verifier.entites_de_test():
        nom = entite.split(".", 1)[1].replace("_", " ").title()
        etats.append(tuiles.Etat(entite, "on", friendly_name=nom, **attributs.get(entite, {})))
    passage = tuiles.Passage(verifier.entrees_blueprint(), etats, {"id": "connexion"},
                             tuiles._tablette("rendu (ESPHome 2026.9.0)"))
    assert passage["protocole"] == 1
    definitions = passage.definitions()
    icones = verifier.icones_du_blueprint(_lire("HomeAssistant_Config", "blueprints", "automation", "tab5",
                                                "tab5_emplacements.yaml"))
    assert verifier.juger_definitions(definitions, icones) == []
    etats_tuiles = verifier.entrees_de(passage.etats_tuiles())
    assert [e[0] for e in etats_tuiles] == [c for c, _ in verifier.tuiles_attendues() + verifier.rangee_attendue()]
    # Rangée sous l'horloge (ADR-0031) : le bouton (action) sauté, quatre au plus, ligne 2 vide ;
    # panneau Ok Nabu (ADR-0041) : sa ligne 2 seule.
    assert verifier.rangee_attendue() == [("h00", "cap"), ("h01", "cap"), ("h02", "bin"), ("h03", "bin"),
                                          ("h20", "cap"), ("n10", "cap"), ("n11", "bin")]
    assert "np|-;nd|24;n10|cap|" in definitions
    assert verifier.juger_definitions(definitions.replace("np|-;", "np|0;"), icones)
    # Tuile − / + (ADR-0033) : la clim du blueprint et la serrure sautées, la vanne liée à sa
    # sixième place (t15, ADR-0066).
    assert [(r["cle"], r["e"]) for r in passage["reglables"]] == [
        ("r0", "media_player.living_room"), ("r1", "light.ceiling_lights"), ("r2", "climate.heatpump"),
        ("r3", "cover.kitchen_window"), ("r4", "valve.front_garden")]
    assert verifier.juger_definitions(definitions.replace("|t20|", "|t21|"), icones)
    # Clim de tuile (ADR-0027) : ses clés cr/ce, pas celles de la clim du blueprint.
    reglages, clims = passage["reglages_tuiles"], passage["etats_clims"]
    assert verifier.juger_clims(reglages, clims) == []
    assert (verifier.CLIM_DE_TUILE, "cli") in verifier.tuiles_attendues()
    assert verifier.EMPLACEMENTS["clim"] not in [t["e"] for t in passage["tuiles_clim"]]
    # Et le juge voit un écart.
    assert verifier.juger_definitions(definitions.replace("|Lights;", "|Kitchen Lights;"), icones)
    assert verifier.juger_clims(reglages.replace("cr24", "cr14"), clims)
    assert verifier.juger_clims(reglages, "")
    assert verifier.juger_clims(reglages.replace("|°C|", "|C|"), clims)


def test_trace_variables_et_appels():
    trace = {"trace": {
        "trigger/0": [{"path": "trigger/0", "changed_variables": {"tuiles": [], "protocole": 1}}],
        "action/2/then/0": [{"path": "action/2/then/0", "changed_variables": {"definitions": "p0|;"}}],
        "action/1/default/0/then/0": [{"path": "x", "result": {"params": {
            "domain": "esphome", "service": "tab5_ha_hmi_tab5_maj_emplacements",
            "service_data": {"payload": "tv|on|nan;"}, "target": {}}, "running_script": False}}],
    }}
    assert verifier.variables_de_trace(trace) == {"tuiles": [], "protocole": 1, "definitions": "p0|;"}
    assert [a["service"] for a in verifier.appels_de_trace(trace)] == ["tab5_ha_hmi_tab5_maj_emplacements"]
    assert verifier.entrees_de("p0|Salon;t00|lum||dc||Lampe;") == [["p0", "Salon"], ["t00", "lum", "", "dc", "", "Lampe"]]


def test_passage_de_la_meteo_reconnu_a_son_declencheur():
    """Le blueprint a deux déclencheurs sur automation_reloaded : rechargement (poussée,
    doit aboutir) et meteo_rechargement (section « Météo », arrêté aux conditions quand il
    n'y a rien à écrire). Seul le second est excusé par juger_passages ; les identifiants
    sont ceux du blueprint."""
    def trace(id_):
        return {"trace": {"trigger/0": [{"path": "trigger/0", "changed_variables": {
            "trigger": {"id": id_, "platform": "event", "description": "event 'automation_reloaded'"}}}]}}

    assert verifier.declencheur_meteo(trace("meteo_rechargement"))
    assert not verifier.declencheur_meteo(trace("rechargement"))
    assert not verifier.declencheur_meteo({"trace": {}})
    blueprint = yaml.load(_lire("HomeAssistant_Config", "blueprints", "automation", "tab5",
                                "tab5_emplacements.yaml"), Loader=_Chargeur)
    ids = [t["id"] for t in blueprint["triggers"]]
    assert {i for i in ids if i.startswith("meteo_")} == set(blueprint["variables"]["meteo_declencheurs"])
    assert "rechargement" in ids and not any(verifier.declencheur_meteo(trace(i)) for i in ids
                                             if i not in blueprint["variables"]["meteo_declencheurs"])


def test_la_tablette_virtuelle_porte_le_nom_de_la_vraie():
    tablette = _lire("tab5-ha-hmi.yaml")
    # Les défauts de `tab5_nom` et `tab5_nom_affiche` (ADR-0063) : le nom livré.
    nom = re.search(r"^  name: \$\{ tab5_nom \| default\('([^']+)'\) \}$", tablette, re.M).group(1)
    affiche = re.search(r"^  friendly_name: \$\{ tab5_nom_affiche \| default\('([^']+)'\) \}$", tablette, re.M).group(1)
    workflow = _lire(".github", "workflows", "installation-ha.yml")
    assert f'-s rendu_nom {nom} -s rendu_nom_affiche "{affiche}"' in workflow
    assert f".esphome/build/{nom} " in workflow
    assert "name: ${rendu_nom}" in _lire("tab5-rendu-host.yaml")
    assert verifier.PREFIXE_ACTIONS == nom.replace("-", "_")
    assert verifier.PREFIXE_ENTITES == re.sub(r"\W+", "_", affiche.lower())
    # Le préfixe d'une tablette sans capteur « Préfixe des actions » (tab5_prefixe,
    # ADR-0063) et le défaut du blueprint.
    assert f"'{verifier.PREFIXE_ACTIONS}'" in _lire("HomeAssistant_Config", "custom_templates", "tab5_tablette.jinja")
    assert f"default: {verifier.PREFIXE_ACTIONS}" in _lire(
        "HomeAssistant_Config", "blueprints", "automation", "tab5", "tab5_emplacements.yaml")


def test_memes_chemins_sur_main_et_en_pr():
    workflow = yaml.safe_load(_lire(".github", "workflows", "installation-ha.yml"))
    declencheurs = workflow.get("on") or workflow[True]  # « on » lu comme un booléen
    assert declencheurs["push"]["paths"] == declencheurs["pull_request"]["paths"]
    assert "tools/installation_ha/**" in declencheurs["pull_request"]["paths"]


def test_plus_d_option_actions_ha():
    """ADR-0025 : « Autoriser l'appareil à effectuer des actions Home Assistant » n'est plus
    une étape. La CI ne la coche plus (et vérifie qu'elle reste décochée) ; le guide ne la
    donne plus comme étape ; les demandes de la tablette sont exercées de bout en bout,
    et leurs fichiers relancent le job."""
    verif = _lire("tools", "installation_ha", "verifier_installation.py")
    assert '"allow_service_calls": True' not in verif and "verifier_option_decochee(" in verif
    assert "demandes_de_la_tablette(ha, ws, rapport)" in verif
    guide = _lire("docs", "installation.md") + "".join(
        _lire("docs", "installation", f) for f in sorted(os.listdir(os.path.join(REPO, "docs", "installation"))))
    for etape in ("**Allow Home Assistant actions**", "**Autoriser les actions Home Assistant**"):
        assert etape not in guide, etape
    # Les événements écoutés par le vérificateur sont bien émis par le firmware.
    for evt in (verifier.EVT_MOIS, verifier.EVT_MAJ_ECRAN, verifier.EVT_REDEMARRAGE):
        assert f"event: {evt}" in "".join(_lire(*c) for c in (
            ("Tab5", "paquets", "tab5-calendar.yaml"), ("Tab5", "ui_components", "console_sys.yaml")))
    assert f"id: {verifier.ID_EVENEMENTS}" in _lire("HomeAssistant_Config", "packages", "tab5_evenements.yaml")
    assert verifier.SELECT_ECRAN.endswith("_aller_a_l_ecran")
    assert "name: \"Aller à l'écran\"" in _lire("Tab5", "paquets", "tab5-navigation.yaml")
    chemins = yaml.safe_load(_lire(".github", "workflows", "installation-ha.yml"))
    chemins = (chemins.get("on") or chemins[True])["pull_request"]["paths"]
    for fichier in ("Tab5/paquets/tab5-alarm.yaml", "Tab5/paquets/tab5-assist.yaml", "Tab5/paquets/tab5-calendar.yaml",
                    "Tab5/paquets/tab5-navigation.yaml", "Tab5/ui_components/console_sys.yaml"):
        assert fichier in chemins, fichier


def test_fonctions_pures():
    assert verifier.longueur_cle("") == 0
    assert verifier.longueur_cle("pas de la base64 !") == 0
    assert verifier.longueur_cle("A" * 43 + "=") == 32
    contenu = {"data": {"entries": [{"entry_id": "a", "domain": "demo"}, {"entry_id": "b", "domain": "esphome"}]}}
    assert verifier.entree_esphome(contenu, "b")["domain"] == "esphome"
    assert verifier.entree_esphome(contenu, "c") is None
    assert verifier.horodatage("2026-09-28T08:00:00+00:00") == 1790582400.0
    assert verifier.horodatage(None) == 0.0
    trace = {"trace": {"action/0": [{"path": "action/0"}],
                       "action/1": [{"path": "action/1", "error": "Action esphome.x not found"}]}}
    assert verifier.erreurs_de_trace(trace) == ["action/1 : Action esphome.x not found"]
    assert verifier.erreurs_de_trace({"error": "boum", "trace": {}}) == ["passage : boum"]



def test_journal_de_ha():
    journal = (
        "s6-rc: info: service legacy-services successfully started\n"
        "\x1b[31m2026-09-28 11:17:49.794 ERROR (MainThread) [homeassistant.components.script.tab5_push_alertes] "
        "Tab5 — pousser: Error executing script. Service not found for call_service at pos 1\x1b[0m\n"
        "2026-09-28 11:17:50.000 WARNING (MainThread) [homeassistant.components.automation] Error evaluating condition:\n"
        "  In 'state' condition: unknown entity binary_sensor.m5stack_tab5_home_assistant_hmi_ha_api_status\n"
        "2026-09-28 11:17:51.000 WARNING (MainThread) [homeassistant.helpers.translation] Invalid domain demo.weather\n"
    )
    entrees = verifier.lignes_du_journal(journal)
    assert [e["niveau"] for e in entrees] == ["ERROR", "WARNING", "WARNING"]
    assert entrees[0]["quand"] == 1790587069.794  # 09:17:49.794 UTC (heure d'été de Paris)
    assert "unknown entity" in entrees[1]["message"]
    assert [verifier.concerne_le_tab5(e) for e in entrees] == [True, True, False]


def test_journal_de_ha_2026_11_heure_avec_decalage():
    """HA 2026.11.0 écrit « 2026-11-09 11:53:12.873+01:00 ERROR (MainThread) … » : l'ancien motif ne
    reconnaissait aucune ligne (CI du 09/11/2026, « journal HA illisible : 0 ligne reconnue »)."""
    import datetime as dt
    journal = (
        "\x1b[31m2026-11-09 11:53:12.873+01:00 ERROR (MainThread) [habluetooth.manager] Missing permissions\x1b[0m\n"
        "2026-11-09 11:53:14.412+01:00 WARNING (MainThread) [homeassistant.components.esphome.manager] "
        "Can't connect to ESPHome API for tab5-ha-hmi:\n"
        "  detail sur la ligne suivante\n"
        "2026-11-09 10:53:15.000Z INFO (MainThread) [homeassistant.components.esphome] heure en UTC\n"
    )
    entrees = verifier.lignes_du_journal(journal)
    assert [e["niveau"] for e in entrees] == ["ERROR", "WARNING", "INFO"]
    assert [e["logger"] for e in entrees][1:] == ["homeassistant.components.esphome.manager",
                                                  "homeassistant.components.esphome"]
    utc = dt.timezone.utc
    assert entrees[0]["quand"] == dt.datetime(2026, 11, 9, 10, 53, 12, 873000, tzinfo=utc).timestamp()
    assert entrees[2]["quand"] == dt.datetime(2026, 11, 9, 10, 53, 15, tzinfo=utc).timestamp()
    assert "detail sur la ligne suivante" in entrees[1]["message"]


def test_classer_le_journal():
    """Erreur Tab5 : fautive avant comme après la connexion (défaut 3 du 28/09/2026 :
    les poussées attendent la tablette), sauf « Not connected » pendant une déconnexion
    voulue ; avertissements : rapportés."""
    def e(quand, niveau, message):
        return {"quand": quand, "niveau": niveau, "logger": "homeassistant.components.script.tab5_x",
                "message": message}
    entrees = [
        e(10, "ERROR", "Action esphome.tab5_ha_hmi_y not found"),           # avant : fautive
        e(20, "WARNING", "Can't connect to ESPHome API for tab5-ha-hmi"),    # avant : rapportée
        e(120, "ERROR", "Failed … tab5_maj_rdv_prochains: Not connected to tab5-ha-hmi"),  # pendant : rapportée
        e(130, "WARNING", "Already running"),                                # avertissement : rapporté
        e(200, "ERROR", "Failed … Not connected to tab5-ha-hmi"),            # hors fenêtre : fautive
        e(210, "ERROR", "Error rendering"),                                  # fautive
        {"quand": 220, "niveau": "ERROR", "logger": "homeassistant.helpers.translation", "message": "demo"},
    ]
    fautives, groupes, autres = verifier.classer_journal(entrees, connexion=100, deconnexions=[(115, 125)])
    assert len(fautives) == 3
    assert "(avant la connexion)" in fautives[0] and "not found" in fautives[0]
    assert "Not connected" in fautives[1] and "Error rendering" in fautives[2]
    assert sorted(m for m, *_ in groupes) == ["après la connexion", "avant la connexion",
                                              "pendant une déconnexion voulue de la tablette"]
    assert autres == 1


_URL_OPEN_METEO = ("https://api.open-meteo.com/v1/forecast?latitude=32.87&longitude=117.23"
                   "&minutely_15=precipitation&forecast_minutely_15=6&timeformat=unixtime")
_URL_VIGIE = "https://vigie.auxfilsdesidees.fr/v1/point?lat=32.87&lon=117.23"


def test_appels_sans_reponse():
    """CI de main du 23/11/2026 : Open-Meteo muet depuis le runner (« Timeout when calling
    resource », HA 2026.10.4). Délai dépassé, erreur réseau, HTTP 429 ou 5xx comptent ; un 400
    (URL fausse, notre faute), un autre service ou une ligne d'avant le contrôle, non. Chaque
    source est jugée par son hôte : un Vigie muet ne compte pas pour Open-Meteo."""
    import datetime as dt
    url = _URL_OPEN_METEO
    prefixe = ("ERROR (MainThread) [homeassistant.helpers.script.trigger_update_coordinator] Trigger Update "
               "Coordinator: If at step 2: Error executing script. Error for call_service at pos 1: ")
    journal = (
        f'\x1b[31m2026-11-23 07:43:59.150 {prefixe}Timeout when calling resource "{url}"\x1b[0m\n'
        f'2026-11-23 07:44:46.841+01:00 {prefixe}Client error occurred when calling resource "{url}"\n'
        f"2026-11-23 07:45:00.000 WARNING (MainThread) [homeassistant.components.rest_command] "
        f"Error. Url: {url}. Status code 503. Payload: b''\n"
        f"2026-11-23 07:45:01.000 WARNING (MainThread) [homeassistant.components.rest_command] "
        f"Error. Url: {url}. Status code 429. Payload: b''\n"
        f"2026-11-23 07:45:02.000 WARNING (MainThread) [homeassistant.components.rest_command] "
        f"Error. Url: {url}. Status code 400. Payload: b''\n"
        f'2026-11-23 07:45:03.000 {prefixe}Timeout when calling resource "https://api.met.no/weatherapi/nowcast/2.0/complete"\n'
        f'2026-11-23 07:45:04.000 {prefixe}Timeout when calling resource "{_URL_VIGIE}"\n'
    )
    entrees = verifier.lignes_du_journal(journal)
    assert len(entrees) == 7
    om, vigie = "api.open-meteo.com", "vigie.auxfilsdesidees.fr"
    assert verifier.appels_sans_reponse(entrees, 0, om) == (4, url)
    # 07:43:59 à Paris (heure d'hiver) = 06:43:59 UTC : avant le contrôle, ne compte pas.
    depuis = dt.datetime(2026, 11, 23, 6, 44, tzinfo=dt.timezone.utc).timestamp()
    assert verifier.appels_sans_reponse(entrees, depuis, om) == (3, url)
    assert verifier.appels_sans_reponse(entrees[4:6], 0, om) == (0, None)
    assert verifier.appels_sans_reponse(entrees, 0, vigie) == (1, _URL_VIGIE)


def test_sources_de_pluie_essayees_en_vrai():
    """La CI essaie d'abord Vigie, la source d'un HA sans Météo-France (ADR-0084), puis
    Open-Meteo ; chaque hôte jugé « muet » est bien celui qu'appelle rest_command.tab5_pluie."""
    assert [s for s, _ in verifier.PLUIES_SANS_CLE] == ["Vigie", "Open-Meteo"]
    url = yaml.load(_lire("HomeAssistant_Config", "packages", "tab5_meteo_sources.yaml"),
                    Loader=_Chargeur)["rest_command"]["tab5_pluie"]["url"]
    for source, hote in verifier.PLUIES_SANS_CLE:
        assert f"https://{hote}/" in url, (source, hote)


def test_pluie_sans_cle_essais_puis_non_jugee(monkeypatch):
    """verifier_pluie_sans_cle avec un faux HA, sur Vigie : relevé au 2e essai = réussi ;
    service muet d'après le journal de HA = « non jugé », le job reste vert ; pas de relevé
    alors que le service a répondu (un autre hôte muet ne compte pas), ou relevé lu avec de
    fausses barres = échec."""
    import asyncio
    import time

    source, hote = "Vigie", "vigie.auxfilsdesidees.fr"
    barres = "".join(f"{i}|0;" for i in range(9))
    sec = {"state": "@0,0", "attributes": {"source": source, "barres": barres}}
    vide = {"state": "@-1,0", "attributes": {"source": source, "barres": barres}}
    muet = [{"quand": time.time() + 60, "niveau": "ERROR", "logger": "x",
             "message": f'Timeout when calling resource "{_URL_VIGIE}"'}]
    autre_muet = [{"quand": time.time() + 60, "niveau": "ERROR", "logger": "x",
                   "message": f'Timeout when calling resource "{_URL_OPEN_METEO}"'}]

    class FauxHA:
        def __init__(self):
            self.choix: list[str] = []

        async def etats(self):
            return {"sensor.tab5_pluie_dans_l_heure": {"state": "@1,5"}}

        async def post(self, chemin, donnees=None):
            if chemin.endswith("/select_option"):
                self.choix.append(donnees["option"])

    async def sans_pause(_):
        return None

    async def retour(*_):
        return "@1,5"

    sondes: list[str] = []

    async def sonder(url):
        sondes.append(url)
        return "TimeoutError après 15 s"

    monkeypatch.setattr(verifier.asyncio, "sleep", sans_pause)
    monkeypatch.setattr(verifier, "attendre_attribut", retour)
    monkeypatch.setattr(verifier, "sonder", sonder)

    def jouer(releves, journal):
        suite = iter(releves)

        async def attendre(_ha, _source, _delai):
            return next(suite)

        async def lire(_ha):
            return journal

        monkeypatch.setattr(verifier, "attendre_releve_pluie", attendre)
        monkeypatch.setattr(verifier, "lire_journal", lire)
        ha, rapport = FauxHA(), verifier.Rapport()
        asyncio.run(verifier.verifier_pluie_sans_cle(ha, rapport, source, hote))
        return ha.choix, rapport

    choix, rapport = jouer([vide, sec], [])
    assert choix == ["Vigie", "None", "Vigie", "Météo-France"]
    assert rapport.lignes[0] == (True, "pluie « Vigie » (rest_command, sans clé) : relevé @0,0, 9 barres "
                                       "(essai 2 sur 3)")
    assert rapport.reussi

    choix, rapport = jouer([vide, vide, vide], muet)
    assert choix == ["Vigie", "None", "Vigie", "None", "Vigie", "Météo-France"]
    assert rapport.lignes[0][0] is None and "NON JUGÉE" in rapport.lignes[0][1]
    assert "1 appel(s)" in rapport.lignes[0][1] and "3 essais" in rapport.lignes[0][1]
    assert sondes == [_URL_VIGIE] and "TimeoutError" in rapport.lignes[0][1]
    assert rapport.reussi

    # Vigie muette mais son repli Open-Meteo (ADR-0085) a rempli la carte : ce relevé n'est
    # pas celui de Vigie (3 essais quand même), non jugée, et le message dit que le repli a servi.
    repli = {"state": "@0,0", "attributes": {"source": "Open-Meteo", "barres": barres}}
    choix, rapport = jouer([repli, repli, repli], muet)
    assert choix == ["Vigie", "None", "Vigie", "None", "Vigie", "Météo-France"]
    assert rapport.lignes[0][0] is None and "NON JUGÉE" in rapport.lignes[0][1]
    assert "le repli Open-Meteo a pris le relais : relevé @0,0, 9 barres" in rapport.lignes[0][1]
    assert rapport.reussi
    # Repli servi alors que Vigie a répondu (aucune trace au journal) : la lecture de Vigie est à revoir.
    choix, rapport = jouer([repli, repli, repli], [])
    assert rapport.lignes[0][0] is False and "source 'Open-Meteo'" in rapport.lignes[0][1]

    for journal in ([], autre_muet):
        choix, rapport = jouer([vide, vide, vide], journal)
        assert rapport.lignes[0][0] is False and "le service a répondu" in rapport.lignes[0][1]
        assert not rapport.reussi

    fausses = {"state": "@0,0", "attributes": {"source": source, "barres": "0|0;"}}
    choix, rapport = jouer([fausses], muet)
    assert choix == ["Vigie", "Météo-France"]
    assert rapport.lignes[0][0] is False and not rapport.reussi


def test_la_tablette_virtuelle_porte_le_modele_de_la_vraie():
    """Les packages et le blueprint reconnaissent la tablette par le modèle de l'appareil
    (bloc `project:`), pas par son nom : la tablette virtuelle doit porter le même."""
    projet = re.search(r"^  project:\n    name: (\S+)", _lire("tab5-ha-hmi.yaml"), re.M).group(1)
    assert re.search(r"^  project:\n    name: " + re.escape(projet) + "$", _lire("tab5-rendu-host.yaml"), re.M)
    modele = projet.split(".", 1)[1]
    assert modele == "tab5-ha-hmi"


# La garde « tablette connectée » (custom_templates/tab5_tablette.jinja, HA-7) : une tablette
# (tab5_connectee), ou l'écran `appareil` qu'on sert (tab5_pret, plusieurs écrans, 25/10/2026).
# Le modèle doit FINIR par cette seule comparaison : « garde or vrai » n'en est pas une.
_GARDE = re.compile(r"\{\{\s*(tab5_connectee\(\)|tab5_pret\(appareil \| default\(''\)\)) == 'oui'\s*\}\}\s*$")
_POUSSEE = "_tab5_maj_"
# Scripts qui répondent à une demande de la tablette : seul le blueprint les lance, sur son
# événement, avec son préfixe ; « les événements de la tablette prouvent d'eux-mêmes qu'elle
# est là » (condition du blueprint). Pas de garde, mais aucun autre appelant.
_REPONSES = {"tab5_energie": "energie", "tab5_historique": "historique"}


def _est_garde(etape):
    return isinstance(etape, dict) and etape.get("condition") == "template" and etape.get("enabled", True) is True \
        and _GARDE.search(str(etape.get("value_template"))) is not None


def _poussees(noeud, garde=False):
    """Chaque action de la tablette d'une séquence : (action, gardée ?, étape). Gardée = une
    condition « tablette connectée » la précède dans sa liste d'étapes ou dans celle d'un
    parent ; une garde au fond d'un `if` ou d'un `repeat` ne protège pas ce qui le suit."""
    if isinstance(noeud, list):
        for etape in noeud:
            yield from _poussees(etape, garde)
            garde = garde or _est_garde(etape)
    elif isinstance(noeud, dict):
        if _POUSSEE in str(noeud.get("action", "")):
            yield noeud["action"], garde, noeud
        for valeur in noeud.values():
            yield from _poussees(valeur, garde)


def test_garde_reconnue():
    """Le lecteur ci-dessus, sur des séquences écrites pour lui : ce qu'il doit refuser."""
    def gardees(sequence):
        return [g for _a, g, _e in _poussees(sequence)]

    appel = {"action": "esphome.{{ tablette }}_tab5_maj_x"}
    garde = {"condition": "template", "value_template": "{%- from 'x' import tab5_connectee -%}\n{{ tab5_connectee() == 'oui' }}"}
    boucle = {"repeat": {"for_each": [], "sequence": [{"variables": {}}, appel]}}
    assert gardees([garde, boucle]) == [True]
    assert gardees([{"variables": {}}, garde, boucle]) == [True]                  # un calcul d'abord
    assert gardees([boucle]) == [False]                                          # aucune garde
    assert gardees([boucle, garde]) == [False]                                   # trop tard
    assert gardees([{"if": "{{ x }}", "then": [garde]}, appel]) == [False]       # ne protège que son `then`
    assert gardees([{**garde, "value_template": "{{ tab5_connectee() == 'oui' or x }}"}, appel]) == [False]
    assert gardees([{**garde, "enabled": False}, appel]) == [False]
    attente = {"wait_template": garde["value_template"], "continue_on_timeout": True}
    assert gardees([attente, appel]) == [False]                                  # continue sans tablette


def test_chaque_poussee_attend_la_tablette():
    """Défauts 2, 3 et 5 du 28/09/2026 : dans TOUS les packages, une action de la tablette
    (`esphome.{{ tablette }}_tab5_maj_*`) ne part qu'après la garde « tablette connectée »
    (trouvée par son modèle), et le blueprint pousse aussi au rechargement des
    automatisations (défaut 4).

    Jusqu'au 22/12/2026 ce test cherchait « esphome.tab5_ha_hmi_ », que les packages
    n'écrivent plus depuis ADR-0063 : il n'examinait plus aucun script. D'où les minimums."""
    examines, appels, dans_le_texte, sans_garde = set(), 0, 0, {}
    lanceurs = []
    for chemin in sorted((preparer.HA_DIR / "packages").glob("*.yaml")):
        texte = chemin.read_text(encoding="utf-8")
        dans_le_texte += len(re.findall(rf"^[^#\n]*\baction:[^#\n]*{_POUSSEE}", texte, re.M))
        paquet = yaml.load(texte, Loader=_Chargeur)
        lanceurs += [chemin.name for n in _noeuds(paquet) for s in _REPONSES
                     if n.get("action") == f"script.{s}" or f"script.{s}" in str((n.get("target") or {}).get("entity_id", ""))]
        blocs = {nom: corps["sequence"] for nom, corps in (paquet.get("script") or {}).items()}
        blocs |= {a["id"]: a["actions"] for a in paquet.get("automation") or []}
        for nom, sequence in blocs.items():
            for action, gardee, etape in _poussees(sequence):
                examines.add(nom)
                appels += 1
                if nom in _REPONSES:
                    assert etape.get("continue_on_error") is True, f"{chemin.name}, {nom} : {action} sans continue_on_error"
                if not gardee:
                    sans_garde.setdefault(nom, []).append(f"{chemin.name} : {action}")
    assert appels == dans_le_texte, "une action de la tablette est écrite hors d'un script ou d'une automatisation"
    assert len(examines) >= 17 and appels >= 33, f"{len(examines)} scripts et automatisations, {appels} appels : que cherche ce test ?"
    oublies = {nom: a for nom, a in sans_garde.items() if nom not in _REPONSES}
    assert not oublies, f"garde « tablette connectée » absente avant l'appel : {oublies}"
    assert set(sans_garde) == set(_REPONSES), "un script de _REPONSES a maintenant sa garde (ou a disparu) : l'en retirer"
    assert not lanceurs, f"scripts de réponse lancés par un package, sans la demande d'une tablette : {lanceurs}"
    assert "select('eq', 'tab5-ha-hmi')" in _lire("HomeAssistant_Config", "custom_templates", "tab5_tablette.jinja")
    push = _lire("HomeAssistant_Config", "packages", "tab5_push.yaml")
    assert "entity_id: binary_sensor.m5stack_tab5_home_assistant_hmi_ha_api_status" not in push
    reveil = _lire("HomeAssistant_Config", "packages", "tab5_reveil.yaml")
    assert "not_to: [unavailable, unknown]" in reveil
    blueprint = _lire("HomeAssistant_Config", "blueprints", "automation", "tab5", "tab5_emplacements.yaml")
    assert "event_type: automation_reloaded" in blueprint
    # Le blueprint : tout déclencheur venu de HA attend une tablette ; seuls passent sans elle
    # ses propres événements (dont ceux de _REPONSES) et la météo, qui n'écrit que dans HA.
    garde = re.search(r"\{\{ trigger\.id in \[([^\]]*)\] \+ meteo_declencheurs\s+or tab5_connectee\(\) == 'oui' \}\}", blueprint)
    assert garde, "la condition « tablette connectée » du blueprint a changé"
    dispenses = set(re.findall(r"'(\w+)'", garde.group(1)))
    declencheurs = {d["id"]: d for d in yaml.load(blueprint, Loader=_Chargeur)["triggers"] if d.get("id") in dispenses}
    assert set(_REPONSES.values()) <= dispenses == set(declencheurs), dispenses ^ set(declencheurs)
    for ident, d in declencheurs.items():
        assert d["trigger"] == "event" and d["event_type"].startswith("esphome.tab5_"), ident


def test_calendrier_chaque_demande_a_sa_reponse():
    """La tablette demande d'affilée le mois affiché et ses voisins (pré-chargement
    M-1 / M+1, Tab5/paquets/tab5-calendar.yaml) : en `mode: restart`, une seule des trois
    demandes aboutissait (job « HA neuf », 28/09/2026). Les deux scripts appelés par
    le popup calendrier sont en file, assez longue pour ces trois demandes."""
    assert "M-1, M+1" in _lire("Tab5", "paquets", "tab5-calendar.yaml"), "pré-chargement des mois voisins disparu ?"
    paquet = yaml.load(_lire("HomeAssistant_Config", "packages", "tab5_calendar.yaml"), Loader=_Chargeur)
    for script in ("tab5_calendrier_mois", "tab5_calendrier_jour"):
        corps = paquet["script"][script]
        assert corps["mode"] == "queued", f"{script} : mode {corps['mode']}"
        assert corps.get("max", 10) >= 3, f"{script} : max {corps.get('max')}"


def _noeuds(noeud):
    """Tous les dict de l'arbre."""
    if isinstance(noeud, dict):
        yield noeud
        for v in noeud.values():
            yield from _noeuds(v)
    elif isinstance(noeud, list):
        for v in noeud:
            yield from _noeuds(v)


def test_syntaxe_actuelle_des_automatisations():
    """Audit du 07/10/2026, HA-14 : la syntaxe de HA 2024.10 et plus partout (`triggers:`,
    `conditions:`, `actions:`, `- trigger: <type>`), plus de `trigger:` / `condition:` /
    `action:` portant une liste ni de `- platform:` dans un déclencheur. Le plancher du projet
    est HA 2026.9 (hacs.json, `min_version` du blueprint). Les `id:` ne changent jamais : ce
    sont les entity_id des automatisations déjà installées."""
    racine = os.path.join(REPO, "HomeAssistant_Config")
    fautes = []
    for dossier in ("packages", "optionnel", "snippets", "blueprints"):
        for base, _, noms in os.walk(os.path.join(racine, dossier)):
            for nom in sorted(n for n in noms if n.endswith(".yaml")):
                chemin = os.path.join(base, nom)
                with open(chemin, encoding="utf-8") as f:
                    doc = yaml.load(f.read(), Loader=_Chargeur)
                rel = os.path.relpath(chemin, racine).replace(os.sep, "/")
                for d in _noeuds(doc):
                    for cle in ("trigger", "condition", "action"):
                        if isinstance(d.get(cle), list):
                            fautes.append(f"{rel} : `{cle}:` à l'ancienne (→ `{cle}s:`)")
                    for t in d.get("triggers") or []:
                        if isinstance(t, dict) and "platform" in t:
                            fautes.append(f"{rel} : `- platform: {t['platform']}` (→ `- trigger:`)")
    assert not fautes, fautes


def test_volet_simule_un_seul_chrono_regle_dans_ha():
    """Audit du 07/10/2026, HA-4 (optionnel/volet_serre_tracking.yaml) : la course du volet
    simulé n'est chronométrée qu'à un endroit (script.tab5_volet_course), appelé par le
    script de la tablette et par le suivi des commandes directes ; sa durée est le réglage
    « Tab5 · shutter travel time », 26 s tant que personne ne l'a changé (la valeur d'avant)."""
    with open(os.path.join(REPO, "HomeAssistant_Config", "optionnel", "volet_serre_tracking.yaml"),
              encoding="utf-8") as f:
        paquet = yaml.load(f.read(), Loader=_Chargeur)
    delais = [d["delay"] for d in _noeuds(paquet) if "delay" in d]
    assert delais == [{"seconds": "{{ states('number.tab5_course_du_volet') | int(26) }}"}]
    course = paquet["script"]["tab5_volet_course"]
    assert course["mode"] == "restart"
    assert not any(str(d.get("action", "")).startswith("cover.") for d in _noeuds(course)),         "la course ne commande pas le volet"
    tablette = paquet["script"]["tab5_volet_action"]
    directe = next(a for a in paquet["automation"] if a["id"] == "volet_serre_track_direct_cover")
    for appelant in (tablette, directe):
        appels = [d for d in _noeuds(appelant) if d.get("action") == "script.tab5_volet_course"]
        assert len(appels) == 1 and "action" in appels[0]["data"]
    # Le suivi direct ignore les commandes du script de la tablette, qui reste « on »
    # pendant la course (appel bloquant, pas script.turn_on).
    assert {"condition": "state", "entity_id": "script.tab5_volet_action", "state": "off"} in directe["conditions"]
    reglage = next(e for b in paquet["template"] for e in b.get("number") or []
                   if e["default_entity_id"] == "number.tab5_course_du_volet")
    assert reglage["state"] == "{{ states('input_text.tab5_memoire_course_volet') | int(26) }}"
    assert reglage["min"] <= 26 <= reglage["max"]
    # Sans initial : il remettrait la valeur à chaque démarrage de HA.
    assert "initial" not in paquet["input_text"]["tab5_memoire_course_volet"]


@pytest.mark.parametrize("etat, mouvement, attendu", [
    ("Ouvert", "off", None), ("Ferme", "off", None), ("Partiel", "off", None),  # restauré : gardé
    ("En_mouvement", "on", "Partiel"),                 # HA arrêté pendant la course
    ("En_mouvement", "off", "Partiel"), ("Ouvert", "on", "Partiel"),  # entre les deux écritures
    ("unknown", "off", "Ferme"), ("", "off", "Ferme"),  # première installation
])
def test_volet_simule_garde_son_etat_au_demarrage(etat, mouvement, attendu):
    """Audit de Home Assistant du 25/12/2026, point 4 : `initial: "Ferme"` affichait le volet
    fermé après chaque redémarrage de HA, alors qu'il était ouvert. Les vrais modèles de
    tab5_volet_demarrage sont rendus sur l'état restauré."""
    from jinja2.nativetypes import NativeEnvironment
    with open(os.path.join(REPO, "HomeAssistant_Config", "optionnel", "volet_serre_tracking.yaml"),
              encoding="utf-8") as f:
        paquet = yaml.load(f.read(), Loader=_Chargeur)
    assert not [n for n, conf in paquet["input_text"].items() if "initial" in conf]
    assert "initial" not in paquet["input_boolean"]["volet_serre_mouvement"]
    autos = {a["id"]: a for a in paquet["automation"]}
    demarrage = autos["tab5_volet_demarrage"]
    assert demarrage["triggers"] == [{"trigger": "homeassistant", "event": "start"}]
    # Une course relancée depuis le démarrage garde son chrono.
    assert demarrage["conditions"] == [
        {"condition": "state", "entity_id": "script.tab5_volet_course", "state": "off"}]
    assert not any(str(d.get("action", "")).startswith("cover.") for d in _noeuds(demarrage))
    variables, garde, arret, ecriture = demarrage["actions"]
    etats = {"input_text.volet_serre_etat": etat, "input_boolean.volet_serre_mouvement": mouvement}
    env = NativeEnvironment()
    env.globals.update(states=etats.get, is_state=lambda e, v: etats[e] == v)
    ctx = {}
    for nom, modele in variables["variables"].items():
        ctx[nom] = env.from_string(modele).render(**ctx)
    assert env.from_string(garde["value_template"]).render(**ctx) is (attendu is not None)
    if attendu is not None:
        assert env.from_string(ecriture["data"]["value"]).render(**ctx) == attendu
    assert arret["action"] == "input_boolean.turn_off"
    assert arret["target"]["entity_id"] == "input_boolean.volet_serre_mouvement"
    assert ecriture["action"] == "input_text.set_value"
    assert ecriture["target"]["entity_id"] == "input_text.volet_serre_etat"
    # Chaque changement est écrit sur le disque : un plantage ne rend pas un état périmé.
    actions = [a["action"] for a in autos["tab5_volet_updater"]["actions"]]
    assert actions == ["homeassistant.save_persistent_states", "script.tab5_push_volet"]


def _evenement_registre(action, changes=None):
    data = {"action": action, "entity_id": "light.x"}
    if changes is not None:
        data["changes"] = changes
    return {"platform": "event", "event": {"event_type": "entity_registry_updated", "data": data}}


def test_listes_ignorent_le_bruit_du_registre():
    """Audit du 07/10/2026, HA-18 : les listes « Tab5 · … » à déclencheurs se
    recalculaient à chaque entity_registry_updated, dont 419 sur 485 chez l'auteur (du 01
    au 08/10/2026) ne changeaient que capabilities / supported_features / options /
    suggested_object_id. Une création, une suppression, un renommage ou un nom changé
    les recalcule toujours. Le bloc de la tablette (tab5_reglages.yaml, qui écoute
    esphome.tab5_connected) n'est pas filtré : il ne lit pas `trigger` (garde d'origine)."""
    from jinja2.sandbox import ImmutableSandboxedEnvironment
    env = ImmutableSandboxedEnvironment()
    fichiers = sorted((preparer.HA_DIR / "packages").glob("*.yaml")) + sorted((preparer.HA_DIR / "optionnel").glob("*.yaml"))
    filtres, conditions = [], set()
    for fichier in fichiers:
        paquet = yaml.load(fichier.read_text(encoding="utf-8"), Loader=_Chargeur) or {}
        for bloc in paquet.get("template") or []:
            types = [d.get("event_type") for d in bloc.get("triggers") or []]
            if "entity_registry_updated" not in types or "esphome.tab5_connected" in types:
                continue
            assert len(bloc.get("conditions") or []) == 1, fichier.name
            filtres.append(fichier.name)
            conditions.add(bloc["conditions"][0]["value_template"])
    # tab5_llm.yaml : la liste « Tab5 · AI server, restart » (ADR-0060).
    assert sorted(filtres) == ["tab5_llm.yaml", "tab5_meteo_sources.yaml", "tab5_reglages.yaml",
                               "tab5_serveur_ia.yaml", "tab5_tv.yaml", "volet_serre_tracking.yaml"]
    assert len(conditions) == 1, "la même condition partout"
    modele = env.from_string(conditions.pop())

    def passe(trigger):
        return modele.render(trigger=trigger).strip() == "True"

    assert passe({"platform": "homeassistant", "event": "start"})
    assert passe({"platform": "state", "entity_id": "input_text.tab5_choix_tv"})
    assert passe({"platform": "event", "event": {"event_type": "event_template_reloaded", "data": {}}})
    assert passe(_evenement_registre("create")) and passe(_evenement_registre("remove"))
    for cles in (["entity_id"], ["name"], ["original_name"], ["capabilities", "original_name"],
                 ["device_class"], ["disabled_by"], ["entity_category"]):
        assert passe(_evenement_registre("update", dict.fromkeys(cles))), cles
    for cles in (["supported_features"], ["capabilities"], ["options"], ["suggested_object_id"],
                 ["capabilities", "supported_features"], ["capabilities", "suggested_object_id"]):
        assert not passe(_evenement_registre("update", dict.fromkeys(cles))), cles

