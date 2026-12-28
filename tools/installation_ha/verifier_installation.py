# -*- coding: utf-8 -*-
"""tools/installation_ha/verifier_installation.py — Installer le Tab5 dans un Home Assistant neuf, sans
matériel, comme un nouvel utilisateur, puis vérifier que tout marche.

[AI-CONTEXT]
@role Seconde moitié du job « installation dans un HA neuf »
      (.github/workflows/installation-ha.yml). Le conteneur Home Assistant tourne déjà sur
      le dossier écrit par preparer_config.py ; ce script lance la tablette virtuelle (le rendu
      hors tablette compilé sous le nom de la vraie, tab5-rendu-host.yaml), puis fait ce
      que docs/installation.md (« Sans compiler », dans cet ordre) fait faire à la souris :
        1. créer le compte (onboarding), fuseau Europe/Paris ; un agenda de travail
           (Calendrier local) ; les listes « Tab5 · … » réglées à la souris (SOURCES,
           plus aucun placeholder à remplir, ADR-0024) et ce qu'en déduisent les
           packages ; chaque source de vigilances (VIGILANCES : DWD, CAP Alerts et Vigie
           par la macro de custom_templates/, Aucune, puis Météo-France) et ce qu'en tire
           « Tab5 Weather warnings » ; la pluie dans l'heure de Vigie (la source d'un HA sans
           Météo-France, ADR-0084) puis d'Open-Meteo, services sans clé appelés par
           rest_command (PLUIES_SANS_CLE, jusqu'à 3 essais, « non jugée » si le journal de HA
           montre que le service n'a pas répondu), puis retour à Météo-France ; le
           blueprint est déjà dans config/ (preparer_config.py) ;
        2. ajouter la tablette (ESPHome, hôte + port). L'option « Autoriser l'appareil
           à effectuer des actions Home Assistant » n'est plus une étape (ADR-0025) :
           elle reste décochée, et c'est vérifié ;
        3. créer l'automatisation du blueprint « Tab5 — emplacements », avec des entités
           de test (emplacements 3.x, deux pièces, une personnalisation, ADR-0023) ;
           puis redémarrer la tablette.
      et vérifie : clé API créée par HA et gardée (jamais affichée), refus de la clé
      nulle et du clair une fois la clé posée, esphome.tab5_connected reçu APRÈS la clé,
      tablette trouvée par le modèle de son appareil (sensor.tab5_tablette),
      poussée complète terminée sans erreur ; puis, après le redémarrage (la clé
      persiste, HA se reconnecte en chiffré), traces du blueprint et de la poussée sans
      erreur, zones masquées renvoyées par la tablette, capture d'écran demandée PAR HA
      (action esphome.tab5_ha_hmi_rendu_capture) ; les demandes de la tablette
      SANS l'option (packages/tab5_evenements.yaml) : calendrier ouvert par le select
      « Aller à l'écran » (événement tab5_calendrier_mois), « MAJ Écran » touché par le
      doigt virtuel (tab5_maj_ecran, la poussée complète repart), un redémarrage forgé
      par un autre appareil ignoré, aucune action refusée par HA (réparation
      « service_calls_not_allowed ») ; pièces : définitions et états des tuiles
      calculés à la connexion (relus dans la trace), tab5_maj_tuiles jamais appelée si
      la tablette est en dessous de 3.2.0 (protocole 1), appelée avec les définitions
      sinon ; la clim d'une tuile sans l'option m (ADR-0027) : ses réglages (crRT) et son
      état (ceRT) calculés et poussés avec les tuiles ; la section « Météo » du blueprint
      (discussion #278) : remplie, écrite dans les listes et suivie par la poussée, une
      liste changée à la main y revient avec une notification, vidée, les listes décident ;
      le tableau de bord de la tablette (custom_templates/tab5_dashboard.jinja) rendu par HA, ses
      entités toutes présentes, enregistré et relu ; journal de HA sans erreur Tab5 ; puis deux
      réinstallations AVEC effacement (préférences de la tablette supprimées, docs/
      troubleshooting.md) : flux de réauth « reauth_encryption_removed_confirm » ouvert, HA
      muet tant qu'il attend, flux confirmé puis même clé redonnée par HA ; « Recharger »
      rouvre le flux ; tools/tab5_redonner_cle.py puis « Recharger » reconnectent aussi. Ce que
      montre l'écran entre la création de l'automatisation et le redémarrage est
      rapporté (capture 1), sans faire échouer. Avec --interface : les captures de
      l'interface de HA du guide d'installation (captures_ha.py). L'agenda de travail mis
      en panne puis revenu (verifier_agenda_muet) : aucun jour de repos inventé. En dernier, la mémoire
      des alertes lues (packages/tab5_alerts.yaml) après un plantage de HA (`docker
      kill`) puis un redémarrage propre, avec une contre-épreuve : une valeur posée sans
      sauvegarde est bien perdue au plantage. Puis HA redémarré pendant que la source des
      vigilances ne répond pas (verifier_source_pas_chargee, fausse intégration Vigie de
      vigie_essai/) : niveau « unknown » pendant la coupure, l'alerte dès le retour.
@contraintes Le mot de passe du compte est tiré au hasard ici et n'est jamais affiché ;
      la clé API est lue dans .storage par `docker exec` (fichiers de root dans le
      conteneur) et n'est jamais affichée non plus, seulement sa longueur.
@ai_instruction Un échec doit dire QUOI et OÙ regarder (trace, journal) : c'est le
      seul retour d'un job sans écran. Les vérifications non fatales s'accumulent dans
      le rapport (résumé du job) ; une étape sans laquelle la suite n'a pas de sens
      lève Echec.

Usage (voir le workflow) :
    python tools/installation_ha/verifier_installation.py --programme .esphome/build/tab5-ha-hmi/.../program \\
        --prefs "$RUNNER_TEMP/prefs" --captures captures --conteneur homeassistant \\
        --interface captures/interface
"""
from __future__ import annotations

import argparse
import asyncio
import base64
import datetime as dt
import json
import logging
import os
import re
import secrets
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

logger = logging.getLogger("installation_ha")

URL_HA = "http://127.0.0.1:8123"
# client_id du compte : l'adresse de HA, comme le fait son interface.
CLIENT_ID = "http://127.0.0.1:8123/"
HOTE_TABLETTE = "127.0.0.1"
PORT_API = 6053
FUSEAU = "Europe/Paris"

# Nom de l'appareil ESPHome (tab5-ha-hmi.yaml) et ce qu'en tire HA : préfixe des actions
# (esphome.<nom avec _>_<action>, écrit en dur dans les packages) et des entités
# (friendly_name « M5Stack Tab5 Home Assistant HMI »).
PREFIXE_ACTIONS = "tab5_ha_hmi"
PREFIXE_ENTITES = "m5stack_tab5_home_assistant_hmi"

# Agenda de travail (Calendrier local), choisi dans « Tab5 · work calendar » (SOURCES).
NOM_AGENDA = "Travail CI"
AGENDA = "calendar.travail_ci"
# Ses deux journées de travail : {jours après aujourd'hui: heures poussées à la tablette}.
POSTES_AGENDA = {1: "09:00-17:30", 2: "09:00-17:30"}
# Son fichier (local_calendar, STORAGE_PATH), remplacé un moment pour le mettre en panne.
FICHIER_AGENDA = "/config/.storage/local_calendar.travail_ci.ics"

# Sources choisies dans les listes « Tab5 · … » (ADR-0024 : plus de placeholder, tout se
# règle à la souris), comme le fait docs/installation.md, étape 4. Le reste (téléphone,
# présence, TV, autres agendas) reste sur « Not set » : un HA neuf doit marcher sans.
SOURCES = {
    "select.tab5_source_des_previsions": "weather.ville_ci",
    "select.tab5_agenda_de_travail": AGENDA,
}
# Ce que les packages en déduisent (packages/tab5_meteo_sources.yaml) : les capteurs
# Météo-France de donnees_test.yaml, trouvés sans placeholder.
DEDUITS = {
    ("sensor.tab5_meteo", "entite"): "weather.ville_ci",
    ("sensor.tab5_sources_meteo", "mf_pluie"): "sensor.ville_ci_next_rain",
    ("sensor.tab5_sources_meteo", "mf_vigilance"): "sensor.99_weather_alert",
    ("sensor.tab5_sources_meteo", "vigie"): "sensor.vigie_ci_niveau_maximal",
    ("sensor.tab5_sources_meteo", "meteoalarm"): "binary_sensor.meteoalarm_ci",
}
# Vigilances DWD et CAP Alerts (listes : l'ordre des états n'est pas garanti, comparées
# triées) puis ce que « Tab5 Weather warnings » en tire pour chaque source de la liste « Tab5 · weather warnings source » (packages/tab5_meteo_sources.yaml et la macro de
# custom_templates/tab5_vigilance.jinja), sur les données de donnees_test.yaml. La
# dernière remet la source par défaut, avant l'ajout de la tablette.
DEDUITS_LISTES = {
    ("sensor.tab5_sources_meteo", "dwd"): ["sensor.ville_ci_niveau_d_alerte_actuel",
                                           "sensor.ville_ci_niveau_d_alerte_anticipee"],
    ("sensor.tab5_sources_meteo", "cap"): ["sensor.cap_ci_brouillard", "sensor.cap_ci_crue",
                                           "sensor.cap_ci_feu_futur", "sensor.cap_ci_grele",
                                           "sensor.cap_ci_incendie", "sensor.cap_ci_seisme",
                                           "sensor.cap_ci_vent"],
}
LISTE_VIGILANCES = "input_select.tab5_source_vigilance"
VIGILANCES_VERTES = "|".join(["Vert"] * 11)
VIGILANCES = (
    # (option, niveau global, 11 cases : vent, inondation, orages, pluie-inondation,
    #  neige-verglas, grand froid, vagues-submersion, canicule, avalanches, brouillard, feux)
    ("MeteoAlarm", "Orange", "Vert|Vert|Vert|Vert|Vert|Vert|Orange|Vert|Vert|Vert|Vert"),
    ("DWD", "Orange", "Orange|Vert|Vert|Vert|Jaune|Vert|Vert|Vert|Vert|Vert|Vert"),
    ("CAP Alerts", "Orange", "Orange|Jaune|Jaune|Vert|Vert|Vert|Vert|Vert|Vert|Jaune|Vert"),
    ("Vigie", "Orange", "Vert|Vert|Orange|Vert|Vert|Vert|Jaune|Vert|Vert|Vert|Vert"),
    ("None", "Vert", VIGILANCES_VERTES),
    ("Météo-France", "Jaune", "Vert|Vert|Jaune|Vert|Vert|Vert|Vert|Vert|Vert|Vert|Vert"),
)
# Capteur de vigilance de Météo-France depuis HA 2026.12 (état anglais, options, phénomènes en
# français) : posé par l'API à la place de l'état « Jaune » (HA d'avant) de donnees_test.yaml,
# puis indisponible ; donnees_test.yaml est remis à la fin. (état, attributs, niveau attendu,
# case des orages) ; « unknown » : un capteur muet n'est pas un vrai « Vert ».
CAPTEUR_VIGILANCE_MF = "sensor.99_weather_alert"
OPTIONS_MF = {"options": ["green", "yellow", "orange", "red"], "device_class": "enum"}
VIGILANCES_MF = (
    ("green", {**OPTIONS_MF, "Orages": "Vert"}, "Vert", "Vert"),
    ("yellow", {**OPTIONS_MF, "Orages": "Jaune"}, "Jaune", "Jaune"),
    ("orange", {**OPTIONS_MF, "Orages": "Orange"}, "Orange", "Orange"),
    ("red", {**OPTIONS_MF, "Orages": "Rouge"}, "Rouge", "Rouge"),
    ("unavailable", OPTIONS_MF, "unknown", "Vert"),
)
# Le capteur « niveau maximal » de Vigie quand Vigie se tait (22/12/2026), posé de la même
# façon pendant que Vigie est la source choisie : (état, attributs). Niveau attendu :
# « unknown », cases vertes.
CAPTEUR_VIGILANCE_VIGIE = "sensor.vigie_ci_niveau_maximal"
VIGIE_MUETTE = (
    ("unknown", {"by_phenomenon": {}, "by_family": {},
                 "sources": [{"source": "meteofrance", "country": "FR", "status": "unavailable"}]}),
    ("unavailable", {"options": ["none", "yellow", "orange", "red"], "device_class": "enum"}),
)
# MeteoAlarm, DWD et CAP Alerts muettes (22/12/2026) : toutes leurs entités posées
# « unavailable », sans leurs attributs d'alerte, comme le font les intégrations (sources dans
# tests/test_vigilance_sources_muettes.py). Même attendu : « unknown », cases vertes.
MUETTES = {
    "MeteoAlarm": [DEDUITS[("sensor.tab5_sources_meteo", "meteoalarm")]],
    "DWD": DEDUITS_LISTES[("sensor.tab5_sources_meteo", "dwd")],
    "CAP Alerts": DEDUITS_LISTES[("sensor.tab5_sources_meteo", "cap")],
}
# Ces entités sont des modèles (donnees_test.yaml), trouvées à ces attributs et non à leur
# intégration : muettes, elles les gardent. Sinon une liste des sources recalculée pendant la
# coupure les perd, et l'alerte ne revient pas (vu une fois sur la CI le 25/12/2026). Les
# vraies sont trouvées à leur intégration (tests/test_vigilance_sources_muettes.py).
RECONNUES_A = ("attribution", "warning_count", "incident_platform_version")
ZONE_CHOISIE = "input_text.tab5_meteo_zone"
# HA redémarré pendant une coupure (24/12/2026) : fausse intégration Vigie (vigie_essai/, un
# capteur, vent orange) qui refuse de se charger tant que ce fichier existe. HA réessaie
# après 5, 10, 20, 40 puis 80 s (config_entries.py) : le retour se voit en 80 s au plus.
CAPTEUR_VIGIE_ESSAI = "sensor.vigie_essai_niveau_maximal"
PANNE_VIGIE = "/config/ci_vigie_en_panne"
DONNEES_TEST = "/config/packages/ci_donnees_test.yaml"
VENT_ORANGE = "|".join(["Orange"] + ["Vert"] * 10)
ATTENTE_RETOUR_VIGIE = 150
# Pluie dans l'heure par les services sans clé (rest_command.tab5_pluie), essayés pour de vrai
# dans cet ordre (option de la liste, hôte appelé) : Vigie, la source d'un HA sans
# Météo-France depuis le 24/11/2026 (ADR-0084), qui couvre le domicile par défaut d'un HA neuf
# où qu'il soit (hors de France, le modèle Open-Meteo servi par Vigie : le chemin essayé ici,
# le domicile par défaut étant en Chine) ; puis Open-Meteo appelé directement, la source
# d'avant, toujours proposée. Le code doit être un vrai relevé (sec ou pluie), pas « pas de
# données » (@-1). Dépend du réseau du runner et du service : le job n'est pas requis.
#
# Open-Meteo injoignable depuis le runner (CI de main du 10/11/2026 et du 23/11/2026 : seul
# contrôle rouge, « Timeout when calling resource "https://api.open-meteo.com/…" » à chaque
# appel pendant plus de 2 min, alors que le service répond en 0,1 s d'habitude et que
# rest_command attend déjà 15 s, `timeout: 15` : un délai plus long n'y aurait rien changé).
# D'où TENTATIVES_PLUIE essais (le capteur relancé par la liste, passée sur « None » puis de
# nouveau sur la source), puis « non jugé » si le journal de HA prouve que l'appel n'a pas eu
# de réponse du service. Messages de rest_command (HA 2026.10.4, strings.json et
# __init__.py) : délai dépassé, erreur réseau, ou réponse HTTP en erreur (WARNING « Error.
# Url: … Status code N ») dont seuls 429 et 5xx comptent : un 400 dirait une URL fausse, donc
# notre faute, et reste un échec, comme une réponse reçue mais mal lue. Même règle pour
# Vigie, par son hôte (motif_sans_reponse).
LISTE_PLUIE = "input_select.tab5_source_pluie"
PLUIES_SANS_CLE = (("Vigie", "vigie.auxfilsdesidees.fr"), ("Open-Meteo", "api.open-meteo.com"))
CODE_RELEVE = re.compile(r"^@[0-4],\d+$")
TENTATIVES_PLUIE = 3


def motif_sans_reponse(hote: str) -> re.Pattern:
    """Ligne du journal de HA d'un appel de rest_command à `hote` resté sans réponse
    exploitable du service : délai dépassé, erreur réseau, HTTP 429 ou 5xx (groupe 1 ou 2 :
    l'URL appelée)."""
    h = re.escape(hote)
    return re.compile(rf'(?:Timeout|Client error occurred) when calling resource "(https://{h}/[^"]*)"'
                      rf"|Error\. Url: (https://{h}/\S*)\. Status code (?:429|5\d\d)\b")

# Automatisation créée depuis le blueprint (étape 4, point 6) et ses entrées : des
# entités de l'intégration demo et de donnees_test.yaml. Pots 4 et 5 laissés vides :
# la tablette doit les masquer (ZONES_ABSENTES).
ID_AUTOMATISATION = "tab5_emplacements_ci"
# Nom montré par la capture de l'éditeur (captures_ha.py) : celui d'une vraie maison.
ALIAS_AUTOMATISATION = "Tab5 — emplacements de l'écran"
CHEMIN_BLUEPRINT = "tab5/tab5_emplacements.yaml"
EMPLACEMENTS = {
    "lumiere_1": "light.bed_light",
    "lumiere_2": "light.ceiling_lights",
    "lumiere_3": "light.kitchen_lights",
    "pc": "switch.decorative_lights",
    "tv": "media_player.living_room",
    "tv_telecommande": "remote.remote_one",
    # Popup télécommande (ADR-0056) : une seconde page ; la demo n'a pas d'Apple TV, les deux
    # sont des « tv ». Une entité absente garderait sa place, sans nom.
    "telecommandes_autres": ["remote.remote_two"],
    "telephone": "sensor.telephone_ci_batterie",
    "salon_temperature": "sensor.outside_temperature",
    "salon_humidite": "sensor.outside_humidity",
    "serre_temperature": "sensor.serre_ci_temperature",
    "clim": "climate.hvac",
    "volet": "cover.hall_window",
    "pot_1": "sensor.pot_ci_1",
    "pot_2": "sensor.pot_ci_2",
    "pot_3": "sensor.pot_ci_3",
    "agenda_travail": AGENDA,
}
# Pièces (ADR-0023) : la pièce 1 reste vide, l'accueil est donc construit depuis les
# entrées 3.x ci-dessus (t00 = PC, t01 = volet, t02..t04 = lumières) ; les pièces 2 et 3
# sont choisies (la 2 a six appareils : le sixième est t15, ADR-0066) ; 4 et 5 vides.
# « Kitchen » est retiré des noms (« Kitchen Lights » → « Lights »). Une même entité
# (kitchen_lights) est dans deux tuiles. Deux clims de l'intégration demo : Hvac, la clim
# du blueprint (t14, option m), et HeatPump, une clim de tuile (t24, ADR-0027).
# Nombre de pièces (ADR-0066) : 6. La pièce 6 a onze appareils (t50 … t59, puis t5a) ; la
# pièce 7, au-delà du nombre, ne part pas (ni définition ni état).
PIECES = {
    "nombre_pieces": 6,
    "piece_2_nom": "Kitchen",
    "piece_2_tuiles": ["light.kitchen_lights", "cover.kitchen_window", "sensor.outside_temperature",
                       "lock.front_door", "climate.hvac", "valve.front_garden"],
    "piece_3_tuiles": ["media_player.living_room", "binary_sensor.movement_backyard",
                       "light.office_rgbw_lights", "button.push", "climate.heatpump"],
    "piece_6_nom": "Annex CI",
    "piece_6_tuiles": ["light.bed_light", "light.ceiling_lights", "light.kitchen_lights", "light.office_rgbw_lights",
                       "cover.kitchen_window", "sensor.outside_temperature", "lock.front_door",
                       "valve.front_garden", "media_player.living_room", "binary_sensor.movement_backyard",
                       "button.push"],
    "piece_7_tuiles": ["light.bed_light", "lock.front_door"],
}
# Clés des éléments d'une pièce (ADR-0066) : T = 0 … 9 puis a … j.
LETTRES = "0123456789abcdefghij"
PERSONNALISATION = [
    {"entite": "light.office_rgbw_lights", "nom": "Bureau | CI; test", "icone": "mdi:led-strip-variant",
     "comportement": "confirmer"},
]
# Rangée sous l'horloge (ADR-0031) : ligne 1 de six entités, dont quatre ont un élément
# (le bouton, une action, est sauté ; la lampe, cinquième, n'a plus de place) ; ligne 2
# vide ; ligne 3 d'un capteur. Plantes en deuxième, 40 s par ligne.
# Panneau Ok Nabu (ADR-0041), même format : ligne 2 de deux entités (la ligne 1 vide),
# écoute masquée, 24 s par ligne.
RANGEE = {
    "rangee_ligne_1": ["sensor.serre_ci_temperature", "button.push", "sensor.outside_humidity",
                       "binary_sensor.movement_backyard", "lock.front_door", "light.bed_light"],
    "rangee_ligne_3": ["sensor.telephone_ci_batterie"],
    "rangee_plantes": "1",
    "rangee_duree": 40,
    "nabu_ligne_2": ["sensor.outside_temperature", "lock.front_door"],
    "nabu_ecoute": "masquee",
    "nabu_duree": 24,
}
# Tuile − / + (ADR-0033) : la TV du blueprint (option t, sa tuile t20), la clim du
# blueprint (sautée : la tablette la met déjà en tête), une lampe (t03, lumiere_2, aussi
# t51 : le lien reste la clé qu'un firmware 3.9 lit), la clim de tuile (t24), un volet
# (t11), la vanne (sixième de sa pièce : t15, ADR-0066) et la serrure (sans type : sautée).
REGLABLES = {
    "reglables": ["media_player.living_room", "climate.hvac", "light.ceiling_lights", "climate.heatpump",
                  "cover.kitchen_window", "valve.front_garden", "lock.front_door"],
}
# (clé, type, options, lien) que le blueprint doit décrire.
REGLABLES_ATTENDUS = [("r0", "son", "t", "t20"), ("r1", "lum", "", "t03"), ("r2", "cli", "", "t24"),
                      ("r3", "vol", "", "t11"), ("r4", "vol", "", "t15")]
# Ce que le blueprint doit calculer pour la rangée (champs : complement, classe).
RANGEE_DETAILS = {
    "h00": {"complement": "°C", "classe": "temperature"},
    "h03": {"complement": "lock"},
    "h20": {"complement": "%", "classe": "battery"},
}
# Type de tuile par domaine : variables.types_par_domaine du blueprint
# (tests/test_installation_ha.py compare).
TYPES_PAR_DOMAINE = {
    "light": "lum", "switch": "int", "input_boolean": "int", "fan": "int", "humidifier": "int",
    "automation": "int", "cover": "vol", "valve": "vol", "media_player": "med", "scene": "act",
    "script": "act", "button": "act", "input_button": "act", "sensor": "cap", "number": "cap",
    "input_number": "cap", "binary_sensor": "bin", "device_tracker": "bin", "person": "bin",
    "lock": "bin", "climate": "cli",
}
# Ce que le blueprint doit calculer pour ces tuiles, au-delà de la clé et du type :
# {clé: {champ: valeur}} (champs : icone, options, complement, nom). L'icône de la
# personnalisation est lue dans le bloc généré du blueprint (icone_du_blueprint).
TUILES_DETAILS = {
    "t10": {"options": "dc", "nom": "Lights"},
    "t11": {"nom": "Window"},
    "t12": {"complement": "°C"},
    "t13": {"complement": "lock"},
    "t14": {"options": "m"},
    "t20": {"options": "t"},
    "t21": {"complement": "motion"},
    "t22": {"options": "dck", "nom": "Bureau / CI, test", "icone": "mdi:led-strip-variant"},
    "t24": {"options": ""},
}
# Clim de tuile sans l'option m (ADR-0027) : ses clés « crRT » (réglages, les champs de
# climr) et « ceRT » (état, les champs de tab5_maj_clim) partent avec les tuiles ; la clim
# du blueprint (t14) n'en a pas.
CLIM_DE_TUILE = "t24"
# Texte du capteur « Zones masquées » attendu (zones_texte_masquees(), tab5_zones.cpp :
# ordre de kCles, séparateur « , »). « discussion » : un HA neuf n'a choisi aucun pipeline
# de discussion (« Tab5 · chat pipeline » = « Not set », ADR-0026).
ZONES_ABSENTES = "pot_4, pot_5, discussion"
ZONES_ENTITE = f"sensor.{PREFIXE_ENTITES}_zones_masquees"

# Automatisations dont les traces doivent être « finished » sans erreur après une
# connexion de la tablette : (id, déclencheur attendu dans la trace). À l'ajout, le
# blueprint n'a pas encore d'automatisation (ordre « Sans compiler ») : la poussée
# complète seulement ; après le redémarrage, les trois.
ID_POUSSEE = "tab5_ha_hmi_updater"          # packages/tab5_push.yaml
TRACES_A_L_AJOUT = (
    (ID_POUSSEE, "esphome.tab5_connected"),
)
# Création de l'automatisation du blueprint, tablette déjà connectée : il pousse tout,
# zones comprises, sur le rechargement des automatisations (défaut 4 du 28/09/2026).
TRACES_A_LA_CREATION = (
    (ID_AUTOMATISATION, "automation_reloaded"),
)
TRACES_ATTENDUES = (
    (ID_AUTOMATISATION, "esphome.tab5_connected"),
    (ID_AUTOMATISATION, "esphome.tab5_zones"),
    (ID_POUSSEE, "esphome.tab5_connected"),
)

# Après la création de l'automatisation, sans reconnexion : temps laissé au blueprint
# pour pousser ce qu'il peut, avant de rapporter l'état de l'écran.
ATTENTE_APRES_CREATION = 20.0

# Demandes de la tablette par événements (ADR-0025) : l'automatisation qui les traduit
# en actions (packages/tab5_evenements.yaml), le select qui ouvre une fenêtre depuis HA
# (tab5-ha-controls.yaml), et le bouton « MAJ Écran » de la console système (page Système
# des Réglages depuis le 08/10/2026, ouverte par l'option « Console système »), touché par
# le doigt virtuel : carte GESTION à (652, 395) à l'écran, bouton de 266 × 107 à (22, 46)
# dans la carte, juste au-dessus de « Redémarrer HA » de tools/rendu/ecrans.py.
ID_EVENEMENTS = "tab5_evenements"
SELECT_ECRAN = f"select.{PREFIXE_ENTITES}_aller_a_l_ecran"
MAJ_ECRAN = (807, 494)
EVT_MOIS = "esphome.tab5_calendrier_mois"
EVT_MAJ_ECRAN = "esphome.tab5_maj_ecran"
EVT_REDEMARRAGE = "esphome.tab5_redemarrage_ha_confirme"

# Alertes de la carte centrale (packages/tab5_alerts.yaml, plan du 06/10/2026) : une
# alerte lue ne revient ni après un plantage de HA ni après un redémarrage propre ; finie,
# elle part d'elle-même. Les mises à jour de l'intégration demo sont les alertes. Le
# témoin est posé dans l'ancienne liste sans sauvegarde : le plantage doit le perdre
# (contre-épreuve : le test sait voir une perte).
CAPTEUR_ALERTES = "sensor.tab5_alertes"
ID_SAUVEGARDE = "tab5_alertes_sauvegarde"
SCRIPT_ALERTES = "tab5_push_alertes"
SERVICE_BULK = f"{PREFIXE_ACTIONS}_tab5_maj_alertes_ha_bulk"
# Réglages de test (événement tab5_alertes_recalculer) : fin confirmée tout de suite,
# pas de grâce après un démarrage.
REGLAGES_ALERTES = {"delai_fin": 0, "grace": 0}
# Abonnements (lot 2) : listes de packages/tab5_alerts.yaml, étiquette cherchée par son nom.
LISTE_MAJ = "input_select.tab5_alertes_maj"
LISTE_ETIQUETTE = "input_select.tab5_alertes_etiquette"
ETIQUETTE_ALERTE = "Tab5 · alerte"
MEMOIRE_ALERTES = "input_text.tab5_alerts_dismissed"
TEMOIN_NON_SAUVE = "ci:temoin"
# `docker restart` tue le conteneur après 10 s par défaut : un arrêt propre de HA peut
# durer plus longtemps.
ARRET_PROPRE_S = 120

# Tolérance sur « reçu après la clé » : HA écrit .storage une seconde après le
# changement (Store, SAVE_DELAY), et ce script le relit toutes les 0,25 s.
TOLERANCE_CLE = 2.0


class Echec(Exception):
    """Étape sans laquelle la suite n'a pas de sens."""


# ─────────────────────────────────────────────────────────────────────────────
# Rapport : chaque vérification, dans le journal et dans le résumé du job.
# ─────────────────────────────────────────────────────────────────────────────

class Rapport:
    def __init__(self) -> None:
        self.lignes: list[tuple[bool | None, str]] = []

    def ok(self, texte: str) -> None:
        logger.info("OK   %s", texte)
        self.lignes.append((True, texte))

    def echec(self, texte: str) -> None:
        logger.error("ÉCHEC %s", texte)
        self.lignes.append((False, texte))
        print(f"::error title=Installation HA::{texte}")

    def info(self, texte: str) -> None:
        logger.info("     %s", texte)
        self.lignes.append((None, texte))

    def avertir(self, texte: str) -> None:
        """Contrôle non jugé pour une cause extérieure prouvée (service tiers injoignable
        depuis le runner) : ni réussi ni échoué, mais visible dans les annotations du job."""
        logger.warning("NON JUGÉ %s", texte)
        self.lignes.append((None, texte))
        print(f"::warning title=Installation HA::{texte}")

    def verifier(self, condition: bool, texte: str, detail: str = "") -> bool:
        if condition:
            self.ok(texte)
        else:
            self.echec(texte + (f" — {detail}" if detail else ""))
        return condition

    @property
    def reussi(self) -> bool:
        return all(ok is not False for ok, _ in self.lignes)

    def resume(self) -> str:
        symboles = {True: "✅", False: "❌", None: "ℹ️"}
        lignes = ["### Installation dans un Home Assistant neuf", ""]
        lignes += [f"- {symboles[ok]} {texte}" for ok, texte in self.lignes]
        return "\n".join(lignes) + "\n"


# ─────────────────────────────────────────────────────────────────────────────
# Fonctions pures (tests/test_installation_ha.py)
# ─────────────────────────────────────────────────────────────────────────────

def entree_esphome(config_entries: dict, entry_id: str) -> dict | None:
    """L'entrée `entry_id` dans le contenu de .storage/core.config_entries."""
    for entree in config_entries.get("data", {}).get("entries", []):
        if entree.get("entry_id") == entry_id:
            return entree
    return None


def longueur_cle(cle: str | None) -> int:
    """Octets de la clé Noise (base64 de 32 octets attendue), 0 si absente ou illisible."""
    if not cle:
        return 0
    try:
        return len(base64.b64decode(cle, validate=True))
    except ValueError:
        return 0


def horodatage(texte: str | None) -> float:
    """Epoch d'un horodatage ISO de HA (time_fired, timestamp.start), 0 sinon."""
    if not texte:
        return 0.0
    try:
        return dt.datetime.fromisoformat(texte).timestamp()
    except ValueError:
        return 0.0


def erreurs_de_trace(trace: dict) -> list[str]:
    """Erreurs d'une trace complète (trace/get) : celle du passage et celles des étapes.

    Une étape en `continue_on_error` qui échoue garde son erreur dans son élément de
    trace même quand le passage continue : c'est là qu'une poussée ratée se voit."""
    erreurs = []
    if trace.get("error"):
        erreurs.append(f"passage : {trace['error']}")
    for chemin, elements in (trace.get("trace") or {}).items():
        for element in elements:
            if element.get("error"):
                erreurs.append(f"{chemin} : {element['error']}")
    return erreurs


def entrees_blueprint() -> dict[str, Any]:
    """Entrées de l'automatisation (use_blueprint.input) : emplacements 3.x, pièces et
    personnalisation."""
    return {**EMPLACEMENTS, **PIECES, **RANGEE, **REGLABLES, "personnalisation": PERSONNALISATION}


def entites_de_test() -> list[str]:
    """Toutes les entités que les entrées nomment (elles doivent exister dans HA)."""
    entites = set()
    for valeur in EMPLACEMENTS.values():  # une liste : les autres télécommandes (ADR-0056)
        entites.update(valeur if isinstance(valeur, list) else [valeur])
    for cle, valeur in PIECES.items():
        if cle.endswith("_tuiles"):
            entites.update(valeur)
    entites.update(p["entite"] for p in PERSONNALISATION)
    for cle, valeur in RANGEE.items():
        if cle.startswith(("rangee_ligne_", "nabu_ligne_")):
            entites.update(valeur)
    entites.update(REGLABLES["reglables"])
    return sorted(entites)


def protocole_de(version: str | None) -> int:
    """Protocole de la tablette selon son sw_version (« 3.1.0 (ESPHome 2026.9.0) ») :
    2 (tuiles) à partir de 3.2.0, 1 sinon ou illisible — la règle du blueprint
    (variable `protocole`)."""
    m = re.match(r" *([0-9]+)[.]([0-9]+)[.]([0-9]+)", version or "")
    return 2 if m and tuple(int(x) for x in m.groups()) >= (3, 2, 0) else 1


def nombre_de_pieces() -> int:
    """« Nombre de pièces » des entrées (ADR-0066), 5 sans elle."""
    return int(PIECES.get("nombre_pieces", 5))


def tuiles_attendues() -> list[tuple[str, str]]:
    """(clé, type) des tuiles que le blueprint doit décrire pour ces entrées : la pièce 1
    depuis les entrées 3.x (places fixes), puis les vingt premières entités de chaque
    pièce choisie jusqu'au nombre de pièces (ADR-0066)."""
    tuiles = []
    premiere = "pc" if EMPLACEMENTS.get("pc") else "tv"
    for t, source in enumerate([premiere, "volet", "lumiere_1", "lumiere_2", "lumiere_3"]):
        if entite := EMPLACEMENTS.get(source):
            tuiles.append((f"t0{t}", TYPES_PAR_DOMAINE[entite.split(".")[0]]))
    for n in range(2, nombre_de_pieces() + 1):
        for t, entite in enumerate(PIECES.get(f"piece_{n}_tuiles", [])[:len(LETTRES)]):
            tuiles.append((f"t{n - 1}{LETTRES[t]}", TYPES_PAR_DOMAINE[entite.split(".")[0]]))
    return tuiles


def rangee_attendue() -> list[tuple[str, str]]:
    """(clé, type) des éléments de la rangée sous l'horloge (ADR-0031, clés h…) puis du
    panneau Ok Nabu (ADR-0041, clés n…) : les quatre premières entités de chaque ligne dont
    le type n'est pas une action."""
    elements = []
    for lettre, entree in (("h", "rangee"), ("n", "nabu")):
        for n in range(3):
            types = [TYPES_PAR_DOMAINE[e.split(".")[0]] for e in RANGEE.get(f"{entree}_ligne_{n + 1}", [])]
            elements += [(f"{lettre}{n}{i}", t) for i, t in enumerate([t for t in types if t != "act"][:4])]
    return elements


def entrees_de(payload: str) -> list[list[str]]:
    """« a|b;c|d; » → [['a', 'b'], ['c', 'd']] (définitions et états des tuiles)."""
    return [e.split("|") for e in (payload or "").split(";") if e]


def juger_definitions(definitions: str, icones_mdi: dict[str, str]) -> list[str]:
    """Écarts entre les définitions calculées par le blueprint et ce qu'on attend."""
    problemes = []
    entrees = entrees_de(definitions)
    nombre = [e for e in entrees if e[0] == "pn"]
    if [e[1:] for e in nombre] != [[str(nombre_de_pieces())]] or entrees[:1] != nombre[:1]:
        problemes.append(f"« pn » {nombre} au lieu de pn|{nombre_de_pieces()} en tête (ADR-0066)")
    pieces = {e[0]: e for e in entrees if e[0].startswith("p") and e[0] != "pn"}
    tuiles = {e[0]: e for e in entrees if e[0].startswith("t")}
    rangee = {e[0]: e for e in entrees if re.fullmatch(r"[hn][0-4][0-4]", e[0])}
    reglages = {e[0]: e for e in entrees if e[0] in ("hp", "hd", "np", "nd")}
    reglables = {e[0]: e for e in entrees if re.fullmatch(r"r[0-7]", e[0])}
    # pR et hp / hd / np / nd : deux champs ; hLI et nLI : sept (la classe en plus) ; tRT :
    # six ; rN : dix.
    if mauvaises := [e for e in entrees
                     if len(e) != (2 if e[0].startswith("p") or e[0] in reglages else 7 if e[0] in rangee
                                   else 10 if e[0] in reglables else 6)]:
        problemes.append(f"entrées mal formées : {mauvaises}")
    # Tuile − / + (ADR-0033) : type, option t et lien ; bornes en nombres, min < max, pas > 0.
    vus = [(cle, e[1], e[3], e[4]) for cle, e in reglables.items()]
    if vus != REGLABLES_ATTENDUS:
        problemes.append(f"tuile − / + {vus} au lieu de {REGLABLES_ATTENDUS}")
    for cle, e in reglables.items():
        try:
            mn, mx, pas = (float(x) for x in e[5:8])
        except ValueError:
            problemes.append(f"{cle} : bornes illisibles {e[5:8]}")
            continue
        if not (mn < mx and pas > 0):
            problemes.append(f"{cle} : bornes {e[5:8]}")
    attendus = {"hp": str(RANGEE["rangee_plantes"]), "hd": str(RANGEE["rangee_duree"]),
                "np": "-" if RANGEE["nabu_ecoute"] == "masquee" else RANGEE["nabu_ecoute"],
                "nd": str(RANGEE["nabu_duree"])}
    if {c: e[1] for c, e in reglages.items()} != attendus:
        problemes.append(f"réglages de la rangée {list(reglages.values())} au lieu de {attendus}")
    if [(cle, e[1]) for cle, e in rangee.items()] != rangee_attendue():
        problemes.append(f"rangée {[(c, e[1]) for c, e in rangee.items()]} au lieu de {rangee_attendue()}")
    for cle, details in RANGEE_DETAILS.items():
        for champ, attendu in details.items():
            vu = rangee.get(cle, [""] * 7)[{"complement": 4, "classe": 6}[champ]]
            if vu != attendu:
                problemes.append(f"{cle}.{champ} = {vu!r} au lieu de {attendu!r}")
    attendues = tuiles_attendues()
    if [(cle, e[1]) for cle, e in tuiles.items()] != attendues:
        problemes.append(f"tuiles {[(c, e[1]) for c, e in tuiles.items()]} au lieu de {attendues}")
    pieces_attendues = sorted({f"p{cle[1]}" for cle, _ in attendues})
    if sorted(pieces) != pieces_attendues:
        problemes.append(f"pièces {sorted(pieces)} au lieu de {pieces_attendues}")
    if pieces.get("p1", ["", ""])[1] != PIECES["piece_2_nom"]:
        problemes.append(f"nom de la pièce 2 : {pieces.get('p1')}")
    champs = {"icone": 2, "options": 3, "complement": 4, "nom": 5}
    for cle, details in TUILES_DETAILS.items():
        for champ, attendu in details.items():
            if champ == "icone":
                attendu = icones_mdi.get(attendu, "")
            vu = tuiles.get(cle, [""] * 6)[champs[champ]]
            if vu != attendu:
                problemes.append(f"{cle}.{champ} = {vu!r} au lieu de {attendu!r}")
    return problemes


def juger_clims(reglages: str, etats: str) -> list[str]:
    """Écarts des clés des clims de tuile (variables reglages_tuiles et etats_clims d'un
    passage à la connexion) : exactement CLIM_DE_TUILE, champs bien formés."""
    problemes = []
    nombre = re.compile(r"-?\d+(\.\d+)?")
    cr, ce = entrees_de(reglages), entrees_de(etats)
    if [e[0] for e in cr] != ["cr" + CLIM_DE_TUILE[1:]]:
        problemes.append(f"réglages pour {[e[0] for e in cr]} au lieu de cr{CLIM_DE_TUILE[1:]}")
    elif (len(cr[0]) != 7 or not all(nombre.fullmatch(x) for x in cr[0][1:4]) or cr[0][4] not in ("°C", "°F")
          or not re.fullmatch(r"[chdfebqsw]*", cr[0][5]) or float(cr[0][1]) >= float(cr[0][2])):
        problemes.append(f"réglages mal formés : {cr[0]}")
    if [e[0] for e in ce] != ["ce" + CLIM_DE_TUILE[1:]]:
        problemes.append(f"état pour {[e[0] for e in ce]} au lieu de ce{CLIM_DE_TUILE[1:]}")
    elif len(ce[0]) != 7 or not all(x == "nan" or nombre.fullmatch(x) for x in ce[0][1:3]) or not all(ce[0][3:]):
        problemes.append(f"état mal formé : {ce[0]}")
    return problemes


def variables_de_trace(trace: dict) -> dict[str, Any]:
    """Variables d'un passage (trace/get) : celles du déclencheur (les variables du
    blueprint) puis celles de chaque étape `variables:`."""
    variables: dict[str, Any] = {}
    for elements in (trace.get("trace") or {}).values():
        for element in elements:
            variables.update(element.get("changed_variables") or {})
    return variables


def appels_de_trace(trace: dict) -> list[dict]:
    """Actions appelées pendant un passage : {domain, service, service_data}."""
    appels = []
    for elements in (trace.get("trace") or {}).values():
        for element in elements:
            params = ((element.get("result") or {}).get("params")) or {}
            if params.get("domain") and params.get("service"):
                appels.append(params)
    return appels


def icones_du_blueprint(texte: str) -> dict[str, str]:
    """« mdi:nom » → code, lu entre les marqueurs du bloc généré du blueprint (un YAML
    autonome une fois désindenté ; le reste du blueprint a des !input)."""
    import textwrap

    import yaml  # tiré par esphome dans le job, par requirements-dev.txt en local

    bloc = texte.split("# >>> icones", 1)[1].split("\n", 1)[1].split("# <<< icones", 1)[0]
    return (yaml.safe_load(textwrap.dedent(bloc)) or {}).get("icones_mdi") or {}


# ─────────────────────────────────────────────────────────────────────────────
# La tablette virtuelle (programme de la plateforme host d'ESPHome)
# ─────────────────────────────────────────────────────────────────────────────

class Tablette:
    """Lance, arrête et relance le programme ; ses préférences (clé API comprise)
    restent dans `prefs` d'un lancement à l'autre, comme la NVS de la vraie."""

    def __init__(self, programme: Path, prefs: Path, captures: Path) -> None:
        self.programme = programme
        self.prefs = prefs
        self.captures = captures
        self.proc: subprocess.Popen | None = None
        self.journal = None
        self.lancements = 0

    def demarrer(self) -> float:
        self.lancements += 1
        self.prefs.mkdir(parents=True, exist_ok=True)
        self.captures.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, ESPHOME_PREFDIR=str(self.prefs.resolve()),
                   ESPHOME_SNAPSHOT_DIR=str(self.captures.resolve()), TZ=FUSEAU)
        self.journal = open(self.captures / f"tablette-{self.lancements}.log", "wb")  # noqa: SIM115
        self.proc = subprocess.Popen([str(self.programme)], env=env, stdout=self.journal,
                                     stderr=subprocess.STDOUT)
        logger.info("Tablette virtuelle lancée (%d), pid %d", self.lancements, self.proc.pid)
        return time.time()

    async def attendre_port(self, delai: float = 30.0) -> None:
        fin = time.monotonic() + delai
        while time.monotonic() < fin:
            if self.proc is not None and self.proc.poll() is not None:
                raise Echec(f"la tablette virtuelle s'est arrêtée (code {self.proc.returncode}), "
                            f"voir tablette-{self.lancements}.log")
            try:
                _, ecriture = await asyncio.open_connection(HOTE_TABLETTE, PORT_API)
                ecriture.close()
                await ecriture.wait_closed()
                return
            except OSError:
                await asyncio.sleep(0.5)
        raise Echec(f"l'API de la tablette virtuelle ne répond pas sur le port {PORT_API}")

    async def arreter(self) -> None:
        if self.proc is None:
            return
        self.proc.terminate()
        for _ in range(40):
            if self.proc.poll() is not None:
                break
            await asyncio.sleep(0.25)
        else:
            self.proc.kill()
            self.proc.wait()
        if self.journal:
            self.journal.close()
        self.proc = None


async def essayer_connexion(psk: str | None) -> str:
    """Se connecte à la tablette avec `psk` (None : en clair). « acceptée » ou le nom
    de l'exception d'aioesphomeapi."""
    from aioesphomeapi import APIClient, APIConnectionError

    client = APIClient(HOTE_TABLETTE, PORT_API, "", noise_psk=psk,
                       client_info="Tab5 installation CI")
    try:
        await asyncio.wait_for(client.connect(login=True), 20)
        await client.device_info()
    except APIConnectionError as exc:
        return type(exc).__name__
    except asyncio.TimeoutError:
        return "délai dépassé"
    finally:
        await client.disconnect(force=True)
    return "acceptée"


# ─────────────────────────────────────────────────────────────────────────────
# Home Assistant : REST et websocket
# ─────────────────────────────────────────────────────────────────────────────

class WS:
    """Websocket de HA : commandes (id → réponse) et événements abonnés."""

    def __init__(self, ws) -> None:
        self.ws = ws
        self.n = 0
        self.attente: dict[int, asyncio.Future] = {}
        self.evenements: list[dict] = []
        self.nouveau = asyncio.Event()
        self.tache: asyncio.Task | None = None

    async def authentifier(self, jeton: str) -> None:
        await self.ws.receive_json()  # auth_required
        await self.ws.send_json({"type": "auth", "access_token": jeton})
        reponse = await self.ws.receive_json()
        if reponse.get("type") != "auth_ok":
            raise Echec(f"websocket : authentification refusée ({reponse.get('type')})")
        self.tache = asyncio.create_task(self._lire())

    async def _lire(self) -> None:
        async for message in self.ws:
            if message.type.name != "TEXT":
                continue
            donnees = json.loads(message.data)
            for d in donnees if isinstance(donnees, list) else [donnees]:
                if d.get("type") == "event":
                    self.evenements.append(d["event"])
                    self.nouveau.set()
                elif (futur := self.attente.pop(d.get("id"), None)) and not futur.done():
                    futur.set_result(d)

    async def commande(self, type_: str, **champs) -> Any:
        self.n += 1
        futur = asyncio.get_running_loop().create_future()
        self.attente[self.n] = futur
        await self.ws.send_json({"id": self.n, "type": type_, **champs})
        reponse = await asyncio.wait_for(futur, 60)
        if not reponse.get("success", False):
            raise Echec(f"websocket {type_} : {reponse.get('error')}")
        return reponse.get("result")

    async def abonner(self, type_evenement: str) -> None:
        await self.commande("subscribe_events", event_type=type_evenement)

    async def attendre_evenement(self, type_evenement: str, apres: float, delai: float) -> dict | None:
        """Premier événement `type_evenement` émis à `apres` ou plus tard (epoch)."""
        fin = time.monotonic() + delai
        while True:
            for evt in self.evenements:
                if evt.get("event_type") == type_evenement and horodatage(evt.get("time_fired")) >= apres:
                    return evt
            reste = fin - time.monotonic()
            if reste <= 0:
                return None
            self.nouveau.clear()
            try:
                await asyncio.wait_for(self.nouveau.wait(), reste)
            except asyncio.TimeoutError:
                pass


class HA:
    def __init__(self, session, base: str, conteneur: str) -> None:
        self.session = session
        self.base = base.rstrip("/")
        self.conteneur = conteneur
        self.jeton: str | None = None
        self.rafraichissement = ""  # jeton de rafraîchissement, pour l'interface (captures_ha.py)
        self.ws: WS | None = None

    @property
    def _entetes(self) -> dict:
        return {"Authorization": f"Bearer {self.jeton}"} if self.jeton else {}

    async def requete(self, methode: str, chemin: str, attendu: tuple[int, ...] = (200,), **kw) -> Any:
        async with self.session.request(methode, self.base + chemin, headers=self._entetes, **kw) as r:
            texte = await r.text()
            if r.status not in attendu:
                raise Echec(f"{methode} {chemin} : HTTP {r.status} {texte[:300]}")
            try:
                return json.loads(texte) if texte else None
            except ValueError:
                return texte

    async def get(self, chemin: str, **kw) -> Any:
        return await self.requete("GET", chemin, **kw)

    async def post(self, chemin: str, donnees: Any = None, **kw) -> Any:
        return await self.requete("POST", chemin, json=donnees, **kw)

    async def attendre_http(self, delai: float = 240.0) -> list:
        """HA répond (page d'accueil de l'onboarding) : les étapes restantes."""
        fin = time.monotonic() + delai
        while time.monotonic() < fin:
            try:
                return await self.get("/api/onboarding")
            except Exception:  # noqa: BLE001 — HA démarre : connexion refusée, 502…
                await asyncio.sleep(2)
        raise Echec("Home Assistant ne répond pas sur /api/onboarding (voir docker logs)")

    async def onboarding(self, mot_de_passe: str) -> None:
        """Étape « créer un compte » de l'interface, puis le jeton de ce compte."""
        reponse = await self.post("/api/onboarding/users", {
            "client_id": CLIENT_ID, "name": "CI", "username": "ci",
            "password": mot_de_passe, "language": "fr",
        })
        async with self.session.post(self.base + "/auth/token", data={
            "grant_type": "authorization_code", "code": reponse["auth_code"], "client_id": CLIENT_ID,
        }) as r:
            if r.status != 200:
                raise Echec(f"/auth/token : HTTP {r.status}")
            jetons = await r.json()
            self.jeton = jetons["access_token"]
            self.rafraichissement = jetons.get("refresh_token", "")

    async def terminer_onboarding(self) -> None:
        """Les écrans suivants de l'onboarding (lieu, statistiques, intégrations)."""
        for chemin, donnees in (("/api/onboarding/core_config", None),
                                ("/api/onboarding/analytics", None),
                                ("/api/onboarding/integration",
                                 {"client_id": CLIENT_ID, "redirect_uri": CLIENT_ID + "?auth_callback=1"})):
            await self.post(chemin, donnees, attendu=(200, 403))

    async def attendre_demarrage(self, delai: float = 180.0) -> dict:
        fin = time.monotonic() + delai
        while time.monotonic() < fin:
            config = await self.get("/api/config")
            if config.get("state") == "RUNNING":
                return config
            await asyncio.sleep(2)
        raise Echec("Home Assistant n'a pas fini de démarrer (état RUNNING)")

    async def websocket(self) -> WS:
        ws = await self.session.ws_connect(self.base.replace("http", "ws", 1) + "/api/websocket",
                                           heartbeat=30, max_msg_size=0)
        self.ws = WS(ws)
        await self.ws.authentifier(self.jeton)
        return self.ws

    async def etats(self) -> dict[str, dict]:
        return {e["entity_id"]: e for e in await self.get("/api/states")}

    async def flux(self, chemin: str, handler: str, saisie: dict | None = None) -> dict:
        """Un flux de configuration ou d'options, comme l'interface : ouverture, puis
        une saisie (sinon les valeurs par défaut du formulaire)."""
        etape = await self.post(chemin, {"handler": handler, "show_advanced_options": False})
        if etape.get("type") != "form":
            return etape
        valeurs = {c["name"]: c["default"] for c in etape.get("data_schema", []) if "default" in c}
        valeurs.update(saisie or {})
        return await self.post(f"{chemin}/{etape['flow_id']}", valeurs)

    async def storage(self, nom: str) -> dict | None:
        """Un fichier de /config/.storage, lu dans le conteneur (propriété de root)."""
        proc = await asyncio.create_subprocess_exec(
            "docker", "exec", self.conteneur, "cat", f"/config/.storage/{nom}",
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        sortie, _ = await proc.communicate()
        if proc.returncode != 0 or not sortie:
            return None
        return json.loads(sortie)

    async def traces(self, item_id: str, domaine: str = "automation") -> list[dict]:
        return await self.ws.commande("trace/list", domain=domaine, item_id=item_id)

    async def trace(self, item_id: str, run_id: str, domaine: str = "automation") -> dict:
        return await self.ws.commande("trace/get", domain=domaine, item_id=item_id, run_id=run_id)


# ─────────────────────────────────────────────────────────────────────────────
# Le scénario
# ─────────────────────────────────────────────────────────────────────────────

async def creer_agenda(ha: HA, rapport: Rapport) -> None:
    """Un agenda de travail avec deux journées « Travail » (heures du planning)."""
    resultat = await ha.flux("/api/config/config_entries/flow", "local_calendar",
                             {"calendar_name": NOM_AGENDA, "import": "create_empty"})
    if resultat.get("type") != "create_entry":
        raise Echec(f"Calendrier local : flux terminé en « {resultat.get('type')} » ({resultat.get('reason')})")
    for _ in range(40):
        if AGENDA in await ha.etats():
            break
        await asyncio.sleep(0.5)
    else:
        raise Echec(f"{AGENDA} n'apparaît pas après l'ajout du Calendrier local")
    from zoneinfo import ZoneInfo

    aujourdhui = dt.datetime.now(ZoneInfo(FUSEAU)).date()
    for decalage in POSTES_AGENDA:
        jour = (aujourdhui + dt.timedelta(days=decalage)).isoformat()
        await ha.post("/api/services/calendar/create_event", {
            "entity_id": AGENDA, "summary": "Travail",
            "start_date_time": f"{jour} 09:00:00", "end_date_time": f"{jour} 17:30:00",
        })
    rapport.ok(f"agenda de travail {AGENDA} (Calendrier local) avec deux journées « Travail »")


async def entree_de_l_agenda(ha: HA) -> str:
    return next(e["entry_id"] for e in await ha.ws.commande("config_entries/get", domain="local_calendar")
                if e.get("title") == NOM_AGENDA)


async def panne_de_l_agenda(ha: HA, en_panne: bool) -> None:
    """L'agenda de travail tombe en panne ou revient : son fichier remplacé par un dossier,
    le Calendrier local ne peut plus le lire (OSError → ConfigEntryNotReady, HA réessaie).
    La vraie intégration, sans rien simuler."""
    commande = (f"mv {FICHIER_AGENDA} {FICHIER_AGENDA}.garde && mkdir {FICHIER_AGENDA}" if en_panne
                else f"rmdir {FICHIER_AGENDA} && mv {FICHIER_AGENDA}.garde {FICHIER_AGENDA}")
    proc = await asyncio.create_subprocess_exec("docker", "exec", ha.conteneur, "sh", "-c", commande)
    if await proc.wait() != 0:
        raise Echec(f"docker exec sh -c « {commande} » a échoué")
    await recharger_entree(ha, await entree_de_l_agenda(ha))


def postes(payload: str | None) -> dict[int, str]:
    """{rang du jour: heures} des jours travaillés d'une poussée des jours."""
    champs = [e.strip().split("|") for e in (payload or "").split(";") if e.strip()]
    return {int(c[0]): c[8] for c in champs if c[5] == "0"}


async def jours_pousses(ha: HA, apres: float, muet: bool, delai: float = 60.0) -> tuple[bool, str | None, str]:
    """Poussée complète relancée par le changement de l'agenda (sensor.tab5_agendas) depuis
    `apres`, celle dont agenda_muet vaut `muet` : (trouvée ?, payload des jours ou None s'ils
    ne sont pas partis, ce qui a été vu)."""
    fin = time.monotonic() + delai
    vu: list = []
    while time.monotonic() < fin:
        vu = []
        for t in await ha.traces(ID_POUSSEE):
            if (t.get("script_execution") != "finished" or "tab5_agendas" not in (t.get("trigger") or "")
                    or horodatage((t.get("timestamp") or {}).get("start")) < apres):
                continue
            trace = await ha.trace(ID_POUSSEE, t["run_id"])
            valeur = variables_de_trace(trace).get("agenda_muet")
            vu.append(valeur)
            if valeur is muet:
                jours = [a["service_data"].get("payload") for a in appels_de_trace(trace)
                         if a["service"].endswith("_tab5_maj_previsions_jours_bulk")]
                return True, (jours[0] if jours else None), f"{len(jours)} envoi(s) des jours"
        await asyncio.sleep(1)
    return False, None, f"aucun passage de {ID_POUSSEE} avec agenda_muet = {muet} (vus : {vu})"


async def verifier_agenda_muet(ha: HA, rapport: Rapport) -> None:
    """Un agenda de travail en panne n'est pas un agenda vide (24/12/2026) : tous ses jours
    partaient en « repos » et le réveil ne sonnait pas. Constaté dans un vrai HA : ce que
    calendar.get_events répond pour un agenda indisponible, seul puis avec un autre qui
    marche, et ce que la tablette reçoit (tests/test_agenda_muet.py, sans HA)."""
    rendu = str(await ha.post("/api/template", {
        "template": "{{ none | int('nan') }}|{{ none | float('nan') }}|{{ 'x' | int(none) }}"}))
    rapport.verifier(rendu == "nan|nan|None", "filtres int et float de HA : une valeur inconnue donne nan (« -- »)",
                     f"rendu {rendu!r}")

    async def demander(*agendas: str) -> Any:
        jour = dt.date.today()
        try:
            reponse = await ha.post("/api/services/calendar/get_events?return_response", {
                "entity_id": list(agendas), "start_date_time": f"{jour} 00:00:00",
                "end_date_time": f"{jour + dt.timedelta(days=5)} 00:00:00"})
        except Echec as exc:
            return str(exc)
        return sorted(reponse["service_response"])

    autre = next((e for e, x in sorted((await ha.etats()).items())
                  if e.startswith("calendar.") and e != AGENDA and x["state"] != "unavailable"), "")
    rapport.verifier(await demander(AGENDA, autre) == sorted([AGENDA, autre]),
                     f"contre-épreuve : {AGENDA} et {autre} répondent tous les deux", "un des deux manque")

    # Un rendez-vous dans deux heures, à garder pendant la panne (le mot de travail le distingue
    # des postes).
    async def rendez_vous_pousses() -> tuple[int, list[str]]:
        """(passages où aucun agenda n'a répondu, listes envoyées par ces passages) si l'agenda
        est en panne ; sinon (passages où il a répondu, leurs listes)."""
        passages, listes = 0, []
        for t in await ha.traces("tab5_rdv_prochains", "script"):
            if t.get("state") != "stopped" or horodatage((t.get("timestamp") or {}).get("start")) < debut:
                continue
            trace = await ha.trace("tab5_rdv_prochains", t["run_id"], "script")
            if (variables_de_trace(trace).get("rdv_lus") == []) is not en_panne:
                continue
            passages += 1
            listes += [str(a["service_data"].get("payload")) for a in appels_de_trace(trace)
                       if a["service"].endswith("_tab5_maj_rdv_prochains")]
        return passages, listes

    async def attendre_rendez_vous() -> tuple[int, list[str]]:
        fin, vus = time.monotonic() + 30, (0, [])
        while not vus[1] and time.monotonic() < fin:
            await ha.post("/api/services/script/turn_on", {"entity_id": "script.tab5_rdv_prochains"})
            await asyncio.sleep(2)
            vus = await rendez_vous_pousses()
        return vus

    from zoneinfo import ZoneInfo

    await ha.post("/api/services/input_text/set_value", {"entity_id": "input_text.tab5_mot_travail", "value": "travail"})
    heure = dt.datetime.now(ZoneInfo(FUSEAU)) + dt.timedelta(hours=2)
    await ha.post("/api/services/calendar/create_event", {
        "entity_id": AGENDA, "summary": "Dentiste", "start_date_time": f"{heure:%Y-%m-%d %H:%M:%S}",
        "end_date_time": f"{heure + dt.timedelta(minutes=30):%Y-%m-%d %H:%M:%S}"})
    debut, en_panne = time.time(), False
    passages, listes = await attendre_rendez_vous()
    rapport.verifier(bool(listes) and listes[-1].endswith("|Dentiste"), "le rendez-vous part vers la tablette",
                     f"{passages} passage(s), envois {listes}")

    panne = debut = time.time()
    await panne_de_l_agenda(ha, True)
    try:
        etat = await attendre_attribut(ha, AGENDA, None, "unavailable")
        rapport.verifier(etat == "unavailable", f"{AGENDA} en panne : unavailable", f"état {etat!r}")
        seul, deux = await demander(AGENDA), await demander(AGENDA, autre)
        rapport.verifier(isinstance(seul, str), "get_events d'un agenda indisponible : HA refuse, aucune réponse",
                         f"réponse {seul!r}")
        rapport.info(f"réponse de HA pour l'agenda indisponible seul : {seul}")
        rapport.verifier(deux == [autre], "avec un autre agenda : HA ne répond que pour l'autre", f"réponse {deux!r}")
        vu, jours, detail = await jours_pousses(ha, panne, True)
        rapport.verifier(vu and postes(jours) == POSTES_AGENDA,
                         "agenda muet : les postes connus partent toujours, avec leurs heures", f"{detail}, {postes(jours)}")
        # Rendez-vous : les passages où l'agenda n'a pas répondu (un passage de l'instant
        # d'avant la panne, encore normal, ne compte pas).
        en_panne = True
        passages, listes = await attendre_rendez_vous()
        rapport.verifier(bool(listes) and all(x.endswith("|Dentiste") for x in listes),
                         "agenda muet : le rendez-vous connu reste sur la tablette", f"{passages} passage(s), envois {listes}")
    finally:
        retour = time.time()
        await panne_de_l_agenda(ha, False)
    vu, jours, detail = await jours_pousses(ha, retour, False)
    rapport.verifier(vu and postes(jours) == POSTES_AGENDA, "agenda revenu : relu tout de suite, mêmes postes",
                     f"{detail}, {postes(jours)}")


async def attendre_attribut(ha: HA, entity_id: str, attribut: str | None, attendu: str,
                            delai: float = 30.0) -> Any:
    """État (attribut None) ou attribut d'une entité, dès qu'il vaut `attendu` ; sinon
    la dernière valeur lue au bout de `delai`."""
    fin = time.monotonic() + delai
    valeur = None
    while time.monotonic() < fin:
        etat = (await ha.etats()).get(entity_id) or {}
        valeur = etat.get("state") if attribut is None else (etat.get("attributes") or {}).get(attribut)
        if valeur == attendu:
            break
        await asyncio.sleep(0.5)
    return valeur


async def choisir_sources(ha: HA, rapport: Rapport) -> None:
    """« Tab5 · … » : chaque liste de SOURCES réglée comme à la souris (select.select_option),
    puis ce que les packages en déduisent (DEDUITS). Les listes sont des modèles à
    déclencheurs : une entité ajoutée (l'agenda) n'y apparaît qu'après
    entity_registry_updated, d'où l'attente de l'option."""
    for liste, option in SOURCES.items():
        fin = time.monotonic() + 30
        options: list = []
        while time.monotonic() < fin:
            options = ((await ha.etats()).get(liste) or {}).get("attributes", {}).get("options") or []
            if option in options:
                break
            await asyncio.sleep(0.5)
        else:
            raise Echec(f"liste {liste} : option {option} absente ({options})")
        await ha.post("/api/services/select/select_option", {"entity_id": liste, "option": option})
        etat = await attendre_attribut(ha, liste, None, option)
        rapport.verifier(etat == option, f"liste {liste} réglée sur {option}", f"état {etat!r}")
    for (entity_id, attribut), attendu in DEDUITS.items():
        valeur = await attendre_attribut(ha, entity_id, attribut, attendu)
        rapport.verifier(valeur == attendu, f"{entity_id} ({attribut}) = {attendu}, trouvé sans placeholder",
                         f"valeur {valeur!r}")


async def attendre_vigilance(ha: HA, globale: str, phenomenes: str, option: str,
                             delai: float = 30.0) -> tuple[bool, str]:
    """Attend (`delai` au plus) que « Tab5 Weather warnings » dise ce niveau et ces 11 cases, lus
    dans la source de cette option (« none » pour « None »). Rend (réussi, ce qui a été vu)."""
    source = "none" if option == "None" else option
    fin = time.monotonic() + delai
    vu: tuple = (None, None, None)
    while time.monotonic() < fin:
        etat = (await ha.etats()).get("sensor.tab5_vigilance") or {}
        attributs = etat.get("attributes") or {}
        vu = (etat.get("state"), attributs.get("phenomenes"), attributs.get("source"))
        if vu == (globale, phenomenes, source):
            return True, ""
        await asyncio.sleep(0.5)
    return False, f"état {vu[0]!r}, phenomenes {vu[1]!r}, source {vu[2]!r}"


async def poser_vigilances(ha: HA, rapport: Rapport, source: str, capteur: str, pose: list, origine: tuple) -> None:
    """Pose par l'API chaque état de `pose` (état, attributs, niveau attendu, cases attendues) sur
    le capteur de cette source, déjà choisie, puis remet l'état d'avant (`origine` : le niveau et
    les cases qu'il donne)."""
    avant = (await ha.etats()).get(capteur) or {}
    for etat, attributs, globale, phenomenes in [*pose, (avant.get("state"), avant.get("attributes") or {}, *origine)]:
        await ha.post(f"/api/states/{capteur}", {"state": etat, "attributes": attributs})
        ok, vu = await attendre_vigilance(ha, globale, phenomenes, source)
        rapport.verifier(ok, f"capteur {source} « {etat} » : {globale}, {phenomenes}", vu)


async def taire(ha: HA, rapport: Rapport, source: str, origine: tuple) -> None:
    """Pose « unavailable » sur toutes les entités de cette source, déjà choisie (MUETTES), fait
    recalculer la liste des sources pendant la coupure, puis remet leurs états (`origine` : le
    niveau et les cases qu'ils donnent)."""
    etats = await ha.etats()
    avant = {e: etats.get(e) or {} for e in MUETTES[source]}
    for e, etat in avant.items():
        gardes = {k: v for k, v in (etat.get("attributes") or {}).items() if k in RECONNUES_A}
        await ha.post(f"/api/states/{e}", {"state": "unavailable", "attributes": gardes})
    ok, vu = await attendre_vigilance(ha, "unknown", VIGILANCES_VERTES, source)
    rapport.verifier(ok, f"source {source} muette : unknown, cases vertes", vu)
    # Changer la zone recalcule la liste ; son attribut `choisis` dit quand c'est fait.
    for zone in ("zone.home", ""):
        await ha.post("/api/services/input_text/set_value", {"entity_id": ZONE_CHOISIE, "value": zone})
        fin = time.monotonic() + 30
        lue = None
        while time.monotonic() < fin and lue != zone:
            attributs = ((await ha.etats()).get("sensor.tab5_sources_meteo") or {}).get("attributes") or {}
            lue = (attributs.get("choisis") or {}).get("zone")
            await asyncio.sleep(0.1)
        rapport.verifier(lue == zone, f"liste des sources recalculée pendant la coupure (zone « {zone} »)", f"zone {lue!r}")
    ok, vu = await attendre_vigilance(ha, "unknown", VIGILANCES_VERTES, source)
    rapport.verifier(ok, f"source {source} muette, liste recalculée : toujours unknown", vu)
    for e, etat in avant.items():
        await ha.post(f"/api/states/{e}", {"state": etat.get("state"), "attributes": etat.get("attributes") or {}})
    ok, vu = await attendre_vigilance(ha, *origine, source)
    rapport.verifier(ok, f"source {source} de retour : {origine[0]}, {origine[1]}", vu)


async def verifier_vigilances(ha: HA, rapport: Rapport) -> None:
    """Les vigilances DWD et CAP Alerts trouvées (DEDUITS_LISTES), puis chaque source de
    VIGILANCES choisie comme à la souris et ce qu'en tire « Tab5 Weather warnings » (état et
    `phenomenes`). DWD, CAP Alerts et Vigie passent par la macro importée de custom_templates/ :
    c'est aussi la preuve que l'import marche dans un HA neuf. Vigie muette (VIGIE_MUETTE) et
    MeteoAlarm, DWD et CAP Alerts muettes (MUETTES) au passage ; enfin les états du capteur Météo-France depuis HA 2026.12 (VIGILANCES_MF), lus par
    le vrai moteur de HA."""
    for (entity_id, attribut), attendu in DEDUITS_LISTES.items():
        fin = time.monotonic() + 30
        valeur: Any = None
        while time.monotonic() < fin:
            valeur = ((await ha.etats()).get(entity_id) or {}).get("attributes", {}).get(attribut)
            if isinstance(valeur, list) and sorted(valeur) == attendu:
                break
            await asyncio.sleep(0.5)
        rapport.verifier(isinstance(valeur, list) and sorted(valeur) == attendu,
                         f"{entity_id} ({attribut}) = {attendu}, trouvés à leurs attributs", f"valeur {valeur!r}")
    for option, globale, phenomenes in VIGILANCES:
        await ha.post("/api/services/input_select/select_option", {"entity_id": LISTE_VIGILANCES, "option": option})
        ok, vu = await attendre_vigilance(ha, globale, phenomenes, option)
        rapport.verifier(ok, f"vigilances « {option} » : {globale}, {phenomenes}", vu)
        if option in MUETTES:
            await taire(ha, rapport, option, (globale, phenomenes))
        if option == "Vigie":
            # Vigie muette (VIGIE_MUETTE) : inconnu, jamais « Vert ». Son capteur est remis après
            # chaque état : le même résultat deux fois de suite ne prouverait rien du second.
            for etat, attributs in VIGIE_MUETTE:
                await poser_vigilances(ha, rapport, "Vigie", CAPTEUR_VIGILANCE_VIGIE,
                                       [(etat, attributs, "unknown", VIGILANCES_VERTES)], (globale, phenomenes))
    # Météo-France est la dernière source choisie : ses mots de HA 2026.12, puis l'état d'avant.
    pose = [(e, a, globale, f"Vert|Vert|{orages}|" + "|".join(["Vert"] * 8))
            for e, a, globale, orages in VIGILANCES_MF]
    await poser_vigilances(ha, rapport, "Météo-France", CAPTEUR_VIGILANCE_MF, pose, VIGILANCES[-1][1:])


def releve_de(etat: dict, source: str) -> bool:
    """L'état du capteur de pluie porte un relevé venu de `source` elle-même : celui du repli
    Open-Meteo de Vigie (attribut `source` = « Open-Meteo », ADR-0085) dit au contraire que
    Vigie a manqué."""
    return ((etat.get("attributes") or {}).get("source") == source
            and CODE_RELEVE.match(etat.get("state") or "") is not None)


def appels_sans_reponse(entrees: list[dict], depuis: float, hote: str) -> tuple[int, str | None]:
    """(nombre, une URL) des appels de rest_command.tab5_pluie à `hote` restés sans
    réponse exploitable du service (délai dépassé, erreur réseau, HTTP 429 ou 5xx), dans
    les entrées du journal de HA (lignes_du_journal) datées de `depuis` (epoch) ou après."""
    motif = motif_sans_reponse(hote)
    nombre, url = 0, None
    for entree in entrees:
        if entree["quand"] < depuis:
            continue
        for m in motif.finditer(entree["message"]):
            nombre += 1
            url = url or m.group(1) or m.group(2)
    return nombre, url


async def sonder(url: str) -> str:
    """Ce que le runner lui-même obtient de `url`, avec le délai de rest_command (15 s) :
    dit si le service est injoignable d'ici ou seulement depuis le conteneur de HA."""
    import urllib.error
    import urllib.request

    def appel() -> str:
        debut = time.monotonic()
        requete = urllib.request.Request(url, headers={"User-Agent": "M5-Tab5-ESPHome-LVGL (CI installation-ha)"})
        try:
            with urllib.request.urlopen(requete, timeout=15) as reponse:
                return f"HTTP {reponse.status} en {time.monotonic() - debut:.1f} s"
        except urllib.error.HTTPError as err:
            return f"HTTP {err.code} en {time.monotonic() - debut:.1f} s"
        except Exception as err:  # délai dépassé, DNS, connexion refusée : tout se rapporte
            return f"{type(err).__name__} après {time.monotonic() - debut:.0f} s ({err})"

    return await asyncio.to_thread(appel)


async def attendre_releve_pluie(ha: HA, source: str, delai: float) -> dict:
    """État de sensor.tab5_pluie_dans_l_heure dès qu'il porte un relevé de `source`,
    sinon le dernier lu au bout de `delai` secondes."""
    fin = time.monotonic() + delai
    etat: dict = {}
    while time.monotonic() < fin:
        etat = (await ha.etats()).get("sensor.tab5_pluie_dans_l_heure") or {}
        attributs = etat.get("attributes") or {}
        if attributs.get("source") == source and CODE_RELEVE.match(etat.get("state") or ""):
            break
        await asyncio.sleep(1)
    return etat


async def verifier_pluie_sans_cle(ha: HA, rapport: Rapport, source: str, hote: str) -> None:
    """« Tab5 · next-hour rain source » sur `source` (PLUIES_SANS_CLE) : le capteur à
    déclencheurs appelle rest_command.tab5_pluie aux coordonnées de zone.home et en tire
    un relevé et 9 barres ; puis retour à Météo-France (données de test), avant l'ajout
    de la tablette. Jusqu'à TENTATIVES_PLUIE essais ; « non jugé » (pas d'échec) si le
    journal de HA montre que `hote` n'a pas répondu (motif_sans_reponse)."""
    avant = ((await ha.etats()).get("sensor.tab5_pluie_dans_l_heure") or {}).get("state")
    debut = time.time()
    await ha.post("/api/services/input_select/select_option", {"entity_id": LISTE_PLUIE, "option": source})
    etat = await attendre_releve_pluie(ha, source, 45)
    essai = 1
    while not releve_de(etat, source) and essai < TENTATIVES_PLUIE:
        # La liste sur « None » (aucun appel) puis de nouveau sur la source : seul le capteur
        # de pluie se relance (event_template_reloaded relancerait ceux de cinq autres packages).
        essai += 1
        await ha.post("/api/services/input_select/select_option", {"entity_id": LISTE_PLUIE, "option": "None"})
        await asyncio.sleep(2)
        await ha.post("/api/services/input_select/select_option", {"entity_id": LISTE_PLUIE, "option": source})
        etat = await attendre_releve_pluie(ha, source, 30)
    attributs = etat.get("attributes") or {}
    barres = [b for b in (attributs.get("barres") or "").split(";") if b]
    code_lu = releve_de(etat, source)
    releve = code_lu and len(barres) == 9
    texte = f"pluie « {source} » (rest_command, sans clé) : relevé {etat.get('state')}, 9 barres"
    # Un relevé lu = le service a répondu : des barres fausses restent notre faute, journal ou
    # pas. Marge de 2 s : le journal est daté à la milliseconde par l'horloge du même hôte.
    sans_reponse, url = (0, None) if code_lu else appels_sans_reponse(await lire_journal(ha), debut - 2, hote)
    if releve:
        rapport.ok(texte + (f" (essai {essai} sur {TENTATIVES_PLUIE})" if essai > 1 else ""))
    elif sans_reponse:
        # Le repli de Vigie (ADR-0085) a pu remplir la carte malgré tout : on le dit.
        repli = (f" ; le repli {attributs.get('source')} a pris le relais : relevé {etat.get('state')}, "
                 f"{len(barres)} barres" if CODE_RELEVE.match(etat.get("state") or "") else "")
        rapport.avertir(f"pluie « {source} » NON JUGÉE : le service n'a pas répondu à HA "
                        f"({sans_reponse} appel(s) de rest_command sans réponse en {essai} essais, journal de HA : "
                        "délai dépassé, erreur réseau, HTTP 429 ou 5xx) ; le runner lui-même : "
                        + (await sonder(url) if url else "pas d'URL relevée") + repli)
    else:
        rapport.echec(f"{texte} — état {etat.get('state')!r}, barres {attributs.get('barres')!r}, "
                      f"source {attributs.get('source')!r} après {essai} essais ; le service a répondu "
                      "(aucun délai dépassé ni erreur réseau au journal de HA) : lecture de la réponse "
                      "ou URL à revoir (rest_command.tab5_pluie, packages/tab5_meteo_sources.yaml)")
    await ha.post("/api/services/input_select/select_option", {"entity_id": LISTE_PLUIE, "option": "Météo-France"})
    retour = await attendre_attribut(ha, "sensor.tab5_pluie_dans_l_heure", None, avant)
    rapport.verifier(retour == avant, f"pluie remise sur Météo-France ({avant})", f"état {retour!r}")


async def verifier_tablette_detectee(ha: HA, rapport: Rapport) -> None:
    """La tablette ajoutée est trouvée par le modèle de son appareil (sensor.tab5_tablette),
    sans nom d'entité écrit dans les packages, et son miroir de liaison est `on`."""
    api = f"binary_sensor.{PREFIXE_ENTITES}_ha_api_status"
    trouve = await attendre_attribut(ha, "sensor.tab5_tablette", "api", api)
    rapport.verifier(trouve == api, f"tablette détectée par son modèle (sensor.tab5_tablette : {api})",
                     f"attribut api = {trouve!r}")
    liaison = await attendre_attribut(ha, "binary_sensor.tab5_connectee", None, "on")
    rapport.verifier(liaison == "on", "miroir binary_sensor.tab5_connectee à on", f"état {liaison!r}")
    attributs = ((await ha.etats()).get("sensor.tab5_tablette") or {}).get("attributes", {})
    rapport.info("entités de la tablette détectées : " + ", ".join(
        f"{cle}={valeur or '—'}" for cle, valeur in attributs.items()
        if cle not in ("friendly_name", "icon")))


async def verifier_blueprint(ha: HA, rapport: Rapport) -> None:
    """Le blueprint copié dans config/ (étape 4, point 6) est lu par HA sans erreur."""
    liste = await ha.ws.commande("blueprint/list", domain="automation")
    if CHEMIN_BLUEPRINT not in liste:
        raise Echec(f"blueprint {CHEMIN_BLUEPRINT} absent de la liste de HA : {sorted(liste)}")
    if erreur := liste[CHEMIN_BLUEPRINT].get("error"):
        raise Echec(f"blueprint {CHEMIN_BLUEPRINT} refusé par HA : {erreur}")
    rapport.ok(f"blueprint {CHEMIN_BLUEPRINT} chargé par HA")


async def creer_automatisation(ha: HA, rapport: Rapport) -> None:
    """« Vos appareils » : une automatisation depuis le blueprint, entités choisies."""
    etats = await ha.etats()
    manquantes = [e for e in entites_de_test() if e not in etats]
    if manquantes:
        domaines = sorted({e.split(".")[0] for e in manquantes})
        existantes = sorted(e for e in etats if e.split(".")[0] in domaines)
        raise Echec(f"entités de test absentes : {manquantes} ; présentes : {existantes}")

    await enregistrer_automatisation(ha, entrees_blueprint())
    for _ in range(40):
        automatisations = [e for e in (await ha.etats()).values()
                           if e["entity_id"].startswith("automation.")
                           and e["attributes"].get("id") == ID_AUTOMATISATION]
        if automatisations and automatisations[0]["state"] == "on":
            rapport.ok(f"automatisation du blueprint créée et active ({automatisations[0]['entity_id']})")
            return
        await asyncio.sleep(0.5)
    raise Echec(f"l'automatisation {ID_AUTOMATISATION} n'est pas active après sa création")


async def ajouter_tablette(ha: HA, rapport: Rapport) -> str:
    """Étape 6 : Paramètres → Appareils et services → Ajouter → ESPHome → hôte, port."""
    flux = "/api/config/config_entries/flow"
    etape = await ha.post(flux, {"handler": "esphome", "show_advanced_options": False})
    if etape.get("type") != "form" or etape.get("step_id") != "user":
        raise Echec(f"flux ESPHome : première étape inattendue {etape}")
    resultat = await ha.post(f"{flux}/{etape['flow_id']}", {"host": HOTE_TABLETTE, "port": PORT_API})
    if resultat.get("type") != "create_entry":
        raise Echec("flux ESPHome : pas d'entrée créée directement — étape "
                    f"« {resultat.get('step_id')} », erreurs {resultat.get('errors')}, "
                    f"type {resultat.get('type')}, raison {resultat.get('reason')}")
    entree = resultat["result"]
    rapport.ok(f"tablette ajoutée sans saisir de clé (entrée « {resultat.get('title')} »)")
    return entree["entry_id"]


async def attendre_cle(ha: HA, entry_id: str, delai: float = 60.0) -> tuple[str, float]:
    """La clé que HA a donnée à la tablette, relue dans core.config_entries."""
    fin = time.monotonic() + delai
    while time.monotonic() < fin:
        contenu = await ha.storage("core.config_entries")
        entree = entree_esphome(contenu or {}, entry_id)
        cle = (entree or {}).get("data", {}).get("noise_psk")
        if longueur_cle(cle) == 32:
            return cle, time.time()
        await asyncio.sleep(0.25)
    raise Echec("aucune clé de 32 octets dans core.config_entries (data.noise_psk) "
                f"{delai:.0f} s après l'ajout (voir docker logs : provisioning)")


async def verifier_option_decochee(ha: HA, entry_id: str, rapport: Rapport) -> None:
    """ADR-0025 : « Autoriser l'appareil à effectuer des actions Home Assistant » n'est
    plus une étape du guide. Elle doit rester à sa valeur par défaut (décochée) :
    cochée, le test ne prouverait plus que la tablette s'en passe."""
    entree = entree_esphome(await ha.storage("core.config_entries") or {}, entry_id) or {}
    rapport.verifier(entree.get("options", {}).get("allow_service_calls") is not True,
                     "option « actions HA » laissée décochée : plus une étape de l'installation (ADR-0025)",
                     "cochée dans core.config_entries")


async def verifier_cle(ha: HA, entry_id: str, cle: str, rapport: Rapport) -> None:
    """La clé est gardée deux fois par HA (entrée, et esphome.encryption_keys par MAC),
    ouvre la tablette, et la tablette refuse désormais la clé nulle et le clair."""
    from aioesphomeapi import ZERO_NOISE_PSK

    rapport.ok("clé API générée par HA et gardée dans core.config_entries (32 octets, non affichée)")
    entree = entree_esphome(await ha.storage("core.config_entries") or {}, entry_id) or {}
    cles = ((await ha.storage("esphome.encryption_keys")) or {}).get("data", {}).get("keys", {})
    rapport.verifier(cles.get(entree.get("unique_id")) == cle,
                     "même clé dans esphome.encryption_keys (MAC de la tablette)",
                     f"{len(cles)} clé(s) gardée(s), aucune identique pour {entree.get('unique_id')}")
    rapport.verifier((r := await essayer_connexion(cle)) == "acceptée",
                     "la clé gardée par HA ouvre la tablette", r)
    rapport.verifier((r := await essayer_connexion(ZERO_NOISE_PSK)) == "InvalidEncryptionKeyAPIError",
                     "clé nulle (appairage) refusée une fois la clé posée", f"résultat : {r}")
    rapport.verifier((r := await essayer_connexion(None)) == "RequiresEncryptionAPIError",
                     "connexion en clair refusée une fois la clé posée", f"résultat : {r}")


# Issues d'un passage refusé parce qu'un autre tourne (mode single, max atteint) : la
# poussée complète est en `mode: single`, et une deuxième connexion rapprochée (autrefois
# le rechargement qui suivait l'option « actions HA ») tombe pendant la première.
# Rapportées, pas fautives, si un autre passage du même déclencheur a abouti.
REFUS_DE_MODE = ("failed_single", "failed_max_runs")


def resume_passage(t: dict) -> str:
    return (f"{(t.get('timestamp') or {}).get('start', '?')[11:19]} {t.get('state')}/"
            f"{t.get('script_execution')} (étape {t.get('last_step')}){' — ' + t['error'] if t.get('error') else ''}")


async def attendre_traces(ha: HA, apres: float, rapport: Rapport, attendues=TRACES_ATTENDUES,
                          delai: float = 150.0) -> None:
    """Chaque (automatisation, déclencheur) de `attendues` : ses passages depuis `apres`,
    jugés quand l'un a abouti et qu'aucun ne tourne encore. Au moins un « finished »,
    aucune étape en erreur, et aucun passage en erreur ni arrêté par ses conditions (le
    cas de la poussée complète sans l'entité « HA API Status », vu le 28/09/2026)."""
    fin = time.monotonic() + delai
    restantes = list(attendues)
    vus: dict[tuple[str, str], list[dict]] = {}
    while restantes and time.monotonic() < fin:
        for item_id, declencheur in list(restantes):
            passages = [t for t in await ha.traces(item_id)
                        if declencheur in (t.get("trigger") or "")
                        and horodatage((t.get("timestamp") or {}).get("start")) >= apres]
            vus[(item_id, declencheur)] = passages
            finis = any(t.get("script_execution") == "finished" for t in passages)
            if finis and all(t.get("state") == "stopped" for t in passages):
                restantes.remove((item_id, declencheur))
                await juger_passages(ha, item_id, declencheur, passages, rapport)
        if restantes:
            await asyncio.sleep(2)
    for item_id, declencheur in restantes:
        passages = vus.get((item_id, declencheur)) or []
        rapport.echec(f"{item_id} ({declencheur}) : aucun passage abouti en {delai:.0f} s — "
                      + ("; ".join(resume_passage(t) for t in passages) or "aucun passage"))


def declencheur_meteo(trace: dict) -> bool:
    """Passage du blueprint lancé par un déclencheur de la météo (meteo_rechargement,
    meteo_demarrage, meteo_liste : mêmes événements que rechargement et demarrage_ha).
    Arrêté par les conditions, c'est que la section « Météo » est vide ou les listes déjà à
    jour : rien à écrire, voulu, ce n'est pas une poussée ratée."""
    declencheur = variables_de_trace(trace).get("trigger") or {}
    return str(declencheur.get("id", "")).startswith("meteo_")


async def juger_passages(ha: HA, item_id: str, declencheur: str, passages: list[dict], rapport: Rapport) -> None:
    fautifs = []
    for t in passages:
        execution = t.get("script_execution")
        if execution in REFUS_DE_MODE:
            rapport.info(f"{item_id} ({declencheur}) : un passage refusé ({execution}), un autre tournait")
        elif execution == "failed_conditions" and declencheur_meteo(await ha.trace(item_id, t["run_id"])):
            rapport.info(f"{item_id} ({declencheur}) : passage de la météo du blueprint, rien à écrire (conditions)")
        elif execution != "finished":
            fautifs.append(resume_passage(t))
        elif erreurs := erreurs_de_trace(await ha.trace(item_id, t["run_id"])):
            fautifs.append(f"{resume_passage(t)} : " + " ; ".join(erreurs[:5]))
    rapport.verifier(not fautifs, f"trace {item_id} ({declencheur}) terminée sans erreur", " | ".join(fautifs))


async def rapporter_apres_creation(ha: HA, cree: float, rapport: Rapport) -> None:
    """Ce que le blueprint a fait depuis la création de son automatisation, sans
    reconnexion de la tablette : ses déclencheurs sont la connexion, la demande des
    zones (une par connexion), le rechargement des automatisations (sa propre
    création), les changements d'état et les mesures toutes les 5 minutes. Rapporté
    pour relecture ; le rechargement et les zones sont jugés dans scenario()."""
    passages = [t for t in await ha.traces(ID_AUTOMATISATION)
                if horodatage((t.get("timestamp") or {}).get("start")) >= cree]
    declencheurs = sorted({t.get("trigger") or "?" for t in passages})
    zones = (await ha.etats()).get(ZONES_ENTITE, {}).get("state")
    rapport.info(f"automatisation créée après l'ajout (ordre « Sans compiler ») : "
                 f"{ATTENTE_APRES_CREATION:.0f} s plus tard, sans reconnexion, {len(passages)} passage(s) "
                 f"du blueprint ({', '.join(declencheurs) or 'aucun'}) et « Zones masquées » = {zones!r} "
                 f"(attendu après une connexion : {ZONES_ABSENTES!r}) — capture installation-ha-1")


async def attendre_etat(ha: HA, entity_id: str, attendu: str, delai: float = 60.0) -> str | None:
    fin = time.monotonic() + delai
    etat = None
    while time.monotonic() < fin:
        etat = (await ha.etats()).get(entity_id, {}).get("state")
        if etat == attendu:
            return etat
        await asyncio.sleep(1)
    return etat


async def capturer(ha: HA, dossier: Path, nom: str, rapport: Rapport) -> None:
    """Capture demandée PAR Home Assistant (action de la tablette), puis PNG à l'endroit
    (même rotation que tools/rendu/capturer.py : la dalle est en portrait)."""
    await ha.post(f"/api/services/esphome/{PREFIXE_ACTIONS}_rendu_capture", {"fichier": nom})
    bmp = dossier / f"{nom}.bmp"
    for _ in range(40):
        if bmp.exists() and bmp.stat().st_size > 0:
            break
        await asyncio.sleep(0.25)
    else:
        rapport.echec(f"capture {nom} : pas de BMP écrit par la tablette après l'action de HA")
        return
    await asyncio.sleep(0.5)
    from PIL import Image

    with Image.open(bmp) as image:
        image.rotate(270, expand=True).save(bmp.with_suffix(".png"), optimize=True)
    bmp.unlink()
    rapport.ok(f"capture d'écran demandée par HA : {nom}.png")


# Ligne du journal de HA (docker logs) : « 2026-09-28 11:17:49.794 ERROR (MainThread)
# [logger] message », à l'heure locale du conteneur (TZ=Europe/Paris) ; les lignes
# suivantes sans en-tête (pile d'appels, détail d'une condition) prolongent le message.
#
# Depuis HA 2026.11.0 l'heure porte son décalage : « 2026-11-09 11:53:12.873+01:00 ERROR (MainThread) … »
# (CI du 09/11/2026 : « 0 ligne reconnue » avec l'ancien motif). Le décalage est facultatif, pour garder
# les HA d'avant (plancher 2026.9.4), et sert à dater la ligne quand il est là.
LIGNE_JOURNAL = re.compile(r"^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3})([+-]\d\d:\d\d|Z)? "
                           r"(DEBUG|INFO|WARNING|ERROR|CRITICAL) \([^)]*\) \[([^\]]+)\] (.*)$")
# Couleurs de la console de HA (« \x1b[31m » devant chaque ligne d'erreur).
COULEURS = re.compile(r"\x1b\[[0-9;]*m")


def lignes_du_journal(texte: str) -> list[dict]:
    """Entrées du journal de HA : epoch, niveau, logger, message (suite comprise)."""
    from zoneinfo import ZoneInfo

    fuseau = ZoneInfo(FUSEAU)
    entrees: list[dict] = []
    for ligne in COULEURS.sub("", texte).splitlines():
        if m := LIGNE_JOURNAL.match(ligne):
            if m.group(2):  # HA 2026.11 et après : l'heure dit son décalage
                quand = dt.datetime.strptime(m.group(1) + m.group(2), "%Y-%m-%d %H:%M:%S.%f%z")
            else:
                quand = dt.datetime.strptime(m.group(1), "%Y-%m-%d %H:%M:%S.%f").replace(tzinfo=fuseau)
            entrees.append({"quand": quand.timestamp(), "niveau": m.group(3),
                            "logger": m.group(4), "message": m.group(5)})
        elif entrees and ligne.strip():
            entrees[-1]["message"] += "\n" + ligne.rstrip()
    return entrees


def concerne_le_tab5(entree: dict) -> bool:
    """Entrée du journal qui parle du Tab5 : ses packages, son blueprint, ses entités ou
    l'intégration ESPHome."""
    texte = (entree.get("logger", "") + " " + entree.get("message", "")).lower()
    return any(mot in texte for mot in ("tab5", "m5stack", "esphome"))


def classer_journal(entrees: list[dict], connexion: float,
                    deconnexions: list[tuple[float, float]]) -> tuple[list[str], dict[tuple, int], int]:
    """(erreurs fautives, groupes rapportés, nombre d'entrées sans rapport avec le Tab5).

    Fautive : une ERREUR qui concerne le Tab5, avant comme après la première connexion
    de la tablette (avant : poussées vers une tablette pas encore ajoutée, « Action …
    not found », défaut 3 du 28/09/2026 : les packages doivent l'attendre). Sauf « Not connected to … » pendant une déconnexion VOULUE (`deconnexions`,
    intervalles d'epoch : redémarrage de la tablette) : une poussée partie vers une
    tablette hors ligne, rapportée à part."""
    fautives: list[str] = []
    groupes: dict[tuple, int] = {}
    autres = 0
    for e in entrees:
        if e["niveau"] not in ("WARNING", "ERROR", "CRITICAL"):
            continue
        if not concerne_le_tab5(e):
            autres += 1
            continue
        premiere = e["message"].splitlines()[0][:220]
        if e["niveau"] == "WARNING":
            moment = "avant la connexion" if e["quand"] < connexion else "après la connexion"
        elif e["quand"] < connexion:
            fautives.append(f"(avant la connexion) {e['niveau']} [{e['logger']}] {e['message'][:600]}")
            continue
            moment = "après la connexion"
        elif "Not connected to" in e["message"] and any(a <= e["quand"] <= b for a, b in deconnexions):
            moment = "pendant une déconnexion voulue de la tablette"
        else:
            fautives.append(f"{e['niveau']} [{e['logger']}] {e['message'][:600]}")
            continue
        cle = (moment, e["niveau"], e["logger"], premiere)
        groupes[cle] = groupes.get(cle, 0) + 1
    return fautives, groupes, autres


async def lire_journal(ha: HA) -> list[dict]:
    """Journal de HA (docker logs), en entrées de lignes_du_journal."""
    proc = await asyncio.create_subprocess_exec("docker", "logs", ha.conteneur, stdout=subprocess.PIPE,
                                                stderr=subprocess.STDOUT)
    sortie, _ = await proc.communicate()
    return lignes_du_journal(sortie.decode("utf-8", "replace"))


async def journal_ha(ha: HA, connexion: float, deconnexions: list[tuple[float, float]], rapport: Rapport) -> None:
    """Journal de HA (docker logs) jugé par classer_journal. Avant la connexion, les
    actions esphome.tab5_ha_hmi_* n'existent pas : dans l'ordre de docs/installation.md
    (packages, puis tablette), les poussées doivent attendre la tablette au lieu
    d'échouer (« Action … not found »)."""
    entrees = await lire_journal(ha)
    # Au moins les lignes d'info de l'intégration ESPHome (logger: dans configuration.yaml) :
    # un journal où rien n'est reconnu ne doit pas passer pour un journal propre.
    if not any(e["logger"].startswith("homeassistant.components.esphome") for e in entrees):
        rapport.echec(f"journal HA illisible : {len(entrees)} ligne(s) reconnue(s), aucune de l'intégration ESPHome")
        return
    fautives, groupes, autres = classer_journal(entrees, connexion, deconnexions)
    for texte in fautives:
        rapport.echec(f"journal HA, erreur Tab5 — {texte}")
    for (moment, niveau, logger_, premiere), n in groupes.items():
        rapport.info(f"journal HA, {moment} — {niveau} ×{n} [{logger_}] {premiere}")
    rapport.info(f"journal HA : {autres} avertissement(s) ou erreur(s) sans rapport avec le Tab5 (demo, traductions…)")


async def version_tablette(ha: HA) -> str | None:
    """sw_version de la tablette dans le registre des appareils (trouvée par son modèle,
    comme le fait le blueprint)."""
    appareils = await ha.ws.commande("config/device_registry/list")
    for appareil in appareils:
        if appareil.get("model") == "tab5-ha-hmi":
            return appareil.get("sw_version")
    return None


async def verifier_tuiles(ha: HA, cree: float, connexion: float, rapport: Rapport) -> None:
    """Pièces (ADR-0023) : ce que le blueprint calcule à la connexion (définitions et
    états des tuiles, dans la trace), et ce qu'il appelle selon la version de la
    tablette. Protocole 1 (tablette virtuelle « rendu », firmware 3.0/3.1) :
    tab5_maj_tuiles ne doit JAMAIS partir (action absente : erreur que
    continue_on_error n'attrape pas) ; protocole 2 : elle part, avec les définitions."""
    version = await version_tablette(ha)
    protocole = protocole_de(version)
    rapport.info(f"tablette {version!r} : protocole {protocole} "
                 f"({'tuiles' if protocole == 2 else 'clés 3.x seulement, pas de tab5_maj_tuiles'})")
    passages = [t for t in await ha.traces(ID_AUTOMATISATION)
                if horodatage((t.get("timestamp") or {}).get("start")) >= cree]
    traces = {t["run_id"]: await ha.trace(ID_AUTOMATISATION, t["run_id"]) for t in passages}

    a_la_connexion = [t for t in passages if "esphome.tab5_connected" in (t.get("trigger") or "")
                      and horodatage((t.get("timestamp") or {}).get("start")) >= connexion
                      and t.get("script_execution") == "finished"]
    if not a_la_connexion:
        rapport.echec("pièces : aucun passage du blueprint abouti à la connexion, rien à relire")
        return
    variables = variables_de_trace(traces[a_la_connexion[-1]["run_id"]])
    definitions = variables.get("definitions")
    if not rapport.verifier(isinstance(definitions, str) and definitions != "",
                            "pièces : le blueprint calcule les définitions des tuiles à la connexion",
                            f"variable definitions = {definitions!r}"):
        return
    racine = Path(__file__).resolve().parents[2]
    icones = icones_du_blueprint((racine / "HomeAssistant_Config" / "blueprints" / "automation"
                                  / CHEMIN_BLUEPRINT).read_text(encoding="utf-8"))
    problemes = juger_definitions(definitions, icones)
    tuiles = [cle for cle, _ in tuiles_attendues()]
    rapport.verifier(not problemes,
                     f"pièces : définitions conformes ({len(tuiles)} tuiles ; pièce 1 depuis les entrées 3.x, "
                     "pièces 2, 3 et 6 choisies, vingt éléments au plus, pièce 7 au-delà du nombre de pièces "
                     "absente, nom de pièce retiré, personnalisation)",
                     " ; ".join(problemes))
    rapport.info(f"définitions : {definitions}")
    etats = variables.get("etats_tuiles") or ""
    rangee = [cle for cle, _ in rangee_attendue()]
    rapport.verifier([e[0] for e in entrees_de(etats)] == tuiles + rangee and all(len(e) == 4 for e in entrees_de(etats)),
                     "pièces : l'état de chaque tuile, de chaque élément de la rangée et du panneau Ok Nabu "
                     "est calculé après les définitions (tRT|état|valeur|couleur, hLI et nLI de même)",
                     f"etats_tuiles = {etats!r}")
    reglages_clims = variables.get("reglages_tuiles") or ""
    etats_clims = variables.get("etats_clims") or ""
    problemes = juger_clims(reglages_clims, etats_clims)
    rapport.verifier(not problemes,
                     f"clims des tuiles : réglages (cr) et état (ce) de {CLIM_DE_TUILE} calculés à la connexion, "
                     "rien pour la clim du blueprint (ADR-0027)", " ; ".join(problemes))
    rapport.info(f"clims des tuiles : {reglages_clims}{etats_clims}")
    # Popup télécommande (ADR-0056) : « telecommandes|écran|nom|…; » à la connexion, la
    # télécommande de la TV d'abord, avec un nom (celui de son appareil ou de l'entité).
    telecommandes = str(variables.get("telecommandes_pousse") or "")
    champs = telecommandes.rstrip(";").split("|")
    rapport.verifier(telecommandes.endswith(";") and champs[0] == "telecommandes" and len(champs) == 5
                     and champs[1] == "tv" and champs[2] != "" and champs[3] == "tv",
                     "télécommandes : les deux pages calculées à la connexion (telecommandes|tv|nom|tv|nom)",
                     f"telecommandes_pousse = {telecommandes!r}")

    appels = [(run_id, a) for run_id, trace in traces.items() for a in appels_de_trace(trace)
              if str(a.get("service", "")).endswith("_tab5_maj_tuiles")]
    if protocole == 1:
        rapport.verifier(not appels, f"protocole 1 : aucun appel de tab5_maj_tuiles ({len(traces)} passage(s) relus)",
                         f"{len(appels)} appel(s)")
        # Et les états tRT ne partent pas non plus, ni les clims des tuiles (crRT, ceRT).
        trt = [a for _, trace in traces.items() for a in appels_de_trace(trace)
               if str(a.get("service", "")).endswith("_tab5_maj_emplacements")
               and re.search(r"(^|;)((t|cr|ce|h)[0-9][0-9a-j]|r[0-7])[|]",
                             str((a.get("service_data") or {}).get("payload", "")))]
        rapport.verifier(not trt, "protocole 1 : aucun état de tuile (tRT, crRT, ceRT), de la rangée (hLI) ni de "
                         "la tuile − / + (rN) poussé", f"{len(trt)} poussée(s)")
    else:
        charges = [(a.get("service_data") or {}).get("payload") for _, a in appels]
        rapport.verifier(definitions in charges, "protocole 2 : tab5_maj_tuiles appelée avec les définitions",
                         f"{len(appels)} appel(s)")
        # Réglages des clims des tuiles, états des tuiles, états des clims : une poussée.
        poussees = [str((a.get("service_data") or {}).get("payload", ""))
                    for a in appels_de_trace(traces[a_la_connexion[-1]["run_id"]])
                    if str(a.get("service", "")).endswith("_tab5_maj_emplacements")]
        rapport.verifier(reglages_clims + etats + etats_clims in poussees,
                         "protocole 2 : clims des tuiles poussées avec les états des tuiles (crRT, tRT, ceRT)",
                         f"{len(poussees)} poussée(s) de tab5_maj_emplacements")
        # Tuile − / + (ADR-0033) : « rN|état|valeur » de chaque appareil, poussé à part.
        etats_reglables = variables.get("etats_reglables") or ""
        cles = [cle for cle, *_ in REGLABLES_ATTENDUS]
        rapport.verifier([e[0] for e in entrees_de(etats_reglables)] == cles
                         and all(len(e) == 3 for e in entrees_de(etats_reglables))
                         and etats_reglables in poussees,
                         "protocole 2 : état de chaque appareil de la tuile − / + calculé et poussé (rN|état|valeur)",
                         f"etats_reglables = {etats_reglables!r}")


async def entite_automatisation(ha: HA, item_id: str) -> dict | None:
    """L'état de l'automatisation d'id `item_id` (son entity_id suit son nom)."""
    for etat in (await ha.etats()).values():
        if etat["entity_id"].startswith("automation.") and etat["attributes"].get("id") == item_id:
            return etat
    return None


async def attendre_passage_refuse(ha: HA, declencheur: str, apres: float, delai: float = 15.0) -> dict | None:
    """Le passage de tab5_evenements déclenché par `declencheur` depuis `apres`, une fois
    terminé (arrêté par ses conditions ou non)."""
    fin = time.monotonic() + delai
    while time.monotonic() < fin:
        for t in await ha.traces(ID_EVENEMENTS):
            if (declencheur in (t.get("trigger") or "") and t.get("state") == "stopped"
                    and horodatage((t.get("timestamp") or {}).get("start")) >= apres):
                return t
        await asyncio.sleep(0.5)
    return None


async def demandes_de_la_tablette(ha: HA, ws: WS, rapport: Rapport) -> None:
    """ADR-0025 : la tablette ne demande plus rien par une action HA (l'option « actions
    HA » est restée décochée), elle émet des événements que packages/tab5_evenements.yaml
    traduit en une liste blanche d'actions. Deux demandes réelles, de bout en bout,
    comme sur la dalle : le calendrier (ouvert par le select « Aller à l'écran ») et
    « MAJ Écran » (touché par le doigt virtuel) ; puis un redémarrage forgé par un autre
    appareil, qui doit être ignoré ; enfin aucune action refusée par HA."""
    if SELECT_ECRAN not in await ha.etats():
        rapport.echec(f"{SELECT_ECRAN} absent : impossible d'ouvrir le calendrier depuis HA")
        return

    # Calendrier : le mois affiché et ses voisins, demandés par événement ; HA lance
    # script.tab5_calendrier_mois, qui répond à la tablette (tab5_maj_calendrier_mois).
    debut = time.time()
    await ha.post("/api/services/select/select_option", {"entity_id": SELECT_ECRAN, "option": "Calendar"})
    evt = await ws.attendre_evenement(EVT_MOIS, debut, 30)
    if rapport.verifier(evt is not None, f"calendrier ouvert : la tablette demande le mois par un événement ({EVT_MOIS})",
                        "rien en 30 s (tab5_cal_request, tab5-calendar.yaml)"):
        rapport.info(f"{EVT_MOIS} : {json.dumps({k: v for k, v in evt.get('data', {}).items() if k != 'device_id'})}")
        await attendre_traces(ha, debut, rapport, ((ID_EVENEMENTS, EVT_MOIS),), delai=60)
        for t in await ha.traces("tab5_calendrier_mois", "script"):
            if horodatage((t.get("timestamp") or {}).get("start")) >= debut:
                rapport.info(f"script.tab5_calendrier_mois lancé par l'événement — {resume_passage(t)}")

    # « MAJ Écran » : HA remet le garde-fou à on et relance la poussée complète.
    await ha.post("/api/services/select/select_option", {"entity_id": SELECT_ECRAN, "option": "System console"})
    await asyncio.sleep(2)
    debut = time.time()
    await ha.post(f"/api/services/esphome/{PREFIXE_ACTIONS}_rendu_toucher",
                  {"x": MAJ_ECRAN[0], "y": MAJ_ECRAN[1], "duree": 150})
    evt = await ws.attendre_evenement(EVT_MAJ_ECRAN, debut, 30)
    if rapport.verifier(evt is not None, f"« MAJ Écran » touché : la tablette émet {EVT_MAJ_ECRAN}",
                        f"rien en 30 s (bouton en {MAJ_ECRAN} de la console système ?)"):
        await attendre_traces(ha, debut, rapport, ((ID_EVENEMENTS, EVT_MAJ_ECRAN),), delai=90)
        poussee = await entite_automatisation(ha, ID_POUSSEE) or {}
        declenchee = horodatage((poussee.get("attributes") or {}).get("last_triggered"))
        rapport.verifier(declenchee >= debut - TOLERANCE_CLE,
                         "« MAJ Écran » relance la poussée complète (automation.trigger fait par HA)",
                         f"{poussee.get('entity_id')} : dernier déclenchement {declenchee - debut:+.1f} s")
    await ha.post("/api/services/select/select_option", {"entity_id": SELECT_ECRAN, "option": "Home"})

    # Un autre appareil qui enverrait l'événement de redémarrage : ignoré par la garde du
    # modèle. Un événement tiré par l'API porte le device_id qu'on lui donne.
    debut = time.time()
    await ws.commande("fire_event", event_type=EVT_REDEMARRAGE, event_data={"device_id": "pas_une_tablette"})
    t = await attendre_passage_refuse(ha, EVT_REDEMARRAGE, debut)
    rapport.verifier(t is not None and t.get("script_execution") == "failed_conditions",
                     "redémarrage demandé par un appareil qui n'est pas une tablette Tab5 : ignoré (conditions)",
                     resume_passage(t) if t else "aucune trace en 15 s")

    # Aucune action refusée : HA crée cette réparation au premier appel d'action d'un
    # appareil sans l'option (manager.py de l'intégration ESPHome).
    issues = (await ws.commande("repairs/list_issues") or {}).get("issues", [])
    refus = [i for i in issues if i.get("domain") == "esphome"
             and "service_calls_not_allowed" in (i.get("translation_key") or i.get("issue_id") or "")]
    rapport.verifier(not refus, "aucune action de la tablette refusée par HA (pas de réparation "
                     "« service_calls_not_allowed ») : elle n'en appelle plus",
                     "; ".join(str(i.get("issue_id")) for i in refus))


async def enregistrer_automatisation(ha: HA, entrees: dict[str, Any]) -> None:
    """L'automatisation du blueprint enregistrée de nouveau avec ces entrées (ce que fait
    « Enregistrer » dans l'éditeur ; HA recharge les automatisations)."""
    await ha.post(f"/api/config/automation/config/{ID_AUTOMATISATION}", {
        "alias": ALIAS_AUTOMATISATION,
        "use_blueprint": {"path": CHEMIN_BLUEPRINT, "input": entrees},
    })


async def attendre_passage(ha: HA, item_id: str, motif: str, apres: float, delai: float = 30.0) -> dict | None:
    """Trace complète du premier passage abouti (« finished ») de `item_id` depuis `apres`
    dont le déclencheur contient `motif` (None au bout de `delai`). Ceux arrêtés par les
    conditions (« failed_conditions ») sont ignorés."""
    fin = time.monotonic() + delai
    while time.monotonic() < fin:
        for t in await ha.traces(item_id):
            if (motif in (t.get("trigger") or "") and t.get("script_execution") == "finished"
                    and horodatage((t.get("timestamp") or {}).get("start")) >= apres):
                return await ha.trace(item_id, t["run_id"])
        await asyncio.sleep(1)
    return None


# La ligne que docs/installation.md fait taper dans Outils de développement → Modèle.
APPEL_TABLEAU = "{% from 'tab5_dashboard.jinja' import tab5_dashboard %}{{ tab5_dashboard() }}"
# Les listes « Tab5 · … » des packages (sources, agendas, téléphone, TV, volet, pipeline) :
# chacune a sa carte dans le tableau de bord.
LISTES_TAB5 = re.compile(r"(select|input_select)\.tab5_")


def entites_du_tableau(noeud: Any, trouvees: set[str] | None = None) -> set[str]:
    """entity_id cités par un tableau de bord : clés entity / entity_id, actions de script,
    et ceux que lit une carte Markdown (`states('…')`, rendus par la carte elle-même)."""
    trouvees = set() if trouvees is None else trouvees
    if isinstance(noeud, dict):
        for cle, valeur in noeud.items():
            if cle in ("entity", "entity_id"):
                trouvees.update([valeur] if isinstance(valeur, str) else valeur)
            elif cle == "perform_action" and str(valeur).startswith("script."):
                trouvees.add(valeur)
            elif cle == "content":
                trouvees.update(re.findall(r"\('([a-z_]+\.[a-z0-9_]+)'\)", str(valeur)))
            else:
                entites_du_tableau(valeur, trouvees)
    elif isinstance(noeud, list):
        for valeur in noeud:
            entites_du_tableau(valeur, trouvees)
    return trouvees


async def verifier_tableau_de_bord(ha: HA, ws: WS, rapport: Rapport) -> None:
    """Le tableau de bord de la tablette (custom_templates/tab5_dashboard.jinja, copié par
    l'archive), installé comme le dit son en-tête : la ligne APPEL_TABLEAU rendue par HA
    (Outils de développement → Modèle, ici /api/template), le résultat enregistré dans un
    tableau de bord « Tab5 » (/dashboard-tab5).
    Vérifie : trois vues, chaque entité citée existe, les listes « Tab5 · … » et les
    automatisations des packages ont leur carte, aucun avertissement de modèle dans le
    journal, le tableau de bord relu est celui envoyé."""
    import yaml  # PyYAML, installé avec esphome

    debut = time.time()
    rendu = await ha.post("/api/template", {"template": APPEL_TABLEAU})
    try:
        tableau = yaml.safe_load(rendu) if isinstance(rendu, str) else None
    except yaml.YAMLError as exc:
        rapport.echec(f"tableau de bord : le rendu n'est pas du YAML ({str(exc)[:300]})")
        return
    vues = [v.get("path") for v in (tableau or {}).get("views", [])]
    if not rapport.verifier(vues == ["tab5", "tab5-reglages", "tab5-sante"],
                            "tableau de bord rendu par HA : vues Tab5, Réglages et Santé",
                            f"vues {vues} ; début du rendu : {str(rendu)[:200]!r}"):
        return
    etats = await ha.etats()
    citees = entites_du_tableau(tableau)
    absentes = sorted(e for e in citees if e not in etats)
    rapport.verifier(not absentes, f"tableau de bord : {len(citees)} entités citées, toutes présentes dans HA",
                     f"absentes : {absentes}")
    listes = {e for e in etats if LISTES_TAB5.match(e)}
    rapport.verifier(bool(listes) and listes <= citees, f"tableau de bord : les {len(listes)} listes « Tab5 · … » ont leur carte",
                     f"sans carte : {sorted(listes - citees)}")
    automatisations = sorted(e for e in citees if e.startswith("automation."))
    rapport.verifier(len(automatisations) >= 10, f"tableau de bord : {len(automatisations)} automatisations des packages trouvées par leur id",
                     "moins de 10 : la table IDS du modèle ne correspond plus aux packages ?")
    tablette = sorted(e for e in etats if PREFIXE_ENTITES in e)
    rapport.info(f"tableau de bord : {len([e for e in tablette if e in citees])} entités de la tablette virtuelle "
                 f"sur {len(tablette)} ont leur carte ; sans carte : {[e for e in tablette if e not in citees]}")
    avertissements = [e for e in await lire_journal(ha)
                      if e["quand"] >= debut - 1 and e["message"].startswith("Template variable")]
    rapport.verifier(not avertissements, "tableau de bord : aucun avertissement de modèle dans le journal de HA",
                     "; ".join(e["message"].splitlines()[0][:200] for e in avertissements[:3]))
    await ws.commande("lovelace/dashboards/create", url_path="dashboard-tab5", title="Tab5",
                      icon="mdi:tablet-dashboard", mode="storage", show_in_sidebar=True, require_admin=False)
    await ws.commande("lovelace/config/save", url_path="dashboard-tab5", config=tableau)
    relu = await ws.commande("lovelace/config", url_path="dashboard-tab5", force=True)
    rapport.verifier(relu == tableau, "tableau de bord « Tab5 » enregistré dans HA et relu à l'identique",
                     "le tableau relu diffère de celui envoyé")


async def verifier_meteo_du_blueprint(ha: HA, rapport: Rapport) -> None:
    """Section « Météo » du blueprint (discussion #278) : remplie, son choix est écrit
    dans les listes du package et la poussée le suit ; une liste changée à la main (select
    « Tab5 · forecast source », input_select des vigilances) y revient, avec une
    notification ; vidée, les listes décident de nouveau. Finit sur l'état d'avant
    (météo SOURCES, vigilances Météo-France)."""
    ville = SOURCES["select.tab5_source_des_previsions"]
    liste_meteo = "input_text.tab5_meteo_previsions"
    select_meteo = "select.tab5_source_des_previsions"
    autres = sorted(e for e in await ha.etats() if e.startswith("weather.") and e != ville)
    if not autres:
        rapport.echec(f"météo du blueprint : aucune autre entité météo que {ville} (intégration demo ?)")
        return
    autre = autres[0]
    # Capteur d'indice UV choisi à la main (30/11/2026) : n'importe quel capteur du HA neuf
    # qui n'est pas du Tab5 ; seuil des alertes de vigilance sur Orange.
    liste_uv, liste_seuil = "input_text.tab5_meteo_uv", "input_select.tab5_alertes_vigilance"
    etats = await ha.etats()
    uv = next((e for e in sorted(etats) if e.startswith("sensor.") and "tab5" not in e), "")
    uv_auto = ((etats.get("sensor.tab5_sources_meteo") or {}).get("attributes") or {}).get("mf_uv")
    seuil_avant = (etats.get(liste_seuil) or {}).get("state")

    # 1. Remplie : écrite à l'enregistrement, suivie par sensor.tab5_meteo et la poussée.
    debut = time.time()
    await enregistrer_automatisation(ha, {**entrees_blueprint(), "meteo_previsions": autre,
                                          "meteo_vigilance": "Aucune", "meteo_uv": uv,
                                          "meteo_vigilance_seuil": "Orange"})
    valeur = await attendre_attribut(ha, liste_meteo, None, autre)
    rapport.verifier(valeur == autre, f"blueprint « Météo » rempli ({autre}) : écrit dans {liste_meteo}",
                     f"état {valeur!r} (trace de {ID_AUTOMATISATION}, déclencheur automation_reloaded)")
    entite = await attendre_attribut(ha, "sensor.tab5_meteo", "entite", autre)
    rapport.verifier(entite == autre, f"sensor.tab5_meteo suit le blueprint ({autre})", f"entite {entite!r}")
    # L'entrée du blueprint garde la valeur « Aucune » ; la liste dit « None » (24/10/2026).
    vigilance = await attendre_attribut(ha, LISTE_VIGILANCES, None, "None")
    rapport.verifier(vigilance == "None", f"blueprint « Vigilances » = Aucune : « None » écrit dans {LISTE_VIGILANCES}",
                     f"état {vigilance!r}")
    seuil = await attendre_attribut(ha, liste_seuil, None, "Orange")
    rapport.verifier(seuil == "Orange", f"blueprint « Alerte de vigilance » = Orange : écrit dans {liste_seuil}",
                     f"état {seuil!r}")
    ecrit = await attendre_attribut(ha, liste_uv, None, uv)
    lu = await attendre_attribut(ha, "sensor.tab5_sources_meteo", "mf_uv", uv)
    rapport.verifier(uv != "" and ecrit == uv and lu == uv,
                     f"blueprint « Indice UV » = {uv} : écrit dans {liste_uv}, lu par sensor.tab5_sources_meteo",
                     f"liste {ecrit!r}, attribut mf_uv {lu!r}")
    fin = time.monotonic() + 60
    meteo_poussee = None
    while time.monotonic() < fin and meteo_poussee != autre:
        for t in await ha.traces(ID_POUSSEE):
            if (t.get("script_execution") == "finished"
                    and horodatage((t.get("timestamp") or {}).get("start")) >= debut):
                meteo_poussee = variables_de_trace(await ha.trace(ID_POUSSEE, t["run_id"])).get("meteo")
                if meteo_poussee == autre:
                    break
        else:
            await asyncio.sleep(2)
    rapport.verifier(meteo_poussee == autre, f"la poussée complète ({ID_POUSSEE}) demande les prévisions de {autre}",
                     f"variable meteo de sa dernière trace : {meteo_poussee!r}")

    # 2. Changée à la main : la liste revient au blueprint, avec une notification.
    for liste, service, champ, a_la_main, attendu in (
            (liste_meteo, "select/select_option", {"entity_id": select_meteo, "option": ville}, ville, autre),
            (LISTE_VIGILANCES, "input_select/select_option", {"entity_id": LISTE_VIGILANCES, "option": "Météo-France"},
             "Météo-France", "None")):
        avant = time.time()
        await ha.post(f"/api/services/{service}", champ)
        trace = await attendre_passage(ha, ID_AUTOMATISATION, liste, avant)
        appels = [f"{a['domain']}.{a['service']}" for a in appels_de_trace(trace or {})]
        etat = ((await ha.etats()).get(liste) or {}).get("state")
        rapport.verifier(trace is not None and etat == attendu and "persistent_notification.create" in appels,
                         f"{liste} réglée à la main sur {a_la_main} : revenue au blueprint ({attendu}), notification",
                         f"état {etat!r}, trace {'trouvée' if trace else 'absente'}, appels {appels}, "
                         f"erreurs {erreurs_de_trace(trace) if trace else '—'}")

    # 3. Vidée : rien n'est écrit, la liste décide de nouveau.
    await enregistrer_automatisation(ha, entrees_blueprint())
    await asyncio.sleep(5)
    await ha.post("/api/services/select/select_option", {"entity_id": select_meteo, "option": ville})
    await ha.post("/api/services/input_select/select_option", {"entity_id": LISTE_VIGILANCES, "option": "Météo-France"})
    await asyncio.sleep(5)
    etats = await ha.etats()
    garde = ((etats.get(liste_meteo) or {}).get("state"), (etats.get(LISTE_VIGILANCES) or {}).get("state"))
    entite = await attendre_attribut(ha, "sensor.tab5_meteo", "entite", ville)
    rapport.verifier(garde == (ville, "Météo-France") and entite == ville,
                     f"blueprint « Météo » vidé : les listes décident de nouveau ({ville}, Météo-France)",
                     f"listes {garde!r}, sensor.tab5_meteo entite {entite!r}")
    # Un capteur retiré du blueprint reste dans sa liste (comme les autres choix) : la vider
    # rend la détection automatique. Puis le seuil d'avant.
    await ha.post("/api/services/input_text/set_value", {"entity_id": liste_uv, "value": ""})
    lu = await attendre_attribut(ha, "sensor.tab5_sources_meteo", "mf_uv", uv_auto)
    rapport.verifier(lu == uv_auto, f"{liste_uv} vidée : la détection automatique revient ({uv_auto!r})",
                     f"attribut mf_uv {lu!r}")
    if seuil_avant:
        await ha.post("/api/services/input_select/select_option", {"entity_id": liste_seuil, "option": seuil_avant})


async def rapporter_traces(ha: HA, item_id: str, depuis: float, rapport: Rapport) -> None:
    """Passages d'une automatisation depuis `depuis` : déclencheur et issue (informatif)."""
    passages = [t for t in await ha.traces(item_id)
                if horodatage((t.get("timestamp") or {}).get("start")) >= depuis]
    for t in passages:
        rapport.info(f"{item_id} : {t.get('trigger')} — {resume_passage(t)}")


async def redemarrer_ha(ha: HA, brutal: bool) -> None:
    """Plantage (`docker kill` : SIGKILL, aucun arrêt propre, comme le SIGBUS vu chez
    l'auteur le 03/10/2026) ou redémarrage propre ; puis HA de nouveau RUNNING."""
    commandes = ((["kill", ha.conteneur], ["start", ha.conteneur]) if brutal
                 else (["restart", "-t", str(ARRET_PROPRE_S), ha.conteneur],))
    for commande in commandes:
        proc = await asyncio.create_subprocess_exec(
            "docker", *commande, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        _, erreur = await proc.communicate()
        if proc.returncode != 0:
            raise Echec(f"docker {' '.join(commande)} : {erreur.decode(errors='replace')[:200]}")
    # Pas attendre_http() : une fois l'onboarding fini, HA ne publie plus /api/onboarding
    # (404 à chaque essai, vu dans la CI du 06/10/2026). Le jeton reste valable.
    fin = time.monotonic() + 300
    while time.monotonic() < fin:
        try:
            if (await ha.get("/api/config")).get("state") == "RUNNING":
                return
        except Exception:  # noqa: BLE001 — HA redémarre : connexion refusée, 502…
            pass
        await asyncio.sleep(2)
    raise Echec("Home Assistant n'est pas revenu (état RUNNING) dans les 300 s après son redémarrage")


async def etat_de(ha: HA, entity_id: str) -> str | None:
    try:
        etat = await ha.get(f"/api/states/{entity_id}")
    except Echec:
        return None
    return etat.get("state") if isinstance(etat, dict) else None


async def attributs_alertes(ha: HA) -> dict:
    try:
        etat = await ha.get(f"/api/states/{CAPTEUR_ALERTES}")
    except Echec:
        return {}
    return (etat.get("attributes") or {}) if isinstance(etat, dict) else {}


def ids_affiches(attributs: dict) -> list[str]:
    """Ids (sans la révision) des alertes à lire, dans l'ordre de l'écran."""
    return [str(a.get("i", "")).split("#")[0] for a in attributs.get("affichees") or []]


async def attendre_alertes(ha: HA, condition, delai: float = 60.0) -> dict:
    """Relance le calcul des alertes (événement tab5_alertes_recalculer, réglages de
    test) jusqu'à ce que ses attributs vérifient `condition` ; les derniers lus sinon."""
    fin = time.monotonic() + delai
    attributs: dict = {}
    while time.monotonic() < fin:
        await ha.post("/api/events/tab5_alertes_recalculer", REGLAGES_ALERTES)
        await asyncio.sleep(1)
        attributs = await attributs_alertes(ha)
        if condition(attributs):
            break
    return attributs


async def poussee_alertes(ha: HA, apres: float, delai: float = 30.0) -> str | None:
    """Payload des bandeaux d'alertes (tab5_maj_alertes_ha_bulk) de la dernière poussée
    finie (script tab5_push_alertes) commencée à `apres` ou plus tard."""
    fin = time.monotonic() + delai
    while time.monotonic() < fin:
        passages = sorted((t for t in await ha.traces(SCRIPT_ALERTES, "script")
                           if t.get("state") == "stopped"
                           and horodatage((t.get("timestamp") or {}).get("start")) >= apres),
                          key=lambda t: horodatage(t["timestamp"]["start"]))
        if passages:
            trace = await ha.trace(SCRIPT_ALERTES, passages[-1]["run_id"], "script")
            for appel in appels_de_trace(trace):
                if appel.get("service") == SERVICE_BULK:
                    return str((appel.get("service_data") or {}).get("payload", ""))
        await asyncio.sleep(1)
    return None


async def attendre_sauvegarde(ha: HA, apres: float, delai: float = 30.0) -> bool:
    """L'automatisation « sauvegarder les alertes lues » a fini un passage commencé à
    `apres` ou plus tard (états restaurés écrits sur le disque)."""
    fin = time.monotonic() + delai
    while time.monotonic() < fin:
        etat = await entite_automatisation(ha, ID_SAUVEGARDE) or {}
        attributs = etat.get("attributes") or {}
        if horodatage(attributs.get("last_triggered")) >= apres and not attributs.get("current"):
            return True
        await asyncio.sleep(0.5)
    return False


async def verifier_alertes(ha: HA, rapport: Rapport) -> None:
    """Les alertes de la carte centrale dans un vrai HA (la logique elle-même est rejouée
    hors HA par tests/test_alertes_ha.py) : une alerte lue quitte les bandeaux poussés,
    ne revient ni après un plantage ni après un redémarrage propre de HA ; une mise à jour
    installée sort des alertes et reste dans l'historique."""
    attributs = await attendre_alertes(
        ha, lambda a: any(x.get("s") == "maj" for x in a.get("affichees") or []))
    maj = [a for a in attributs.get("affichees") or [] if a.get("s") == "maj"]
    if not rapport.verifier(len(maj) >= 2, "les mises à jour de démo sont des alertes à lire (sensor.tab5_alertes)",
                            f"alertes à lire : {attributs.get('affichees')!r}"):
        return
    # À installer : une mise à jour installable (bit INSTALL), sans progression de
    # préférence (plus rapide) ; à lire : la première autre alerte, donc poussée.
    etats = await ha.etats()

    def fonctions(alerte: dict) -> int:
        entite = etats.get(str(alerte["i"]).split("#")[0]) or {}
        return int((entite.get("attributes") or {}).get("supported_features") or 0)

    installables = sorted((a for a in maj if fonctions(a) & 1), key=lambda a: bool(fonctions(a) & 4))
    a_installer = installables[0] if installables else None
    a_lire = next(a for a in maj if a is not a_installer)
    lue, rev = str(a_lire["i"]).split("#")
    rapport.info(f"alertes à lire : {[a['i'] for a in attributs.get('affichees') or []]} ; "
                 f"lue : {a_lire['i']}, installée : {a_installer and a_installer['i']}")

    # La tablette reçoit « id#révision » (et le renvoie tel quel au tap).
    avant = time.time()
    await ha.post(f"/api/services/script/{SCRIPT_ALERTES}", {})
    payload = await poussee_alertes(ha, avant - TOLERANCE_CLE)
    rapport.verifier(f"{a_lire['i']}|" in (payload or ""),
                     f"la tablette reçoit l'alerte avec sa révision ({a_lire['i']})", f"payload = {payload!r}")

    # Contre-épreuve : une valeur posée sans sauvegarde est perdue au plantage.
    await ha.post("/api/services/input_text/set_value",
                  {"entity_id": MEMOIRE_ALERTES, "value": TEMOIN_NON_SAUVE})
    await redemarrer_ha(ha, brutal=True)
    await ha.websocket()  # l'ancien est mort avec HA
    valeur = await etat_de(ha, MEMOIRE_ALERTES)
    rapport.verifier(valeur != TEMOIN_NON_SAUVE,
                     "contre-épreuve : posée sans sauvegarde, la valeur est perdue au plantage de HA",
                     f"valeur gardée ({valeur!r}) : le plantage n'en est pas un, le test ne prouve rien")

    # Le tap, comme packages/tab5_evenements.yaml le relaie.
    tap = time.time()
    await ha.post("/api/services/script/tab5_dismiss_alert", {"alert_id": a_lire["i"]})
    attributs = await attendre_alertes(ha, lambda a: str((a.get("lues") or {}).get(lue)) == rev, 20)
    if not rapport.verifier(str((attributs.get("lues") or {}).get(lue)) == rev and lue not in ids_affiches(attributs),
                            f"le tap marque {a_lire['i']} comme lue, elle n'est plus à lire",
                            f"lues = {attributs.get('lues')!r}, à lire = {ids_affiches(attributs)}"):
        return
    payload = await poussee_alertes(ha, tap)
    rapport.verifier(payload is not None and f"{lue}#" not in payload,
                     "la poussée qui suit le tap retire l'alerte lue des bandeaux de la tablette",
                     f"payload = {payload!r}")
    rapport.verifier(await attendre_sauvegarde(ha, tap),
                     "l'alerte lue est écrite sur le disque tout de suite (tab5_alertes_sauvegarde)",
                     "aucun passage fini en 30 s")

    for brutal, texte in ((True, "après un plantage de HA (docker kill)"),
                          (False, "après un redémarrage propre de HA")):
        redemarre = time.time()
        await redemarrer_ha(ha, brutal)
        attributs = await attendre_alertes(ha, lambda a: int(a.get("demarrage") or 0) >= redemarre - TOLERANCE_CLE)
        rapport.verifier(int(attributs.get("demarrage") or 0) >= redemarre - TOLERANCE_CLE,
                         f"{texte}, les alertes sont recalculées au démarrage", f"demarrage = {attributs.get('demarrage')!r}")
        rapport.verifier(str((attributs.get("lues") or {}).get(lue)) == rev and lue not in ids_affiches(attributs),
                         f"{texte}, l'alerte lue ne revient pas",
                         f"lues = {attributs.get('lues')!r}, à lire = {ids_affiches(attributs)}")
    await ha.websocket()

    # Une mise à jour installée : l'alerte part, son passage reste dans l'historique.
    if a_installer is None:
        rapport.echec(f"aucune mise à jour de démo installable : {maj!r}")
        return
    installee = str(a_installer["i"]).split("#")[0]
    await ha.post("/api/services/update/install", {"entity_id": installee})
    attributs = await attendre_alertes(ha, lambda a: installee not in (a.get("suivi") or {}))
    rapport.verifier(installee not in (attributs.get("suivi") or {}) and installee not in ids_affiches(attributs),
                     f"{installee} installée : l'alerte n'est plus à lire ni suivie",
                     f"à lire = {ids_affiches(attributs)}, suivies = {list(attributs.get('suivi') or {})}")
    passage = next((h for h in attributs.get("historique") or [] if h.get("i") == installee), {})
    rapport.verifier(int(passage.get("f") or 0) > 0, f"l'historique garde {installee}, terminée",
                     f"entrée = {passage!r}")
    await verifier_abonnements(ha, lue, rapport)


async def verifier_source_pas_chargee(ha: HA, rapport: Rapport) -> None:
    """HA redémarré pendant que la source des vigilances ne répond pas : l'intégration n'est pas
    chargée, integration_entities() n'en voit rien. Le niveau dit « unknown », pas « Vert », et
    l'alerte revient avec la source sans que rien d'autre ne change
    (tests/test_vigilance_redemarrage.py pour les cinq sources, sans HA). Les données de test
    partent au redémarrage : reconnu à ses attributs, leur faux capteur Vigie répondait à la
    place de l'intégration, « Orange » là où un vrai HA disait « Vert » (vu le 24/12/2026)."""
    async def dans_ha(commande: str, fichier: str) -> None:
        proc = await asyncio.create_subprocess_exec("docker", "exec", ha.conteneur, commande, fichier)
        if await proc.wait() != 0:
            raise Echec(f"docker exec {commande} {fichier} a échoué")

    resultat = await ha.flux("/api/config/config_entries/flow", "vigie")
    if not rapport.verifier(resultat.get("type") == "create_entry", "fausse intégration Vigie ajoutée",
                            f"flux terminé en {resultat.get('type')!r} ({resultat.get('reason')!r})"):
        return
    await choisir(ha, LISTE_VIGILANCES, "Vigie")
    ok, vu = await attendre_vigilance(ha, "Orange", VENT_ORANGE, "Vigie")
    rapport.verifier(ok, "vigilance de la fausse intégration Vigie : Orange", vu)

    await dans_ha("touch", PANNE_VIGIE)
    await dans_ha("rm", DONNEES_TEST)
    await redemarrer_ha(ha, brutal=False)
    # La liste des sources est recalculée quand HA a fini de démarrer : juger après.
    await asyncio.sleep(10)
    etat = (await ha.etats()).get(CAPTEUR_VIGIE_ESSAI) or {}
    rapport.verifier(etat.get("state") == "unavailable" and (etat.get("attributes") or {}).get("restored") is True,
                     "contre-épreuve : l'intégration en panne au démarrage n'est pas chargée",
                     f"{CAPTEUR_VIGIE_ESSAI} = {etat!r}")
    ok, vu = await attendre_vigilance(ha, "unknown", VIGILANCES_VERTES, "Vigie")
    rapport.verifier(ok, "HA redémarré pendant la coupure : vigilance unknown, pas « Vert »", vu)
    await dans_ha("rm", PANNE_VIGIE)
    ok, vu = await attendre_vigilance(ha, "Orange", VENT_ORANGE, "Vigie", ATTENTE_RETOUR_VIGIE)
    rapport.verifier(ok, "la source revenue toute seule, sa vigilance orange est lue", vu)


def sources_affichees(attributs: dict) -> set[str]:
    return {str(a.get("s")) for a in attributs.get("affichees") or []}


async def choisir(ha: HA, liste: str, option: str) -> None:
    await ha.post("/api/services/input_select/select_option", {"entity_id": liste, "option": option})


async def verifier_abonnements(ha: HA, lue: str, rapport: Rapport) -> None:
    """Abonnements (listes « Tab5 · alerts: … ») : désabonnées, les alertes partent tout de
    suite ; réabonnées, ce qui était lu le reste. Étiquette « Tab5 · alerte » posée sur un
    capteur allumé de la démo : il devient une alerte."""
    await choisir(ha, LISTE_MAJ, "None")
    attributs = await attendre_alertes(ha, lambda a: "maj" not in sources_affichees(a), 20)
    rapport.verifier("maj" not in sources_affichees(attributs),
                     "désabonnée des mises à jour (« None »), leurs alertes partent tout de suite",
                     f"à lire = {ids_affiches(attributs)}")
    await choisir(ha, LISTE_MAJ, "All")
    attributs = await attendre_alertes(ha, lambda a: "maj" in sources_affichees(a), 20)
    rapport.verifier("maj" in sources_affichees(attributs) and lue not in ids_affiches(attributs),
                     f"réabonnée, les mises à jour reviennent, sauf {lue} déjà lue",
                     f"à lire = {ids_affiches(attributs)}")

    # Le capteur binaire allumé de la démo qui n'est pas un « problème » (sinon il serait
    # déjà une alerte) : seule l'étiquette peut le rendre visible.
    etats = await ha.etats()
    allume = next((e for e, x in sorted(etats.items()) if e.startswith("binary_sensor.") and x["state"] == "on"
                   and (x.get("attributes") or {}).get("device_class") != "problem"), None)
    if allume is None:
        rapport.echec("aucun capteur binaire allumé dans la démo pour l'étiquette « Tab5 · alerte »")
        return
    etiquette = await ha.ws.commande("config/label_registry/create", name=ETIQUETTE_ALERTE)
    await ha.ws.commande("config/entity_registry/update", entity_id=allume, labels=[etiquette["label_id"]])
    attributs = await attendre_alertes(ha, lambda a: allume in ids_affiches(a), 20)
    rapport.verifier(allume in ids_affiches(attributs) and "etiquette" in sources_affichees(attributs),
                     f"l'étiquette « {ETIQUETTE_ALERTE} » fait de {allume} une alerte",
                     f"à lire = {ids_affiches(attributs)}")
    await choisir(ha, LISTE_ETIQUETTE, "No")
    attributs = await attendre_alertes(ha, lambda a: allume not in ids_affiches(a), 20)
    rapport.verifier(allume not in ids_affiches(attributs),
                     "désabonnée de l'étiquette, l'alerte part", f"à lire = {ids_affiches(attributs)}")


# ─────────────────────────────────────────────────────────────────────────────
# Réinstallation AVEC effacement d'une tablette que HA connaît (docs/troubleshooting.md)
# ─────────────────────────────────────────────────────────────────────────────

# Vu le 19/10/2026 sur la 7B de l'auteur : la page /install/ propose l'effacement à une
# nouvelle installation (new_install_prompt_erase, tools/publication/preparer.py) ; NVS
# vidée, la tablette n'a plus de clé, HA se voit refuser la sienne et ouvre ce flux de
# réauth, qui attend l'utilisateur (homeassistant/components/esphome/config_flow.py,
# async_step_reauth : la tablette répond en clair alors que l'entrée a une clé).
ETAPE_CLE_RETIREE = "reauth_encryption_removed_confirm"
# Le flux attend : HA ne doit pas se reconnecter tout seul (son ReconnectLogic est arrêté
# par _start_reauth_and_disconnect, homeassistant/components/esphome/manager.py).
SILENCE_S = 20.0
# Lignes de l'intégration ESPHome (logger à info, configuration.yaml de la CI) qui disent
# d'où vient la clé redonnée : celle que HA garde (esphome.encryption_keys) ou une neuve.
CLE_DU_STOCKAGE = "Set encryption key from storage on device"
CLE_NEUVE = "Generated and stored encryption key for device"


async def flux_reauth(ha: HA, entry_id: str, sauf: frozenset[str] = frozenset(),
                      delai: float = 120.0) -> dict | None:
    """Le flux de réauth en cours de l'entrée `entry_id`, hors ceux de `sauf` (websocket
    config_entries/flow/progress : le GET REST de la liste répond 405)."""
    fin = time.monotonic() + delai
    while True:
        for flux in await ha.ws.commande("config_entries/flow/progress"):
            contexte = flux.get("context") or {}
            if (flux.get("handler") == "esphome" and contexte.get("source") == "reauth"
                    and contexte.get("entry_id") == entry_id and flux.get("flow_id") not in sauf):
                return flux
        if time.monotonic() >= fin:
            return None
        await asyncio.sleep(1)


async def reparation_reauth(ha: HA, entry_id: str) -> dict | None:
    """La réparation que HA ouvre avec un flux de réauth (config_entries.py,
    _async_init_reauth : homeassistant / config_entry_reauth_<domaine>_<entrée>)."""
    for issue in (await ha.ws.commande("repairs/list_issues")).get("issues", []):
        if issue.get("issue_id") == f"config_entry_reauth_esphome_{entry_id}":
            return issue
    return None


async def effacer_et_relancer(tablette: Tablette) -> float:
    """Ce que fait l'effacement de la page d'installation : la NVS vidée (clé API, Wi-Fi,
    réglages de l'écran), puis le premier démarrage, fenêtre d'appairage ouverte."""
    await tablette.arreter()
    shutil.rmtree(tablette.prefs, ignore_errors=True)
    relance = tablette.demarrer()
    await tablette.attendre_port()
    return relance


async def attendre_flux_cle_retiree(ha: HA, entry_id: str, relance: float, rapport: Rapport,
                                    sauf: frozenset[str] = frozenset()) -> dict:
    """Le flux de réauth de la tablette effacée, à l'étape « chiffrement retiré » ; HA reste
    déconnecté tant qu'il attend."""
    flux = await flux_reauth(ha, entry_id, sauf)
    if flux is None:
        raise Echec("tablette effacée : aucun flux de réauth en 120 s (HA s'est-il reconnecté ? docker logs)")
    rapport.verifier(flux.get("step_id") == ETAPE_CLE_RETIREE,
                     f"tablette effacée : HA ouvre un flux de réauth « {ETAPE_CLE_RETIREE} » "
                     f"{time.time() - relance:.0f} s après son démarrage",
                     f"étape {flux.get('step_id')!r}")
    evt = await ha.ws.attendre_evenement("esphome.tab5_connected", relance, SILENCE_S)
    rapport.verifier(evt is None, f"flux en attente : HA ne se reconnecte pas tout seul ({SILENCE_S:.0f} s)",
                     "esphome.tab5_connected reçu")
    return flux


async def attendre_reconnexion_chiffree(ha: HA, cle: str, apres: float, rapport: Rapport, quoi: str) -> None:
    """La tablette a de nouveau une clé (clé nulle refusée), puis HA y est reconnecté :
    l'entité « HA API Status » revient à on après la coupure que fait la tablette en
    prenant sa clé (« Disconnecting all clients to reset PSK »)."""
    from aioesphomeapi import ZERO_NOISE_PSK

    fin = time.monotonic() + 120
    while (r := await essayer_connexion(ZERO_NOISE_PSK)) != "InvalidEncryptionKeyAPIError":
        if time.monotonic() >= fin:
            raise Echec(f"{quoi} : la tablette n'a pas de clé 120 s après (clé nulle : {r})")
        await asyncio.sleep(0.5)
    rapport.ok(f"{quoi} : la tablette a de nouveau une clé, {time.time() - apres:.1f} s après")
    await asyncio.sleep(3)
    api = f"binary_sensor.{PREFIXE_ENTITES}_ha_api_status"
    etat = await attendre_etat(ha, api, "on", 120)
    rapport.verifier(etat == "on", f"{quoi} : HA reconnecté ({api} = on, {time.time() - apres:.1f} s après)",
                     f"état {etat!r}")
    rapport.verifier((r := await essayer_connexion(cle)) == "acceptée",
                     f"{quoi} : la clé que garde HA ouvre la tablette", r)
    rapport.verifier((r := await essayer_connexion(None)) == "RequiresEncryptionAPIError",
                     f"{quoi} : connexion en clair refusée", r)


async def verifier_cle_gardee(ha: HA, entry_id: str, cle: str, cles_avant: dict, rapport: Rapport,
                              quoi: str) -> None:
    """HA garde la même clé, à ses deux endroits, et n'a plus ni flux ni réparation ouverts."""
    entree = entree_esphome(await ha.storage("core.config_entries") or {}, entry_id) or {}
    apres = entree.get("data", {}).get("noise_psk")
    rapport.verifier(apres == cle, f"{quoi} : même clé qu'avant l'effacement dans core.config_entries",
                     f"clé de {longueur_cle(apres)} octets, différente")
    cles = ((await ha.storage("esphome.encryption_keys")) or {}).get("data", {}).get("keys", {})
    rapport.verifier(cles == cles_avant, f"{quoi} : esphome.encryption_keys inchangé", f"{len(cles)} clé(s)")
    rapport.verifier(await flux_reauth(ha, entry_id, delai=0) is None, f"{quoi} : plus de flux de réauth",
                     "un flux attend encore")
    rapport.verifier(await reparation_reauth(ha, entry_id) is None, f"{quoi} : réparation de réauth fermée",
                     "encore dans Corrections (Repairs)")


async def textes_du_flux(ha: HA, rapport: Rapport) -> None:
    """Les textes que montre HA, dans chaque langue du site (docs/troubleshooting.md les
    cite) : l'étape du flux et la réparation qui l'accompagne."""
    for langue in ("en", "fr"):
        config = (await ha.ws.commande("frontend/get_translations", language=langue, category="config",
                                       integration=["esphome"])).get("resources", {})
        issues = (await ha.ws.commande("frontend/get_translations", language=langue, category="issues",
                                       integration=["homeassistant"])).get("resources", {})
        etape = f"component.esphome.config.step.{ETAPE_CLE_RETIREE}"
        rapport.info(f"textes {langue} : étape « {config.get(etape + '.title', '')} » "
                     f"{config.get(etape + '.description')!r} ; réparation "
                     f"{issues.get('component.homeassistant.issues.config_entry_reauth.title')!r}")


async def recharger_entree(ha: HA, entry_id: str) -> float:
    """⋮ → Recharger sur l'entrée ESPHome de la tablette (abandonne ses flux de réauth)."""
    debut = time.time()
    await ha.post("/api/services/homeassistant/reload_config_entry", {"entry_id": entry_id})
    return debut


async def origine_de_la_cle(ha: HA, depuis: float) -> str:
    """Ce que dit le journal de l'intégration ESPHome depuis `depuis` (epoch)."""
    proc = await asyncio.create_subprocess_exec(
        "docker", "logs", "--since", str(int(depuis) - 1), ha.conteneur,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    sortie = (await proc.communicate())[0].decode("utf-8", "replace")
    if CLE_DU_STOCKAGE in sortie:
        return "stockage"
    return "neuve" if CLE_NEUVE in sortie else "inconnue"


async def reinstallation_effacee(ha: HA, tablette: Tablette, entry_id: str, cle: str, args,
                                 rapport: Rapport) -> None:
    """Deux réinstallations avec effacement de la tablette que HA connaît : le geste de
    l'interface (confirmer le flux), puis tools/tab5_redonner_cle.py ; entre les deux, les
    captures de l'interface (--interface) et ce que fait « Recharger »."""
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    from tab5_redonner_cle import redonner_cle

    rapport.info("— réinstallation avec effacement (docs/troubleshooting.md)")
    cles_avant = ((await ha.storage("esphome.encryption_keys")) or {}).get("data", {}).get("keys", {})

    # 1. Le geste de l'interface : confirmer le flux (ce que fait « Valider » dans sa boîte).
    relance = await effacer_et_relancer(tablette)
    rapport.verifier((r := await essayer_connexion(None)) == "acceptée",
                     "tablette effacée : plus de clé, connexion en clair acceptée (fenêtre d'appairage ouverte)", r)
    flux = await attendre_flux_cle_retiree(ha, entry_id, relance, rapport)
    rapport.verifier(await reparation_reauth(ha, entry_id) is not None,
                     "une réparation accompagne le flux (Paramètres → Système → Corrections en français, Repairs en anglais)", "aucune")
    await textes_du_flux(ha, rapport)
    confirme = time.time()
    resultat = await ha.post(f"/api/config/config_entries/flow/{flux['flow_id']}", {})
    rapport.verifier(resultat.get("type") == "abort" and resultat.get("reason") == "reauth_successful",
                     "flux confirmé (formulaire vide, comme « Valider ») : reauth_successful",
                     f"{resultat.get('type')} / {resultat.get('reason')}")
    await attendre_reconnexion_chiffree(ha, cle, confirme, rapport, "après confirmation")
    rapport.info(f"après confirmation, origine de la clé dans le journal : {await origine_de_la_cle(ha, confirme)}")
    await verifier_cle_gardee(ha, entry_id, cle, cles_avant, rapport, "après confirmation")

    # 2. Sans l'interface : l'outil, puis « Recharger ». Avant, les captures et ce que
    # fait un rechargement pendant que le flux attend.
    relance = await effacer_et_relancer(tablette)
    flux = await attendre_flux_cle_retiree(ha, entry_id, relance, rapport)
    if args.interface:
        import captures_ha

        await captures_ha.capturer_reauth(ha, rapport, args.interface, client_id=CLIENT_ID,
                                          titre=(flux.get("context", {}).get("title_placeholders") or {})
                                          .get("name", "M5Stack Tab5"))
        reste = await flux_reauth(ha, entry_id, delai=0)
        rapport.info("boîte du flux fermée sans valider : le flux "
                     + ("attend toujours" if reste and reste["flow_id"] == flux["flow_id"] else "a disparu"))
    await recharger_entree(ha, entry_id)
    nouveau = await flux_reauth(ha, entry_id, frozenset({flux["flow_id"]}))
    rapport.verifier(nouveau is not None and nouveau.get("step_id") == ETAPE_CLE_RETIREE,
                     "« Recharger » pendant la fenêtre : HA abandonne le flux et en rouvre un, même étape",
                     f"nouveau flux : {nouveau and nouveau.get('step_id')!r}")
    rapport.verifier((r := await redonner_cle(HOTE_TABLETTE, cle, PORT_API)) == "donnee",
                     "tools/tab5_redonner_cle.py : clé de HA redonnée à la tablette, qui l'accepte", f"résultat : {r}")
    recharge = await recharger_entree(ha, entry_id)
    await attendre_reconnexion_chiffree(ha, cle, recharge, rapport, "après l'outil et « Recharger »")
    await verifier_cle_gardee(ha, entry_id, cle, cles_avant, rapport, "après l'outil")


async def scenario(args, rapport: Rapport) -> None:
    import aiohttp

    tablette = Tablette(args.programme, args.prefs, args.captures)
    tablette.demarrer()
    try:
        async with aiohttp.ClientSession() as session:
            ha = HA(session, args.ha, args.conteneur)
            await ha.attendre_http()
            await ha.onboarding(secrets.token_urlsafe(24))
            config = await ha.attendre_demarrage()
            rapport.ok(f"Home Assistant {config.get('version')} neuf, compte créé (onboarding)")
            ws = await ha.websocket()
            await ws.commande("config/core/update", time_zone=FUSEAU, country="FR",
                              language="fr", currency="EUR", unit_system="metric")
            await ha.terminer_onboarding()
            for evenement in ("esphome.tab5_connected", "esphome.tab5_zones", EVT_MOIS, EVT_MAJ_ECRAN):
                await ws.abonner(evenement)

            # « Sans compiler », 1 : Home Assistant d'abord. Packages et blueprint sont
            # déjà dans config/ (preparer_config.py) ; un agenda, comme chez l'utilisateur,
            # puis les sources choisies dans les listes « Tab5 · … » (étape 4).
            await creer_agenda(ha, rapport)
            await choisir_sources(ha, rapport)
            await verifier_vigilances(ha, rapport)
            for source, hote in PLUIES_SANS_CLE:
                await verifier_pluie_sans_cle(ha, rapport, source, hote)
            await verifier_blueprint(ha, rapport)

            # 4 : ajout de la tablette dans sa fenêtre d'appairage (plus d'option « actions
            # HA » depuis l'ADR-0025 : elle reste décochée).
            await tablette.attendre_port()
            debut = time.time()
            entry_id = await ajouter_tablette(ha, rapport)
            cle, vue = await attendre_cle(ha, entry_id)
            await verifier_cle(ha, entry_id, cle, rapport)
            evt = await ws.attendre_evenement("esphome.tab5_connected", vue - TOLERANCE_CLE, 120)
            if not rapport.verifier(evt is not None, "esphome.tab5_connected reçu après la clé (connexion chiffrée)",
                                    "rien en 120 s : HA s'est-il reconnecté avec la clé ? (docker logs)"):
                raise Echec("la tablette n'est pas reconnectée à HA après la clé")
            connexion = horodatage(evt["time_fired"])
            rapport.info(f"clé vue {vue - debut:.1f} s après l'ajout, tab5_connected "
                         f"{connexion - debut:.1f} s après")
            await verifier_tablette_detectee(ha, rapport)
            # Déconnexions voulues de la tablette (son redémarrage, plus bas).
            deconnexions: list[tuple[float, float]] = []
            await verifier_option_decochee(ha, entry_id, rapport)
            await attendre_traces(ha, debut, rapport, TRACES_A_L_AJOUT)

            # 6 : « Vos appareils », l'automatisation du blueprint, APRÈS l'ajout : elle
            # doit remplir l'écran tout de suite, sans attendre une reconnexion.
            cree = time.time()
            await creer_automatisation(ha, rapport)
            await attendre_traces(ha, cree, rapport, TRACES_A_LA_CREATION)
            etat = await attendre_etat(ha, ZONES_ENTITE, ZONES_ABSENTES, ATTENTE_APRES_CREATION)
            rapport.verifier(etat == ZONES_ABSENTES,
                             f"dès la création de l'automatisation, sans reconnexion, la tablette masque "
                             f"les emplacements vides ({ZONES_ABSENTES})", f"capteur « Zones masquées » = {etat!r}")
            await rapporter_apres_creation(ha, cree, rapport)
            await capturer(ha, args.captures, "installation-ha-1", rapport)

            # Redémarrage de la tablette : la clé persiste, HA revient en chiffré, et
            # l'automatisation du blueprint voit enfin une connexion.
            arret = time.time()
            await tablette.arreter()
            relance = tablette.demarrer()
            await tablette.attendre_port()
            evt = await ws.attendre_evenement("esphome.tab5_connected", relance, 120)
            deconnexions.append((arret, (horodatage(evt["time_fired"]) if evt else time.time()) + 1))
            rapport.verifier(evt is not None, "après un redémarrage de la tablette, HA se reconnecte (tab5_connected)",
                             "rien en 120 s")
            from aioesphomeapi import ZERO_NOISE_PSK

            rapport.verifier((r := await essayer_connexion(ZERO_NOISE_PSK)) == "InvalidEncryptionKeyAPIError",
                             "après le redémarrage, la clé est toujours là (clé nulle refusée)", f"résultat : {r}")
            await attendre_traces(ha, relance, rapport)
            await verifier_tuiles(ha, cree, relance, rapport)
            etat = await attendre_etat(ha, ZONES_ENTITE, ZONES_ABSENTES)
            rapport.verifier(etat == ZONES_ABSENTES, f"la tablette masque les emplacements vides ({ZONES_ABSENTES})",
                             f"capteur « Zones masquées » = {etat!r}")
            await asyncio.sleep(3)
            await capturer(ha, args.captures, "installation-ha-2", rapport)
            # Les demandes de la tablette, sans l'option « actions HA » (ADR-0025).
            await demandes_de_la_tablette(ha, ws, rapport)
            # Météo choisie dans le blueprint (discussion #278), puis rendue aux listes.
            await verifier_meteo_du_blueprint(ha, rapport)
            # Rendez-vous (packages/tab5_reveil.yaml) : ses passages et leurs déclencheurs,
            # pour relire une erreur « Not connected » du journal.
            await rapporter_traces(ha, "tab5_rdv_push", debut, rapport)
            # Tableau de bord de la tablette, rendu par HA et enregistré (custom_templates/).
            await verifier_tableau_de_bord(ha, ws, rapport)
            await journal_ha(ha, connexion, deconnexions, rapport)
            # Captures de l'interface pour le guide (docs/installation/), après le journal
            # jugé juste avant : tout est installé, la tablette tourne encore.
            if args.interface:
                import captures_ha

                await captures_ha.capturer_interface(
                    ha, rapport, args.interface, client_id=CLIENT_ID,
                    entite_tablette=f"binary_sensor.{PREFIXE_ENTITES}_ha_api_status",
                    automatisation=ID_AUTOMATISATION, alias=ALIAS_AUTOMATISATION, modele=APPEL_TABLEAU)
            # Agenda de travail en panne puis revenu : ses erreurs de HA sont voulues.
            await verifier_agenda_muet(ha, rapport)
            # Réinstallation AVEC effacement (docs/troubleshooting.md), après le journal jugé :
            # les refus de clé qu'elle provoque y sont voulus. La tablette en ressort reconnectée.
            await reinstallation_effacee(ha, tablette, entry_id, cle, args, rapport)
            # En dernier : HA est tué puis redémarré (journal déjà jugé, captures faites).
            await verifier_alertes(ha, rapport)
            await verifier_source_pas_chargee(ha, rapport)
    finally:
        await tablette.arreter()


def main() -> int:
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--programme", type=Path, required=True, help="programme de la tablette virtuelle")
    parser.add_argument("--prefs", type=Path, required=True, help="dossier de ses préférences (ESPHOME_PREFDIR)")
    parser.add_argument("--captures", type=Path, required=True, help="dossier des captures et journaux")
    parser.add_argument("--conteneur", default="homeassistant", help="nom du conteneur Home Assistant")
    parser.add_argument("--ha", default=URL_HA, help=f"adresse de HA (défaut {URL_HA})")
    parser.add_argument("--interface", type=Path,
                        help="dossier des captures de l'interface de HA pour le guide (Playwright, captures_ha.py)")
    args = parser.parse_args()

    rapport = Rapport()
    try:
        asyncio.run(scenario(args, rapport))
    except Echec as exc:
        rapport.echec(str(exc))
    except Exception as exc:  # noqa: BLE001 — le résumé doit sortir quoi qu'il arrive
        logger.exception("erreur inattendue")
        rapport.echec(f"erreur inattendue : {type(exc).__name__}: {exc}")
    if resume := os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(resume, "a", encoding="utf-8") as f:
            f.write(rapport.resume())
    print(rapport.resume())
    return 0 if rapport.reussi else 1


if __name__ == "__main__":
    sys.exit(main())
