# Changelog

Format based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Dates are the day each pull request was merged into `main`.

## [Unreleased]

**Contrat HA ↔ firmware** : le firmware d'abord (depuis v3.10.0).
**Contrat HA ↔ firmware** : le firmware d'abord (depuis v3.10.1-rc.1).

## [3.11.0] — 2026-12-08

De `v3.10.0` à aujourd'hui : dix-sept pull requests (#643 → #674, dont #674 qui regroupe les quatorze
de Dependabot), dont une de pré-release
([v3.10.1-rc.1](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases/tag/v3.10.1-rc.1) le 29/11,
#652) et huit de documentation ou de site, plus celle de la release. Douze jours après la 3.10.0. Le
gros de la version : tout le curseur de luminosité agit sur un Tab5 ST7121
([#647](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/issues/647)) ; une page « Normale » dans le
popup Météo (aujourd'hui face aux normales du mois, France avec l'intégration Vigie) ; la section
« Météo » du blueprint complète ; l'écran dans le navigateur (démo WebAssembly) ; un guide
d'installation plus simple et une page pour relier sa voiture électrique.

**Contrat HA ↔ firmware** : le firmware d'abord (depuis v3.10.0).

**À faire en mettant à jour depuis la 3.10.0** (contrat HA ↔ firmware : le firmware d'abord).

*Avec l'intégration* (« Tab5 — fichiers HA · HA files » dans Paramètres → Mises à jour) :
- Mises à jour → Tab5 → Installer, puis redémarrer Home Assistant (apporte `blueprints/automation/tab5/tab5_emplacements.yaml`, `packages/tab5_meteo_sources.yaml`, `packages/tab5_push.yaml`) — requis.
- Recharger le YAML — fait par l'intégration.
- Firmware : enchaîné par l'intégration si « Mettre ensuite la tablette à jour » est coché ; sinon entité « Firmware » de la tablette → Installer (17 fichier(s) de firmware et les traductions) — requis.
- Tableau de bord : « Tab5 : le tableau de bord … peut être mis à jour » dans Paramètres → Système → Corrections, une confirmation — facultatif.
- Gestes : 2 pour le requis, 2 avec le recommandé, 3 avec tout (facultatif compris).

*À la main* (`tab5_home_assistant.zip`) :
- Télécharger `tab5_home_assistant.zip` et copier ses dossiers dans `config/` (apporte `blueprints/automation/tab5/tab5_emplacements.yaml`, `packages/tab5_meteo_sources.yaml`, `packages/tab5_push.yaml`) — requis.
- Recharger : Outils de développement → YAML → Toute la configuration YAML, puis l'action `homeassistant.reload_custom_templates` (ou redémarrer Home Assistant) — requis.
- Blueprint importé depuis son adresse : l'importer de nouveau — facultatif.
- Firmware : entité « Firmware » de la tablette → Installer (17 fichier(s) de firmware et les traductions) — requis.
- Tableau de bord (étape 7 du guide) — facultatif.
- Gestes : 5 pour le requis, 5 avec le recommandé, 9 avec tout (facultatif compris).

`tab5_hacs.zip` n'est pas à télécharger : c'est le fichier que lit HACS.
Le détail des étapes : `docs/installation/updates.md`.

Ce qu'apporte chaque fichier Home Assistant :
- `blueprints/automation/tab5/tab5_emplacements.yaml` : la section « Météo » complète (seuil des
  alertes de vigilance et sept capteurs à choisir) ; vide, rien ne change.
- `packages/tab5_meteo_sources.yaml` : les capteurs choisis dans le blueprint, lus avant la détection
  automatique ; `sensor.tab5_normale` pour la page « Normale » ; la pluie dans l'heure sans
  « pas de données » fugace.
- `packages/tab5_push.yaml` : envoie la page « Normale » à l'écran avec la météo ; il ne sert que si
  l'intégration Vigie donne l'écart à la normale (France).
- Le tableau de bord (facultatif) : rien de neuf pour le Tab5 dans cette version.

**Mesures de la version** : taille du firmware lue dans la compilation `build` de la CI (Tab5 ST7123,
ESPHome 2026.11.1, run 46298932568 du 29/11, dernier changement du firmware) : flash 5 260 072 octets
(64,7 %), RAM statique 260 063 octets (58,4 %), contre 5 233 736 et 259 583 pour la 3.10.0
(+26 Kio de flash, +0,5 Kio de RAM). Les deux compilations n'ont pas forcément été faites avec la même
version d'ESPHome : l'écart mêle le code et l'outil.

**Problèmes connus** :
- **Luminosité du ST7121** : tout le curseur agit maintenant, mais la dalle ne descend pas plus bas
  qu'avant (rien sous ~25 % de rapport cyclique) : c'est une limite de cette révision du matériel.
- La page « Normale » n'existe qu'en France et avec l'intégration Vigie ; ailleurs, le popup Météo
  garde ses trois pages.
- La build publiée n'a pas été installée sur une tablette avant la publication. Le firmware n'a pas
  changé depuis #653 (29/11) ; le Tab5 ST7121 de l'auteur a reçu ce firmware, compilé à part, le 29/11.
  Le ST7123, l'ILI9881C et la Waveshare 7B ne sont pas essayés pour cette version.
- **La partie voitures (Tesla) n'est toujours pas testée** avec une vraie voiture (voir la 3.10.0).

### Ajouté

- **Page « Relier sa voiture électrique »** ([docs/installation/electric-cars.md](docs/installation/electric-cars.md)) : comment faire entrer une Tesla dans Home Assistant (Teslemetry, Tessie, Tesla Fleet : ce qu'il faut, coût, difficulté, clé virtuelle), quelle entité Tesla choisir pour chaque champ du blueprint, les entités désactivées par défaut à activer, et la marche à suivre pour les autres marques (intégrations officielles, HACS, bornes de recharge). Liée depuis « Adapter à sa maison » (discussion #278).
- **Section « Météo » du blueprint, complète** : en plus de la météo des prévisions et des sources de la pluie et des vigilances, elle règle maintenant le seuil des alertes de vigilance (jaune, orange, rouge ou jamais) et sept capteurs que le package trouvait seul : indice UV, risque de gel, risque de neige, écart à la normale (Vigie), capteur des vigilances (département Météo-France, lieu Vigie ou alerte MeteoAlarm), pluie Météo-France (avec plusieurs villes) et lieu de la pluie (une zone de HA, au lieu du domicile, pour Vigie et les radars sans clé). Chaque champ rempli est écrit dans un texte « Tab5 · chosen … » de [`tab5_meteo_sources.yaml`](HomeAssistant_Config/packages/tab5_meteo_sources.yaml), lu avant la détection automatique ; vide, rien ne change. Aucun changement du firmware.
- **Installation par le Marketplace de Home Assistant 2026.11, essayée** : le guide [Fichiers Home Assistant](docs/installation/home-assistant-files.md#with-hacs) donne les étapes avec le Marketplace (HACS intégré à HA) : *Paramètres → Marketplace → Add from link*, le lien du dépôt, la connexion GitHub une fois, *Install*, puis l'intégration, sans redémarrage. Un nouveau test (`.github/workflows/marketplace-ha.yml`, `tools/installation_ha/verifier_marketplace.py`) installe chaque semaine et après chaque publication la dernière release publiée par le Marketplace dans un Home Assistant 2026.11.3 neuf, comme un utilisateur : constaté avec la 3.10.0 le 29/11/2026 (fichiers actifs, aucun redémarrage).
- **Page « Normale » du popup Météo** ([ADR-0087](docs/decisions/0087-weather-popup-normal-page.md)) : aujourd'hui face aux normales du mois, d'après le capteur « Écart à la normale » de l'intégration Vigie (Météo-France, normales 1991-2020 de la station la plus proche, France seulement). Un titre à la couleur du jugement (« Plus doux que la normale de novembre », « Record de froid de novembre battu »…), les écarts du jour et de la nuit au dixième, un thermomètre gradué tous les 5° (normales du mois, la journée prévue, records de froid et de chaleur avec leur date, maxi prévu), la pluie du jour face au record en un jour, la station et sa distance. Sans normales (hors de France, sans Vigie), ni page ni onglet : le popup garde ses trois pages. Nouvelle action `tab5_maj_normale` (contrat 1.9.0), poussée avec la météo par `sensor.tab5_normale` (`packages/tab5_meteo_sources.yaml`, `packages/tab5_push.yaml`) ; textes dans les sept langues de l'écran, vrai signe moins (−) ajouté aux polices.
- **Démo web : l'écran dans le navigateur** ([ADR-0086](docs/decisions/0086-web-demo-webassembly.md)) : le firmware de la tablette virtuelle compilé en WebAssembly, à côté d'un Home Assistant simulé en JavaScript avec la maison de la démo, dans les deux sens (toucher une lampe à l'écran la change dans le panneau, et l'inverse). La maison vit à l'heure des captures du rendu (16 juin 2026, 7 h 45, heure de Paris) ; les réglages de l'écran, sa langue comprise, survivent à son redémarrage. Construite et essayée dans Chromium par `.github/workflows/demo-web.yml` à chaque release, jointe à la release (`tab5-demo-web.zip`), posée sous `demo/` du site pour la stable par `tools/publication/pages.py`, sans rien compiler sur le site. Page : `web/demo/index.html` (français et anglais) ; outils : `tools/web/`.

### Modifié

- **CI** : `installation-ha.yml` et `integration-hacs.yml` passent de Home Assistant 2026.11.0 à 2026.11.3 (dernier correctif de la série).
- **Page d'installation et démo aux couleurs du site** : la [page d'installation](web/install/index.html), la [démo dans le navigateur](web/demo/index.html) et la page d'accueil du site prennent la palette de auxfilsdesidees.fr, déjà celle de la documentation (fond crème ou bleu nuit, accent orange) ; l'ambre des lampes allumées de la démo ne change pas.
- **Guide d'installation, étapes 2 à 7** : même présentation que l'étape 1 ; les deux chemins en tête quand il y en a deux (page d'installation ou compilation, USB ou téléphone, assistant de configuration ou à la main), puis les gestes numérotés à côté de leur animation, un encadré « C'est bon si » et un dépliant « Ça ne marche pas ? » ; les ancres existantes sont gardées ([docs/installation/](docs/installation/flash.md)).
- **Installation, étape 1 plus simple** : la page [Fichiers Home Assistant](docs/installation/home-assistant-files.md) propose d'abord deux chemins (avec HACS, recommandé, ou à la main), puis les quatre étapes de HACS en un fil numéroté à côté de l'animation, un encadré « C'est bon si » et les pannes connues repliées dans « Ça ne marche pas ? ». Le site de documentation prend les couleurs de auxfilsdesidees.fr (fond chaud, accent terre cuite).

### Corrigé

- **Tesla Fleet dans « Relier sa voiture électrique »** ([docs/installation/electric-cars.md](docs/installation/electric-cars.md)) : la page le disait gratuit pour un usage personnel ; la page de facturation de Tesla dit qu'une application sans moyen de paiement est désactivée, puis accorde une remise de 10 $ par mois. Nouvelle section « Tesla Fleet sans domaine à soi » : la clé publique hébergée par FleetKey (fait par Teslemetry), et Home Assistant qui n'a pas besoin d'être sur Internet (connexion par `my.home-assistant.io`, Tailscale ou VPN compris) (discussion #278).
- **Autonomie d'une Tesla** : la doc et les aides du blueprint disaient le capteur d'autonomie désactivé par défaut chez Teslemetry ; la page de l'intégration le donne actif. Seuls les pneus et le compteur kilométrique sont à activer.
- **Pluie dans l'heure : plus de « pas de données » fugace ni d'avertissement « source_lue is undefined »** : quand un déclencheur du capteur `sensor.tab5_pluie_dans_l_heure` arrivait pendant que le passage précédent attendait encore sa requête de pluie (« Already running » dans le journal), Home Assistant 2026.8 à 2026.11 mettait quand même le capteur à jour sans les variables de ses actions : la carte pluie passait un instant à « pas de données » et le journal écrivait « 'source_lue' is undefined ». Le capteur garde alors son état, ses barres et sa source, que le passage en cours remplace juste après (`packages/tab5_meteo_sources.yaml`). Le repli de Vigie sur Open-Meteo ([ADR-0085](docs/decisions/0085-vigie-rain-open-meteo-fallback.md)) ne change pas.
- **Luminosité de l'écran sur un Tab5 ST7121** : le rétroéclairage de cette révision ne bouge pas sous environ 25 % de rapport cyclique, si bien que le curseur des Réglages et la lumière « Display Backlight » de Home Assistant ne changeaient rien sous ~60 % ([#647](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/issues/647), mesuré sur la tablette de l'auteur). Sur le ST7121 seulement, le bas du curseur tombe maintenant sur ce seuil et la courbe est linéaire : tout le curseur agit, de la plus faible lumière que la dalle sait faire jusqu'au maximum. La dalle ne descend pas plus bas qu'avant, c'est une limite du matériel ; l'écran éteint reste éteint ([`ecran-st7121.yaml`](Tab5/paquets/ecran-st7121.yaml)).

## Versions 3.0.0 à 3.10.0

Archivées dans [`docs/changelog/CHANGELOG-3.x.md`](docs/changelog/CHANGELOG-3.x.md)
(3.0.0 du 28/09/2026 → 3.10.0 du 26/11/2026).

## Versions 2.x

Archivées dans [`docs/changelog/CHANGELOG-2.x.md`](docs/changelog/CHANGELOG-2.x.md)
(2.0.0 du 25/09/2026 → 2.2.0 du 27/09/2026).

## [1.2.0] et versions antérieures

Archivées dans [`docs/changelog/CHANGELOG-1.x.md`](docs/changelog/CHANGELOG-1.x.md)
(1.0.0 du 06/07/2026 → 1.2.0 du 08/09/2026).
