# Changelog

Format based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Dates are the day each pull request was merged into `main`.

## [Unreleased]

### Ajouté

- **Caméra interne du Tab5 (optionnelle, `-s tab5_camera_interne oui`)** : paquet optionnel `Tab5/paquets/tab5-camera-interne.yaml` (`tab5_camera_interne: non` par défaut, absent des binaires précompilés) exposant la caméra frontale `SC2356` via le pilote officiel `mipi_csi` / `SC202CS` (`YUV422`, `5 fps`, `idle_framerate: 0 fps`), l'aperçu local dans le popup Caméras, la détection de mouvement 16×9 avec réveil d'écran et 6 entités Home Assistant reprises automatiquement dans la vue Réglages du tableau de bord Tab5 ([notice Caméras](docs/notice/cameras.md)).

### Modifié

- **Vigilances inconnues : l'écran le dit** : quand la source des vigilances ne répond pas, la date devient grise et la carte centrale montre un nuage gris et « Vigilances inconnues », dans la langue de la tablette ; avant, l'écran était celui d'un jour sans vigilance. Le bouton « Alertes » de la roue ne s'allume pas pour cela. Demande le firmware et `packages/tab5_push.yaml` ; l'un sans l'autre, rien ne change.
- **« Vigilances : pas de capteur pour la ville choisie » arrive après 15 minutes** au lieu de 24 heures : seul un réglage corrige ce cas. Une source en panne n'est toujours annoncée sur la carte qu'après 24 heures. Fichier de Home Assistant : `custom_templates/tab5_alertes.jinja`.
- **CI plus rapide** : le rendu hors tablette et les écrans sous sanitizers ouvrent les écrans
  avec plusieurs tablettes virtuelles côte à côte (`tools/rendu/en_parallele.py`), et les tests
  Python tournent sur tous les cœurs (`pytest -n auto`). Mêmes captures, mêmes tests, même firmware.
- **Sanitizers** : un écran qui ne s'ouvre pas (accueil à sa place, pas de capture, même image
  qu'un autre) fait maintenant échouer la tâche ; avant, un simple avertissement.
- **Home Assistant 2026.9 au minimum** (2026.8 avant) : le firmware est compilé avec ESPHome
  2026.12, qui le demande. Mettre Home Assistant à jour **avant** la tablette : un Home Assistant
  plus ancien prend toutes ses entités pour des neuves et les recrée. Le blueprint et `hacs.json`
  annoncent ce minimum, la CI l'essaie (2026.9.4).
- **Caméras externes (vidéo MJPEG et images fixes) : réduction RGB565 sur le cœur 0** : la réduction en place déjà utilisée pour la caméra interne (`Tab5/ecran/tab5_cameras_charge.cpp`) s'applique désormais aussi aux flux MJPEG et images fixes externes de Home Assistant plus grands que leur cadre d'affichage (vue en grand ou vignette de mosaïque), soulageant LVGL sur le cœur 1 (discussion #278). La réduction fait la **moyenne de zone** des pixels sources (en entiers, sans allocation : plus d'escaliers à un rapport non entier comme 1280 × 720 → 960 × 540), et une **vignette est « couvrante »** : réduite à la plus petite taille qui couvre sa case puis recadrée, sans jamais être agrandie (une image très large, 640 × 270, n'est plus rapetissée puis étirée). Le journal `tab5.cameras` donne la taille reçue avant réduction et le temps de la réduction à part du décodage.
- **Socle ESPHome 2026.12.2 (ESP-IDF 6.1.1, LVGL 9.6.0)** : relèvement du plancher `min_version` et des versions de publication (`ESPHOME_PUBLICATION` / `ESPHOME_PUBLICATION_CARTES`) à `2026.12.2` (OTA compressées, `http_request` non bloquant, correctifs Wi-Fi WPA3 et API provisioning ; **prérequis Home Assistant ≥ 2026.9.0**). Retrait de l'ancienne clé dépréciée `esphome: platformio_options:` (`-DLV_DRAW_SW_SUPPORT_RGB565A8=1` déplacé dans `esphome: build_flags:` sur `tab5-ha-hmi.yaml` et `tab5-rendu-host.yaml`), retrait de `active_high: true` dans `esp32_hosted`, suppression de la branche ESP-Hosted 2.x dans `Tab5/ecran/tab5_lien_c6.cpp` et migration des appels `lv_obj_*_flag()` dépréciés en LVGL 9.6.0 vers les setters/getters dédiés (`lv_obj_set_<flag>()`, `lv_obj_is_<flag>()`, `lv_obj_set_user_flag()`, `lv_obj_get_user_flag()`). Adaptation de `esphome.tab5_connected` à l'API 2026.12 (`on_client_synced:` + `APIServer::send_homeassistant_action()`) et du job `sanitizers` au backend Ninja natif de `host:` (`esphome: build_flags:` via `tools/sanitizers/variante.py`).

### Corrigé

- **Réveil : une URL de sonnerie qui ne joue pas laisse la place à la mélodie interne** : l'adresse morte (fichier déplacé, serveur en panne) était retentée sans un son jusqu'à la durée maximale. La tablette attend maintenant que le haut-parleur parte, 10 secondes au plus, puis joue sa propre mélodie jusqu'à la fin de cette sonnerie.
- **Réveil : un redémarrage ne fait plus perdre la répétition** : l'heure de la répétition, ou de la sonnerie en cours, est gardée en flash. Après un redémarrage, le réveil sonne à l'heure prévue, ou tout de suite si elle est passée depuis moins de 30 minutes.
- **Réveil : son volume ne devient plus celui de la tablette** : avec une URL de sonnerie, le volume du réveil restait après la sonnerie pour la musique et les réponses vocales.
- **Un agenda de travail en panne ne coupe plus le réveil** : quand Home Assistant n'arrivait plus à lire l'agenda choisi, les quinze jours passaient en « repos » et le réveil calé sur le travail restait silencieux. Home Assistant retient maintenant les derniers jours travaillés qu'il a lus (`sensor.tab5_jours_de_travail`) et s'en sert ; un jour jamais lu fait sonner à l'heure fixe. L'écran garde aussi ses rendez-vous, et le briefing du matin ne dit plus « pas de travail aujourd'hui » sans le savoir. Agenda supprimé pour de bon : remettre « Tab5 · work calendar » sur « Not set ».
- **Plus de valeurs inventées** : une clim qui ne donne pas sa température affichait 20 °C, un gel, une neige ou un indice UV inconnus affichaient 0. L'écran montre « -- ».
- **Congélateur trop chaud, capteur muet** : l'alerte reste rouge jusqu'à la mesure suivante, au lieu de redescendre à l'orange quand le capteur se tait.
- **Vigilances par Vigie : Vigicrues seule ne vaut plus une réponse** : quand Météo-France ne répondait plus à Vigie mais que Vigicrues répondait, une vigilance en cours quittait l'écran, qui repassait à « aucune vigilance ». Le niveau est maintenant inconnu et la vigilance reste affichée, 24 heures au plus. Demande une version de l'intégration Vigie qui suit cette règle (vigie-api, PR 504). Fichier de Home Assistant : `custom_templates/tab5_vigilance.jinja`.
- **Vigilances : une alerte n'est plus manquée quand Home Assistant redémarre pendant une coupure de la source** : `sensor.tab5_vigilance` disait « Vert » pendant la coupure, et le disait encore après le retour de la source, même si elle annonçait alors une alerte, jusqu'à un autre redémarrage ou un changement dans les entités. Les entités que Home Assistant connaît sans les avoir encore chargées sont maintenant reconnues : le niveau est `unknown` pendant la coupure, et l'alerte s'affiche dès que la source répond. Concerne Météo-France (sauf les anciens noms de capteurs, qui n'avaient pas le défaut), Vigie, MeteoAlarm et DWD. La liste des sources est aussi recalculée tous les quarts d'heure. Fichier de Home Assistant à mettre à jour : `packages/tab5_meteo_sources.yaml` ; aucun firmware à mettre à jour.
- **Plusieurs villes, régions, zones ou lieux de vigilance** : celui qui est lu ne change plus au hasard des redémarrages de Home Assistant. C'est celui de l'entité météo choisie (Météo-France, Vigie), sinon celui qui était lu avant ; l'autre ne répond plus « Vert » à sa place pendant une coupure. Effacer « Tab5 · chosen weather entity » ou « Tab5 · chosen weather warnings sensor » remet ce choix à plat.
- **Vigilance Météo-France quand on change de ville** : une ville choisie sans capteur de vigilance à elle (Home Assistant n'en crée qu'un par département) lit celui de son département, et non plus celui de la ville d'avant. Si ce département n'est pas sûr (entrée renommée, ville hors de France), le niveau est `unknown`, jamais « Vert » par défaut ; « Tab5 · chosen weather warnings sensor » permet de choisir le capteur à la main. La carte centrale ne garde plus non plus, dans le doute, l'alerte de l'ancienne ville. Fichiers de Home Assistant à mettre à jour ensemble : `packages/tab5_meteo_sources.yaml` et `custom_templates/tab5_alertes.jinja`.
- **Vigilances par MeteoAlarm, DWD et CAP Alerts : une coupure n'est plus lue comme « Vert »** : quand la source choisie ne répond plus (toutes ses entités sont indisponibles ; pour le DWD, celles de la première région, la seule lue), `sensor.tab5_vigilance` vaut désormais `unknown`, comme avec Météo-France et Vigie. Une vigilance déjà présente dans les alertes de l'écran y reste pendant la coupure, au lieu de disparaître puis de revenir comme une nouvelle alerte. Une source qui répond « pas d'alerte » met toujours fin à l'alerte. Fichiers de Home Assistant à mettre à jour : `packages/tab5_meteo_sources.yaml`, `custom_templates/tab5_vigilance.jinja` et `custom_templates/tab5_alertes.jinja` ; aucun firmware à mettre à jour.
- **Une source de vigilances muette ne garde pas une alerte pour toujours** : 24 heures au plus, Météo-France et Vigie comprises. Ensuite la vigilance se termine, et la carte centrale affiche « Vigilances : … ne répond plus depuis … » jusqu'au retour de la source. Sans cette limite, une vigilance finie restait à l'écran tant que durait la coupure, et la suivante, identique à une alerte déjà lue, ne s'affichait pas.
- **MeteoAlarm : une alerte marine a sa case** : le type 14 colore « vagues-submersion », comme avec CAP Alerts ; il ne montait que le niveau global.
- **Écran figé puis redémarrage (cause probable)** : après des heures de marche, la tablette pouvait se figer 15 secondes puis redémarrer seule. Un relevé la montre arrêtée dans la rotation matérielle de l'image. Un défaut de l'ESP32-P4, contourné en partie seulement par ESP-IDF 6.1.1 ([esp-idf#19462](https://github.com/espressif/esp-idf/issues/19462)), peut empêcher certaines tailles de zone de finir. Les zones redessinées sont maintenant des multiples de 8 pixels, ce qui évite ces tailles. Essai réussi du 25 au 28/12/2026 : aucun blocage en 50 h d'écran allumé, contre 4 en 58 h avant ; ça semble corrigé.
- **Vigilances par Vigie : une coupure n'est plus lue comme « Vert »** : quand Vigie, ou toutes les sources derrière elle, ne répondent pas, `sensor.tab5_vigilance` vaut désormais `unknown`, comme avec Météo-France depuis la 3.12.1. Une vigilance déjà présente dans les alertes de l'écran y reste pendant la coupure ; avant, elle disparaissait, puis revenait comme une nouvelle alerte si la coupure durait plus de 5 minutes, même déjà lue. La couleur de la date et les icônes reviennent toujours à « aucune vigilance » en attendant le retour de Vigie. Un seul fichier de Home Assistant change vraiment : `custom_templates/tab5_vigilance.jinja` ; aucun firmware à mettre à jour.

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

## Versions 3.0.0 à 3.11.0

Archivées dans [`docs/changelog/CHANGELOG-3.x.md`](docs/changelog/CHANGELOG-3.x.md)
(3.0.0 du 28/09/2026 → 3.11.0 du 08/12/2026).

## Versions 2.x

Archivées dans [`docs/changelog/CHANGELOG-2.x.md`](docs/changelog/CHANGELOG-2.x.md)
(2.0.0 du 25/09/2026 → 2.2.0 du 27/09/2026).

## [1.2.0] et versions antérieures

Archivées dans [`docs/changelog/CHANGELOG-1.x.md`](docs/changelog/CHANGELOG-1.x.md)
(1.0.0 du 06/07/2026 → 1.2.0 du 08/09/2026).
