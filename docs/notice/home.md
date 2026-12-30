# Home screen

## English · [Français](#version-française)

---

The top of the screen never changes: voice (or the chart or the music player that can take its place), clock, buttons, temperatures, climate and the row under the clock. The numbers are those of the [overview](README.md).

## Voice: Domo, microphone, Discu, Ok Nabu (1 to 4)

![Home Assistant wall screen (ESP32-P4): the home screen in conversation mode: the robot button is lit](../images/notice/accueil-mode-discussion-en.webp)

- **Domo** (house) and **Discu** (robot): the two voice modes. A tap picks one; the lit button is the current mode. Domo sends what you say to Home Assistant's assistant, which runs commands (« turn on the living room »). Discu sends it to your conversation assistant, for questions and chat. How to set them up: [the two voice modes](../installation/settings.md#voice-assistant-the-two-modes).
- **Microphone**: a tap listens right away, without the wake word. While the tablet answers, a tap cuts the answer and listens again. A **long press** opens the [voice assistant window](voice.md). Its colour gives the state: grey, waiting; green, listening; orange, thinking; blue, answering; red, error.
- **Ok Nabu: ON / OFF**: a tap turns the wake word on or off. Off, the tablet only listens when you tap the microphone.
- **Now playing**: while a player chosen for the [music player](music.md) plays, and for 5 minutes after a pause, a bar takes the place of the Ok Nabu button: the cover, the title and the artist, and a play / pause button. A tap on the bar opens the music player. The Ok Nabu button comes back when the bar goes. The bar does not show while the area left of the clock shows the music player (below).
- **Lines in the Ok Nabu button**: the « Tab5 — emplacements » blueprint (section « Panneau Ok Nabu · Ok Nabu panel ») can put up to three lines of four sensors there, like the [row under the clock](#row-under-the-clock-11). The listening line « Ok Nabu: ON / OFF » is first by default; it can be second, third or hidden. A tap on the listening line still turns the wake word on or off; on a sensor line it does nothing. A tap on the hours of the clock shows the next line; small dashes under the button show which line is on. The lines stay put unless you choose « Automatique » in the blueprint: they then take turns with the central card.

Without a conversation assistant (« Tab5 · chat pipeline » set to « Not set »), Domo and Discu are not shown and the tablet stays in Domo mode.

**Voice, chart, music or sensor.** The area left of the clock, above Ok Nabu, shows the voice controls (Domo, microphone, Discu), a **chart of the next 15 hours** (the temperature curve, its warmest and coldest values, the rain bars and the total rain expected; a tap opens the [weather window](weather.md)), or a **compact music player**: the cover, the title and the artist, a thin position bar, and previous, play / pause and next (a tap elsewhere on it opens the [music player](music.md)), or a **tracked sensor**: its name, its change, its value and its curve over the last 24 hours (a tap opens the [tracking window](tracking.md)). With nothing playing, the player says so (« Rien en lecture », « Lecteur éteint ») with the player's name. A **tap on the second temperature** (see [temperatures](#temperatures-and-climate-9-10)) shows the next one; the music player is skipped while no player is chosen in Home Assistant, the sensor while no sensor is tracked. Which one shows at start, and which ones the tap goes through, is chosen in the « Tab5 — emplacements » blueprint, section « Zone à gauche de l'horloge »; the tablet remembers the last one shown after a restart. Ok Nabu stays in place in every case, and so does the wake word.

## Clock and date (5)

The clock has three touch areas: the **hours** (left half of the digits), the **minutes** (right half) and the **date** (below).

- **Long press on the hours or the minutes**: the [alarm clock](alarm.md).
- **Tap on the minutes**: the next device of the − / + tile, as if you picked it in its list (see [temperatures and climate](#temperatures-and-climate-9-10)).
- **Tap on the date**: the next line of the row under the clock.
- **Long press on the date**: the [calendar](calendar.md).
- **Tap on the hours**: the next line of the Ok Nabu button when it has lines (see [voice](#voice-domo-microphone-discu-ok-nabu-1-to-4)), otherwise nothing.

The date changes colour with the day's weather warnings (yellow, orange, red; grey when their source does not answer). In the status row, top left, the bell of the alarm is green when it will ring, amber when it is on but no day qualifies, struck through when it is off.

## The three buttons, top right (6 to 8)

- **Home Assistant** (house): a tap shows your **devices** in the bottom row instead of the weather; tap again for the weather. It is lit while it shows the devices. Not shown when no room has a device. Details: [bottom row and rooms](tiles.md). A **long press** opens the [Energy window](energy.md) when the solar production shows in the status row, top left: a small solar panel then marks the button, in its top-right corner.
- **Gear**: a tap opens the [settings](settings.md) (brightness, screen off, theme, language…); a **long press**, the same settings on their System page, the [system console](console.md).
- **Gamepad**: a tap opens the [Arcade](arcade.md); a **long press**, the [TV remote](tv.md) when a TV is picked in the blueprint: a small screen then marks the button, in its top-right corner. Without a TV, the button stays and its long press does nothing.

**Your own gestures.** What the twelve gestures of the clock and of these three buttons do (a tap and a long press on the hours, the minutes, the date, and on each button) is chosen in the « Tab5 — emplacements » blueprint, section « Horloge et boutons du haut · Clock and top buttons »: Automatic (what is described above), Nothing, a screen — voice assistant, calendar, alarm clock, climate, plants, TV remote, system console, Energy, settings, alerts, Arcade, [house](house.md), [lights](lights.md), [shutters](shutters.md), temperature, [music](music.md) — or an action: device mode (the tap of the Home Assistant button), next device of the − / + tile, next line under the clock, next line of the Ok Nabu button, wake word on / off (the tap of Ok Nabu), the [navigation wheel](#central-card-12), next content left of the clock (voice or chart), or turning the screen off (a touch turns it back on). A small icon in the button's top-right corner shows what its long press does (the icon of the window's title); when its tap is changed, the button's own icon shows what the tap does. A screen your home lacks (no climate, no plant, no TV, no light, no shutter, no temperature, no solar production for Energy) does not open, and the icon is not shown. If the gear no longer opens the console, the tablet's « Go to screen » entity in Home Assistant still does.

## Temperatures and climate (9, 10)

- The two temperatures: the room (sofa) and a second sensor (greenhouse). A **tap on the second one** shows the next content of the area left of the clock: voice controls, chart, music player, tracked sensor (see [voice, chart, music or sensor](#voice-domo-microphone-discu-ok-nabu-1-to-4)); without a second sensor, a carousel icon stands in its place and does the same. The [Arcade](arcade.md) opens with the gamepad button or « Jeux » in the navigation wheel.
- A **long press on either temperature** opens its [history](temperature.md): 24 hours, 7 or 30 days, and the weather forecast for the second one.
- A **tap on the first temperature** (the room) opens the [quick actions of a climate](climate.md#quick-actions-from-the-room-temperature) on it: off, mode, target, options, **Climates** to switch to another unit, and **Details** for the [climate window](climate.md) (one page per unit, swipe for the next). It is the unit of the room shown in HA mode (the room's own climate first, when its section of the blueprint has one), otherwise the climate picked in the blueprint. Until Home Assistant has sent that unit's settings, the tap opens the climate window directly.
- **Target temperature**: a tap opens the [climate window](climate.md).
- **−** and **+**: one step down or up. The new target shows at once; quick taps add up and leave as one command when you stop.
- **Another device for − and +**: a long press on the value between − and + unfolds a list — the climate, the devices chosen in the « Tab5 — emplacements » blueprint (section « Tuile − / + · − / + tile »: a TV or soundbar volume, a light's brightness, a thermostat, a water heater, a humidifier, a fan's speed, a shutter's position, a number), then the tablet's volume (« Son de la tablette », Tablet volume: a speaker, crossed out at 0 % or when the sound is muted). Tap one: − and + now adjust it, its icon and value show between them (the climate too), and it stays chosen, even after a restart. A tap elsewhere closes the list. A tap on the minutes of the clock moves to the next one without unfolding the list. With « Automatique » in the blueprint (« Défilement · Scrolling » of the same section), the climate and the blueprint's devices also take turns by themselves, with the central card (every 32 seconds by default); never while the list is open, and the device you pick stays a whole turn. A tap on the value opens the device's window when it has one (a light or a shutter placed in a room, the TV's remote); a shutter or a valve that is not a tile of any room opens its action wheel instead (Open, Stop, Close, and Position when it can be set to a position); otherwise nothing. The climate of the list is the one « here »: when your home has a single climate, that one, on every room; with several, in device mode, the room's own climate (else the first climate card of the room), otherwise the one chosen in the blueprint — and no climate line on a room without one if the blueprint has none. Any other device you pick stays picked on every room.

## Another layout: alerts in large

From 3.13. In the tablet's [settings](settings.md) (Screen page, « Interface »), or with the « Tab5 Interface » entity in Home Assistant, **Alerts** replaces the layout described here, the way a theme changes. The clock moves to the left above the temperatures, the three buttons are stacked on the right, the voice controls, Ok Nabu and the sensor row share one line above the tiles, and a large card takes the place of the central card:

- **One or two alerts**: each on a band of its colour (red, orange or yellow), the most serious first. Beyond two, they take turns every 8 seconds, with their rank (« 3/6 »). A **tap on the round ✓** marks the alert as read; a tap elsewhere on the band opens the [alerts window](alerts.md).
- **No alert**: the curve of the next 15 hours; a tap opens the [weather](weather.md).
- **Below**, one or two lines: the rain of the hour, then in turn the schedule, the message and the warnings already read; a tap shows the next one. The name of the room, the dates of a forecast page and the spoken answer show there too.

A **long press** on the large card opens the navigation wheel; a **swipe** on it changes the forecast page or the room. The other gestures of the home screen stay the same, except the tap on the second temperature, which does nothing here: the compact music player, the tracked sensor and the decorations of the themes only show in the classic layout.

## A third layout: the day in large

From 3.13 too. **Today**, chosen in the same place, shows the first card large, on the left under the clock, and the four others in a grid beside it. The three buttons, the microphone, Domo and Discu are in a bar on the left edge.

- **The forecast**: today in large, with the curve of the coming hours under it and a line on the present time. Swipe for the hours (the next hour in large) and the following days, as usual.
- **The devices of a room**: the first device in large, the room name at the top. With more than five devices the cards are cut in two, then in four, as in the classic layout, the large one last; the room name then stands above it. **Tap** the room name for the House popup, **long press** it for the navigation wheel.
- **The band** above the small cards: one alert with a round button that marks it as read, or two side by side; a tap opens the Alerts popup. Without an alert, the rain, the schedule and the messages take turns there; a spoken answer or the schedule of the day you touch comes first. A **long press** opens the navigation wheel.

As in **Alerts**, the compact music player, the tracked sensor and the decorations of the themes only show in the classic layout.

## Row under the clock (11)

Up to three lines of four sensors, plus the plants line, chosen in the « Tab5 — emplacements » blueprint (section « Sous l'horloge · Under the clock »). With two lines or more they take turns, just before the central card changes (every 32 seconds by default, set in the blueprint), and small dashes under the row show which line is on. « Fixe » in the blueprint (« Défilement · Scrolling ») stops the turns: the line then changes only with a tap.

- **The plants line**: four icons, one per pot, coloured by soil moisture (red: to water, green: fine, blue: too wet). A **long press** opens the [plant details](plants.md).
- **A sensor line**: an icon per device, and the value of each sensor, coloured by what it measures (temperatures on the screen's scale, humidity, battery, gold for power and energy). A switch, a light or a detector shows its state; it is not controlled from here.
- **Tap**, or a tap on the date of the clock: the next line at once.

Without plant sensors and without a sensor line, the area stays empty.

## Central card (12)

It changes every 8 seconds between the day's schedule, the rain in the next hour, the weather warnings, a message and the alerts sent by Home Assistant.

![Central card showing the rain of the next hour and an orange warning](../images/notice/2-pluie-alerte-orange-en.webp)

- **Tap** on the schedule, the rain or the warnings: the next panel at once.
- **Tap** on a message or an alert: it is dismissed and does not come back, until Home Assistant sends a new one.
- **Long press**, whatever it shows (the dates of a forecast page and the name of a room too): the **navigation wheel**, centred on the card, to reach every screen of the tablet. Its first ring, each button with its word: **Alerts** (the [alerts window](alerts.md), the 20 latest alerts; the button is lit while a warning or an alert is on the card), **Rooms**, **Devices**, **Agenda**, **Tablet** and **Assistant** (the [voice assistant](voice.md)). A button with a dot unfolds its screens on a second ring above it, and the hub names it:

    - **Rooms**: [House](house.md), then each room that has a device, its number in the button and its name beside it; a tap shows its devices in the bottom row (device mode), the room shown is lit; with more than six such rooms, the last button, « More », shows the others, and « Back » returns;
    - **Devices**: temperatures (the [history](temperature.md) of the first temperature of the home screen), climate, lights and shutter (the window of the room shown, otherwise of the first room that has one), Energy, plants, [music](music.md) (unless no player is chosen in Home Assistant) and the [TV remote](tv.md) (only with a TV);
    - **Agenda**: [weather](weather.md), [calendar](calendar.md), [alarm clock](alarm.md), [cameras](cameras.md);
    - **Tablet**: [Arcade](arcade.md) games, [settings](settings.md), [system console](console.md).

    Only what your home has is offered (no climate, no shutter, no solar production for Energy…): a family with nothing in it disappears. A tap on a screen opens it; a tap elsewhere folds the second ring, then closes the wheel.

It also shows, for a moment, the tablet's spoken answer, a day's schedule (when you tap that day's temperatures, see [bottom row](tiles.md)), the dates of another forecast page, or the name of the room in device mode: a tap on that name opens the [House](house.md) window, every room and its devices at once.

---

## Version Française

---

Le haut de l'écran ne change jamais : voix (ou le graphique ou le lecteur de musique qui peuvent la remplacer), horloge, boutons, températures, clim et rangée sous l'horloge. Les numéros sont ceux de la [vue d'ensemble](README.md#version-française).

## Voix : Domo, micro, Discu, Ok Nabu (1 à 4)

![Écran mural Home Assistant (ESP32-P4) : l'écran d'accueil en mode discussion : le bouton du robot est allumé](../images/notice/accueil-mode-discussion-fr.webp)

- **Domo** (maison) et **Discu** (robot) : les deux modes vocaux. Un tap en choisit un ; le bouton allumé est le mode en cours. Domo envoie ce que vous dites à l'assistant de Home Assistant, qui exécute les commandes (« allume le salon »). Discu l'envoie à votre assistant de discussion, pour les questions et la conversation. Pour les régler : [les deux modes vocaux](../installation/settings.md#assistant-vocal--les-deux-modes).
- **Micro** : un tap écoute tout de suite, sans le mot de réveil. Pendant que la tablette répond, un tap coupe la réponse et réécoute. Un **appui long** ouvre la [fenêtre de l'assistant vocal](voice.md#version-française). Sa couleur donne l'état : gris, en attente ; vert, écoute ; orange, réflexion ; bleu, réponse ; rouge, erreur.
- **Ok Nabu : ON / OFF** : un tap active ou coupe le mot de réveil. Coupé, la tablette n'écoute que si vous touchez le micro.
- **En lecture** : pendant qu'un lecteur choisi pour le [lecteur de musique](music.md#version-française) joue, et 5 min après une pause, une barre prend la place du bouton Ok Nabu : la pochette, le titre et l'artiste, et un bouton lecture / pause. Un tap sur la barre ouvre le lecteur de musique. Le bouton Ok Nabu revient quand la barre s'en va. La barre ne s'affiche pas tant que la zone à gauche de l'horloge montre le lecteur de musique (ci-dessous).
- **Des lignes dans le bouton Ok Nabu** : le blueprint « Tab5 — emplacements » (section « Panneau Ok Nabu · Ok Nabu panel ») peut y mettre jusqu'à trois lignes de quatre capteurs, comme la [rangée sous l'horloge](#rangée-sous-lhorloge-11). La ligne d'écoute « Ok Nabu : ON / OFF » vient en premier d'origine ; elle peut être deuxième, troisième ou masquée. Un tap sur la ligne d'écoute active ou coupe toujours le mot de réveil ; sur une ligne de capteurs, il ne fait rien. Un tap sur les heures de l'horloge montre la ligne suivante ; de petits tirets sous le bouton montrent la ligne affichée. Les lignes restent en place, sauf si vous choisissez « Automatique » dans le blueprint : elles se relaient alors avec la carte centrale.

Sans assistant de discussion (« Tab5 · chat pipeline » sur « Not set »), Domo et Discu ne s'affichent pas et la tablette reste en mode Domo.

**Voix, graphique, musique ou capteur.** La zone à gauche de l'horloge, au-dessus d'Ok Nabu, montre les commandes vocales (Domo, micro, Discu), un **graphique des 15 prochaines heures** (la courbe de la température, ses valeurs la plus chaude et la plus froide, les barres de pluie et le cumul de pluie prévu ; un tap ouvre la [fenêtre météo](weather.md#version-française)), ou un **lecteur de musique compact** : la pochette, le titre et l'artiste, une fine barre de position, et précédent, lecture / pause et suivant (un tap ailleurs ouvre le [lecteur de musique](music.md#version-française)), ou un **capteur suivi** : son nom, sa variation, sa valeur et sa courbe des 24 dernières heures (un tap ouvre la [fenêtre Suivi](tracking.md#version-française)). Sans rien en lecture, le lecteur le dit (« Rien en lecture », « Lecteur éteint ») avec le nom du lecteur. Un **tap sur la seconde température** (voir [températures](#températures-et-clim-9-10)) passe au suivant ; le lecteur de musique est sauté tant qu'aucun lecteur n'est choisi dans Home Assistant, le capteur tant qu'aucun capteur n'est suivi. Ce qui s'affiche au démarrage, et ce que le tap fait défiler, se choisit dans le blueprint « Tab5 — emplacements », section « Zone à gauche de l'horloge » ; la tablette garde le dernier affiché après un redémarrage. Ok Nabu reste en place dans tous les cas, et le mot de réveil aussi.

## Horloge et date (5)

L'horloge a trois zones tactiles : les **heures** (moitié gauche des chiffres), les **minutes** (moitié droite) et la **date** (dessous).

- **Appui long sur les heures ou les minutes** : le [réveil](alarm.md#version-française).
- **Tap sur les minutes** : l'appareil suivant de la tuile − / +, comme si vous le choisissiez dans sa liste (voir [températures et clim](#températures-et-clim-9-10)).
- **Tap sur la date** : la ligne suivante de la rangée sous l'horloge.
- **Appui long sur la date** : le [calendrier](calendar.md#version-française).
- **Tap sur les heures** : la ligne suivante du bouton Ok Nabu quand il a des lignes (voir [voix](#voix--domo-micro-discu-ok-nabu-1-à-4)), sinon rien.

La date change de couleur avec les vigilances météo du jour (jaune, orange, rouge ; gris quand leur source ne répond pas). Dans la ligne d'état, en haut à gauche, la cloche du réveil est verte quand il sonnera, ambre quand il est activé mais qu'aucun jour ne convient, barrée quand il est éteint.

## Les trois boutons, en haut à droite (6 à 8)

- **Home Assistant** (maison) : un tap montre vos **appareils** dans la rangée du bas au lieu de la météo ; un nouveau tap revient à la météo. Il est allumé tant qu'il montre les appareils. Absent quand aucune pièce n'a d'appareil. Le détail : [rangée du bas et pièces](tiles.md#version-française). Un **appui long** ouvre la [fenêtre Énergie](energy.md#version-française) quand la production solaire s'affiche dans la ligne d'état, en haut à gauche : un petit panneau solaire marque alors le bouton, dans son coin en haut à droite.
- **Engrenage** : un tap ouvre les [réglages](settings.md#version-française) (luminosité, extinction, thème, langue…) ; un **appui long**, les mêmes réglages sur leur page Système, la [console système](console.md#version-française).
- **Manette** : un tap ouvre l'[Arcade](arcade.md#version-française) ; un **appui long**, la [télécommande TV](tv.md#version-française) quand une TV est choisie dans le blueprint : un petit écran marque alors le bouton, dans son coin en haut à droite. Sans TV, le bouton reste et son appui long ne fait rien.

**Vos propres gestes.** Ce que font les douze gestes de l'horloge et de ces trois boutons (un tap et un appui long sur les heures, les minutes, la date, et sur chaque bouton) se choisit dans le blueprint « Tab5 — emplacements », section « Horloge et boutons du haut · Clock and top buttons » : Automatique (ce qui est décrit ci-dessus), Rien, un écran — assistant vocal, calendrier, réveil, clim, plantes, télécommande TV, console système, Énergie, réglages, alertes, Arcade, [maison](house.md#version-française), [lumières](lights.md#version-française), [volets](shutters.md#version-française), température, [musique](music.md#version-française) — ou une action : mode appareils (le tap du bouton Home Assistant), appareil suivant de la tuile − / +, ligne suivante sous l'horloge, ligne suivante du bouton Ok Nabu, mot de réveil activé / coupé (le tap d'Ok Nabu), la [roue de navigation](#carte-centrale-12), contenu suivant à gauche de l'horloge (voix ou graphique), ou éteindre l'écran (un toucher le rallume). Une petite icône dans le coin en haut à droite du bouton montre ce que fait son appui long (celle du titre de la fenêtre) ; quand son tap est changé, l'icône du bouton montre ce que fait le tap. Un écran absent de la maison (pas de clim, pas de plante, pas de TV, ni lumière, ni volet, ni température, pas de production solaire pour Énergie) ne s'ouvre pas, et l'icône ne s'affiche pas. Si l'engrenage n'ouvre plus la console, l'entité « Go to screen » de la tablette dans Home Assistant l'ouvre toujours.

## Températures et clim (9, 10)

- Les deux températures : la pièce (canapé) et une seconde sonde (serre). Un **tap sur la seconde** passe au contenu suivant de la zone à gauche de l'horloge : commandes vocales, graphique, lecteur de musique, capteur suivi (voir [voix, graphique, musique ou capteur](#voix--domo-micro-discu-ok-nabu-1-à-4)) ; sans seconde sonde, une icône de carrousel prend sa place et fait de même. L'[Arcade](arcade.md#version-française) s'ouvre par le bouton manette ou « Jeux » dans la roue de navigation.
- Un **appui long sur l'une des deux températures** ouvre son [historique](temperature.md#version-française) : 24 heures, 7 ou 30 jours, et la prévision de la météo pour la seconde.
- Un **tap sur la première température** (la pièce) ouvre sur elle les [actions rapides d'une clim](climate.md#actions-rapides-par-la-température-de-la-pièce) : éteindre, mode, consigne, options, **Clims** pour passer à un autre appareil, et **Détails** pour la [fenêtre de la clim](climate.md#version-française) (une page par clim, un glisser pour la suivante). C'est la clim de la pièce affichée en mode HA (d'abord la clim propre de la pièce, quand sa section du blueprint en a une), sinon celle choisie dans le blueprint. Tant que Home Assistant n'a pas envoyé les réglages de cette clim, le tap ouvre directement la fenêtre de la clim.
- **Consigne** : un tap ouvre la [fenêtre de la clim](climate.md#version-française).
- **−** et **+** : un pas de moins ou de plus. La nouvelle consigne s'affiche tout de suite ; des taps rapides s'additionnent et partent en une seule commande quand vous vous arrêtez.
- **Un autre appareil pour − et +** : un appui long sur la valeur entre − et + déroule une liste — la clim, les appareils choisis dans le blueprint « Tab5 — emplacements » (section « Tuile − / + · − / + tile » : volume d'une TV ou d'une barre de son, luminosité d'une lampe, un thermostat, un chauffe-eau, un humidificateur, la vitesse d'un ventilateur, la position d'un volet, un nombre), puis le volume de la tablette (« Son de la tablette » : un haut-parleur, barré à 0 % ou quand le son est coupé). Un tap en choisit un : − et + le règlent désormais, son icône et sa valeur s'affichent entre les deux (la clim aussi), et il reste choisi, même après un redémarrage. Un tap ailleurs ferme la liste. Un tap sur les minutes de l'horloge passe au suivant sans dérouler la liste. Avec « Automatique » dans le blueprint (« Défilement · Scrolling » de la même section), la clim et les appareils du blueprint se relaient aussi d'eux-mêmes, avec la carte centrale (toutes les 32 secondes d'origine) ; jamais quand la liste est ouverte, et l'appareil que vous choisissez reste un tour entier. Un tap sur la valeur ouvre la fenêtre de l'appareil quand il en a une (une lampe ou un volet placé dans une pièce, la télécommande de la TV) ; un volet ou une vanne qui n'est la tuile d'aucune pièce ouvre à la place sa roue d'actions (Ouvrir, Stop, Fermer, et Position quand il se règle à une position) ; sinon rien. La clim de la liste est celle « d'ici » : quand la maison n'en a qu'une, celle-là, dans toutes les pièces ; avec plusieurs, en mode appareils, la clim propre de la pièce (sinon la première carte de clim de la pièce), sinon celle choisie dans le blueprint — et pas de ligne de clim sur une pièce qui n'en a pas si le blueprint n'en a pas. Un autre appareil choisi reste choisi dans toutes les pièces.

## Une autre mise en page : les alertes en grand

À partir de la 3.13. Dans les [réglages](settings.md#version-française) de la tablette (page Écran, « Interface »), ou avec l'entité « Tab5 Interface » dans Home Assistant, **Alertes** remplace la mise en page décrite ici, comme on change de thème. L'horloge passe à gauche au-dessus des températures, les trois boutons s'empilent à droite, la voix, Ok Nabu et la rangée de capteurs tiennent sur une ligne au-dessus des tuiles, et une grande carte prend la place de la carte centrale :

- **Une ou deux alertes** : chacune sur une bande de sa couleur (rouge, orange ou jaune), la plus grave d'abord. Au-delà de deux, elles se relaient toutes les 8 secondes, avec leur rang (« 3/6 »). Un **tap sur le rond ✓** marque l'alerte lue ; un tap ailleurs sur la bande ouvre la [fenêtre des alertes](alerts.md#version-française).
- **Aucune alerte** : la courbe des 15 prochaines heures ; un tap ouvre la [météo](weather.md#version-française).
- **Dessous**, une ou deux lignes : la pluie de l'heure, puis tour à tour le planning, le message et les vigilances déjà lues ; un tap passe à la suivante. Le nom de la pièce, les dates d'une page de prévisions et la réponse parlée s'y affichent aussi.

Un **appui long** sur la grande carte ouvre la roue de navigation ; un **glissé** y change de page de prévisions ou de pièce. Les autres gestes de l'accueil restent les mêmes, sauf le tap sur la seconde température, qui ne fait rien ici : le lecteur compact, le capteur suivi et les décors des thèmes ne s'affichent que dans la mise en page classique.

## Une troisième mise en page : la journée en grand

Elle aussi à partir de la 3.13. **Journée**, au même endroit, montre la première carte en grand, à gauche sous l'horloge, et les quatre autres en grille à côté. Les trois boutons, le micro, Domo et Discu sont dans une barre au bord gauche.

- **Les prévisions** : aujourd'hui en grand, avec dessous la courbe des heures à venir et un trait sur l'heure qu'il est. Glisser montre les heures (la prochaine en grand) et les jours suivants, comme d'habitude.
- **Les appareils d'une pièce** : le premier appareil en grand, le nom de la pièce en haut. Au-delà de cinq appareils, les cartes se coupent en deux puis en quatre comme dans l'accueil classique, la grande en dernier ; le nom de la pièce passe alors au-dessus d'elle. Un **appui** sur ce nom ouvre la fenêtre Maison, un **appui long** la roue de navigation.
- **La bande** au-dessus des petites cartes : une alerte avec un bouton rond qui la marque lue, ou deux côte à côte ; un appui ouvre la fenêtre Alertes. Sans alerte, la pluie, le planning et les messages y passent à tour de rôle ; une réponse vocale ou le planning du jour touché passe devant. Un **appui long** ouvre la roue de navigation.

Comme dans **Alertes**, le lecteur de musique compact, le capteur suivi et les décors des thèmes ne se montrent que dans l'accueil classique.

## Rangée sous l'horloge (11)

Jusqu'à trois lignes de quatre capteurs, plus la ligne des plantes, choisies dans le blueprint « Tab5 — emplacements » (section « Sous l'horloge · Under the clock »). À partir de deux lignes, elles se relaient juste avant que la carte centrale change (toutes les 32 secondes d'origine, réglable dans le blueprint), et de petits tirets sous la rangée montrent la ligne affichée. « Fixe » dans le blueprint (« Défilement · Scrolling ») arrête le relais : la ligne ne change plus que d'un tap.

- **La ligne des plantes** : quatre icônes, une par pot, colorées selon l'humidité de la terre (rouge : à arroser, vert : bien, bleu : trop humide). Un **appui long** ouvre le [détail des plantes](plants.md#version-française).
- **Une ligne de capteurs** : une icône par appareil, et la valeur de chaque capteur, colorée selon ce qu'il mesure (températures sur l'échelle de l'écran, humidité, batterie, or pour la puissance et l'énergie). Un interrupteur, une lampe ou un détecteur montre son état ; il ne se commande pas d'ici.
- **Tap**, ou un tap sur la date de l'horloge : la ligne suivante, tout de suite.

Sans capteurs de plantes ni ligne de capteurs, la zone reste vide.

## Carte centrale (12)

Elle passe toutes les 8 secondes du planning du jour à la pluie de l'heure qui vient, aux vigilances météo, à un message et aux alertes envoyées par Home Assistant.

![La carte centrale montre la pluie de l'heure qui vient et une vigilance orange](../images/notice/2-pluie-alerte-orange-fr.webp)

- **Tap** sur le planning, la pluie ou les vigilances : le panneau suivant, tout de suite.
- **Tap** sur un message ou une alerte : il est écarté et ne revient pas, jusqu'à ce que Home Assistant en envoie un nouveau.
- **Appui long**, quoi qu'elle montre (les dates d'une page de prévisions et le nom d'une pièce aussi) : la **roue de navigation**, centrée sur la carte, pour aller à chaque écran de la tablette. Son premier anneau, chaque bouton avec son mot : **Alertes** (la [fenêtre des alertes](alerts.md#version-française), les 20 dernières alertes ; le bouton est allumé tant qu'une vigilance ou une alerte est sur la carte), **Pièces**, **Appareils**, **Agenda**, **Tablette** et **Assistant** (l'[assistant vocal](voice.md#version-française)). Un bouton marqué d'un point déplie ses écrans sur un second anneau au-dessus de lui, et le moyeu dit lequel :

    - **Pièces** : [Maison](house.md#version-française), puis chaque pièce qui a un appareil, son numéro dans le bouton et son nom à côté ; un tap montre ses appareils dans la rangée du bas (mode appareils), la pièce affichée est allumée ; avec plus de six pièces de ce genre, le dernier bouton, « Suite », montre les autres, et « Retour » revient ;
    - **Appareils** : températures (l'[historique](temperature.md#version-française) de la première température de l'accueil), clims, lumières et volets (la fenêtre de la pièce affichée, sinon de la première qui en a), Énergie, plantes, [musique](music.md#version-française) (sauf si aucun lecteur n'est choisi dans Home Assistant) et la [télécommande TV](tv.md#version-française) (seulement avec une TV) ;
    - **Agenda** : [météo](weather.md#version-française), [calendrier](calendar.md#version-française), [réveil](alarm.md#version-française), [caméras](cameras.md#version-française) ;
    - **Tablette** : les jeux de l'[Arcade](arcade.md#version-française), les [réglages](settings.md#version-française), la [console système](console.md#version-française).

    Seul ce que la maison a est proposé (pas de clim, pas de volet, pas de production solaire pour Énergie…) : une famille vide disparaît. Un tap sur un écran l'ouvre ; un tap ailleurs replie le second anneau, puis ferme la roue.

Elle montre aussi, un moment, la réponse parlée de la tablette, le planning d'un jour (quand vous touchez les températures de ce jour, voir la [rangée du bas](tiles.md#version-française)), les dates d'une autre page de prévisions, ou le nom de la pièce en mode appareils : un tap sur ce nom ouvre la fenêtre [Maison](house.md#version-française), toutes les pièces et leurs appareils d'un coup.
