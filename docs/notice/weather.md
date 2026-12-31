# Weather

## English · [Français](#version-française)

---

**Opens with** a long press on a weather card of the bottom row that holds no device, with « Agenda ▸ Weather » on the [navigation wheel](home.md) (long press on the central card), with the « Weather » entry of the tablet's « Go to screen » list in Home Assistant, or with a tap or a long press of the clock or of a button top right when the blueprint gives it « Météo · Weather » ([home screen](home.md#the-three-buttons-top-right-6-to-8)).

The weather in graphs, on three pages, and a fourth, **Normal**, when Home Assistant knows the normals of your place. Their names are at the top, next to the title, the one shown in colour: **tap a name**, or **swipe** left or right anywhere in the window, to change page (the last one leads back to the first).

![Home Assistant wall screen (ESP32-P4): the weather window, Today page: temperature and rain hour by hour](../images/notice/meteo-aujourdhui-en.webp)

- **Today**: on top, now: the weather icon, the temperature in its colour, the weather in words (« Sunny spells », « Rain »…), the low and high of the day, and on the right the rain expected over the hours shown below. Under it, the next hours (up to 15): the hour, its icon, a curve of the temperatures with each value in its colour, and a bar with the millimetres where it rains. The current hour is on a lightly tinted column; where the hours pass midnight, a thin line and « Tomorrow ».
- **The next days** (the tab says how many: as many as your weather source gives, 14 at most): the same page as « Today », one column per day, with the same drawing: the sky or its icon, one temperature line from one day to the next with the low and the high of each day, the rain and, depending on the style, the wind. Where the source no longer gives the hours, the line becomes pale dashes. About seven days fit on the screen: swipe left for the following ones, and once more at the end for the next page. The top card shows today, wind included; with the « Painted sky » style, touch a day to see it there.
- **Details**: the rain in the next hour, from now to 60 min, in bars from light to very heavy against dashed level lines (the same bars as the central card, on a time scale), with the central card's sentence on the right (« Showers in 12 min »…). Under it four cards: humidity (dry, comfortable or humid air), the UV index with its level (low to extreme), and the probabilities of frost and snow.
- **Normal**: today against the normals of the month (Météo-France, 1991-2020). A title says it in words (milder or cooler than the normal, near it, or a record of the month beaten), then the gaps of the day and of the night. On the thermometer: the band of the normals, the day's forecast, the cold and heat records of the month with their date. Below, the rain of the day, the one-day rain record of the month, and the station. The page needs the Home Assistant integration of [Vigie](../related_projects.md) and a place in France or its overseas territories; otherwise it is not shown.

The first three pages use what Home Assistant already sends to the home page: nothing to set up. A value Home Assistant has not sent yet shows « -- », and a page without any data says « Waiting for Home Assistant ». The window follows the data while it is open. The hours past the tenth need the Home Assistant files of this version. Like every window, it closes with its **×**, a tap on the dark area around it, or after 45 s without a touch.

---

## Version Française

---

**S'ouvre par** un appui long sur une carte météo de la rangée du bas qui ne porte pas d'appareil, par « Agenda ▸ Météo » de la [roue de navigation](home.md#version-française) (appui long sur la carte centrale), par l'entrée « Weather » de la liste « Go to screen » de la tablette dans Home Assistant, ou par un tap ou un appui long sur l'horloge ou un bouton en haut à droite quand le blueprint lui donne « Météo · Weather » ([écran d'accueil](home.md#les-trois-boutons-en-haut-à-droite-6-à-8)).

La météo en graphiques, sur trois pages, et une quatrième, **Normale**, quand Home Assistant connaît les normales de votre lieu. Leurs noms sont en haut, à côté du titre, celle affichée en couleur : **tap sur un nom**, ou **glisser** vers la gauche ou la droite n'importe où dans la fenêtre, pour changer de page (la dernière ramène à la première).

![Écran mural Home Assistant (ESP32-P4) : la fenêtre de la météo, page Aujourd'hui : température et pluie heure par heure](../images/notice/meteo-aujourdhui-fr.webp)

- **Aujourd'hui** : en haut, le moment : l'icône météo, la température dans sa couleur, le temps en mots (« Éclaircies », « Pluie »…), le minimum et le maximum du jour, et à droite la pluie attendue sur les heures montrées dessous. Dessous, les heures qui viennent (jusqu'à 15) : l'heure, son icône, une courbe des températures avec chaque valeur dans sa couleur, et une barre avec les millimètres là où il pleut. L'heure en cours est sur une colonne légèrement teintée ; là où les heures passent minuit, un trait fin et « Demain ».
- **Les prochains jours** (l'onglet dit combien : autant que votre source météo en donne, 14 au plus) : la même page qu'« Aujourd'hui », une colonne par jour, avec le même dessin : le ciel ou son icône, une seule courbe de température d'un jour à l'autre avec la plus basse et la plus haute de chaque jour, la pluie et, selon le style, le vent. Quand la source ne donne plus les heures, la courbe passe en pointillé pâle. Environ sept jours tiennent à l'écran : glissez vers la gauche pour voir les suivants, et encore une fois au bout pour la page suivante. La carte du haut montre aujourd'hui, avec le vent ; avec le style « Ciel dessiné », touchez un jour pour l'y voir.
- **Détails** : la pluie dans l'heure, de maintenant à 60 min, en barres de faible à très forte devant des lignes de niveau pointillées (les mêmes barres que la carte centrale, à l'échelle du temps), avec la phrase de la carte centrale à droite (« Averses dans 12 mn »…). Dessous, quatre cartes : l'humidité (air sec, confortable ou humide), l'indice UV avec son niveau (faible à extrême), et les probabilités de gel et de neige.
- **Normale** : aujourd'hui face aux normales du mois (Météo-France, 1991-2020). Un titre le dit en mots (plus doux ou plus frais que la normale, proche d'elle, ou un record du mois battu), puis les écarts du jour et de la nuit. Sur le thermomètre : la bande des normales, la prévision du jour, les records de froid et de chaleur du mois avec leur date. Dessous, la pluie du jour, le record de pluie du mois en un jour, et la station. La page demande l'intégration Home Assistant de [Vigie](../related_projects.md#version-française) et un lieu en France ou outre-mer ; sinon elle n'est pas affichée.

Les trois premières pages prennent ce que Home Assistant envoie déjà à la page d'accueil : rien à régler. Une valeur que Home Assistant n'a pas encore envoyée affiche « -- », et une page sans aucune donnée dit « En attente de Home Assistant ». La fenêtre suit les données pendant qu'elle est ouverte. Les heures au-delà de la dixième demandent les fichiers Home Assistant de cette version. Comme toute fenêtre, elle se ferme par sa **×**, un tap sur la zone sombre autour, ou après 45 s sans toucher.
