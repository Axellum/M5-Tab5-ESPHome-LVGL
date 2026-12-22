# Changelog

Format based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Dates are the day each pull request was merged into `main`.

## [Unreleased]

## [3.12.1] — 2026-12-22

De `v3.12.0` à aujourd'hui : un seul correctif (#690), côté Home Assistant. Il concerne ceux qui
utilisent l'intégration **Météo-France** : depuis Home Assistant 2026.12, une vigilance rouge ou jaune
s'affichait en vert sur la tablette. Cette version part de la 3.12.0 et ne contient rien d'autre ; les
changements de `main` arrivés entre-temps (ESPHome 2026.12, caméras) attendent la version suivante.

**Le firmware n'a pas besoin d'être mis à jour** : son code est celui de la 3.12.0. Comme à chaque version,
des binaires sont quand même publiés, compilés avec les mêmes versions d'ESPHome que ceux de la 3.12.0 :
la tablette proposera donc la 3.12.1, et l'intégration l'installera à la suite des fichiers si « Mettre
ensuite la tablette à jour » est coché (réglage par défaut). Seul le numéro affiché change.

**À faire en mettant à jour depuis la 3.12.0** (contrat HA ↔ firmware : compatible dans les deux sens).

*Avec l'intégration* (« Tab5 — fichiers HA · HA files » dans Paramètres → Mises à jour) :
- Mises à jour → Tab5 → Installer, puis redémarrer Home Assistant (apporte `packages/tab5_meteo_sources.yaml`) — facultatif.
- Recharger le YAML — fait par l'intégration.
- Firmware : rien à faire, même code que la 3.12.0 ; enchaîné par l'intégration si « Mettre ensuite la tablette à jour » est coché — facultatif.
- Gestes : 0 pour le requis, 0 avec le recommandé, 2 avec tout (facultatif compris).

*À la main* (`tab5_home_assistant.zip`) :
- Télécharger `tab5_home_assistant.zip` et copier ses dossiers dans `config/` (apporte `packages/tab5_meteo_sources.yaml`) — facultatif.
- Recharger : Outils de développement → YAML → Toute la configuration YAML, puis l'action `homeassistant.reload_custom_templates` (ou redémarrer Home Assistant) — requis si vous copiez les fichiers.
- Firmware : rien à faire, même code que la 3.12.0 — facultatif.
- Gestes : 0 pour le requis, 0 avec le recommandé, 5 avec tout (facultatif compris).

`tab5_hacs.zip` n'est pas à télécharger : c'est le fichier que lit HACS.
Le détail des étapes : `docs/installation/updates.md`.

Ce qu'apporte le fichier Home Assistant :
- `packages/tab5_meteo_sources.yaml` : la vigilance et les capteurs de l'intégration Météo-France, lus avec
  Home Assistant 2026.12 comme avec les versions d'avant. À installer si vous utilisez cette
  intégration ; sans effet sinon.

**Essayé** : la vraie intégration Météo-France dans des Home Assistant neufs (Toulouse, un jour de
vigilance jaune), en 2026.11.3 puis après sa mise à jour en 2026.12.3, et des installations neuves
2026.12.3 en français, anglais et allemand. L'orange et le rouge ont été essayés en simulation, et rien de
tout cela n'a été regardé sur un écran réel.

**Problèmes connus** :
- Installation neuve de Home Assistant 2026.12 dans une autre langue que le français ou l'anglais : les
  risques de gel et de neige de Météo-France ne sont pas trouvés seuls ; les choisir dans la section
  « Météo · Weather » du blueprint
  ([docs/installation/weather.md](docs/installation/weather.md)).
- Les problèmes connus de la 3.12.0 sont inchangés.

### Modifié

- **Contrôles avec Home Assistant 2026.12.3** : les jobs « Installation dans un HA neuf » et « Intégration HACS » l'essaient à la place de la 2026.9.4 (plancher 2026.8.3 gardé).

### Corrigé

- **Vigilance Météo-France avec Home Assistant 2026.12** : une vigilance rouge ou jaune ne s'affiche plus « Vert ». Depuis Home Assistant 2026.12, l'intégration Météo-France écrit le niveau en anglais (`green`, `yellow`, `orange`, `red`) ; `packages/tab5_meteo_sources.yaml` lit les deux écritures. Un capteur indisponible donne `unknown` à `sensor.tab5_vigilance`, plus « Vert » : une vigilance en cours reste dans les alertes de l'écran. Fichiers Home Assistant seulement, pas de nouveau firmware. *A red or yellow Météo-France warning no longer shows as green with Home Assistant 2026.12; Home Assistant files only, no new firmware.*
- **Capteurs Météo-France d'une installation neuve de Home Assistant 2026.12** : pluie, vigilance, UV, risques de gel et de neige sont de nouveau trouvés seuls, alors que leurs noms suivent maintenant la langue de Home Assistant. Une installation existante garde ses noms et marche comme avant. *Météo-France sensors are found again on a new installation, where their names now follow Home Assistant's language.*

## [3.12.0] — 2026-12-10

De `v3.11.0` à aujourd'hui : cinq pull requests (#678 → #682), plus celle de la release — sortie
volontairement rapide après la 3.11.0 (09/12) pour arriver à temps pour les fêtes de fin d'année. Le
gros de la version : 11 thèmes festifs (5 Noël, 5 Nouvel An, 1 Anniversaire) en modes Jour et Nuit ;
un mode « boule à neige » interactif piloté par l'IMU BMI270 sur les 5 thèmes de Noël (neige
verticale et petits écoulements sans capteur sur la 7B) ; des feux d'artifice aléatoires avec
bouquet final à `:59` sur Nouvel An et Anniversaire ; un mode Auto optionnel dans Home Assistant
(15 décembre → 2 janvier + anniversaires) ; et un avis de redémarrage immédiat après mise à jour de
l'intégration HACS/Marketplace (#678).

**À faire en mettant à jour depuis la 3.11.0** (contrat HA ↔ firmware : compatible dans les deux sens).

*Avec l'intégration* (« Tab5 — fichiers HA · HA files » dans Paramètres → Mises à jour) :
- Mises à jour → Tab5 → Installer, puis redémarrer Home Assistant (apporte `custom_templates/tab5_dashboard.jinja`, `custom_templates/tab5_tablette.jinja`, `packages/tab5_themes_fetes.yaml`, `custom_components/tab5/__init__.py`, `custom_components/tab5/const.py`, `custom_components/tab5/installation.py` +9) — facultatif.
- Recharger le YAML — fait par l'intégration.
- Firmware : enchaîné par l'intégration si « Mettre ensuite la tablette à jour » est coché ; sinon entité « Firmware » de la tablette → Installer (24 fichier(s) de firmware et les traductions) — recommandé.
- Tableau de bord : « Tab5 : le tableau de bord … peut être mis à jour » dans Paramètres → Système → Corrections, une confirmation — facultatif.
- Gestes : 0 pour le requis, 1 avec le recommandé, 3 avec tout (facultatif compris).

*À la main* (`tab5_home_assistant.zip`) :
- Télécharger `tab5_home_assistant.zip` et copier ses dossiers dans `config/` (apporte `custom_templates/tab5_dashboard.jinja`, `custom_templates/tab5_tablette.jinja`, `packages/tab5_themes_fetes.yaml`) — facultatif.
- Recharger : Outils de développement → YAML → Toute la configuration YAML, puis l'action `homeassistant.reload_custom_templates` (ou redémarrer Home Assistant) — requis si vous copiez les fichiers.
- Firmware : entité « Firmware » de la tablette → Installer (24 fichier(s) de firmware et les traductions) — recommandé.
- Tableau de bord (étape 7 du guide) — facultatif.
- Gestes : 0 pour le requis, 1 avec le recommandé, 8 avec tout (facultatif compris).

`tab5_hacs.zip` n'est pas à télécharger : c'est le fichier que lit HACS.
Le détail des étapes : `docs/installation/updates.md`.

Ce qu'apporte chaque fichier Home Assistant :
- `packages/tab5_themes_fetes.yaml` : rotation automatique quotidienne des thèmes de Noël (15–25 déc.),
  du Nouvel An (26 déc.–2 janv.) et du thème Anniversaire (agenda des anniversaires ou date libre) ;
  facultatif si vous choisissez les thèmes à la main.
- `custom_templates/tab5_dashboard.jinja` et `tab5_tablette.jinja` : ajoute la tuile `Décors des thèmes`
  sur le tableau de bord généré ; facultatif.
- `custom_components/tab5/` (intégration HACS / Marketplace) : avis de redémarrage immédiat après le
  téléchargement d'une future mise à jour (#678) ; facultatif.

**Mesures de la version** : taille du firmware lue dans la compilation `build` de la CI (Tab5 ST7123,
ESPHome 2026.11.2, run 48418891686 du 09/12 sur `b36aef0`) : flash 5 334 056 octets (65,6 %), RAM
statique 264 799 octets (59,5 %), contre 5 260 072 et 260 063 pour la 3.11.0 (+72 Kio de flash,
+4,6 Kio de RAM). Les deux compilations n'ont pas utilisé exactement la même révision d'ESPHome
(2026.11.2 contre 2026.11.1) : l'écart mêle le code et l'outil. Sur le Tab5 ST7121 de l'auteur (build
local ESPHome 2026.9.0 du 09/12, code identique à `2d01f407`) : `sensor.tab5_loop_time` relevé à
96 ms sous `Victorian tale` (boule à neige) et 75–116 ms sous les feux d'artifice (pic à `:59`).

**Problèmes connus** :
- **Waveshare 7B** : pas de capteur IMU (BMI270) sur cette carte ; la neige tombe verticalement et
  s'entasse avec les petits écoulements sur les 5 thèmes de Noël, mais sans réaction à l'inclinaison
  ni au retournement.
- La build publiée n'a pas été installée sur une tablette avant la publication. Le même code firmware
  (`2d01f407`), compilé en local, tourne sur le Tab5 ST7121 de l'auteur depuis le 09/12 ; le ST7123,
  l'ILI9881C et la Waveshare 7B ne sont pas essayés pour cette version.
- **Luminosité du ST7121** : limite matérielle inchangée (~25 % de rapport cyclique minimum).
- **La partie voitures (Tesla) n'est toujours pas testée** avec une vraie voiture (voir la 3.10.0).

### Ajouté

- **Boule à neige interactive étendue aux 5 thèmes de Noël** : `Candy cane` (Sucre d'orge), `Winter chalet` (Chalet d'hiver), `Frost` (Givre polaire) et `Victorian tale` (Conte victorien) bénéficient désormais du même moteur physique boule à neige piloté par l'IMU BMI270 que `Saint Nicholas` (15 rebords enneigés + congères bas/haut, 48 flocons strictement verticaux selon la gravité réelle, dégringolade équitable à l'inclinaison, retournement 180°→0° et ornements de coins sur l'horloge), tout en conservant leurs propres décors de thème (`Tab5/ecran/tab5_fetes.cpp`).
- **Boule à neige interactive sur Saint-Nicolas (IMU BMI270)** : couche de neige généreuse et toujours présente sur tous les cadres et boutons de l'accueil (horloge, colonne gauche, Ok Nabu, boutons haut-droit, températures, clim, cadre central, 5 tuiles et bas d'écran) qui s'épaissit progressivement sans remise à zéro, avec petits écoulements et dégringolade équitable en tourniquet sur tous les rebords à l'inclinaison, plus décor de houx dans les deux coins bas de la tuile Horloge (`Tab5/socle/tab5_fetes_logique.h`, `Tab5/ecran/tab5_fetes.cpp`). Les 48 flocons (24 permanents + 24 cascade) descendent strictement à la verticale réelle quelle que soit l'inclinaison ; retourner la tablette à l'envers rassemble la neige en haut (`y = 0`), puis la remettre à l'endroit fait redescendre la neige en rideau pour reremplir toutes les tuiles. Cadence BMI270 locale adaptative à 20 Hz uniquement sur Saint-Nicolas accueil (`Tab5/ecran/tab5_registry.cpp`, `Tab5/paquets/tab5-imu.yaml`), zéro trafic Home Assistant.
- **11 thèmes festifs (5 Noël, 5 Nouvel An, 1 Anniversaire) avec décors animés** : *Saint-Nicolas*, *Sucre d'orge*, *Chalet d'hiver*, *Givre*, *Conte victorien*, *Minuit champagne*, *Art Déco*, *Feu d'artifice*, *Gala miroir*, *Cuvée rosée* et *Anniversaire* ([`Tab5/themes/`](Tab5/themes/)), chacun en mode Jour et Nuit avec contrastes vérifiés, capsules automatiques sur les fonds de jour saturés et décors LVGL animés légers ([`Tab5/ecran/tab5_fetes.cpp`](Tab5/ecran/tab5_fetes.cpp), désactivables par l'interrupteur `Décors des thèmes`, automatiquement mis en pause hors accueil / écran éteint / popup / animations non Complètes).
- **Mode Auto fin d'année & anniversaire (Home Assistant)** : nouveau package [`HomeAssistant_Config/packages/tab5_themes_fetes.yaml`](HomeAssistant_Config/packages/tab5_themes_fetes.yaml) qui fait tourner quotidiennement les 5 thèmes de Noël du 15 au 25 décembre, les 5 thèmes du Nouvel An du 26 décembre au 2 janvier, bascule sur *Anniversaire* les jours présents dans l'agenda des anniversaires, puis restaure le thème normal.
- **Intégration Tab5 (HACS / Marketplace) : avis de redémarrage immédiat après téléchargement d'une mise à jour** (retour de `husyildiz` sur la [discussion #278](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/discussions/278)) : dès qu'une nouvelle version de l'intégration est décompressée dans `custom_components/tab5/` (`fichiers/MANIFESTE.json` différent de la version en mémoire), l'intégration ouvre aussitôt la réparation `redemarrage_mise_a_jour` (bouton de redémarrage de Home Assistant en un clic, après vérification de la configuration) et une notification persistante dans les sept langues. `RedemarrageFlow` transmet désormais aussi `{version}` au formulaire de confirmation.

### Modifié

- **Décors des thèmes de Noël (glace, congères et neige cyclique)** : ajout d'effets de givre/glace et d'ornements propres à chaque thème de Noël (glace et cristaux sur Givre, givre et houx sur Saint-Nicolas, glaçage et rayures sur Sucre d'orge, vitre givrée ambrée sur Chalet d'hiver, filigrane or et givre sur Conte victorien) dans les coins du cadre central et des cinq tuiles, ainsi que des congères blanches ondulées (en bas d'écran, sur le cadre central et sur le haut des tuiles) qui grossissent pendant les phases de neige intense et fondent doucement en accalmie de façon cyclique (`Tab5/socle/tab5_fetes_logique.h`, `Tab5/ecran/tab5_fetes.cpp`). Rendu vectoriel direct en `LV_EVENT_DRAW_MAIN` sans bitmap ni canvas, avec invalidation échelonnée par paliers et plafonnement des zones sales LVGL pour préserver mémoire et fluidité.
- **Feux d'artifice pyrotechniques aléatoires et bouquet de fin d'heure (Anniversaire & Nouvel An)** : calque vectoriel unique `LV_EVENT_DRAW_MAIN` avec invalidation serrée `lv_obj_invalidate_area` + filtrage `_clip_area` ; 7 types aléatoires (chrysanthème 16 rayons, saule pleureur, double anneau, crépitant, double éclatement en cascade, tourbillons rotatifs et fontaines/gerbes au sol) tirés depuis le sol avec palette aléatoire sur 10 couleurs `UIColor.*`, durées et vitesses imprévisibles. Régime léger et respirant « de temps en temps » (3–4 slots) de `:00` à `:58`, puis crescendo jusqu'au grand bouquet final (8 slots dont 2 fontaines) pendant la dernière minute avant chaque heure (`HH:59:00 → HH:00:09`).
- **Capsules de contraste des fonds de jour saturés** : retrait des fonds sous le bandeau d'état haut-gauche, la rangée des plantes/pots et les points de pagination (seule la carte alignée des températures Salon/Serre et le disque micro si affiché sont conservés).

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
