# Step 6 — Your devices

## English · [Français](#version-française)

---

Your devices (lights, shutters, climate, plants, TV, sensors) are picked in **one automation**, made from the blueprint « Tab5 — emplacements de l'écran · screen slots » that step 1 added ([ADR-0019](../decisions/0019-logical-slots-blueprint.md)). **One automation per tablet**: as soon as it is saved, the tablet receives your devices. The tablet itself names no device: changing one is an edit in Home Assistant, no flash, no restart. Pick how to create it:

<div class="deux-chemins">
<p><a class="chemin recommande" href="#with-the-setup-assistant"><strong>With the setup assistant</strong> <em>recommended</em><br>The « Tab5 » integration: it fills the automation in from your Home Assistant areas.</a></p>
<p><a class="chemin" href="#by-hand"><strong>By hand</strong><br>Create the automation from the blueprint and fill in the sections yourself.</a></p>
</div>

## With the setup assistant

With the « Tab5 » integration of [step 1](home-assistant-files.md#with-hacs) (Marketplace or HACS), from 3.8, an assistant creates the automation from your Home Assistant areas ([ADR-0052](../decisions/0052-setup-assistant-rooms.md), [ADR-0053](../decisions/0053-setup-assistant-home-lists.md)). It needs your devices assigned to areas, and the tablet already in Home Assistant ([step 4](add-to-home-assistant.md)).

1. **Start it.** *Settings → System → Repairs*, « Tab5: set up the tablet from your rooms ». Or any time: *Settings → Devices & services → Tab5 → Configure*, box « Start the setup assistant ».
2. **Check each page.** First your rooms, ten at most, the best equipped ones already ticked; then a page per room with its lights, covers, sensors and climate; then the *Home* and *Calendars and people* pages. Every page comes filled in: change what you like, *Submit*.
3. **Fill in the rest.** The assistant does not ask for everything: the other sections of the automation (list [below](#the-sections)) are filled in by hand, in *Settings → Automations & scenes*.

**What it writes, and what it protects.** It writes the automation into `automations.yaml` (saved first in `tab5_sauvegardes/automatisations/`) and reloads the automations; an existing automation of the blueprint only changes if you tick « Replace the rooms and home inputs of the existing automation ». If `automations.yaml` cannot be written safely, nothing is written and a notification gives the YAML to paste.

![The Configure box of the Tab5 integration, with « Start the setup assistant » outlined](../images/installation/assistant_configuration.webp)

## By hand

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Find the blueprint.** *Settings → Automations & scenes → Blueprints*, « Tab5 — emplacements de l'écran · screen slots ». Not in the list? *Import blueprint*, with
    `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/blob/main/HomeAssistant_Config/blueprints/automation/tab5/tab5_emplacements.yaml`

2. **Create the automation.** *Create automation*.

3. **Fill in the sections, then save.** Fill the sections you need (every field is optional; the labels are in French and English), then *Save*, with a name of your choice (« Tab5 screen » for instance). The tablet receives your devices as soon as it is saved.

</div>

<div class="animation" markdown>

![Home Assistant on the left, the screen on the right: the number of rooms set to 4 in the automation, and the House window of the screen following it](../images/installation/pieces_en_direct.webp)

**1** a field of the automation (here « Number of rooms », from 10 to 4), then *Save*; **2** the screen follows at once, without a restart.

</div>

</div>

![The screen slots automation in the Home Assistant editor: the blueprint, its description and its sections, Room 1 open, Rooms 2 to 5 and Customise tiles folded](../images/installation/ha_blueprint_en.png)

<div class="reussi" markdown>

**It worked if** the tiles at the bottom of the screen show your devices: tap the house button, top right of the home screen, then a tile to switch its device on or off. Something is missing? The tablet's diagnostic sensor « Hidden zones » (« Zones masquées » until [its entities have their English names](add-to-home-assistant.md#give-its-entities-their-english-names)) lists what is hidden: a slot you left empty, or an entity that does not exist.

</div>

## The sections

Every section opens folded except Rooms and Room 1: click its title to open it. Each field has a help sentence under it.

| Section | What you pick | More |
|---|---|---|
| Pièces · Rooms | « Nombre de pièces · Number of rooms »: how many rooms the tablet has, 1 to 10 (5 by default) | [rooms](adapt-to-your-home.md#rooms-firmware-32-and-later) |
| Pièce 1 — accueil · Room 1 — home | a name and up to twenty devices: the tiles of the home page, left to right (beyond five, the last tiles are cut in two, then in four) | [rooms](adapt-to-your-home.md#rooms-firmware-32-and-later) |
| Pièce 2 to 10 · Room 2 to 10 | the rooms a swipe away (rooms 6 to 10: a page each, after days 10-14); in every room, optionally, its temperature, humidity and climate (shown in HA mode) | [rooms](adapt-to-your-home.md#rooms-firmware-32-and-later) |
| Personnaliser des tuiles · Customise tiles | another name, icon or behaviour for a tile (on only, confirm, read only) | [tile icons](../tiles_icons.md) |
| TV, téléphone · TV, phone | the TV, its remote, the phone battery | [other zones](adapt-to-your-home.md#other-zones) |
| Températures · Temperatures | room temperature and humidity, a second temperature (greenhouse) and whether it is outdoors | [temperature history](adapt-to-your-home.md#temperature-history) |
| Climatisation · Climate | the climate unit of the home card | [climate, any brand](adapt-to-your-home.md#limits) |
| Tuile − / + · − / + tile | other devices for the − / + buttons of the home page (a volume, a light's brightness, a thermostat, a fan, a shutter, a number…), picked on the tablet with a long press on the value between − and +; scrolling fixed (default) or automatic, and the time per device | [user manual, temperatures and climate](../notice/home.md#temperatures-and-climate-9-10) |
| Plantes · Plants | up to five moisture sensors | |
| Sous l'horloge · Under the clock | up to three lines of four sensors under the clock (temperatures, humidity, production, batteries, detectors, switches: shown, not controlled), the place of the plants line, scrolling automatic (default) or fixed, the time per line | [user manual, home screen](../notice/home.md) |
| Panneau Ok Nabu · Ok Nabu panel | up to three lines of four sensors in the « Ok Nabu » button, like the row under the clock, the place of the listening line « Ok Nabu: ON / OFF » (first by default, or hidden), scrolling fixed (default) or automatic, the time per line | [user manual, home screen](../notice/home.md#voice-domo-microphone-discu-ok-nabu-1-to-4) |
| Zone à gauche de l'horloge · Left of the clock | what the left column above the Ok Nabu frame shows first: the microphone with the Domo / Discu buttons, the next 15 hours as a chart, the compact music player or a tracked sensor; a tap on the second temperature shows the next one | [user manual, home screen](../notice/home.md#voice-domo-microphone-discu-ok-nabu-1-to-4) |
| Horloge et boutons du haut · Clock and top buttons | what a tap and a long press do on the hours, the minutes and the date of the clock, and on each of the three buttons at the top right (house, gear, gamepad), twelve gestures: Automatic, Nothing, a screen (the house and weather windows included) or an action (device mode, next device of the − / + tile, next line under the clock, next line of the Ok Nabu panel, wake word on / off) | [user manual, home screen](../notice/home.md#the-three-buttons-top-right-6-to-8) |
| Planning de travail · Work schedule | empty: the calendar of the « Tab5 · work calendar » list ([step 5](sources.md)) | |
| Météo · Weather | empty: the weather lists of [step 5](sources.md). Filled, it writes its choice into them and wins over them; with several tablets, fill it in one automation only | [weather providers](weather.md) |
| Énergie : solaire · Energy: solar | solar power and solar energy produced (a main sensor, then the other inverters if you have several), the panels' peak power | [solar energy](adapt-to-your-home.md#solar-energy-optional) |
| Énergie : réseau et maison · Energy: grid and home | grid power (bought or sold), home consumption | [solar energy](adapt-to-your-home.md#solar-energy-optional) |
| Énergie : batterie · Energy: battery | level, power and temperature of a home battery | [solar energy](adapt-to-your-home.md#solar-energy-optional) |
| Énergie : voitures · Energy: cars | up to two electric cars: the battery is enough, the other sensors (charging, odometer, tyres…) are optional | [electric cars](adapt-to-your-home.md#electric-cars-optional) |
| Caméras · Cameras | up to sixteen cameras for the Cameras popup (still images refreshed every few seconds while it is open, grouped by their Home Assistant area); « Vidéo de la caméra en grand · Video of the enlarged camera » to play the large camera as video (off by default); Home Assistant's address only if the images do not come | [user manual, cameras](../notice/cameras.md) |
| Ancien accueil (si la pièce 1 est vide) · Former home page (if room 1 is empty) | the five fixed places of the first versions (PC or TV, shutter, three lights): shown while room 1 is empty, and by a firmware too old for rooms | [rooms](adapt-to-your-home.md#rooms-firmware-32-and-later) |
| Avancé · Advanced | the tablet's name in ESPHome: change it only if you renamed the device | |

**What you don't have disappears**, with its buttons: leave its slot empty ([other zones](adapt-to-your-home.md#other-zones)).

How to use the tiles on the screen (tap, long press, swipe): [user manual, bottom row](../notice/tiles.md).

**Next (optional): [step 7, a dashboard](dashboard.md).**

---

## Version Française

---

Vos appareils (lumières, volets, clim, plantes, TV, capteurs) se choisissent dans **une automatisation**, créée depuis le blueprint « Tab5 — emplacements de l'écran · screen slots » que l'étape 1 a ajouté ([ADR-0019](../decisions/0019-logical-slots-blueprint.md)). **Une automatisation par tablette** : dès qu'elle est enregistrée, la tablette reçoit vos appareils. La tablette ne nomme aucun appareil : en changer se fait dans Home Assistant, ni flash ni redémarrage. Choisissez comment la créer :

<div class="deux-chemins">
<p><a class="chemin recommande" href="#avec-lassistant-de-configuration"><strong>Avec l'assistant de configuration</strong> <em>recommandé</em><br>L'intégration « Tab5 » : il remplit l'automatisation depuis vos pièces de Home Assistant.</a></p>
<p><a class="chemin" href="#à-la-main"><strong>À la main</strong><br>Créer l'automatisation depuis le blueprint et remplir les sections vous-même.</a></p>
</div>

## Avec l'assistant de configuration

Avec l'intégration « Tab5 » de l'[étape 1](home-assistant-files.md#avec-hacs) (Marketplace ou HACS), depuis la 3.8, un assistant crée l'automatisation à partir de vos pièces de Home Assistant ([ADR-0052](../decisions/0052-setup-assistant-rooms.md), [ADR-0053](../decisions/0053-setup-assistant-home-lists.md)). Il faut vos appareils rattachés à des pièces, et la tablette déjà dans Home Assistant ([étape 4](add-to-home-assistant.md#version-française)).

1. **Lancez-le.** *Paramètres → Système → Corrections*, « Tab5 : configurer la tablette depuis vos pièces ». Ou quand vous voulez : *Paramètres → Appareils et services → Tab5 → Configurer*, case « Lancer l'assistant de configuration ».
2. **Vérifiez chaque page.** D'abord vos pièces, dix au plus, les mieux équipées déjà cochées ; puis une page par pièce avec ses lumières, volets, capteurs et climatisation ; puis les pages *Maison* et *Agendas et personnes*. Chaque page arrive remplie : changez ce que vous voulez, *Valider*.
3. **Complétez le reste.** L'assistant ne demande pas tout : les autres sections de l'automatisation (liste [ci-dessous](#les-sections)) se remplissent à la main, dans *Paramètres → Automatisations et scènes*.

**Ce qu'il écrit, et ce qu'il protège.** Il écrit l'automatisation dans `automations.yaml` (sauvegardé avant dans `tab5_sauvegardes/automatisations/`) et recharge les automatisations ; une automatisation du blueprint déjà là ne change que si vous cochez « Remplacer les pièces et les entrées de la maison de l'automatisation existante ». Si `automations.yaml` ne peut pas être écrit sans risque, rien n'est écrit et une notification donne le YAML à coller.

![La boîte Configurer de l'intégration Tab5, avec « Start the setup assistant » (lancer l'assistant d'installation) encadré](../images/installation/assistant_configuration.webp)

## À la main

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Trouvez le blueprint.** *Paramètres → Automatisations et scènes → Blueprints*, « Tab5 — emplacements de l'écran · screen slots ». Absent de la liste ? *Importer un blueprint*, avec
    `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/blob/main/HomeAssistant_Config/blueprints/automation/tab5/tab5_emplacements.yaml`

2. **Créez l'automatisation.** *Créer une automatisation*.

3. **Remplissez les sections, puis enregistrez.** Remplissez les sections utiles (tous les champs sont facultatifs ; les libellés sont en français et en anglais), puis *Enregistrer*, avec le nom de votre choix (« Écran Tab5 » par exemple). La tablette reçoit vos appareils dès l'enregistrement.

</div>

<div class="animation" markdown>

![Home Assistant à gauche, l'écran à droite : le nombre de pièces passé à 4 dans l'automatisation, et la fenêtre Maison de l'écran qui suit](../images/installation/pieces_en_direct.webp)

**1** un champ de l'automatisation (ici « Nombre de pièces », de 10 à 4), puis *Enregistrer* ; **2** l'écran suit aussitôt, sans redémarrer.

</div>

</div>

![L'automatisation des emplacements dans l'éditeur de Home Assistant : le blueprint, sa description et ses sections, Pièce 1 ouverte, Pièces 2 à 5 et Personnaliser des tuiles repliées](../images/installation/ha_blueprint_fr.png)

<div class="reussi" markdown>

**C'est bon si** les tuiles du bas de l'écran montrent vos appareils : touchez le bouton maison, en haut à droite de l'accueil, puis une tuile pour allumer ou éteindre son appareil. Il manque quelque chose ? Le capteur de diagnostic « Hidden zones » de la tablette (« Zones masquées » tant que [ses entités n'ont pas leurs noms anglais](add-to-home-assistant.md#donner-leurs-noms-anglais-à-ses-entités)) liste ce qui est masqué : un emplacement laissé vide, ou une entité qui n'existe pas.

</div>

## Les sections

Toutes les sections s'ouvrent repliées, sauf « Pièces » et la pièce 1 : cliquez sur un titre pour l'ouvrir. Chaque champ a une phrase d'aide dessous.

| Section | Ce que vous choisissez | Plus |
|---|---|---|
| Pièces · Rooms | « Nombre de pièces · Number of rooms » : combien de pièces a la tablette, 1 à 10 (5 par défaut) | [pièces](adapt-to-your-home.md#pièces-firmware-32-et-plus) |
| Pièce 1 — accueil · Room 1 — home | un nom et jusqu'à vingt appareils : les tuiles de l'accueil, de gauche à droite (au-delà de cinq, les dernières tuiles sont coupées en deux, puis en quatre) | [pièces](adapt-to-your-home.md#pièces-firmware-32-et-plus) |
| Pièce 2 à 10 · Room 2 to 10 | les pièces à un glissement ou plus (pièces 6 à 10 : une page chacune, après J+10 à J+14) ; dans chaque pièce, en option, sa température, son humidité et sa clim (montrées en mode HA) | [pièces](adapt-to-your-home.md#pièces-firmware-32-et-plus) |
| Personnaliser des tuiles · Customise tiles | un autre nom, une autre icône ou un comportement pour une tuile (allumer seulement, confirmer, lecture seule) | [icônes des tuiles](../tiles_icons.md#version-française) |
| TV, téléphone · TV, phone | la TV, sa télécommande, la batterie du téléphone | [autres zones](adapt-to-your-home.md#autres-zones) |
| Températures · Temperatures | température et humidité de la pièce, une seconde température (serre) et si elle est dehors | [historique des températures](adapt-to-your-home.md#historique-des-températures) |
| Climatisation · Climate | la clim de la carte de l'accueil | [clim, toutes marques](adapt-to-your-home.md#limites) |
| Tuile − / + · − / + tile | d'autres appareils pour les boutons − / + de l'accueil (un volume, la luminosité d'une lampe, un thermostat, un ventilateur, un volet, un nombre…), choisis sur la tablette d'un appui long sur la valeur entre − et + ; défilement fixe (d'origine) ou automatique, et la durée d'un appareil | [notice, températures et clim](../notice/home.md#températures-et-clim-9-10) |
| Plantes · Plants | jusqu'à cinq capteurs d'humidité | |
| Sous l'horloge · Under the clock | jusqu'à trois lignes de quatre capteurs sous l'horloge (températures, humidités, production, batteries, détecteurs, interrupteurs : montrés, pas commandés), la place de la ligne des plantes, le défilement automatique (d'origine) ou fixe, la durée d'une ligne | [notice, écran d'accueil](../notice/home.md#version-française) |
| Panneau Ok Nabu · Ok Nabu panel | jusqu'à trois lignes de quatre capteurs dans le bouton « Ok Nabu », comme la rangée sous l'horloge, la place de la ligne d'écoute « Ok Nabu : ON / OFF » (première d'origine, ou masquée), le défilement fixe (d'origine) ou automatique, la durée d'une ligne | [notice, écran d'accueil](../notice/home.md#voix--domo-micro-discu-ok-nabu-1-à-4) |
| Zone à gauche de l'horloge · Left of the clock | ce que montre d'abord la colonne de gauche, au-dessus du cadre Ok Nabu : le micro avec les boutons Domo / Discu, les 15 heures qui viennent en graphique, le lecteur de musique compact ou un capteur suivi ; un tap sur la seconde température passe au suivant | [notice, écran d'accueil](../notice/home.md#voix--domo-micro-discu-ok-nabu-1-à-4) |
| Horloge et boutons du haut · Clock and top buttons | ce que font un tap et un appui long sur les heures, les minutes et la date de l'horloge, et sur chacun des trois boutons en haut à droite (maison, engrenage, manette), douze gestes : Automatique, Rien, un écran (les fenêtres Maison et Météo comprises) ou une action (mode appareils, appareil suivant de la tuile − / +, ligne suivante sous l'horloge, ligne suivante du panneau Ok Nabu, mot de réveil activé / coupé) | [notice, écran d'accueil](../notice/home.md#les-trois-boutons-en-haut-à-droite-6-à-8) |
| Planning de travail · Work schedule | vide : l'agenda de la liste « Tab5 · work calendar » ([étape 5](sources.md#version-française)) | |
| Météo · Weather | vide : les listes météo de l'[étape 5](sources.md#version-française). Remplie, elle écrit son choix dans ces listes et prime sur elles ; avec plusieurs tablettes, remplissez-la dans une seule automatisation | [fournisseurs météo](weather.md#version-française) |
| Énergie : solaire · Energy: solar | puissance et énergie solaires produites (un capteur principal, puis les autres onduleurs s'il y en a plusieurs), la puissance crête des panneaux | [énergie solaire](adapt-to-your-home.md#énergie-solaire-facultatif) |
| Énergie : réseau et maison · Energy: grid and home | puissance du réseau (achat ou vente), consommation de la maison | [énergie solaire](adapt-to-your-home.md#énergie-solaire-facultatif) |
| Énergie : batterie · Energy: battery | niveau, puissance et température d'une batterie domestique | [énergie solaire](adapt-to-your-home.md#énergie-solaire-facultatif) |
| Énergie : voitures · Energy: cars | jusqu'à deux voitures électriques : la batterie suffit, les autres capteurs (charge, odomètre, pneus…) sont facultatifs | [voitures électriques](adapt-to-your-home.md#voitures-électriques-facultatif) |
| Caméras · Cameras | jusqu'à seize caméras pour le popup Caméras (images fixes rafraîchies toutes les quelques secondes tant qu'il est ouvert, rangées par leur pièce de Home Assistant) ; « Vidéo de la caméra en grand · Video of the enlarged camera » pour lire la caméra en grand en vidéo (désactivée par défaut) ; l'adresse de Home Assistant seulement si les images ne viennent pas | [notice, caméras](../notice/cameras.md#version-française) |
| Ancien accueil (si la pièce 1 est vide) · Former home page (if room 1 is empty) | les cinq places fixes des premières versions (PC ou TV, volet, trois lumières) : montrées tant que la pièce 1 est vide, et par un firmware trop ancien pour les pièces | [pièces](adapt-to-your-home.md#pièces-firmware-32-et-plus) |
| Avancé · Advanced | le nom de la tablette dans ESPHome : ne le changez que si vous avez renommé l'appareil | |

**Ce que vous n'avez pas disparaît**, avec ses boutons : laissez son emplacement vide ([autres zones](adapt-to-your-home.md#autres-zones)).

Se servir des tuiles à l'écran (appui, appui long, glissement) : [notice, rangée du bas](../notice/tiles.md#version-française).

**Ensuite (facultatif) : [étape 7, un tableau de bord](dashboard.md#version-française).**
