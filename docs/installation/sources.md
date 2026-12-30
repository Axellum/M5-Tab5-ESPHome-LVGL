# Step 5 — Your sources

## English · [Français](#version-française)

---

What applies to the whole home — weather, calendars, phone, presence, TV, voice — is picked in Home Assistant, in the « Tab5 · » lists that step 1 added. No YAML: each list offers what your Home Assistant has ([ADR-0024](../decisions/0024-packages-without-placeholders.md)).

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Open the lists.** *Settings → Devices & services → Entities*, search **select.tab5_** for the lists alone (**« Tab5 · »** also shows the texts and sensors of the packages).

2. **Choose each source.** Open a list and choose. Set only what you have: **left on « Not set », a feature simply stays off**, without errors.

</div>

<div class="animation" markdown>

![The « Tab5 · » lists in the entity table of Home Assistant, searched with select.tab5_: calendars, presence sensor, chat pipeline, weather sources, phone and TV](../images/installation/ha_listes_en.png)

The lists, searched with `select.tab5_`.

</div>

</div>

Each list has an English name (« Tab5 · work calendar »; « Tab5 · agenda de travail · work calendar » before 2026-10-24) and keeps its entity id.

<div class="reussi" markdown>

**It worked if** the search lists the « Tab5 · » lists and each one you set shows your choice. The ones left on « Not set » just keep their feature off.

</div>

## What each list drives

What each list does, and what it picks by itself when you touch nothing:

| List | What it drives | Chosen by default |
|---|---|---|
| Tab5 · forecast source | forecasts and current weather (any `weather.*`) | the Météo-France city, otherwise the first weather entity |
| Tab5 · next-hour rain source | rain card: Météo-France, Vigie, OpenWeatherMap, Buienradar, DWD, Met.no, Open-Meteo or None | Météo-France; without the Météo-France integration, Vigie is used (everywhere, no key) |
| Tab5 · weather warnings source | warning icons: Météo-France, Vigie, MeteoAlarm, DWD, CAP Alerts or None | Météo-France; without the Météo-France integration, no icons (as « None ») |
| Tab5 · chosen … (seven texts: UV index, freeze chance, snow chance, gap to normal, weather warnings, Météo-France rain sensor, rain zone) | the entity to use instead of the one found (UV, Freeze and Snow cards, « Normal » page, warnings, next-hour rain) | empty: found by themselves; a removed or mistyped entity is ignored |
| Tab5 · work calendar | work events: planning, rest days and the **alarm time** (which events: [see below](#which-events-are-work)) | nothing |
| Tab5 · appointments calendar | calendar popup, appointment reminders, morning briefing | nothing |
| Tab5 · birthdays calendar | birthdays in the calendar popup | the only calendar named « anniversaires » (or birthday…) |
| Tab5 · public holidays calendar | public holidays in the calendar popup | the only public-holiday calendar (Holiday integration, or its name says so) |
| Tab5 · school holidays calendar | school holidays in the calendar popup (every event of this calendar) | the only calendar whose name says so (« calendrier scolaire », « vacances scolaires », school…) |
| Tab5 · phone | screen on when you come home, off when you leave | the only phone of the companion app |
| Tab5 · presence sensor | screen on at presence, off after 15 min without; any presence or motion sensor of Home Assistant, Frigate's for instance ([with the tablet's own camera](../notice/cameras.md)) | nothing |
| Tab5 · night screen off | during the window, the screen goes off after 1 min without a touch (a touch wakes it) and comes back on by itself at the end: a still image all night long wears an LCD panel. « Not set »: never | 00:00-06:00; « Not set » if a presence sensor is chosen (it already turns off the screen of an empty room). A window typed by hand into « Tab5 · memory · night screen off » (`HH:MM-HH:MM`) joins the list |
| Tab5 · Samsung TV, Tab5 · TV address | app buttons of the TV popup (Samsung Tizen) | the only Samsung Smart TV; the address given by a router tracker when it reports one, otherwise type its IP |
| Tab5 · chat pipeline | the voice assistant of the screen's « Discu » mode ([the two modes](settings.md#voice-assistant-the-two-modes)) | nothing: the Domo / Discu buttons are then hidden |
| Tab5 · screen to set, then Tab5 · this screen · presence sensor, Tab5 · this screen · night screen off, Tab5 · this screen · music players | with several screens: pick a screen, then what is different on it | « Same as home »: the lists of the home |
| Tab5 · music players | the players of the [music window](../notice/music.md), up to six: each pick adds or removes one | nothing |
| Tab5 · tracked sensors | the sensors of the [tracking window](../notice/tracking.md), up to six (a share price, a power…): each pick adds or removes one | nothing |
| Tab5 · seasonal & birthday auto theme (a switch) and the text « Tab5 · extra birthday dates (DD/MM) » | the tablet changes its theme by itself: Christmas from 15 to 25 December, New Year until 2 January, « Birthday » on the days of the birthdays calendar and on the dates typed here (`22/12, 05/04`); then your theme comes back | off; no date |
| Tab5 · fridges, Tab5 · freezers | the temperature sensors of the [fridges window](../notice/fridge.md), four appliances at most in all | nothing |
| Tab5 · AI server type (and the text « Tab5 · AI server address ») | a local AI server to follow: Ollama, llama.cpp or LM Studio ([AI server](../serveur-ia.md)) | None |
| Seven lists « Tab5 · alerts: … »: updates, weather warnings from, problem sensors, unavailable entities, « Tab5 · alerte » label, fridges and freezers, batteries below | what shows as an alert on the central card, until you tap it; to follow a door, a leak or a lock, create the « Tab5 · alerte » label in Home Assistant and put it on the entity | everything (updates: all; warnings: from yellow; batteries: below 20 %, phones of the mobile app left out) |
| Tab5 · shutter with simulated travel, Tab5 · shutter travel time | only with the [optional shutter file](home-assistant-files.md): the shutter whose travel is simulated, and its full travel time in seconds | « Not set »; 26 s |

Outside France, or for another rain or warning source: [weather providers](weather.md). The weather sources can also be set in the blueprint of step 6 (its « Météo · Weather » section): filled, it writes its choice into these lists and wins over them.

The weather providers' own entities (Météo-France rain and warning sensors, OpenWeatherMap, MeteoAlarm, DWD, CAP Alerts, Vigie) and the tablet's entities (screen, alarm, microphone…) are found by themselves: the tablet by its device model, whatever you named it.

## Which events are work

The text « Tab5 · work event keyword » holds the words that make an event of the work calendar a work shift: comma-separated, in any case, looked for in the title. **Empty = every event of the work calendar**, for a calendar that holds only your shifts. The author's work calendar also holds his appointments: he types `Travail`.

A work calendar that stops answering is not an empty one: Home Assistant remembers the last work days it read, and the screen and the alarm go on following them. A day it never read counts as a work day without hours: the alarm rings at the fixed time, even on an unchecked day. Calendar deleted for good? Put the list back on « Not set ».

## School holidays

Any calendar of yours. In France, the ministry publishes one ICS file per zone: *Settings → Devices & services → Add integration → Remote Calendar*, name « Calendrier scolaire » (the list then picks it by itself), URL `https://fr.ftp.opendatasoft.com/openscol/fr-en-calendrier-scolaire/Zone-A.ics` (`Zone-B.ics`, `Zone-C.ics` for the other zones; checked on 2026-09-29, until summer 2028).

**Next: [step 6, your devices](devices.md).**

---

## Version Française

---

Ce qui vaut pour toute la maison — météo, agendas, téléphone, présence, TV, voix — se choisit dans Home Assistant, dans les listes « Tab5 · » que l'étape 1 a ajoutées. Pas de YAML : chaque liste propose ce que votre Home Assistant possède ([ADR-0024](../decisions/0024-packages-without-placeholders.md)).

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Ouvrez les listes.** *Paramètres → Appareils et services → Entités*, cherchez **select.tab5_** pour les listes seules (**« Tab5 · »** montre aussi les textes et les capteurs des packages).

2. **Choisissez chaque source.** Ouvrez une liste et choisissez. Réglez seulement ce que vous avez : **laissée sur « Not set » (aucun), une fonction reste simplement éteinte**, sans erreur.

</div>

<div class="animation" markdown>

![Les listes « Tab5 · » dans la table des entités de Home Assistant, cherchées avec select.tab5_ : agendas, capteur de présence, pipeline de discussion, sources météo, téléphone et TV](../images/installation/ha_listes_fr.png)

Les listes, cherchées avec `select.tab5_`.

</div>

</div>

Chaque liste porte un nom anglais (« Tab5 · work calendar » ; « Tab5 · agenda de travail · work calendar » avant le 24/10/2026) et garde son identifiant d'entité.

<div class="reussi" markdown>

**C'est bon si** la recherche liste les listes « Tab5 · » et que chacune que vous avez réglée montre votre choix. Celles laissées sur « Not set » gardent simplement leur fonction éteinte.

</div>

## Ce que règle chaque liste

Ce que fait chaque liste, et ce qu'elle choisit seule quand vous ne touchez à rien :

| Liste | Ce qu'elle règle | Choix par défaut |
|---|---|---|
| Tab5 · forecast source | prévisions et météo du moment (n'importe quelle entité `weather.*`) | la ville Météo-France, sinon la première entité météo |
| Tab5 · next-hour rain source | carte pluie : Météo-France, Vigie, OpenWeatherMap, Buienradar, DWD, Met.no, Open-Meteo ou None | Météo-France ; sans l'intégration Météo-France, Vigie prend le relais (partout, sans clé) |
| Tab5 · weather warnings source | icônes de vigilance : Météo-France, Vigie, MeteoAlarm, DWD, CAP Alerts ou None | Météo-France ; sans l'intégration Météo-France, aucune icône (comme « None ») |
| Tab5 · chosen … (sept textes : UV index, freeze chance, snow chance, gap to normal, weather warnings, Météo-France rain sensor, rain zone) | l'entité à prendre à la place de celle trouvée (cartes UV, Gel et Neige, page « Normale », vigilances, pluie dans l'heure) | vide : trouvées toutes seules ; une entité disparue ou mal tapée est ignorée |
| Tab5 · work calendar | événements de travail : planning, jours de repos et **heure du réveil** (lesquels : [voir plus bas](#quels-événements-sont-du-travail)) | rien |
| Tab5 · appointments calendar | popup calendrier, rappels de rendez-vous, briefing du matin | rien |
| Tab5 · birthdays calendar | anniversaires du popup calendrier | le seul agenda nommé « anniversaires » (ou birthday…) |
| Tab5 · public holidays calendar | jours fériés du popup calendrier | le seul agenda de jours fériés (intégration Jours fériés, ou son nom le dit) |
| Tab5 · school holidays calendar | vacances scolaires du popup calendrier (tous les événements de cet agenda) | le seul agenda dont le nom le dit (« calendrier scolaire », « vacances scolaires », school…) |
| Tab5 · phone | écran allumé à votre retour, éteint à votre départ | le seul téléphone de l'application mobile |
| Tab5 · presence sensor | écran allumé à la présence, éteint après 15 min sans ; tout capteur de présence ou de mouvement de Home Assistant, celui de Frigate par exemple ([avec la caméra de la tablette](../notice/cameras.md)) | rien |
| Tab5 · night screen off | pendant la plage, l'écran s'éteint après 1 min sans toucher (un toucher le rallume) et se rallume seul à la fin : une image fixe toute la nuit use une dalle LCD. « Not set » : jamais | 00:00-06:00 ; « Not set » si un capteur de présence est choisi (il éteint déjà l'écran d'une pièce vide). Une plage tapée à la main dans « Tab5 · memory · night screen off » (`HH:MM-HH:MM`) rejoint la liste |
| Tab5 · Samsung TV, Tab5 · TV address | boutons d'applications du popup TV (Samsung Tizen) | la seule TV Samsung Smart TV ; l'adresse donnée par un suivi du routeur s'il la connaît, sinon tapez son IP |
| Tab5 · chat pipeline | l'assistant vocal du mode « Discu » de l'écran ([les deux modes](settings.md#assistant-vocal--les-deux-modes)) | rien : les boutons Domo / Discu sont alors masqués |
| Tab5 · screen to set, puis Tab5 · this screen · presence sensor, Tab5 · this screen · night screen off, Tab5 · this screen · music players | avec plusieurs écrans : choisissez un écran, puis ce qui change sur lui | « Same as home » : les listes de la maison |
| Tab5 · music players | les lecteurs de la [fenêtre Musique](../notice/music.md#version-française), six au plus : chaque choix en ajoute ou en retire un | rien |
| Tab5 · tracked sensors | les capteurs de la [fenêtre Suivi](../notice/tracking.md#version-française), six au plus (une action en bourse, une puissance…) : chaque choix en ajoute ou en retire un | rien |
| Tab5 · seasonal & birthday auto theme (un interrupteur) et le texte « Tab5 · extra birthday dates (DD/MM) » | la tablette change de thème toute seule : Noël du 15 au 25 décembre, Nouvel An jusqu'au 2 janvier, « Birthday » les jours de l'agenda des anniversaires et aux dates tapées ici (`22/12, 05/04`) ; votre thème revient ensuite | éteint ; aucune date |
| Tab5 · fridges, Tab5 · freezers | les sondes de la [fenêtre Frigos](../notice/fridge.md#version-française), quatre appareils au plus en tout | rien |
| Tab5 · AI server type (et le texte « Tab5 · AI server address ») | un serveur d'IA local à suivre : Ollama, llama.cpp ou LM Studio ([serveur IA](../serveur-ia.md#version-française)) | None |
| Sept listes « Tab5 · alerts: … » : updates (mises à jour), weather warnings from (vigilance à partir de), problem sensors (capteurs « problème »), unavailable entities (entités indisponibles), « Tab5 · alerte » label (étiquette), fridges and freezers (frigos et congélateurs), batteries below (piles sous) | ce qui s'affiche en alerte sur la carte centrale, jusqu'au tap ; pour suivre une porte, une fuite ou une serrure, créez l'étiquette « Tab5 · alerte » dans Home Assistant et posez-la sur l'entité | tout (mises à jour : toutes ; vigilance : à partir du jaune ; piles : sous 20 %, sans les téléphones de l'application mobile) |
| Tab5 · shutter with simulated travel, Tab5 · shutter travel time | seulement avec le [fichier de volet facultatif](home-assistant-files.md#version-française) : le volet dont la course est simulée, et la durée de sa course complète en secondes | « Not set » ; 26 s |

Hors de France, ou pour une autre source de pluie ou de vigilances : [fournisseurs météo](weather.md#version-française). Les sources météo se règlent aussi dans le blueprint de l'étape 6 (sa section « Météo · Weather ») : remplie, elle écrit son choix dans ces listes et prime sur elles.

Les entités des fournisseurs météo (capteurs de pluie et de vigilance Météo-France, OpenWeatherMap, MeteoAlarm, DWD, CAP Alerts, Vigie) et celles de la tablette (écran, réveil, micro…) sont trouvées seules : la tablette par le modèle de son appareil, quel que soit le nom que vous lui avez donné.

## Quels événements sont du travail

Le texte « Tab5 · work event keyword » contient les mots qui font d'un événement de l'agenda de travail un poste : séparés par des virgules, sans tenir compte des majuscules, cherchés dans le titre. **Vide = tous les événements de l'agenda de travail**, pour un agenda qui ne contient que vos postes. L'agenda de travail de l'auteur contient aussi ses rendez-vous : il y tape `Travail`.

Un agenda de travail qui ne répond plus n'est pas un agenda vide : Home Assistant retient les derniers jours travaillés qu'il a lus, l'écran et le réveil continuent de les suivre. Un jour jamais lu compte comme travaillé sans horaire : le réveil sonne à l'heure fixe, même un jour décoché. Agenda supprimé pour de bon ? Remettez la liste sur « Not set ».

## Vacances scolaires

N'importe quel agenda. En France, le ministère publie un fichier ICS par zone : *Paramètres → Appareils et services → Ajouter une intégration → Remote Calendar*, nom « Calendrier scolaire » (la liste le prend alors seule), URL `https://fr.ftp.opendatasoft.com/openscol/fr-en-calendrier-scolaire/Zone-A.ics` (`Zone-B.ics`, `Zone-C.ics` pour les autres zones ; vérifié le 29/09/2026, jusqu'à l'été 2028).

**Ensuite : [étape 6, vos appareils](devices.md#version-française).**
