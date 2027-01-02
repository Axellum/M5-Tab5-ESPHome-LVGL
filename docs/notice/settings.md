# Settings

## English · [Français](#version-française)

---

The tablet settings you may want to change without opening Home Assistant, on five pages on the Tab5 (the fifth, **Camera**: [Cameras](cameras.md)) and four on the Waveshare 7B. **Opens with** a tap on the gear button, top right of the home screen, on the **Screen** page; a long press opens the **System** page (the [system console](console.md)).

The page names sit at the bottom: the page shown is filled with the accent colour. Tap a name to show its page, or slide your finger left (next page) or right (previous page) anywhere in the window; after the last page comes the first again. Sliding the brightness or the volume slider moves the slider, never the page, and a slide that starts on a button does not press it.

![Home Assistant wall screen (ESP32-P4): the Settings window on its Screen page: brightness, auto screen off and the two ways to wake the screen](../images/notice/reglages-en.webp)

**Screen**

- **Brightness**: the slider, from 10 to 100 %. On battery the energy saving mode caps it at 50 %, then lowers it to the minimum after 30 s without a touch or below 35 % battery (**Power saving**, on the Battery page).
- **Interface** (from 3.13): the layout of the home screen. **Classic** is the usual one; **Alerts** shows the alerts large, see [another layout](home.md#another-layout-alerts-in-large); **Today** shows the first card large, see [a third layout](home.md#a-third-layout-the-day-in-large).
- **Home screen at startup**: **Weather** (the default) or **Devices**: your devices room by room come back after a restart, when the screen wakes up and when Home Assistant asks for the home screen ([device mode](tiles.md#your-devices)).
- **Auto screen off**: **Never**, or 1, 2, 5, 10 or 30 min without a touch. Never while the alarm rings, the voice assistant is busy or a game is open. To have it only on battery, turn on « Screen auto-off on battery only » in Home Assistant.
- **On with « Okay Nabu »**: a switch. When it is off, the screen stays dark and the answer is only spoken.
- **On with a tap**: a switch; a small knock on the case.

**Appearance**

- **Theme**: the two arrows go to the previous or the next theme; the screen repaints at once. The name stays the same in every language.
- **Light or dark**: **Dark**, **Light** or **Auto**: light by day, dark at night.
- **Night (Auto mode)**: what Auto follows. Home Assistant sets it from the sun, at sunset, at sunrise and each time the tablet connects: a change made here lasts until then.
- **Weather style**: **Classic** (the default), **Clouds** or **Painted sky**. **Clouds**: on the hour and day cards and the « Today » page of the weather, the clouds by level, the light, the rain and the wind. The day cards have no icon any more: three strips of clouds from midnight to midnight, drops (or flakes) when it rains, a bolt for a storm, and the temperature curve hour by hour, from one card to the next. In pale dashes, the source no longer gives the hours: only the low and the high of the day are known. On far days, a single strip: gold for the sun, grey for the clouds. **Painted sky**: the « Today » page paints the sky of the next hours; slide your finger on it to see one hour in the card above. The home cards are those of Clouds. What your weather source does not give is not drawn.
- **Animations**: **Full** (the default), **Essential**: only the central card still turns, or **None**: everything is instant. While power saving is on, it is **None**.
- **Language**: the two arrows show the languages one by one, each written in its own language; nothing changes until you tap the name. The tablet asks first, because it restarts in the new language: **Cancel** or **Confirm**.

![Before changing the language, the tablet asks: Cancel or Confirm](../images/notice/reglages-langue-en.webp)

**Battery**

Five settings:

- **Charge limit**: **100 %** or **80 %**. At 80 %, charging stops at 80 % and starts again at 70 %: for a tablet that stays plugged in.
- **Charging mode**: **Classic** (the default) or **Fast**: the charger's quick charge, only while the battery is charging.
- **Power saving**: **Never**, **On battery** (the default) or **Always**: what caps the brightness, as above.
- **Eco Wi-Fi**: **Never** (the default), **On battery** or **Always**: the Wi-Fi saves a little power between two exchanges; answers may come a little later. Never during voice, sound or an update.
- **Battery fitted**: a switch; on, it shows the battery icon in the status bar (a plug when the voltage says there is no battery).

At the bottom, what the tablet reads, refreshed every 2 seconds while the page is shown:

- **State**: **Charging**, **On USB**, **On battery**, **No battery detected**, or **Measuring** for the first minute after a restart.
- **Level**, **Voltage** and **Consumption**: "--" when no battery is detected or nothing has been measured yet, never a made-up 0 %.

**System**

The [system console](console.md): memory, network, the processor and the volume, and the management buttons.

The filled button is the current choice. Each setting is also an entity of the tablet in Home Assistant ([tablet settings](../installation/settings.md)): what you change here is what Home Assistant sees, and the reverse.

---

## Version Française

---

Les réglages de la tablette qu'on veut changer sans ouvrir Home Assistant, sur cinq pages sur le Tab5 (la cinquième, **Caméra** : [Caméras](cameras.md#version-française)) et quatre sur la Waveshare 7B. **S'ouvre par** un tap sur le bouton engrenage, en haut à droite de l'accueil, sur la page **Écran** ; un appui long ouvre la page **Système** (la [console système](console.md#version-française)).

Les noms des pages sont en bas : la page affichée est remplie de la couleur d'accent. Un tap sur un nom montre sa page ; on peut aussi glisser le doigt vers la gauche (page suivante) ou vers la droite (page précédente) n'importe où dans la fenêtre ; après la dernière page revient la première. Glisser le curseur de la luminosité ou du volume bouge le curseur, jamais la page, et un glissement parti d'un bouton ne l'appuie pas.

![Écran mural Home Assistant (ESP32-P4) : la fenêtre Réglages sur sa page Écran : luminosité, extinction auto et les deux façons de rallumer l'écran](../images/notice/reglages-fr.webp)

**Écran**

- **Luminosité** : le curseur, de 10 à 100 %. Sur batterie, le mode économie la plafonne à 50 %, puis la met au plus bas après 30 s sans toucher ou sous 35 % de batterie (**Économie d'énergie**, sur la page Batterie).
- **Interface** (à partir de la 3.13) : la mise en page de l'accueil. **Classique** est celle de toujours ; **Alertes** montre les alertes en grand, voir [une autre mise en page](home.md#une-autre-mise-en-page--les-alertes-en-grand) ; **Journée** montre la première carte en grand, voir [une troisième mise en page](home.md#une-troisième-mise-en-page--la-journée-en-grand).
- **Accueil au démarrage** : **Météo** (d'origine) ou **Appareils** : vos appareils, pièce par pièce, reviennent après un redémarrage, au réveil de l'écran et quand Home Assistant demande l'accueil ([mode appareils](tiles.md#vos-appareils)).
- **Extinction auto** : **Jamais**, ou 1, 2, 5, 10 ou 30 min sans toucher. Jamais pendant que le réveil sonne, que l'assistant vocal travaille ou qu'un jeu est ouvert. Pour qu'elle ne joue que sur batterie, allumer « Screen auto-off on battery only » dans Home Assistant.
- **Allumer par « Okay Nabu »** : un interrupteur. Éteint, l'écran reste noir et la réponse est seulement parlée.
- **Allumer d'une tape** : un interrupteur ; un petit coup sur le boîtier.

**Apparence**

- **Thème** : les deux flèches passent au thème précédent ou suivant ; l'écran se repeint aussitôt. Le nom reste le même dans toutes les langues.
- **Clair ou sombre** : **Sombre**, **Clair** ou **Auto** : clair le jour, sombre la nuit.
- **Nuit (mode Auto)** : ce que suit Auto. Home Assistant le règle d'après le soleil, au coucher, au lever et à chaque connexion de la tablette : un changement fait ici dure jusque-là.
- **Style météo** : **Classique** (d'origine), **Nuages** ou **Ciel dessiné**. **Nuages** : sur les cartes des heures et des jours et la page « Aujourd'hui » de la météo, les nuages par étage, la lumière, la pluie et le vent. Les cartes des jours n'ont plus d'icône : trois bandes de nuages de minuit à minuit, des gouttes (ou des flocons) au moment où il pleut, un éclair pour l'orage, et la courbe de température heure par heure, d'une carte à l'autre. En pointillé pâle, la source ne donne plus les heures : seules la plus basse et la plus haute du jour sont connues. Sur les jours lointains, une seule bande : dorée pour le soleil, grise pour les nuages. **Ciel dessiné** : la page « Aujourd'hui » peint le ciel des prochaines heures ; glissez le doigt dessus pour voir une heure dans la carte du haut. Les cartes de l'accueil sont celles de Nuages. Ce que votre source météo ne donne pas n'est pas dessiné.
- **Animations** : **Complètes** (d'origine), **Essentielles** : seule la carte du centre tourne encore, ou **Aucune** : tout est instantané. Quand l'économie d'énergie est active, c'est **Aucune**.
- **Langue** : les deux flèches montrent les langues une par une, chacune écrite dans sa langue ; rien ne change tant que vous n'en touchez pas le nom. La tablette demande d'abord, parce qu'elle redémarre dans la nouvelle langue : **Annuler** ou **Confirmer**.

![Avant de changer de langue, la tablette demande : Annuler ou Confirmer](../images/notice/reglages-langue-fr.webp)

**Batterie**

Cinq réglages :

- **Limite de charge** : **100 %** ou **80 %**. À 80 %, la charge s'arrête à 80 % et reprend à 70 % : pour une tablette toujours branchée.
- **Mode de charge** : **Classique** (d'origine) ou **Rapide** : la charge rapide du chargeur, seulement pendant que la batterie charge.
- **Économie d'énergie** : **Jamais**, **Sur batterie** (d'origine) ou **Toujours** : ce qui plafonne la luminosité, comme plus haut.
- **Wi-Fi éco** : **Jamais** (d'origine), **Sur batterie** ou **Toujours** : le Wi-Fi économise un peu entre deux échanges ; les réponses peuvent arriver un peu plus tard. Jamais pendant la voix, un son ou une mise à jour.
- **Batterie montée** : un interrupteur ; allumé, il montre l'icône de la batterie dans le bandeau d'état (une prise quand la tension dit qu'il n'y a pas de batterie).

En bas, ce que la tablette lit, rafraîchi toutes les 2 secondes tant que la page est affichée :

- **État** : **En charge**, **Sur USB**, **Sur batterie**, **Pas de batterie détectée**, ou **Mesure en cours** la première minute après un redémarrage.
- **Niveau**, **Tension** et **Consommation** : « -- » quand aucune batterie n'est détectée ou que rien n'est encore mesuré, jamais un faux 0 %.

**Système**

La [console système](console.md#version-française) : mémoire, réseau, processeur et volume, et les boutons de gestion.

Le bouton allumé est le choix en cours. Chaque réglage est aussi une entité de la tablette dans Home Assistant ([réglages de la tablette](../installation/settings.md#version-française)) : ce que vous changez ici, Home Assistant le voit, et l'inverse.
