# Demo Mode — Try It Without Home Assistant

## English · [Français](#version-française)

---

## Why this exists

The full install (see [`installation.md`](installation/README.md)) assumes you already run Home Assistant with a weather integration, Google Calendar, a climate entity, BLE plant sensors... That's a lot to set up just to see whether the dashboard is worth the effort.

To see the screen with no tablet at all, the [web demo](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/demo/) runs its interface in the browser, with a simulated Home Assistant.

The firmware is **push-only** ([ADR-0001](decisions/0001-push-only-zero-polling.md)): it never asks Home Assistant for anything, it only reacts to ESPHome native API calls. That means anything that can speak the ESPHome API protocol can drive the screen — including a small script that isn't Home Assistant at all.

`tools/demo/demo_pusher.py` does exactly that: it connects to your flashed Tab5 with [`aioesphomeapi`](https://github.com/esphome/aioesphomeapi) (the same library Home Assistant's own ESPHome integration uses) and pushes rotating synthetic scenes — weather, forecast, climate, planning, plant moisture, weather alerts. No Home Assistant install, no entity mapping, no account created anywhere. Stop the script with `Ctrl+C` and there is nothing left to clean up except the flashed device itself.

## What it does *not* touch

Nothing in `Tab5/paquets/*.yaml`, the C++ of `Tab5/socle|ecran|jeux/`, `Tab5/user_entities.yaml`, or `HomeAssistant_Config/` is modified by demo mode. It is a standalone script that talks to the same API surface real automations use — purely additive.

## Steps

1. **Install the ready-made firmware**, as for a normal use: nothing to compile, no key to create. From the browser on a Tab5 ([step 2](installation/flash.md) of the guide), with [its own steps](installation/flash.md#on-a-waveshare-7b) on a Waveshare 7B. Skip step 1 (the Home Assistant files), and do not add the tablet to Home Assistant for now.
2. **Give it your Wi-Fi** ([step 3](installation/wifi.md)), the same network as your computer, and **note its IP address**: a long press on the gear button, top right of the home screen, shows it (your router knows it too).
3. **Get the script.** On the [releases page](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases), open the version you installed, unfold *Assets* at the bottom, download **« Source code (zip) »** and unzip it. Install [Python](https://www.python.org/downloads/) if you do not have it; on Windows, accept what it offers to set up.
4. **Run it.** Open a terminal in the unzipped folder, the one that holds `README.md` and `tools` (on Windows, type `cmd` in the address bar of the file explorer; on a Mac, type `cd` and a space in *Terminal*, then drop the folder on the window). Type these two lines, with the address of step 2, four numbers separated by dots, in place of `TABLET-IP` (on a Mac, `python3` in place of `python`):
   ```bash
   python -m pip install -r tools/demo/requirements.txt
   python tools/demo/demo_pusher.py --host TABLET-IP
   ```
   It works within 30 minutes of the tablet's start. The script writes its messages in French; « Connecté à … » means it works. « La tablette a refusé la clé », or a long message ending with an « Error »: check the address, restart the tablet and type the second line again. « La tablette a déjà une clé »: restarting changes nothing, the tablet is already in Home Assistant (see below) or already ran the demo from another folder: run it from that folder, which holds the key.
5. **Watch the screen.** Every ~20 seconds it cycles between three scenes (sunny day, rainy day with a weather alert, a rest day with a plant that needs watering), driving nine dashboard push services, the optional-zones answer (`tab5_maj_zones`) and the home's slots (`tab5_maj_emplacements`: lights, temperatures, PC, TV, phone, plants), as the Home Assistant blueprint would (lot 6a) — and, on a 3.2 firmware, the rooms of the bottom tiles (`tab5_maj_tuiles`, see [Rooms](#rooms-32-firmware)), and the solar installation of the Energy popup (`tab5_maj_energie` and `tab5_maj_energie_historique`, [ADR-0028](decisions/0028-solar-energy-popup.md); `tab5_maj_energie_soleil` and `tab5_maj_energie_bilan`, [ADR-0058](decisions/0058-energy-sun-forecast-balance.md)), and a local LLM server for the AI server popup (`tab5_maj_serveur_ia`, one server per scene, [ADR-0059](decisions/0059-local-llm-server-popup.md)), and the normals of the month for the « Normale » page of the Weather popup (`tab5_maj_normale`, the real numbers of Biarritz on 2026-11-22 in every scene, none in the minimal house, [ADR-0087](decisions/0087-weather-popup-normal-page.md)). With `--voitures`, the solar house has no battery and two cars on the Flux page (`tab5_maj_voiture`, [ADR-0076](decisions/0076-cars-on-the-flux-page.md)): one charging at 7.2 kW, one plugged in, with their tyre pressures, temperatures, lock, Sentry and software for the « État » page ([ADR-0081](decisions/0081-cars-state-page.md); the second has a soft tyre); and their last six charges on the « Charges » page (`tab5_maj_voiture_charges`, [ADR-0077](decisions/0077-charges-page.md)) and, with their hours of the day (`tab5_maj_voiture_jour`, [ADR-0078](decisions/0078-today-page-consumption.md)), the « Charge » page of the Cars popup with its suggested window to charge on the sun ([ADR-0082](decisions/0082-cars-charge-page.md)); and their kilometres of the last seven days on the « Trajets » page of the Voitures popup (`tab5_maj_voiture_trajets`, [ADR-0083](decisions/0083-cars-popup-trips-page.md)). The remaining services are out of scope by design — they belong to features a demo can't fake (`tab5_maj_reponse_vocale` / `tab5_assist_reponse` need a voice pipeline, `tab5_maj_calendrier_mois` / `_jour` and `tab5_maj_rdv_prochains` need a real calendar, `tab5_maj_alertes_ha_bulk` needs live HA entities, `tab5_maj_alertes_historique` the alerts memory of Home Assistant, `tab5_maj_lecteur` real media players, `tab5_maj_musique_pieces` / `tab5_maj_musique_liste` the players and the library of Music Assistant, `tab5_maj_cameras` real cameras, `tab5_maj_suivi` the statistics of real sensors, `tab5_maj_froid` those of real fridge and freezer thermometers), and `tab5_maj_planning` is obsolete since 2026-09-08 (the tablet derives the planning banner from the daily forecast; kept for compatibility, it will be removed in a future major version).
6. **Stop with `Ctrl+C`.** Nothing persists outside the device, except `tools/demo/cle_demo.txt` for a tablet the demo gave its key to.

> [!NOTE]
> The published firmware 3.12.1 and 3.13.0-rc.1 have every action the demo calls, with the same variables (checked with `--dry-run` against each version). The whole path, from the install page to the demo, is **still to be tried on a real tablet**.

**To use the tablet with Home Assistant afterwards**: the script gave the tablet an encryption key, as Home Assistant would, and keeps it in `tools/demo/cle_demo.txt` ([ADR-0020](decisions/0020-no-secret-firmware-signed-ota.md)). **Keep that file**: Home Assistant asks for that key when you add the tablet. Then go back to [step 1](installation/README.md) of the guide.

**The tablet is already in Home Assistant?** Give the script Home Assistant's key: `--cle`, the `TAB5_CLE_API` variable, or `--config-ha <HA config folder>` to read it where Home Assistant keeps it. Home Assistant and the demo then both push to the screen.

**You compile your own firmware?** It works too: [Compile it yourself](installation/build.md), with `Tab5/user_entities.example.yaml` copied to `Tab5/user_entities.yaml` unmodified.

Want to check, without any hardware or dependency at all, that every call has exactly the variables the firmware declares (read in `Tab5/paquets/tab5-api-logic.yaml`) and every payload its format (it prints them, and fails on a mismatch):
```bash
python tools/demo/demo_pusher.py --dry-run
```

## Minimal home (optional zones)

A zone whose Home Assistant entity doesn't exist disappears from the screen ([ADR-0018](decisions/0018-optional-zones-confirmed-by-ha.md)). To see what a smaller home looks like:
```bash
python tools/demo/demo_pusher.py --host <device-ip> --maison-minimale
```
The script then behaves like a Home Assistant without a climate unit, TV, phone, third light, greenhouse sensor, plants 3 to 5, shutter or work calendar: it pushes nothing for those slots, answers the tablet's `esphome.tab5_zones` request with their keys, and pushes nothing for the climate and the shutter. What stays: the PC, two lights, the living-room temperature and two plants. The greenhouse spot shows a carousel icon (its tap still switches the area left of the clock). On a 3.2 firmware, the rooms come down to one, without a name (« Pièce 1 » on screen): the PC and the two lamps, where they were in 3.x.

**Restart the tablet when switching from a full demo to this one**: a zone that has already received data stays on screen (data always wins). The other way round needs nothing: a full demo answers "nothing missing" as soon as it connects.

## Rooms (3.2 firmware)

Since 3.2 ([ADR-0023](decisions/0023-rooms-generic-tiles.md)), each page of the five bottom tiles belongs to a room that Home Assistant describes, five devices a page. The demo's rooms have five devices at most. When the tablet has the `tab5_maj_tuiles` action, the demo pushes its own home, as the blueprint does: the definitions (name, type, icon, options of each tile), then the states, after the slots in `tab5_maj_emplacements` (`tRT|state|value|colour` keys).

| Room | Page (reached from home by) | Devices |
|---|---|---|
| Salon | home, days 0-4 | TV (off; long press: remote), shutter opening, dimmable orange colour lamp, ceiling light, a scene |
| Entrée | days 5-9 (swipe left) | front door (closed), corridor motion (detected), a read-only wall light, a script that asks for a second tap, an offline plug |
| Chambre d'amis à l'étage | days 10-14 (swipe left twice) | bedside lamp, the climate (same mode and temperature as the climate card of the scene), presence (away): three spaced tiles, side by side in HA mode. The name is longer than the 24 bytes the tablet keeps |
| Bureau | next 5 hours (swipe right) | the PC (on, never switched off from the screen) and the solar production (1.45 kW; tap: the Energy popup): two tiles, centred in HA mode |
| Jardin | hours 5-9 (swipe right twice) | awning 60 % open, soil moisture, a speaker playing, a dark indigo string light (its name is cut), outdoor temperature |

What to look at: in weather mode, each page shows its room's devices in the « shoulders » of its tiles; the **HA** button shows the room's cards, and a swipe goes from room to room. On a 3.x firmware (no `tab5_maj_tuiles`), the demo pushes the 3.x slots only, and the screen keeps its five fixed tiles.

## Interactive mode (light/climate buttons)

By default, the script also logs when you tap a light, climate, or shutter control on screen (confirms the touch path works), via ESPHome's `subscribe_home_assistant_states_and_services` hook. On a 3.2 firmware, a tile's command is logged with its room and name, e.g. `t02 (Salon › Lampe d'ambiance, lum) : basculer`. Disable it with `--no-interactive`.

**Known limitation**: the light popup targets `id(current_light_slot)`, an internal firmware global set by a long-press on a card — it isn't observable over the native API protocol, so the script cannot mirror the exact on-screen light state back after a tap. It logs the button press (proof the touchscreen works) but does not fake a state change. This is a deliberate scope limit, not a bug.

## Reference: what gets pushed

| Service | Demo behavior |
|---|---|
| `tab5_maj_meteo_actuelle`, `_probabilites`, `_previsions_heures_bulk`, `_previsions_jours_bulk` | Full 15-hour / 15-day forecast per scene |
| `tab5_maj_alerte_meteo_france` | 11-field vigilance payload; the rainy scene triggers an Orange alert banner |
| `tab5_maj_pluie_1h_bulk` | 9-bar short-term rain chart, one call (`idx|intensity;…`) |
| `tab5_maj_clim`, `_volet_etat`, `_info_texte` | Climate, shutter and info-banner cards (`_info_texte` takes 3 args: `texte`, `couleur`, `meteo_id`). Rain and banner use the lot 4c codes (`@level,start`, `@ha|…`), so the tablet writes them in its own language. The planning banner is derived by the tablet from the daily push, as with Home Assistant |
| `tab5_maj_zones` | Optional zones: empty answer (full home), or the minimal home's keys with `--maison-minimale` |
| `tab5_maj_emplacements` (lot 6a) | The home's slots, as the blueprint pushes them: lights, room temp/humidity, phone battery, PC, TV, 5 plants with their details (one deliberately low, to show the dynamic sort). On a 3.2 firmware, followed by the states of the rooms' tiles (`tRT` keys). The screen's commands (`esphome.tab5_action`) are only logged |
| `tab5_maj_tuiles` (3.2, ADR-0023) | The rooms: 5 rooms, 20 tiles (one room of 3 with `--maison-minimale`), a full snapshot sent before the states. Only when the tablet has this action |
| `tab5_maj_energie`, `_energie_historique` (ADR-0028) | A solar installation: 1.45 kW produced, 620 W for the home, 430 W sold, battery at 64 % and charging; production per hour (today), per day (30 days) and per month (12 months), pushed at every scene and on every request of the tablet (`esphome.tab5_energie`). Only when the tablet has these actions |
| `tab5_maj_energie_soleil`, `_energie_bilan` (ADR-0058) | The same installation for the « Aujourd'hui » and « Bilan » pages: sunrise 08:13, solar noon 13:52, sunset 19:31, 17.8 kWh forecast today and 12.1 tomorrow (learned curve × weather), best window 12:00-15:00, the 24 hours of the forecast and of the clear-sky curve; the balance in kWh ([ADR-0062](decisions/0062-energy-balance-kwh-grid-battery.md)) of a home with only its production and consumption meters (import and export estimated hour by hour, no price): today's hours, the days of June (net of the month ahead of the grid, a few days behind), the months of the year. Only when the tablet has these actions |
| `tab5_maj_historique` (ADR-0032) | The Temperature popup: the curve of the room (around 21 °C) or of the greenhouse (up to 28 °C in the afternoon) over 24 h, 7 days or 30 days, ending on the home-screen value, and, for the greenhouse, the outdoor forecast. Only on a request of the tablet (`esphome.tab5_historique`, a long press on a temperature): the popup ignores an answer it did not ask for. Only when the tablet has this action |

Source of the exact payload contract: `Tab5/paquets/tab5-api-logic.yaml` and `Tab5/ecran/tab5_services.cpp` / `tab5_forecast.cpp` (parsing rules, field counts, buffer limits) — see comments in `tools/demo/scenarios.py` for the specifics.

---

---

## Version Française

---

## Pourquoi ce mode existe

L'installation complète (voir [`installation.md`](installation/README.md)) suppose que vous avez déjà Home Assistant avec une intégration météo, Google Calendar, une entité climatisation, des capteurs BLE plantes... Beaucoup de travail juste pour voir si le tableau de bord vaut le coup.

Pour voir l'écran sans tablette du tout, la [démo web](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/demo/) fait tourner son interface dans le navigateur, avec un Home Assistant simulé.

Le firmware est **push-only** ([ADR-0001](decisions/0001-push-only-zero-polling.md)) : il ne demande jamais rien à Home Assistant, il réagit seulement aux appels de l'API native ESPHome. N'importe quel client qui parle ce protocole peut donc piloter l'écran — y compris un petit script qui n'est pas du tout Home Assistant.

`tools/demo/demo_pusher.py` fait exactement ça : il se connecte à votre Tab5 flashé via [`aioesphomeapi`](https://github.com/esphome/aioesphomeapi) (la même librairie que l'intégration ESPHome de Home Assistant) et pousse des scènes synthétiques qui tournent — météo, prévisions, clim, planning, humidité des plantes, alertes météo. Aucune installation Home Assistant, aucun mappage d'entités, aucun compte créé nulle part. Arrêtez le script avec `Ctrl+C` et il ne reste rien à nettoyer à part l'appareil flashé lui-même.

## Ce que ça ne touche pas

Rien dans `Tab5/paquets/*.yaml`, le C++ de `Tab5/socle|ecran|jeux/`, `Tab5/user_entities.yaml` ou `HomeAssistant_Config/` n'est modifié par le mode démo. C'est un script autonome qui parle la même API que les vraies automations — purement additif.

## Étapes

1. **Installez le firmware tout prêt**, comme pour un usage normal : rien à compiler, aucune clé à créer. Depuis le navigateur sur un Tab5 ([étape 2](installation/flash.md#version-française) du guide), avec [ses propres étapes](installation/flash.md#sur-une-waveshare-7b) sur une Waveshare 7B. Sautez l'étape 1 (les fichiers Home Assistant), et n'ajoutez pas la tablette à Home Assistant pour l'instant.
2. **Donnez-lui votre Wi-Fi** ([étape 3](installation/wifi.md#version-française)), le même réseau que votre ordinateur, et **notez son adresse IP** : un appui long sur le bouton engrenage, en haut à droite de l'accueil, l'affiche (votre box la connaît aussi).
3. **Prenez le script.** Sur la [page des releases](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases), ouvrez la version que vous avez installée, dépliez *Assets* tout en bas, téléchargez **« Source code (zip) »** et décompressez-le. Installez [Python](https://www.python.org/downloads/) si vous ne l'avez pas ; sous Windows, acceptez ce qu'il propose de mettre en place.
4. **Lancez-le.** Ouvrez un terminal dans le dossier décompressé, celui qui contient `README.md` et `tools` (sous Windows, tapez `cmd` dans la barre d'adresse de l'explorateur de fichiers ; sur un Mac, tapez `cd` et une espace dans *Terminal*, puis déposez le dossier sur la fenêtre). Tapez ces deux lignes, avec l'adresse de l'étape 2, quatre nombres séparés par des points, à la place de `IP-TABLETTE` (sur un Mac, `python3` à la place de `python`) :
   ```bash
   python -m pip install -r tools/demo/requirements.txt
   python tools/demo/demo_pusher.py --host IP-TABLETTE
   ```
   Cela marche dans les 30 minutes qui suivent le démarrage de la tablette. « Connecté à … » veut dire que ça marche. « La tablette a refusé la clé », ou un long message qui finit par une « Error » : vérifiez l'adresse, redémarrez la tablette et retapez la deuxième ligne. « La tablette a déjà une clé » : redémarrer n'y change rien, la tablette est déjà dans Home Assistant (voir plus bas) ou a déjà fait la démo depuis un autre dossier : relancez-la depuis ce dossier-là, qui contient la clé.
5. **Regardez l'écran.** Toutes les ~20 secondes, il alterne entre trois scènes (journée ensoleillée, jour de pluie avec alerte météo, jour de repos avec une plante à arroser), qui pilotent neuf services de push du dashboard, la réponse des zones optionnelles (`tab5_maj_zones`) et les emplacements de la maison (`tab5_maj_emplacements` : lumières, températures, PC, TV, téléphone, plantes), comme le ferait le blueprint Home Assistant (lot 6a) — et, avec un firmware 3.2, les pièces des tuiles du bas (`tab5_maj_tuiles`, voir [Pièces](#pièces-firmware-32)), et l'installation solaire du popup Énergie (`tab5_maj_energie` et `tab5_maj_energie_historique`, [ADR-0028](decisions/0028-solar-energy-popup.md) ; `tab5_maj_energie_soleil` et `tab5_maj_energie_bilan`, [ADR-0058](decisions/0058-energy-sun-forecast-balance.md)), et un serveur de LLM local pour le popup Serveur IA (`tab5_maj_serveur_ia`, un serveur par scène, [ADR-0059](decisions/0059-local-llm-server-popup.md)), et les normales du mois de la page « Normale » du popup Météo (`tab5_maj_normale`, les vrais chiffres de Biarritz du 22/11/2026 à chaque scène, aucun dans la maison minimale, [ADR-0087](decisions/0087-weather-popup-normal-page.md)). Avec `--voitures`, la maison solaire n'a plus de batterie et deux voitures sont sur la page Flux (`tab5_maj_voiture`, [ADR-0076](decisions/0076-cars-on-the-flux-page.md)) : l'une en charge à 7,2 kW, l'autre branchée, avec la pression de leurs pneus, leurs températures, le verrou, la Sentinelle et le logiciel pour la page « État » ([ADR-0081](decisions/0081-cars-state-page.md) ; la seconde a un pneu mou) ; et leurs six dernières charges sur la page « Charges » (`tab5_maj_voiture_charges`, [ADR-0077](decisions/0077-charges-page.md)) et, avec leurs heures du jour (`tab5_maj_voiture_jour`, [ADR-0078](decisions/0078-today-page-consumption.md)), la page « Charge » du popup Voitures et son créneau conseillé pour charger au soleil ([ADR-0082](decisions/0082-cars-charge-page.md)) ; et leurs kilomètres des sept derniers jours sur la page « Trajets » du popup Voitures (`tab5_maj_voiture_trajets`, [ADR-0083](decisions/0083-cars-popup-trips-page.md)). Les services restants sont hors périmètre par choix : ils relèvent de fonctions qu'une démo ne peut pas simuler (`tab5_maj_reponse_vocale` / `tab5_assist_reponse` demandent un pipeline vocal, `tab5_maj_calendrier_mois` / `_jour` et `tab5_maj_rdv_prochains` un vrai calendrier, `tab5_maj_alertes_ha_bulk` des entités HA vivantes, `tab5_maj_alertes_historique` la mémoire des alertes de Home Assistant, `tab5_maj_lecteur` de vrais lecteurs multimédias, `tab5_maj_musique_pieces` / `tab5_maj_musique_liste` les lecteurs et la bibliothèque de Music Assistant, `tab5_maj_cameras` de vraies caméras, `tab5_maj_suivi` les statistiques de vrais capteurs, `tab5_maj_froid` celles de vrais thermomètres de réfrigérateur et de congélateur), et `tab5_maj_planning` est obsolète depuis le 08/09/2026 (la tablette dérive le bandeau planning des prévisions journalières ; gardé pour compatibilité, il sera retiré dans une future version majeure).
6. **Arrêtez avec `Ctrl+C`.** Rien ne persiste en dehors de l'appareil, sauf `tools/demo/cle_demo.txt` pour une tablette à qui la démo a donné sa clé.

> [!NOTE]
> Les firmwares publiés 3.12.1 et 3.13.0-rc.1 ont toutes les actions que la démo appelle, avec les mêmes variables (vérifié par `--dry-run` contre chaque version). Le parcours entier, de la page d'installation à la démo, reste **à essayer sur une vraie tablette**.

**Pour utiliser ensuite la tablette avec Home Assistant** : le script lui a donné une clé de chiffrement, comme Home Assistant le ferait, et la garde dans `tools/demo/cle_demo.txt` ([ADR-0020](decisions/0020-no-secret-firmware-signed-ota.md)). **Gardez ce fichier** : Home Assistant demande cette clé quand vous y ajoutez la tablette. Reprenez alors à l'[étape 1](installation/README.md#version-française) du guide.

**La tablette est déjà dans Home Assistant ?** Donnez au script la clé de Home Assistant : `--cle`, la variable `TAB5_CLE_API`, ou `--config-ha <dossier de configuration de HA>` pour la lire là où il la garde. Home Assistant et la démo envoient alors tous deux à l'écran.

**Vous compilez votre firmware ?** Cela marche aussi : [Compiler soi-même](installation/build.md#version-française), avec `Tab5/user_entities.example.yaml` copié vers `Tab5/user_entities.yaml` sans le modifier.

Pour vérifier, sans matériel ni dépendance du tout, que chaque appel a exactement les variables déclarées par le firmware (lues dans `Tab5/paquets/tab5-api-logic.yaml`) et chaque payload son format (il les affiche, et échoue sur un écart) :
```bash
python tools/demo/demo_pusher.py --dry-run
```

## Maison minimale (zones optionnelles)

Une zone dont l'entité Home Assistant n'existe pas disparaît de l'écran ([ADR-0018](decisions/0018-optional-zones-confirmed-by-ha.md)). Pour voir à quoi ressemble une maison plus petite :
```bash
python tools/demo/demo_pusher.py --host <ip-appareil> --maison-minimale
```
Le script se comporte alors comme un Home Assistant sans clim, TV, téléphone, troisième lumière, capteur de serre, pots 3 à 5, volet ni agenda de travail :
- il ne pousse rien pour ces emplacements ;
- il répond à la demande `esphome.tab5_zones` de la tablette avec leurs clés ;
- il ne pousse rien pour la clim ni le volet.

Il reste le PC, deux lumières, la température du salon et deux pots. À la place de la serre, une icône de carrousel : son tap change toujours la zone à gauche de l'horloge. Avec un firmware 3.2, il ne reste qu'une pièce, sans nom (« Pièce 1 » à l'écran) : le PC et les deux lampes, à leur place de la 3.x.

**Redémarrez la tablette en passant d'une démo complète à celle-ci** : une zone qui a déjà reçu une donnée reste à l'écran (la donnée l'emporte). Dans l'autre sens, rien à faire : une démo complète répond « rien ne manque » dès sa connexion.

## Pièces (firmware 3.2)

Depuis la 3.2 ([ADR-0023](decisions/0023-rooms-generic-tiles.md)), chaque page des cinq tuiles du bas appartient à une pièce que Home Assistant décrit, cinq appareils par page. Les pièces de la démo ont cinq appareils au plus. Quand la tablette a l'action `tab5_maj_tuiles`, la démo pousse sa propre maison, comme le blueprint : les définitions (nom, type, icône, options de chaque tuile), puis les états, à la suite des emplacements dans `tab5_maj_emplacements` (clés `tRT|état|valeur|couleur`).

| Pièce | Page (atteinte depuis l'accueil par) | Appareils |
|---|---|---|
| Salon | l'accueil, jours 0-4 | TV (éteinte ; appui long : télécommande), volet qui s'ouvre, lampe couleur orange à variateur, plafonnier, une scène |
| Entrée | jours 5-9 (glisser à gauche) | porte d'entrée (fermée), mouvement du couloir (détecté), une applique en lecture seule, un script qui demande un second appui, une prise hors ligne |
| Chambre d'amis à l'étage | jours 10-14 (deux fois à gauche) | chevet, la clim (même mode et même température que la carte clim de la scène), présence (absent) : trois tuiles espacées, côte à côte en mode HA. Le nom dépasse les 24 octets que garde la tablette |
| Bureau | 5 prochaines heures (glisser à droite) | le PC (allumé, jamais éteint depuis l'écran) et la production solaire (1,45 kW ; au toucher : le popup Énergie) : deux tuiles, centrées en mode HA |
| Jardin | heures 5-9 (deux fois à droite) | store ouvert à 60 %, humidité du sol, une enceinte en lecture, une guirlande indigo foncé (son nom est coupé), température extérieure |

À regarder : en mode météo, chaque page montre les appareils de sa pièce dans les « épaules » de ses tuiles ; le bouton **HA** montre les cartes de la pièce, et un glissement passe de pièce en pièce. Avec un firmware 3.x (sans `tab5_maj_tuiles`), la démo ne pousse que les emplacements 3.x, et l'écran garde ses cinq tuiles fixes.

## Mode interactif (boutons lumière/clim)

Par défaut, le script loggue aussi quand vous appuyez sur un contrôle lumière/clim/volet à l'écran (confirme que le tactile fonctionne), via le hook `subscribe_home_assistant_states_and_services` d'ESPHome. Avec un firmware 3.2, la commande d'une tuile est journalisée avec sa pièce et son nom, par exemple `t02 (Salon › Lampe d'ambiance, lum) : basculer`. Désactivez avec `--no-interactive`.

**Limitation connue** : le popup lumière cible `id(current_light_slot)`, un global interne au firmware réglé par un appui long sur une carte — invisible depuis le protocole natif. Le script loggue l'appui (preuve que le tactile fonctionne) mais ne simule pas de changement d'état à l'écran. C'est une limite de périmètre assumée, pas un bug.

## Référence : ce qui est poussé

| Service | Comportement démo |
|---|---|
| `tab5_maj_meteo_actuelle`, `_probabilites`, `_previsions_heures_bulk`, `_previsions_jours_bulk` | Prévisions complètes 15h / 15 jours par scène |
| `tab5_maj_alerte_meteo_france` | Payload vigilance à 11 champs ; la scène pluie déclenche une bannière d'alerte Orange |
| `tab5_maj_pluie_1h_bulk` | Graphe de pluie court terme à 9 barres, un seul appel (`idx|intensité;…`) |
| `tab5_maj_clim`, `_volet_etat`, `_info_texte` | Cartes clim et volet, bandeau info (`_info_texte` prend 3 arguments : `texte`, `couleur`, `meteo_id`). Pluie et bandeau passent par les codes du lot 4c (`@niveau,début`, `@ha|…`) : la tablette les écrit dans sa langue. Le bandeau planning est dérivé par la tablette de la poussée des jours, comme avec Home Assistant |
| `tab5_maj_zones` | Zones optionnelles : réponse vide (maison complète), ou les clés de la maison minimale avec `--maison-minimale` |
| `tab5_maj_emplacements` (lot 6a) | Les emplacements de la maison, comme le blueprint les pousse : lumières, temp/humidité de la pièce, batterie du téléphone, PC, TV, 5 pots avec leurs détails (un volontairement bas, pour montrer le tri dynamique). Avec un firmware 3.2, suivis des états des tuiles des pièces (clés `tRT`). Les commandes de l'écran (`esphome.tab5_action`) sont seulement journalisées |
| `tab5_maj_tuiles` (3.2, ADR-0023) | Les pièces : 5 pièces, 20 tuiles (une pièce de 3 avec `--maison-minimale`), instantané complet envoyé avant les états. Seulement si la tablette a cette action |
| `tab5_maj_energie`, `_energie_historique` (ADR-0028) | Une installation solaire : 1,45 kW produits, 620 W pour la maison, 430 W vendus, batterie à 64 % qui charge ; production par heure (aujourd'hui), par jour (30 jours) et par mois (12 mois), poussée à chaque scène et à chaque demande de la tablette (`esphome.tab5_energie`). Seulement si la tablette a ces actions |
| `tab5_maj_energie_soleil`, `_energie_bilan` (ADR-0058) | La même installation pour les pages « Aujourd'hui » et « Bilan » : lever 08:13, midi solaire 13:52, coucher 19:31, 17,8 kWh prévus aujourd'hui et 12,1 demain (courbe apprise × météo), meilleur créneau 12 h-15 h, les 24 heures de la prévision et de la courbe « ciel clair » ; le bilan en kWh ([ADR-0062](decisions/0062-energy-balance-kwh-grid-battery.md)) d'une maison qui n'a que ses compteurs de production et de consommation (achat et vente estimés heure par heure, sans prix) : les heures du jour, les jours de juin (mois en avance sur le réseau, quelques jours en retard), les mois de l'année. Seulement si la tablette a ces actions |
| `tab5_maj_historique` (ADR-0032) | Le popup Température : la courbe de la pièce (autour de 21 °C) ou de la serre (jusqu'à 28 °C l'après-midi) sur 24 h, 7 jours ou 30 jours, finie sur la valeur de l'accueil, et, pour la serre, la prévision de dehors. Seulement à la demande de la tablette (`esphome.tab5_historique`, un appui long sur une température) : le popup ignore une réponse qu'il n'a pas demandée. Seulement si la tablette a cette action |

Source du contrat exact des payloads : `Tab5/paquets/tab5-api-logic.yaml` et `Tab5/ecran/tab5_services.cpp` / `tab5_forecast.cpp` (règles de parsing, nombre de champs, limites de buffer) — voir les commentaires de `tools/demo/scenarios.py` pour le détail.
