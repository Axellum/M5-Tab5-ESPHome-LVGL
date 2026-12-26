# Home Assistant Configuration for Tab5

## English · [Français](#version-française)

---

This folder contains the Home Assistant side of the Tab5 integration: automations that push data to the device, scripts triggered by the device, template sensors and helpers. Everything is a Home Assistant **package** (`packages/`), with **no placeholder** since 2026-09-28 ([ADR-0024](../docs/decisions/0024-packages-without-placeholders.md)): every value of your home is picked in Home Assistant (the « Tab5 · … » lists), and the tablet is found by its device model.

> **One source (2026-09-26).** The author's Home Assistant runs these very packages (as they are since 2026-09-28): there are no private versions anymore. Until that day, three hand-merged example files (`automations_examples.yaml.example`, `scripts_examples.yaml`, `template_sensors_examples.yaml`) were derived from private files, and they drifted: the shutter package had never run anywhere, and `script.allumer_pc_tv`, called by the firmware, existed in no public file.

> **Install = one archive.** Unzip `tab5_home_assistant.zip` (attached to each release) into HA's `config/`, enable `homeassistant: packages: !include_dir_named packages` in `configuration.yaml` (the only YAML line to write), restart, then pick your sources (see [Adapting to your setup](#adapting-to-your-setup)). Nothing to merge into `automations.yaml` or `scripts.yaml`. From 3.7.0, the « Tab5 » integration installed by HACS does the same and updates the files in one click ([ADR-0035](../docs/decisions/0035-hacs-integration-ha-files.md), [guide](../docs/installation/home-assistant-files.md#with-hacs)). Automations and scripts defined in a package are read-only in the HA UI: change the file, deploy.

---

## Files

### `packages/tab5_reglages.yaml` — your choices (since 2026-09-28)
What used to be placeholders, picked in HA's UI (*Settings → Devices & services → Entities*, search « Tab5 · »):
- **Lists** (template selects, the choice kept in an `input_text.tab5_choix_*` that HA restores): « Tab5 · work calendar », « Tab5 · appointments calendar », « Tab5 · birthdays calendar », « Tab5 · public holidays calendar », « Tab5 · school holidays calendar », « Tab5 · phone », « Tab5 · presence sensor », « Tab5 · chat pipeline », and the multiple-choice lists « Tab5 · music players » and « Tab5 · tracked sensors », « Tab5 · fridges », « Tab5 · freezers ». Their names are in English since 2026-10-24 (« Tab5 · work calendar »; « Tab5 · agenda de travail · work calendar » before); `default_entity_id` keeps their entity IDs. State = the chosen entity (or pipeline), or « Not set » (« Aucun » before). A default is picked only when there is no doubt (the only birthdays calendar, the only public-holiday calendar, the only school-holiday calendar, the only phone of the companion app); work calendar, appointments, presence sensor and chat pipeline are never guessed. The text « Tab5 · work event keyword » is typed by hand. The lists are trigger-based (start, template reload, entity added or renamed, choice changed): iterating `states.binary_sensor` in a plain template would re-render it on every sensor change of the house.
- **`sensor.tab5_tablette`**: the tablet, found like the `tab5_connectee` guard (the « HA API Status » sensor of an ESPHome device whose model is `tab5-ha-hmi`); its entities (screen, alarm ringing, restart reason, uptime, wake-word switch, voice satellite, appointment lead time, night switch of the theme) in attributes, whatever the device is called (part of the author's entities carry a `salon_` prefix).
- **Mirrors** for the automations' triggers (a `state:` trigger needs an entity ID written in YAML): `binary_sensor.tab5_presence`, `sensor.tab5_telephone_suivi`, `binary_sensor.tab5_connectee`, `sensor.tab5_demarrage`, `sensor.tab5_rendez_vous_annoncer_avant`, `sensor.tab5_agendas`. Unavailable while nothing is chosen: nothing fires.

### `packages/tab5_push.yaml`
The push automations, the scripts they share, the scripts the Tab5 calls, and the optional-zones answer. They push data to the Tab5 via native ESPHome service calls; blocks sent from more than one automation live once in the `tab5_push_*` scripts. This is the package to start from.

What it pushes:
- **Daily forecast (15 days):** every 10 min, on calendar changes and on (re)connection — serializes 15 × (index, day label, condition, min, max, weekend/holiday flags, work hours) into a `|`/`;`-delimited string sent to `tab5_maj_previsions_jours_bulk`
- **Hourly forecast (10 slots):** two chunks of 5 through `tab5_maj_previsions_heures_bulk` (the screen has two hourly pages)
- **Short-term rain chart:** when the rain code or the bars of `sensor.tab5_pluie_dans_l_heure` (packages/tab5_meteo_sources.yaml) change, by the light push with the rain code (since 3.8 a rain change no longer restarts the full push, which still resends the bars every 10 min) — **9** bars in **one** call (`tab5_maj_pluie_1h_bulk`, payload `idx|intensity;…`, index 0–8 = 0/5/10/…/55 min, intensity = Météo-France label or level 0–4), from the source chosen in HA: Météo-France, OpenWeatherMap or none
- **Current weather / probabilities:** `tab5_maj_meteo_actuelle` (condition, temperature, humidity) and `tab5_maj_probabilites` (UV, frost, snow) — when they change (`tab5_ha_hmi_meteo_push`) and on (re)connection, script `tab5_push_meteo`
- **Normals of the month:** `tab5_maj_normale` (« Normale » page of the Weather popup, ADR-0087) — the payload of `sensor.tab5_normale` (packages/tab5_meteo_sources.yaml), made from the « Écart à la normale » sensor of the Vigie integration (France only; empty without it: no page), pushed by the same script `tab5_push_meteo`, on its change and on (re)connection
- **Climate state:** pushed by the blueprint `tab5_emplacements.yaml` since 3.0 (`tab5_maj_clim`: target, current, mode, preset, fan, swing), on each change and on (re)connection
- **Shutter state:** `tab5_maj_volet_etat` when the helpers change (`tab5_volet_updater`) and on (re)connection, script `tab5_push_volet` — also arms the device-local “Stop” wake word while the shutter moves
- **Info banner:** `tab5_maj_info_texte` (text, colour, dismiss id) — the `@ha|…` code (updates, errors, unavailable entities, weather-warning banner), written by the Tab5 in its language
- **Weather warnings:** `tab5_maj_alerte_meteo_france` (historical name) — one `|`-delimited payload: rain code, overall level, then 11 hazards (the 9 Météo-France ones, fog, forest fire), from `sensor.tab5_vigilance` (Météo-France, Vigie, MeteoAlarm, DWD, CAP Alerts or none)
- **HA alert queue:** `tab5_maj_alertes_ha_bulk` — up to 4 banners in the central rotator (see `packages/tab5_alerts.yaml`)

Also in the package, not a push: **`tab5_screen_presence_wifi`** switches the screen backlight on when the presence sensor detects someone (or the phone comes home) if it is off, and off after **15 min** without presence (or when the phone leaves) if it is on and the alarm is not ringing. With the screen off the firmware pauses LVGL; a touch or a tap on the panel wakes it.

And **`tab5_theme_jour_nuit`** (« Tab5 — day/night theme », 3.6): it keeps the tablet's « Nuit (thème auto) » switch on `sun.sun`, on when the sun sets, off when it rises, and again on each tablet connection and when Home Assistant starts. It only matters while the tablet's « Clair ou sombre » is on « Auto » (light by day, dark at night). To decide yourself (a light sensor, bedtime…), turn this automation off and switch « Nuit (thème auto) » from your own. The switch is found by `sensor.tab5_tablette` (attribute `theme_nuit`): nothing to pick.

Room temperatures, lights, PC, TV, phone and plants do **not** go through this package: since 3.0 the blueprint `tab5_emplacements.yaml` pushes them (`tab5_maj_emplacements`). The tablet no longer subscribes to any entity of your home.

**No periodic re-push of unchanged state (2026-09-26):** current weather, probabilities, climate and shutter used to be re-sent every 10 min on top of their on-change pushes (576 calls a day, each one repainted by the device). The full push now sends them only on (re)connection and when Home Assistant starts (the tablet often reconnects before automations are active, and its `esphome.tab5_connected` is then lost).

**No pauses between pushes (2026-10-01):** the automation sends its blocks one after the other. The `delay: 1s` between blocks dated from July, when a push made about twenty calls in loops; their stated reason (not overwhelming the device's TCP socket alongside the audio stream) was never measured, and with 8 bulk calls they only delayed the screen by 6 s after each reboot. Bulk payloads stay split in blocks: the device rejects one larger than 2048 bytes.

---

**Scripts.** Since 3.0 the Tab5 calls no script for your devices: its commands go to the blueprint (see below). The blueprint still calls `script.tab5_volet_action` (shutter package) and `script.tab5_tv_app` (TV package); the calendar, alarm and dismiss scripts are started by `packages/tab5_evenements.yaml` when the tablet asks (see below). The tablet itself calls no action at all ([ADR-0025](../docs/decisions/0025-events-only.md)).

Also the **push scripts** `tab5_push_alertes` (sections 1, 7 and 7b: Météo-France vigilance, info banner, HA alert rotator — all read from `sensor.tab5_alertes`, `packages/tab5_alerts.yaml`), `tab5_push_meteo` and `tab5_push_volet`. These are called *by the automations*, not by the Tab5: each block exists once instead of being copied into the full push and into its on-change automation.

**Template sensor** (now in `packages/tab5_meteo_sources.yaml`, see below). `Tab5 Rain in the next hour` turns the next-rain forecast into a **code**, `@level,start` (level -1 no data, 0 dry, 1 to 4 light to very heavy, 5 unknown intensity; start = UTC epoch of the rain, 0 if it is already raining). Since lot 4c (2026-09-27), the Tab5 writes the sentence itself, in its own language (« Averses dans 12 mn » / “Showers in 12 min”), and counts the minutes down on its own clock: the sensor only changes with the Météo-France data, no longer every minute. The info banner and the HA alert rotator are sent as codes too (`@ha|…`, `@maj:`, `@indispo:`). **Deploy this package after the lot 4c firmware**: an older firmware would show the codes as they are.

**Optional zones (lot 5, [ADR-0018](../docs/decisions/0018-optional-zones-confirmed-by-ha.md)).** Since 3.0 the blueprint answers the tablet's zones request: an empty slot, or an entity that doesn't exist, disappears from the screen. The pushes of this package follow the same rule: `tab5_push_volet` sends nothing without a shutter. See [Adapt to your home](../docs/installation/adapt-to-your-home.md).

**No more `input_boolean.is_primary_active` guard (3.8).** Every push used to be conditioned on this leftover of a former two-instance setup ([ADR-0008](../docs/decisions/0008-single-ha-instance.md)); stuck `off`, it froze the screen without any error. It is gone, with `force_primary_active_on_boot` and its health guard: nothing gates the pushes any more.

The assistant-reply example (engine → assistant popup) moved to `snippets/tab5_assist_reponse_exemple.yaml`: inside a package it would have been active for everyone.

When the work calendar stops answering, `sensor.tab5_jours_de_travail` (« Tab5 · work days »), written by the full push after each successful read, gives the last known days; a day never read is sent as a work day without hours.

---

### `blueprints/automation/tab5/tab5_emplacements.yaml` — pick your devices (since 3.0)
The Tab5 knows no entity of your home any more ([ADR-0019](../docs/decisions/0019-logical-slots-blueprint.md)): this **blueprint** maps its slots to your entities. Import it (*Settings → Automations & scenes → Blueprints → Import blueprint*, then paste its GitHub URL) or copy it into `config/blueprints/automation/tab5/`, then create **one automation per tablet**. All inputs are optional:
- **rooms 1 to 5** (firmware 3.2 and later, [ADR-0023](../docs/decisions/0023-rooms-generic-tiles.md)): a name and up to five devices each, in the order of the tiles — one room per page of the bottom row (room 1 = home page). Lights, switches, covers and valves, media players, scenes/scripts/buttons, sensors, binary sensors, people and locks, climate. An optional customisation per device: name, icon, behaviour (on only, confirm, read only);
- TV and its remote, phone battery, room temperature and humidity, a second temperature (greenhouse), climate, plants 1-5 (the moisture sensor; conductivity, light, temperature and battery are taken from the same device), work calendar;
- the **3.x setup** of the home page (folded section « Ancien accueil · Former home page »): lights 1-3, PC, shutter. A 3.0/3.1 firmware only uses these; a 3.2 firmware too while room 1 is empty;
- **weather** (optional, since 2026-10-03, [discussion #278](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/discussions/278)): the forecast weather entity, the next-hour rain source and the warnings source. Left empty, nothing changes: the « Tab5 · … » lists of `tab5_meteo_sources` decide, as before. Filled, the automation **writes** its choice into those lists when it is saved and when Home Assistant starts; they stay the only thing the sensors and the pushes read, so the screen follows without any other setting. **The blueprint wins while the field is filled**: a list changed by hand goes back to the blueprint's choice, with a notification; empty the field to choose in the list again. The lists apply to the whole home: with several tablets, fill this section in one automation only;
- **energy** (optional, since 2026-10-04, [ADR-0028](../docs/decisions/0028-solar-energy-popup.md), [discussion #278](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/discussions/278)): the sensors of a solar installation — solar power, solar energy produced (kWh, the meter of HA's Energy dashboard: it gives the day total and the bars), with several inverters or panel strings the other power sensors and meters in « Other solar power » and « Other solar energy produced » (added up: an inverter unavailable at night is skipped, a meter without data for a period counts as 0), grid power (+ import, − export; « Invert » box otherwise, or a second sensor for the export), home consumption (computed if empty), battery level, power (+ charging) and temperature. Left empty, nothing changes. Filled, place one of these sensors in a room (the solar one, for instance): its tile shows its value and opens the **Energy popup** on tap; « Aller à l'écran → Énergie » opens it too. Needs the `tab5_energie` package below. With the panels' **peak power** (kWp, 0 = none), the blueprint also pushes the production as a percentage of it (key `solaire` of `tab5_maj_emplacements`, with every full push, then with the 5-minute measurements if the sensor changed): an icon of the status strip shows it by its colour;
- **cameras** (optional, since 2026-10-09, [ADR-0049](../docs/decisions/0049-cameras-popup.md), [discussion #278](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/discussions/278)): up to sixteen `camera` entities, in the order of the popup's pages, and « Adresse de Home Assistant » (empty by default: the tablet calls `http://<the address Home Assistant connects from>:8123`; fill it with https, another port or a reverse proxy, for instance `https://ha.example.com`). The **Cameras popup** shows a still image of each, refreshed every 5 s while it is open; it opens with « Aller à l'écran → Caméras » or a gesture (« Caméras · Cameras »). No package, no script.

The automation:
- reads the tablet's version (`sw_version` of the device, found by its model): from 3.2.0 it describes the rooms with `tab5_maj_tuiles` (`pR|name;tRT|type|icon|options|complement|name;…`) on (re)connection, on automation reload, when Home Assistant starts and on the zones request, then pushes each tile's state (`tRT|state|value|colour`, in `tab5_maj_emplacements`). Below 3.2.0, or with an unreadable version, it never calls `tab5_maj_tuiles` (a missing action is an error `continue_on_error` does not catch);
- pushes the 3.x slots with `tab5_maj_emplacements` (`key|state|value;…`): all of them on (re)connection and when Home Assistant starts, lights, PC and TV on each visible change, measurements (and sensors placed in a room) grouped every 5 minutes; the climate with `tab5_maj_clim`, and a shutter that reports its travel with `tab5_maj_volet_etat`;
- runs the screen's commands (`esphome.tab5_action` events: toggle, brightness, colour, setpoint, HVAC mode, TV keys and apps, shutter…): a 3.x slot on the chosen entity, a tile (`tRT`) or a room (`pR`, « Tout éteindre ») according to the domain of the tile's entity — never on an entity that no tile holds. Events need no « allow the device to perform Home Assistant actions » option;
- answers the zones request (`esphome.tab5_zones`, [ADR-0018](../docs/decisions/0018-optional-zones-confirmed-by-ha.md)): an empty slot, or an entity that doesn't exist, disappears from the screen;
- answers the Energy popup (`esphome.tab5_energie`, the view shown): starts `script.tab5_energie` with the sensors of its « Energy » section, or answers « no sensor chosen » when the section is empty.
- answers the Cameras popup (`esphome.tab5_cameras`): `tab5_maj_cameras` with the address and, for each camera of its « Cameras » section that has one, its name, its `entity_picture` (the URL with the token of the moment), its area (`area_name`, ADR-0057) and, when it is `unavailable`, since when; an empty list when the section is empty.
- answers the Temperature popup (`esphome.tab5_historique`, the temperature and the view shown, [ADR-0032](../docs/decisions/0032-temperature-history-popup.md)): starts `script.tab5_historique` with the sensor of that slot, its humidity sensor if any ([ADR-0047](../docs/decisions/0047-room-climate-chart.md)) and the box « La seconde température est dehors · The second temperature is outdoors ».

No placeholder: the file is generic. Changing a device (or the weather) is an edit of the automation in HA's UI — no flash, no restart. The block between `# >>> icones` and `# <<< icones` (the icon palette) is written by `tools/gen_tuiles_icones.py`; the room and row triggers (`# >>> déclencheurs des pièces`, `# >>> déclencheurs de la rangée`) by `tools/gen_blueprint_emplacements.py`.

### `packages/tab5_evenements.yaml` — the tablet's requests (events only)
Since [ADR-0025](../docs/decisions/0025-events-only.md) the firmware never calls a Home Assistant action: the « Allow the device to perform Home Assistant actions » option is no longer needed. The tablet sends `esphome.tab5_*` events, and this package's single automation (`tab5_evenements`, `mode: parallel`) turns each one into a **fixed** action, for a device of model `tab5-ha-hmi` only, on that tablet's own entities (found with `device_entities`, no entity to configure):

| Event (data) | Action |
|---|---|
| `tab5_reveil_annonce` | `script.tab5_reveil_annonce` (below) |
| `tab5_annonce` (`message`) | `assist_satellite.announce` on the tablet's satellite (appointments, « Volet arrêté ») |
| `tab5_calendrier_mois` (`annee`, `mois`), `tab5_calendrier_jour` (`date`) | `script.tab5_calendrier_mois` / `_jour` (below) |
| `tab5_alerte_lue` (`alert_id`) | `script.tab5_dismiss_alert` (below) |
| `tab5_voix_stop` | `media_player.media_stop` on the tablet's player |
| `tab5_mode_assistant` (`option`) | `select.select_option` on the tablet's pipeline select, only if the option exists |
| `tab5_maj_ecran` | « MAJ Écran »: `automation.trigger` of the full push (found by its id, `tab5_ha_hmi_updater`) |
| `tab5_recharger_automatisations` | `automation.reload` |
| `tab5_redemarrage_ha_confirme` | `homeassistant.restart` — sent only by « Confirmer » on the tablet's confirmation screen |

No action name or entity comes from the event itself. A missing script (package not installed) or option is skipped silently. **Deploy it before a firmware newer than 3.1**; with 3.1 or older (which still calls actions) it simply waits. See [Upgrading from 3.1](../docs/installation/updates.md#upgrading-from-31). No placeholder: the file is generic.

### `packages/tab5_meteo_sources.yaml`
Weather adapters (lot 4c-2, 2026-09-27). Two selects pick the source **in Home Assistant, without YAML**: « Tab5 · next-hour rain source » (Météo-France / Vigie / OpenWeatherMap / Buienradar / DWD / Met.no / Open-Meteo / Aucune) and « Tab5 · weather warnings source » (Météo-France / Vigie / MeteoAlarm / DWD / CAP Alerts / Aucune). Two normalized sensors turn any source into what the Tab5 reads, and the pushes only read them:
- `sensor.tab5_pluie_dans_l_heure`: state = rain code `@level,start`, attribute `barres` = the 9 bars. It is a trigger-based template: it runs `openweathermap.get_minute_forecast` (minute series in mm/h, read from the integration's cache — no extra API call) or, since 2026-09-29, `rest_command.tab5_pluie` of the same package for five keyless services queried at `zone.home` rounded to 0.01° (radars Buienradar, DWD through Bright Sky, Met.no Nowcast; the Open-Meteo model in 15-min steps; since 2026-11-22 Vigie, Météo-France's PIAF nowcast in mainland France and the Open-Meteo model elsewhere), only while chosen — and Vigie when the select is left on Météo-France (its default) without a Météo-France rain sensor (Open-Meteo from 2026-10-02, a user outside France, to 2026-11-24, [ADR-0084](../docs/decisions/0084-vigie-default-rain-source.md)): the sensor reads its own `source` variable, never the select, and its `source` attribute shows the source really used (« Open-Meteo » when Vigie gave nothing and Home Assistant asked Open-Meteo directly, [ADR-0085](../docs/decisions/0085-vigie-rain-open-meteo-fallback.md)). Every answer is turned into one series (start, length, mm/h) that the state and bars read. Thresholds: < 0.1 dry, < 2.5 light, < 7.6 moderate, < 50 heavy, then very heavy;
- `sensor.tab5_vigilance`: state = overall level (Vert / Jaune / Orange / Rouge; `unknown` while the chosen source does not answer: Météo-France or MeteoAlarm sensor unavailable, the first DWD region or every CAP Alerts entity unavailable, or Vigie silent, or no certain sensor for the chosen Météo-France city; « no warning » from a source that answers stays Vert), attribute `phenomenes` = 11 levels. Météo-France's level is read in both its wordings (`green` / `yellow` / `orange` / `red` since Home Assistant 2026.12, French before). MeteoAlarm codes are mapped to the Tab5 slots (wind, snow-ice, thunderstorms, fog, heat, cold, coastal and marine, forest fire, avalanches, rain, flooding); it exposes one alert at a time. DWD (2026-09-29: every warning of the region, pre-warnings left out by their `urgency`, since the entity IDs follow HA's language) and CAP Alerts (HACS, one entity per alert; slot from the MeteoAlarm hazard type or the icon the integration derives) go through the macro `tab5_vigilance` of `custom_templates/tab5_vigilance.jinja`, imported inside their branch only: warnings in force or starting within 24 h, overall level = the highest. Vigie (2026-11-23, the `vigie` integration of [Axellum/vigie-api](https://github.com/Axellum/vigie-api)) goes through the same macro: the state of its « maximum level » sensor and its `by_phenomenon` attribute (wind, flood, thunderstorm, rain, snow-ice, cold, coastal, heat, avalanche, fog, fire each in their Tab5 slot; `other` only raises the overall level); the warnings counted are Vigie's own (in force or announced).

- **Forecast source** (lot 4c-3): the select « Tab5 · forecast source » lists the `weather.*` entities (choice kept in `input_text.tab5_meteo_previsions`; empty or gone: the Météo-France city, otherwise the first weather entity). The three choices can also be made in the blueprint's « Weather » section, which then writes them into these lists (see the blueprint above); since 2026-11-30 this section also sets the weather-warning alert threshold (« Tab5 · alerts: weather warnings from ») and seven sensors otherwise found automatically, written into the « Tab5 · chosen … » texts (UV index, freeze chance, snow chance, gap to normal, weather warnings, Météo-France rain, rain zone), which `sensor.tab5_sources_meteo` reads before its own detection (attribute `choisis`; a removed or mistyped entity falls back to the detection). The providers' entities are found by `sensor.tab5_sources_meteo` (trigger-based): the Météo-France sensors on the same device as the city (rain, warnings and UV by their content; frost and snow by their name, English before Home Assistant 2026.12, English or French on a newer installation), the OpenWeatherMap weather, the MeteoAlarm binary sensor (by its attribution), the DWD and CAP Alerts sensors (attributes `dwd` and `cap`: the integration's sensors, otherwise recognized by their attributes), Vigie's « maximum level » sensor (attribute `vigie`: on the device of the chosen weather entity if it is Vigie's, otherwise of the first watched place; recognized by its options `none` / `yellow` / `orange` / `red`, never by its entity ID, which follows HA's language). `sensor.tab5_meteo` gives its condition (state) and `temperature`, `humidite`, `uv`, `gel`, `neige`, plus what the entity supports (`type_jours` = daily, twice_daily or hourly; `heures_ok`). The full push asks only for supported types and groups twice-daily or hourly forecasts by date.

OpenWeatherMap (forecasts and rain) was tried on the author's installation on 2026-09-27; the MeteoAlarm branch and the twice-daily/hourly grouping were tested with simulated data in Home Assistant's template engine only. DWD was added to the author's installation on 2026-09-29 (a day without warnings); its warnings and CAP Alerts were tested with simulated data (template engine, fresh-install CI). Vigie: the sensor was found on the author's installation on 2026-11-23 (a day without warnings, Home Assistant's template engine); its warnings were tested with simulated data (template engine, fresh-install CI). Setup: [weather providers](../docs/installation/weather.md).

### `packages/tab5_health.yaml`
Health-monitoring package: six guard automations that alert when the push pipeline silently degrades, or when the tablet runs low on its battery, and three sensors that keep long-term reliability statistics. Because the Tab5 is push-only (see `docs/decisions/0001-push-only-zero-polling.md`), a stale screen raises no error on its own — these automations are the HA-side safety net.

What it watches:
- **A new boot time on `Tab5 Uptime`** (a timestamp, published once per boot since 26/09/2026) — unexpected device reboot (brownout, firmware crash, power cut); a plain Wi-Fi drop without reboot comes back with the same boot time and does *not* trigger it
- **`HA API Status` off/unavailable for more than 2 min** — device unreachable, every push fails during the outage
- **A Tab5 automation logs « Error rendering »** — a push action failed to render its template and `continue_on_error` skipped it silently (real incident, 18/09/2026: Météo-France dropped `templow` from the 15th day). Requires `system_log: fire_event: true` in `configuration.yaml` (restart needed) — without it the guard loads but never fires. Exclude `system_log_event` from the recorder. At most one notification per hour while the error repeats
- **The boot and outage journal sent by the Tab5** (`esphome.tab5_journal`, since 26/09/2026) — the firmware (`Tab5/ecran/tab5_journal.cpp`) keeps its errors, and its warnings while HA is not connected, in memory that survives software resets and crashes (plus an NVS copy once Wi-Fi has been missing for 90 s, for power cuts), and sends them when HA reconnects for: an abnormal reset or a crash report (ESPHome's: PC and backtrace of both cores), Wi-Fi missing for 90 s or more (the Wi-Fi co-processor link, or the router), a boot that never reached HA, an error (ESPHome or ESP-IDF, including the ESP-Hosted driver) after HA connected, or HA reached more than 90 s after boot. Lines logged before the first HA connection are context only: a normal boot sends nothing, and neither does HA being away while Wi-Fi is up. Persistent notification every time; phone push only when `grave` (abnormal reset, crash, or Wi-Fi missing 90 s). No `system_log` prerequisite
- **Home Assistant files older than the firmware** (since 2026-09-29) — `sensor.tab5_version_des_fichiers_ha` holds the release of the archive these files came from (« dépôt » when copied from the repository: never compared); `binary_sensor.tab5_fichiers_ha_en_retard` turns on when the tablet runs a newer X.Y (major or minor: a patch release alone does not count, it may ask for a single file). Persistent notification only, removed once the versions meet
- **A low battery, sent by the Tab5** (`esphome.tab5_batterie_faible`, since 2026-10-08) — while the tablet runs on its battery, the firmware sends the event when the level drops below 20 %, then below 10 % (once per threshold, re-armed at 30 % or when charging resumes), with `niveau` (level in %) and `seuil` (« 20 » or « 10 »). Persistent notification (the 10 % one replaces the 20 % one) and phone push, in French: « Tab5 : batterie faible » or « batterie presque vide », with the level
- **A charger safety cut-off, sent by the Tab5** (`esphome.tab5_securite_chargeur`, since 2026-10-16) — the firmware switches its battery charger off when the CPU is too hot (55 °C), when the voltage rises above a full 2S battery (8.45 V) or when no charging current flows for 30 s (charging into nothing, without a battery), with `cause` (« thermique », « tension », « courant »), `mesure` (°C, V or A) and `verrouille` (« oui »: second cut-off within an hour, charger locked until the tablet restarts). Persistent notification and phone push, in French: « Tab5 : chargeur coupé par sécurité », with the reason. The `Tab5 Sécurité chargeur` entity stays on while a lock is set

Long-term reliability statistics (since 2026-10-09): the recorder keeps states for a few days only, and `Tab5 Uptime` (a timestamp) and the reset reason (a text) have no statistics. Three trigger-based sensors with a `state_class` fill the gap; HA keeps their long-term statistics with no time limit:
- `sensor.tab5_redemarrages` « Tab5 · restarts » (`total_increasing`) — +1 on each `tab5_sante_redemarrage` event, fired by the unexpected-reboot guard for every restart it recognizes, requested or not (a Wi-Fi drop without reboot, a HA restart or the tablet's arrival in HA never reach that point)
- `sensor.tab5_redemarrages_inattendus` « Tab5 · unexpected restarts » (`total_increasing`) — the same event when the guard classifies the restart as unexpected (the very variable that decides its notification: no copied logic)
- `sensor.tab5_fonctionnement_continu` « Tab5 · continuous uptime » (`duration`, `measurement`, hours) — time since the last boot, every 15 min and when the boot time changes; unavailable while the tablet is

Both counters restore their state after a HA restart (trigger-based template sensors) and add 0 on HA start and template reload; if a restored value were ever missing, `total_increasing` reads the drop as a meter reset and the statistics sum keeps growing.

Design notes:
- The guards notify through one script, `script.tab5_health_notify` (persistent notification + `notify.notify`), so the channels are adapted in a single place; each channel carries `continue_on_error: true` so one failing channel doesn't block the other
- No template uses raw `now()` — detection relies on trigger `for:` windows and `trigger.from_state` / `trigger.to_state`; the run time reads the instant of its own trigger (`trigger.now`, `trigger.to_state.last_updated`)
- Numeric comparisons use `| float(0)` defaults (boot safety)

It's a self-contained HA *package*; enable packages in `configuration.yaml` first:

```yaml
homeassistant:
  packages: !include_dir_named packages
```

Only `notify.notify` may need adapting (the notification channel). The tablet's entities are no longer named in the file: the guards read the mirrors `sensor.tab5_demarrage` and `binary_sensor.tab5_connectee` (`packages/tab5_reglages.yaml`); the arrival of a new tablet is not taken for a reboot.

---

### `packages/tab5_calendar.yaml`
Backend of the firmware's **calendar popup** (long press on the clock). Two scripts requested *by the device* (events `esphome.tab5_calendrier_mois` / `_jour`, started by `packages/tab5_evenements.yaml`), both `mode: queued` (`max: 10`; until 2026-09-28 `restart`, which let only one of the three requests the tablet sends in a row — the shown month and its neighbours — get an answer):

- **`tab5_calendrier_mois`** (`annee`, `mois`) — reads the four calendars chosen in the « Tab5 · … calendar » lists (work, public holidays, appointments, birthdays; one left on « Not set » is skipped) over the requested month and pushes back `esphome.<device>_tab5_maj_calendrier_mois`: a 62-hex-char string (2 per day — bits: work / public holiday / school holiday / appointment / birthday) plus 31 `|`-separated work-hour fields and a `details` field (day-detail lines, `~`-separated — required by the firmware since the 25/07/2026 schema, sent empty here)
- **`tab5_calendrier_jour`** (`date`) — builds the day-detail lines (`type|text;...`, max 6) and pushes `esphome.<device>_tab5_maj_calendrier_jour`

School holidays come from the calendar chosen in « Tab5 · school holidays calendar » (every event of it; in France, the ministry's ICS file of your zone through the Remote Calendar integration, see [docs/installation.md](../docs/installation/home-assistant-files.md)); until 2026-09-29 they came from a static Zone A table. Work events are those whose title holds a word of « Tab5 · work event keyword » (any case; empty = all of the work calendar). The Google public-holidays calendar mixes real holidays with civil observances, hence the `feries_connus` whitelist; a calendar of the Holiday integration holds only public holidays, all taken. Same package install as above.

The four Jinja macros shared by its templates (`ev_start`, `ev_end`, `ev_summary`, `couvre` — one normalisation of a `calendar.get_events` event, all-day or timed) live in `custom_templates/tab5_calendar.jinja`. Deploy that file to HA's `config/custom_templates/` and call `homeassistant.reload_custom_templates` (or restart) **before** loading the package: without it both scripts fail at their import line.

---

### `packages/tab5_energie.yaml` — the Energy popup (optional)
Backend of the firmware's **Energy popup** ([ADR-0028](../docs/decisions/0028-solar-energy-popup.md)). One script, `tab5_energie` (`mode: restart`), started by the blueprint when the tablet opens the popup or changes its view, with the sensors of the blueprint's « Energy » section. It pushes:
- the history of the view shown (`tab5_maj_energie_historique`): the solar production of each hour of today, of the last 30 days or of the last 12 months, in kWh, read from the **recorder's statistics** (`recorder.get_statistics`; no helper, no extra database write; while the popup stays open, asked again at most every 5 minutes, since 3.8). The produced-energy sensor must have statistics (`state_class` `total_increasing` or `total`, as for the Energy dashboard); without it, no chart, the cards fill the popup;
- the live values (`tab5_maj_energie`): solar, home, grid, battery and today's production, again at each change of a chosen sensor (every 5 s at most), as long as the tablet's « Écran courant » says « Énergie » (15 minutes at most).

Nothing is pushed while the popup is closed. Without this package, the popup waits (« En attente de Home Assistant »). With two tablets opening it at the same time, the last request wins.

---

### `packages/tab5_voitures.yaml` — analysis of the cars' charges (optional, not pushed to the tablet yet)
The calculations for **one or two electric cars** in the Energy popup ([ADR-0074](../docs/decisions/0074-car-charges-analysis.md)). Home Assistant's Tesla integrations (Tesla Fleet, Teslemetry) give the battery, the charger power and the energy added to the current charge — not the list of charges, the share of the sun in a charge, the kWh per hour or the month: this package computes them from the **recorder's statistics**, like the Energy popup. One script, `tab5_voitures_analyse` (`mode: queued`), that **reads and answers**: it pushes nothing to the tablet (a later lot does), calls nothing of the car's integration and so never wakes the car. No entity is created.

Fields: `capteurs` (a dictionary, as for `tab5_energie`: `solaires` the solar power sensors, `maison` the home power sensor, `maison_inclut_voitures` true by default — your home sensor counts the cars' charge, for instance because the charger is on the house meter —, `voitures` one or two cars: `rang` « 1 » / « 2 », `nom`, `puissance_charge`, `odometre` optional, `energie_ajoutee` optional and not used) and `jour` (`YYYY-MM-DD`, today by default). To try it by hand: *Developer tools → Actions → `script.tab5_voitures_analyse`*, which shows the response. The charger power may be in W or kW (the script asks the recorder for W).

The response, strings in the formats the tablet's services will take: `charges`, `charges_1`, `charges_2` (up to 6 lines `rank|day|time|minutes|kWh|sun %` separated by `;`, newest first: both cars together, then each), `jour_debut` and `jour_1`, `jour_2` (24 kWh, one per local hour of the day, empty = no row for the car that hour), `bilan_debut` and `bilan` (the month: per car kWh, sun %, km, kWh/100 km, kWh taken from the grid; then the cars' part of the home), `trajets_1`, `trajets_2` (the « Trajets » page of the Voitures popup, [ADR-0083](../docs/decisions/0083-cars-popup-trips-page.md), empty without an odometer: `start|odometer km|km of the month|kWh/100 km|7 km per day|7 kWh per day`, days oldest first, the last one today, an empty number = no reading — a day without a row is never « 0 km »; the days come from the recorder's daily statistics of the odometer, in km whatever the unit of the sensor), `precision`.

**How it counts.** A car *charges* in a slot when its mean power is above **100 W**; slots at most **30 minutes** apart are one charge (a data hole or a pause under a cloud does not cut it). The sun available to the cars in a slot is the solar power minus the home power without the cars (never below 0), shared between the cars charging together; a charge's share is the sun's energy over its energy. No solar sensor chosen: empty; no home sensor or no row for it during the charge: `nan` (« -- » on the tablet). kWh/100 km is the energy charged over the kilometres of the month (odometer, only above 20 km): an **approximation**, not the car's consumption.

**Precision, by the statistics Home Assistant still has** (`precision` in the response):

| Statistics found | Start and end of a charge | Duration | kWh | Share of the sun |
|---|---|---|---|---|
| 5-minute rows (the last `purge_keep_days` days, 10 by default) | to 5 minutes | to 5 minutes | exact | slot by slot |
| hourly rows only (older charges, or a short `purge_keep_days`) | rounded down to the hour | whole hours touched, up to 2 h too long | exact | from hourly means: a short cloud disappears, the share tends to be higher |
| both (a charge across the limit) | each part as above | | exact | |

Limits: the charger power is not what the grid supplies (charging losses); a home battery is not counted as sun; a charge away from home that the car reports is listed, with a meaningless sun share; the calculation walks thousands of rows (0.3 s for 10 000 on a PC, not measured on a Raspberry Pi): call it when the popup opens, then at most every 5 minutes. The car's sensors need statistics (`state_class` `measurement` for the power, `total_increasing` for the odometer); the odometer and the tyre pressures are **disabled by default** in the Tesla integrations, and a sleeping car can leave its sensors unavailable (no row: a hole). **Not verified on a real Home Assistant nor with a real car.**

---

### `packages/tab5_historique.yaml` — the Temperature popup
Backend of the firmware's **Temperature popup** ([ADR-0032](../docs/decisions/0032-temperature-history-popup.md)), opened by a long press on one of the two home-screen temperatures. One script, `tab5_historique` (`mode: parallel`), started by the blueprint with the sensor of that slot; it pushes `tab5_maj_historique` **once** per request:
- the curve of the view shown: mean, minimum and maximum of each hour (24 h), of each 3 hours (7 days) or of each day (30 days), read from the **recorder's long-term statistics** (`recorder.get_statistics`; no helper, no extra database write). The sensor needs a `state_class` (thermometers have `measurement`); without one, the popup says « Aucun historique »;
- for the second temperature, the forecast of the weather entity used by the tablet (`sensor.tab5_meteo`, `weather.get_forecasts`): hour by hour when it provides it, day by day otherwise and for 30 days;
- with a humidity sensor for that slot (« Salon — humidité », or the room's « Humidité de la pièce »; [ADR-0047](../docs/decisions/0047-room-climate-chart.md)), its curve from the same statistics, drawn with the temperature. That sensor needs a `state_class` too; without one the popup shows the temperature alone.

Nothing is pushed while the popup is closed. Without this package, the popup waits (« En attente de Home Assistant »).

---

### `packages/tab5_lecteur.yaml` — the Music popup
Backend of the firmware's **Music popup** ([ADR-0050](../docs/decisions/0050-music-player.md)): a music player for any `media_player` (Apple TV, TV, Freebox, speaker, the tablet itself…). The players offered are those chosen in the list « Tab5 · music players » (`tab5_reglages.yaml`, six at most; each pick adds or removes one). The player shown is the one picked on the tablet (a chip, or the long press of a `med` tile through the blueprint), otherwise the first of the list that plays; a listed player that starts playing is shown when the current one does not play.
- `script.tab5_lecteur_pousser` (`mode: restart`, a 0.4 s wait so a burst of changes leaves once) pushes `tab5_maj_lecteur`: the list, then the shown player — title, artist, album, app, position (advanced up to the send; the tablet advances it while playing, HA does not push every second), duration, volume, mute, shuffle, repeat, the commands it supports (`supported_features`) and its `entity_picture`. Pushed when the shown player changes, when the list changes, when the tablet connects and when the popup opens.
- `script.tab5_lecteur_commande`, run by `tab5_evenements.yaml` on `esphome.tab5_lecteur`: play / pause, previous, next, shuffle, repeat, mute, volume, seek, turn on, choose a player. It only acts on a player of the list (by its index) or on the shown one: no action or entity name comes from the event.
- The cover is downloaded by the tablet from Home Assistant over **http** (the address of HA the tablet sees, port 8123): a Home Assistant served only in https sends no cover, the music note shows instead.

Without this package, the popup waits (« En attente de Home Assistant ») and the « now playing » bar never shows.

---

### `packages/tab5_musique.yaml` — music in every room (Rooms and Library pages)
Backend of the **Rooms** and **Library** pages of the Music popup ([ADR-0067](../docs/decisions/0067-hifi-music-assistant.md)), from the smallest home to the largest, nothing to set. **Music Assistant is optional**: when its integration (`music_assistant`) is there, the rooms are its players (eight at most, sorted by name) and the Library, the queue and the transfer are offered; without it, the rooms are the players of the list « Tab5 · music players » (six) and there is no Library. Music Assistant's `config_entry_id` is found, never written.
- One list of rooms, in `custom_templates/tab5_musique.jinja` (`tab5_musique_entites()`), read by the push and by the commands: an index is the same room on both sides. Deploy that file and call `homeassistant.reload_custom_templates` **before** loading the package (like `tab5_tablette.jinja`).
- `script.tab5_musique_pieces_pousser` (`mode: restart`, 1 s wait) pushes `tab5_maj_musique_pieces`: per room its name, kind (TV, speaker, screen, group), state, volume, mute, group leader, what it can do and the title playing; and the context (Music Assistant there, the shown player — `sensor.tab5_lecteur_montre` of `tab5_lecteur.yaml` —, the size of its queue and the next item, by `music_assistant.get_queue`). Pushed when the mirror `sensor.tab5_musique_signature` changes, when a tablet connects and when the pages open.
- `script.tab5_musique_commande`, run by `tab5_evenements.yaml` on `esphome.tab5_musique`: browse the library (`music_assistant.get_library`: favourites of every kind, playlists, albums, artists, radios, podcasts, ten per page), open an artist / album / playlist / podcast (`media_player.browse_media` of a Music Assistant player), play now / next / at the end / in radio mode (`music_assistant.play_media`), show a room on « Lecture » (`script.tab5_lecteur_montrer`), group / ungroup (`media_player.join` / `unjoin`, « Tout ici » / « Tout séparer »), send the music to a room (`music_assistant.transfer_queue`), volume, mute, power, sources. Lists go back to the tablet that asked, through `script.tab5_musique_liste_envoyer` (`tab5_maj_musique_liste`). Only a room of the list (its index) or the shown player is touched; a reference is accepted only as a Music Assistant URI (`^[a-z0-9_-]+://[^|;\s]+$`); every action has `continue_on_error`.
- **Recent** (`sensor.tab5_musique_recente`): Home Assistant cannot ask Music Assistant what it played (its `last_played` order does not follow radios, and its own API needs a token), so the package keeps the last 20 items it saw playing on a Music Assistant player, restored at start.
- Covers are asked small (Music Assistant's image proxy at `size=160`, Google images at `=w160-h160`); a missing cover is normal (many radio logos fail upstream).
- The room names are the players' names in Home Assistant: rename an entity for a shorter card.

Without this package (or with a firmware older than this contract), there is no Rooms or Library page; the Music popup of `tab5_lecteur.yaml` works as before.

---

### `packages/tab5_suivi.yaml` — the Tracking popup
Backend of the firmware's **Tracking popup** and of the « capteur » content left of the clock ([ADR-0054](../docs/decisions/0054-tracked-sensors.md)): any numeric sensor you want to follow (a share price, a temperature, a power…). The sensors are those chosen in the list « Tab5 · tracked sensors » (`tab5_reglages.yaml`, six at most, only sensors with `state_class: measurement`; each pick adds or removes one; the first one is the one shown left of the clock).
- `script.tab5_suivi_pousser` (`mode: restart`) reads `recorder.get_statistics` (hourly means of the last 24 hours, in UTC) and pushes `tab5_maj_suivi`: per sensor its name, value, unit, change (the entity's `change_pct` when it has one, otherwise the difference since the first hour) and the curve scaled 0–100. No entity ID reaches the tablet.
- Automation `tab5_suivi`: on a change of a tracked sensor (the mirror « Tab5 · tracked sensors signature »), pushes at once, then waits five minutes and pushes again only if something changed meanwhile — at most one push every five minutes. Automation `tab5_suivi_immediat`: at once when the list changes, when the tablet connects, on « MAJ Écran », at HA start and every hour (the curve moves on).

Without this package, the popup and the card left of the clock wait (« En attente de Home Assistant »).

---

### `packages/tab5_llm.yaml` — a local AI server (optional settings)
Sensors for a local inference server — **Ollama**, **llama.cpp** (`llama-server`) or **LM Studio** — with no firmware change ([guide](../docs/serveur-ia.md)). Pick the server in « Tab5 · AI server type » (« None » by default: no request at all) and type its address in « Tab5 · AI server address » (`http://host:port`).
- `sensor.tab5_serveur_ia_releve` (trigger-based, every 30 s, only when a server is chosen) calls `rest_command.tab5_serveur_ia` (GET, 5 s at most): Ollama `/api/ps`; llama.cpp `/health`, `/props`, `/metrics` (with `--metrics`), `/slots`; LM Studio `/api/v1/models` (0.4 and later). State `aucun` / `ok` / `chargement` / `hors_ligne` / `erreur`, the reason in the `raison` attribute.
- Visible sensors: `binary_sensor.tab5_serveur_ia_en_ligne`, `sensor.tab5_serveur_ia_modele` (loaded models), and three with `state_class: measurement`, offered in « Tab5 · tracked sensors »: `sensor.tab5_serveur_ia_vram` (GiB, Ollama), `sensor.tab5_serveur_ia_vitesse` (tokens/s, llama.cpp with `--metrics`), `sensor.tab5_serveur_ia_requetes` (llama.cpp). A value the server does not give is unavailable, never invented (Ollama has no global tokens/s counter).
- Hardware (GPU temperature and VRAM, RAM, power): not here; use the Glances or System Monitor integration and pick its sensors in « Tab5 · tracked sensors ».
- **Actions of the AI server popup** ([ADR-0060](../docs/decisions/0060-ai-server-actions.md)): `sensor.tab5_serveur_ia_actions` says which buttons the tablet shows, active or greyed — unload the model (Ollama: `POST /api/generate` with `keep_alive: 0` per loaded model; LM Studio: `POST /api/v1/models/unload` per instance; llama.cpp: none), wake the PC (`wake_on_lan.send_magic_packet` on « Tab5 · AI server MAC address », empty by default), restart the service (the script or button picked in « Tab5 · AI server, restart », « Not set » by default). `script.tab5_serveur_ia_action` (mode `single`, one action every 5 s at most) runs only an action offered at that moment; the tablet asks it by the `esphome.tab5_serveur_ia_action` event (`tab5_evenements.yaml`). The empty `wake_on_lan:` key loads the Wake on LAN integration; one already in `configuration.yaml` is no duplicate.

---

### `packages/tab5_serveur_ia.yaml` — the AI server popup
Backend of the firmware's **AI server popup** ([ADR-0059](../docs/decisions/0059-local-llm-server-popup.md)): a live view of one local LLM server. The package talks to no server: it reads the sensors picked in ten lists « Tab5 · AI server, … » (state, model, tokens/s, requests running, requests queued, VRAM used, VRAM total, GPU temperature, RAM, power; one choice each, « Not set » by default, never guessed; each list offers only the sensors that fit). They can come from `tab5_llm.yaml` above, Glances, System Monitor, a metered plug…
- `sensor.tab5_poussee_serveur_ia` (state = how many lists are set) assembles the payload in its `payload` attribute: units converted (data units to GiB written « Go », °F to °C, kW to W), values rounded so that measurement noise does not push, the VRAM percentage computed, the GPU temperature level from **two thresholds in one place** (80 and 90 °C, cautious values not verified per GPU). With no `requests queued` sensor, the `en_attente` attribute of the running-requests sensor is used (the shape of `tab5_llm.yaml`).
- Automation `tab5_serveur_ia` (mode `single`): pushes `tab5_maj_serveur_ia` on a change of the payload, **two seconds apart at least**, again after the wait if it changed meanwhile. Automation `tab5_serveur_ia_immediat`: at once when a list changes, when the tablet connects, on « MAJ Écran » and at HA start. `script.tab5_serveur_ia_pousser` pushes only when the tablet is connected.
- The payload attribute writes a recorder row on each change: exclude `sensor.tab5_poussee_serveur_ia` from the recorder if the database size matters.

Without this package, the popup waits (« En attente de Home Assistant ») and the navigation wheel does not offer it.

---

### `packages/tab5_froid.yaml` — fridges and freezers
Backend of the firmware's **Fridges and freezers popup**, of its central-card alerts and of the icon that blinks on the clock ([ADR-0055](../docs/decisions/0055-fridge-freezer-monitoring.md)). The appliances are the temperature sensors chosen in the lists « Tab5 · fridges » and « Tab5 · freezers » (`packages/tab5_reglages.yaml`, four at most in all, only sensors with `state_class: measurement`; never guessed).
- `script.tab5_froid_calculer` (`mode: queued`) is where Home Assistant decides: **thresholds in one place**, the `seuils` variable at the top of the script (fridge 0 to 5 °C; attention when the 15-minute mean leaves it; serious above 8 °C for 30 min or at 10 °C; freezer -18 °C at most, attention above -15 °C, serious above -12 °C for 30 min or at -10 °C; a rise of 2 / 4 °C since the lowest of the last 30 minutes is « door open? », still there after 20 minutes without cooling down « door not closed »; no reading for 30 minutes « sensor silent »). It reads `recorder.get_statistics` (5-minute and hourly), keeps the state in `sensor.tab5_froid` (a trigger-based template sensor, restored at restart, updated by the `tab5_froid_bilan` event) and pushes `tab5_maj_froid` when the tablet is connected.
- Automation `tab5_froid`: on a change of a sensor (the mirror « Tab5 · cold storage signature »), computes at once, then at most once a minute. Automation `tab5_froid_immediat`: every five minutes, when a list changes, when the tablet connects, on « MAJ Écran » and at HA start.
- Alerts: the source « froid » of `custom_templates/tab5_alertes.jinja` (Orange at attention, Red when serious), subscription « Tab5 · alerts: fridges and freezers ».

Without this package, the popup waits (« En attente de Home Assistant ») and the icon never shows.

---

### `packages/tab5_reveil.yaml`
What Home Assistant adds to the firmware's **alarm clock** — and nothing more. **The alarm itself does not depend on this file**: the device computes its ring time from the SNTP clock and the work hours it already caches, and rings a locally synthesised melody. Stop HA and the alarm still goes off; only the spoken briefing and the appointment reminders go missing. Never move the decision to ring in here.

- **`tab5_rdv_prochains`** — pushes the next 24 h of *timed* appointments to `esphome.<device>_tab5_maj_rdv_prochains` as `epoch|title~epoch|title~…` (8 max). Work events are excluded: their hours already drive the alarm time, and they are not appointments. **The device runs the countdown itself**, so an HA outage between the push and the deadline misses nothing.
- **`tab5_reveil_annonce`** — the spoken morning briefing (time, today's shift, next appointment, temperature) in the screen's language (select « Langue »: French, English, German, Dutch, Spanish, Italian or Turkish), requested *by the firmware* (event `esphome.tab5_reveil_annonce`, through `packages/tab5_evenements.yaml`) when `switch.tab5_alarm_tts` is on, and only on the first ring — not on snoozes.
- **automation `tab5_rdv_push`** — keeps the list fresh: every 5 min, on calendar changes, on `esphome.tab5_connected` (otherwise the list stays empty after a device reboot), and when the lead time changes.

The calendars are the lists « Tab5 · appointments calendar » and « Tab5 · work calendar »; the satellite that speaks is the detected tablet's. Nothing to edit. **The alarm time comes from the work calendar** (pushed with the daily forecast): left on « Not set », every day is a rest day. Same package install as above.

---

### `packages/tab5_alerts.yaml`
Backend of the **HA alerts** — panels 4 to 7 of the central rotating card, and the weather warning of the info banner. The « Tab5 Alerts » sensor (`sensor.tab5_alertes`; logic in `custom_templates/tab5_alertes.jinja`, rules at the top of that file, tested by `tests/test_alertes_ha.py`) follows four sources: updates (`update.*` on; Home Assistant Core, Supervisor and OS in red), `problem` binary sensors, entities unavailable for 10 minutes (one alert, with their count) and the weather warning (yellow and up). Its state is the number of alerts to read; its attributes are the memory: alerts in progress (`suivi`), alerts read (`lues`) and the last 30 alerts (`historique`: appeared, read, ended).

An alert is a source plus a **revision**: HA sends « id#revision » and the tablet sends back the one it was showing when you tap it (event `esphome.tab5_alerte_lue` → `packages/tab5_evenements.yaml` → `script.tab5_dismiss_alert` → internal event `tab5_alertes_lue`). Once read, an alert only comes back if it changes (a newer version, another warning level or hazard, a new unavailable entity) or if it really ends and starts again. « Really ends »: back to normal for 5 minutes, or gone for an hour; an unavailable or unknown source never ends an alert, and nothing ends during the 15 minutes after Home Assistant starts. Back to normal, an unread alert leaves the screen at once. `alert_id` « * » marks everything as read. The memory survives restarts and crashes: the sensor restores its attributes, and an automation writes the restored states to disk as soon as an alert is read (Home Assistant only does it every 15 minutes and on a clean stop).

**Subscriptions** (« Tab5 · alerts: … » lists, Settings page of the tablet's dashboard): updates (All / Home Assistant only / None), weather warnings from Yellow, Orange or Red (or None), `problem` sensors, unavailable entities, entities with the « Tab5 · alerte » label (on, open, unlocked, jammed or triggered: a door, a leak, a lock — create the label in Home Assistant and put it on the entity), batteries below 10 to 30 % (`battery` sensors; a battery stays an alert until it is 10 % above the threshold; phones of the mobile app are left out), fridges and freezers (`packages/tab5_froid.yaml`). A list rather than a switch: without `initial`, a list starts on its first option, then Home Assistant restores your choice. Unsubscribing hides the alerts of that source at once; they are still followed, so subscribing again does not bring back what was already read.

The light push automation (`tab5_ha_hmi_alerts_push` in `packages/tab5_push.yaml`) re-pushes sections 1, 7 and 7b whenever the alerts to read change. Also here: `sensor.tab5_unavailable_count` (Health view of the dashboard, counted every 5 min). `input_text.tab5_alerts_dismissed` is the former list of dismissed ids: read once, when the sensor starts with no memory, then never written again. The nightly cleanup of stale ids is gone: an ended alert is forgotten by the sensor itself.

---

### `optionnel/volet_serre_tracking.yaml` — optional
**Not installed by default** (`tab5_optionnel/` in the release archive): copy it into `config/packages/` only for a shutter that reports neither position nor travel, then pick it in « Tab5 · shutter with simulated travel ». Once a shutter is picked there, the blueprint hands that shutter's buttons to `script.tab5_volet_action`; on « Not set » (the default) every shutter is driven directly.

Everything for a roller shutter whose motor reports **no position and no end-stop** (typical cheap Tuya module): the two helpers (an `input_boolean` armed for the measured travel time, an `input_text` carrying the label shown on screen), the central script `tab5_volet_action` called by the Tab5, `tab5_volet_updater`, which pushes the label to `tab5_maj_volet_etat`, and `volet_serre_track_direct_cover`, which updates the helpers when the shutter is commanded some other way (HA UI, sunrise/sunset automation, another integration) so the screen follows.

Set the travel time of your own shutter in « Tab5 · shutter travel time » (seconds, 26 by default): one script, `tab5_volet_course`, times the travel for the Tab5 and for the direct-cover automation.

After a Home Assistant restart the shutter keeps its last known state (since 2026-12-25; it used to come back as « closed »). If Home Assistant stopped during a travel, the position is unknown: the screen shows it partly open until the next command.

### `packages/tab5_micro_absence.yaml`
Turns the Tab5 wake word (« Ok Nabu ») **off when nobody is home** and back on when someone returns. It listens 24/7 otherwise (10 ms frames, model + voice activity detection: an estimated 5-15 % of a core plus the I2S bus and the microphone ADC), for nothing when the flat is empty.

- Presence is `zone.home` (number of tracked people at home): no personal entity ID in the file. To follow a single person, replace it with a condition on your `person.*`.
- Off after **10 min** of empty home (a GPS glitch does nothing), on again **as soon as** someone is back.
- A manual choice is kept: the microphone is only switched back on if this automation switched it off (`input_boolean.tab5_micro_coupe_absence`).
- A departure or return missed while the tablet was offline is caught up when it reconnects or when HA restarts.
- The alarm clock still arms its voice « Stop » while ringing, even with the wake word off (firmware side, nothing to do).

After deploying: reload **Input booleans** and **Automations**.

### `packages/tab5_mesure_conso.yaml` — consumption test
A script you run by hand, for a tablet **with its battery**: *Settings → Automations & scenes → Scripts → « Tab5 — consumption test »* (or the « Consumption test » button of the tablet's dashboard). Unplug the USB cable first and leave the tablet alone for about 1 h. It goes through 11 cases of 5 minutes (screen 100 / 50 / 10 % and off, « Okay Nabu » off, speaker off, a very dark theme and the same theme in light mode, energy saving « Always », everything off, the first case again), reads « Tab5 Consommation » every 5 s, leaving out the first 45 s of each case, then puts your settings back and shows a notification with a table to copy: average, minimum and maximum power per case, difference with the first case, battery level and voltage, core temperature, energy used, and, if the level dropped by at least 5 points, a rough battery life per case.

- The tablet and its entities are found by its device, like the other packages: nothing to choose. « Tab5 Batterie » and « Tab5 Tension batterie » are disabled by default in Home Assistant: enable them to get the level and voltage columns.
- From firmware 3.8.0-rc.3 the script switches on « Tab5 Mesure de consommation », which reads the battery every 2 s instead of every minute (back to normal at the end, after 2 h at most, or at a reboot). With an older firmware, one reading a minute: the « Readings » column shows it.
- It stops, and puts the settings back, as soon as the tablet is plugged in. A script stopped by hand does not: the notification shown at the start lists your settings.
- *Dry run*: the same cases, 1 min each, without a battery and without measuring anything, to check that the tablet follows.

After deploying: reload **Scripts**.

### `custom_templates/tab5_dashboard.jinja` — the tablet's dashboard (optional)
Not a package: a Jinja macro that **writes** a Home Assistant dashboard for the tablet, with the entity ids of your home (they change from one home to another: room, device name, entity name). The tablet is found by its device model, each entity by the end of its id, the selects Home Assistant adds (Assist pipeline, wake words, end of speech) by their options, since their ids follow Home Assistant's language. Three views: **Tab5** (brightness, volume, screen shown, alarm, appointments, voice assistant; alert badges only when something is wrong), **Settings** (an « At a glance » table of what is chosen, then every setting and every « Tab5 · … » list) and **Health** (connection, performance graphs, network, pushes, health alerts). A card only appears when its entity exists.

*Developer tools → Template*: `{% from 'tab5_dashboard.jinja' import tab5_dashboard %}{{ tab5_dashboard() }}`, then paste the result into a dashboard's raw configuration editor; details in [docs/installation.md, Step 7](../docs/installation/dashboard.md). `tests/test_tableau_de_bord.py` checks that every firmware entity has its card and that every entity it cites exists; the « fresh HA » CI job renders it in a real Home Assistant and saves the dashboard.

---

## Adapting to your setup

**Nothing to edit in the files** ([ADR-0024](../docs/decisions/0024-packages-without-placeholders.md)). After installing ([docs/installation.md, Step 4](../docs/installation/home-assistant-files.md)), pick your sources in HA (*Settings → Devices & services → Entities*, search « Tab5 · »):

| List | Package | What it drives |
|------|---------|----------------|
| Tab5 · forecast source | `tab5_meteo_sources` | forecasts and current weather (any `weather.*`); also in the blueprint's « Weather » section, which then takes precedence |
| Tab5 · next-hour rain source / des vigilances | `tab5_meteo_sources` | Météo-France, Vigie, OpenWeatherMap, Buienradar, DWD, Met.no, Open-Meteo / Vigie, MeteoAlarm, DWD, CAP Alerts, or Aucune |
| Tab5 · chosen UV index / freeze chance / snow chance / gap to normal / weather warnings / Météo-France rain sensor, chosen rain zone (text) | `tab5_meteo_sources` | empty: found automatically; an entity: used instead (UV, Freeze and Snow cards, « Normal » page, warnings of the chosen source, next-hour rain, coordinates sent to the keyless rain sources); also in the blueprint's « Weather » section |
| Tab5 · work calendar | `tab5_reglages` | planning, rest days, alarm time; its other events are appointments |
| Tab5 · work event keyword (text) | `tab5_reglages` | which events of the work calendar are work (empty = all) |
| Tab5 · appointments calendar / des anniversaires / des jours fériés / des vacances scolaires | `tab5_reglages` | calendar popup, reminders, morning briefing |
| Tab5 · chat pipeline | `tab5_reglages` | the Assist pipeline of the « Discu » mode (« Not set » hides its buttons) |
| Tab5 · phone, Tab5 · presence sensor | `tab5_reglages` | screen on / off |
| Tab5 · Samsung TV, Tab5 · TV address | `tab5_tv` | the TV popup's app buttons (Tizen REST API on port 8001) |
| Tab5 · alerts: updates / vigilance à partir de / capteurs « problème » / entités indisponibles / étiquette « Tab5 · alerte » / piles sous | `tab5_alerts` | what shows as an alert on the central card (all of it by default, batteries below 20 %) |
| Tab5 · shutter with simulated travel | `optionnel/volet_serre_tracking` | the shutter whose travel is simulated |
| Tab5 · shutter travel time (number) | `optionnel/volet_serre_tracking` | its full travel time, in seconds (26 by default) |

The action names follow the ESPHome name of each screen (`esphome.tab5_ha_hmi_…` for the default `tab5-ha-hmi`): every push loops over the connected tablets and reads each one's prefix from its « Préfixe des actions » sensor (`tab5_destinataires()` in `custom_templates/tab5_tablette.jinja`, [ADR-0063](../docs/decisions/0063-several-screens.md)). Several screens show the same display; nothing to set. What reads one screen's entities (presence, theme, night, microphone, health, alarm briefing) does it for each screen through `tab5_cibles()` / `tab5_entite()`, and `sensor.tab5_ecrans` (« Tab5 · screens ») lists them ([ADR-0071](../docs/decisions/0071-screen-registry.md)). Presence sensor, night screen off and music players can differ per screen: pick the screen in « Tab5 · screen to set », then its value in the « Tab5 · this screen · … » lists (« Same as home » by default; [ADR-0072](../docs/decisions/0072-screen-settings.md)).

**Contributors.** `python tools/render_ha_config.py` now only copies the public files into `HomeAssistant_Config/rendered/`. `--check` is still the leak guard (pre-commit, and CI with the `HA_PLACEHOLDERS` secret): it fails if a value listed in your gitignored `placeholders.yaml` (your real entity IDs, one `name: value` per line, template `placeholders.example.yaml`) or a `VOTRE_…` placeholder appears in a public file, and never prints the value. The release archive is built by `tools/publication/archive_ha.py`.

After replacing the files on an existing install: **Developer Tools → YAML**, reload the custom templates, **Input texts**, **Template entities**, then **Scripts**, **Automations** and **REST commands** (or restart HA). The Tab5 receives its first push within a few seconds of connecting to the API.

---

## How the push works (quick summary)

```
HA state change (e.g., the weather entity updates)
  ↓
Automation trigger fires
  ↓
HA calls: action: esphome.tab5_ha_hmi_tab5_maj_previsions_jours_bulk
          data:
            payload: "0|Auj 30|sunny|16.0|28.0|0|0|0|09h00 - 17h30;1|Ven 31|..."
  ↓
ESPHome receives the service call (Tab5/paquets/tab5-api-logic.yaml)
  ↓
C++ parse_and_update_jours_bulk() runs, updates the LVGL labels in one pass
```

The service name seen by HA is `esphome.<device_name>_<service>` — with the stock `name: tab5-ha-hmi`, `tab5_maj_previsions_jours_bulk` becomes `esphome.tab5_ha_hmi_tab5_maj_previsions_jours_bulk`. Give each screen its own name (`tab5_nom`, [ADR-0063](../docs/decisions/0063-several-screens.md)): the packages call `esphome.{{ tablette }}_…` once per connected tablet, the prefix read from the tablet itself.

The device never polls. It only receives. When nothing changes in HA, the device uses near-zero CPU.

---

---

## Version Française

---

Ce dossier contient le côté Home Assistant de l'intégration Tab5 : automatisations qui poussent des données vers l'appareil, scripts déclenchés par l'appareil, capteurs de template et helpers. Tout est en **packages** Home Assistant (`packages/`), **sans placeholder** depuis le 28/09/2026 ([ADR-0024](../docs/decisions/0024-packages-without-placeholders.md)) : chaque valeur de votre maison se choisit dans Home Assistant (les listes « Tab5 · … »), et la tablette est trouvée par le modèle de son appareil.

> **Une seule source (26/09/2026).** Le Home Assistant de l'auteur fait tourner ces mêmes packages (tels quels depuis le 28/09/2026) : il n'y a plus de version privée. Jusqu'à ce jour, trois fichiers d'exemples à fusionner à la main (`automations_examples.yaml.example`, `scripts_examples.yaml`, `template_sensors_examples.yaml`) étaient tirés de fichiers privés, et ils dérivaient : le package du volet n'avait jamais tourné nulle part, et `script.allumer_pc_tv`, appelé par le firmware, n'existait dans aucun fichier public.

> **Installer = une archive.** Décompressez `tab5_home_assistant.zip` (jointe à chaque release) dans le `config/` de HA, activez `homeassistant: packages: !include_dir_named packages` dans `configuration.yaml` (la seule ligne de YAML à écrire), redémarrez, puis choisissez vos sources (voir [Adapter à votre setup](#adapter-à-votre-setup)). Rien à fusionner dans `automations.yaml` ni `scripts.yaml`. Depuis la 3.7.0, l'intégration « Tab5 » installée par HACS fait la même chose et met les fichiers à jour en un clic ([ADR-0035](../docs/decisions/0035-hacs-integration-ha-files.md), [guide](../docs/installation/home-assistant-files.md#avec-hacs)). Les automatisations et scripts d'un package sont en lecture seule dans l'interface HA : modifier le fichier, déployer.

---

## Fichiers

### `packages/tab5_reglages.yaml` — vos choix (depuis le 28/09/2026)
Ce qui était des placeholders, choisi dans l'interface de HA (*Paramètres → Appareils et services → Entités*, chercher « Tab5 · ») :
- **Listes** (template selects, choix gardé dans un `input_text.tab5_choix_*` que HA restaure) : « Tab5 · work calendar », « Tab5 · appointments calendar », « Tab5 · birthdays calendar », « Tab5 · public holidays calendar », « Tab5 · school holidays calendar », « Tab5 · phone », « Tab5 · presence sensor », « Tab5 · chat pipeline », et les listes à plusieurs choix « Tab5 · music players » et « Tab5 · tracked sensors », « Tab5 · fridges », « Tab5 · freezers ». Leurs noms sont en anglais depuis le 24/10/2026 (« Tab5 · work calendar » ; « Tab5 · agenda de travail · work calendar » avant) ; `default_entity_id` garde leurs entity_id. État = l'entité (ou le pipeline) choisie, ou « Not set » (« Aucun » avant). Un choix par défaut n'est pris que sans doute possible (le seul agenda d'anniversaires, le seul agenda de jours fériés, le seul agenda de vacances scolaires, le seul téléphone de l'application mobile) ; agenda de travail, rendez-vous, capteur de présence et pipeline de discussion ne sont jamais devinés. Le texte « Tab5 · work event keyword » se tape à la main. Les listes sont à déclencheurs (démarrage, rechargement des modèles, entité ajoutée ou renommée, choix changé) : parcourir `states.binary_sensor` dans un modèle ordinaire le ferait recalculer à chaque changement d'un capteur de la maison.
- **`sensor.tab5_tablette`** : la tablette, trouvée comme par la garde « tablette connectée » (le capteur « HA API Status » d'un appareil ESPHome de modèle `tab5-ha-hmi`) ; ses entités (écran, réveil en cours, raison du redémarrage, uptime, micro, satellite vocal, délai d'annonce des rendez-vous, interrupteur de nuit du thème) en attributs, quel que soit le nom de l'appareil (une partie de celles de l'auteur ont un préfixe `salon_`).
- **Miroirs** pour les déclencheurs des automatisations (un déclencheur `state:` veut un entity_id écrit dans le YAML) : `binary_sensor.tab5_presence`, `sensor.tab5_telephone_suivi`, `binary_sensor.tab5_connectee`, `sensor.tab5_demarrage`, `sensor.tab5_rendez_vous_annoncer_avant`, `sensor.tab5_agendas`. Indisponibles tant que rien n'est choisi : rien ne se déclenche.

### `packages/tab5_push.yaml`
Les automatisations de poussée, les scripts qu'elles partagent, les scripts appelés par le Tab5, et la réponse des zones optionnelles. Elles poussent les données vers le Tab5 via des appels de service ESPHome natifs ; les blocs envoyés par plusieurs automatisations n'existent qu'une fois, dans les scripts `tab5_push_*`. C'est le package par lequel commencer.

Ce qu'elle pousse :
- **Prévisions journalières (15 jours) :** toutes les 10 min, au changement du calendrier et à la (re)connexion — sérialise 15 × (index, libellé jour, condition, min, max, drapeaux week-end/férié, heures de travail) en chaîne délimitée `|`/`;` vers `tab5_maj_previsions_jours_bulk`
- **Prévisions horaires (10 créneaux) :** deux chunks de 5 via `tab5_maj_previsions_heures_bulk` (l'écran a deux pages horaires)
- **Graphe de pluie court terme :** quand le code de pluie ou les barres de `sensor.tab5_pluie_dans_l_heure` (packages/tab5_meteo_sources.yaml) changent, par la poussée légère avec le code de pluie (depuis la 3.8, un changement de pluie ne relance plus la poussée complète, qui renvoie encore les barres toutes les 10 min) — **9** barres en **un** appel (`tab5_maj_pluie_1h_bulk`, payload `idx|intensité;…`, index 0–8 = 0/5/10/…/55 min, intensité = libellé Météo-France ou niveau 0–4), depuis la source choisie dans HA : Météo-France, OpenWeatherMap ou aucune
- **Météo actuelle / probabilités :** `tab5_maj_meteo_actuelle` (condition, température, humidité) et `tab5_maj_probabilites` (UV, gel, neige) — au changement (`tab5_ha_hmi_meteo_push`) et à la (re)connexion, script `tab5_push_meteo`
- **Normales du mois :** `tab5_maj_normale` (page « Normale » du popup Météo, ADR-0087) — le payload de `sensor.tab5_normale` (packages/tab5_meteo_sources.yaml), tiré du capteur « Écart à la normale » de l'intégration Vigie (France seulement ; vide sans elle : pas de page), poussé par le même script `tab5_push_meteo`, à son changement et à la (re)connexion
- **État climatisation :** poussé par le blueprint `tab5_emplacements.yaml` depuis la 3.0 (`tab5_maj_clim` : cible, actuelle, mode, preset, ventilation, oscillation), à chaque changement et à la (re)connexion
- **État volet :** `tab5_maj_volet_etat` au changement des helpers (`tab5_volet_updater`) et à la (re)connexion, script `tab5_push_volet` — arme aussi le wake word local « Stop » pendant le mouvement
- **Bandeau info :** `tab5_maj_info_texte` (texte, couleur, id de dismiss) — le code `@ha|…` (mises à jour, erreurs, entités indisponibles, bannière de vigilance), écrit par le Tab5 dans sa langue
- **Vigilances :** `tab5_maj_alerte_meteo_france` (nom historique) — un seul payload délimité `|` : code de pluie, niveau global, puis 11 phénomènes (les 9 de Météo-France, brouillard, feux de forêt), depuis `sensor.tab5_vigilance` (Météo-France, Vigie, MeteoAlarm, DWD, CAP Alerts ou aucune)
- **File d'alertes HA :** `tab5_maj_alertes_ha_bulk` — jusqu'à 4 bandeaux dans le rotateur central (voir `packages/tab5_alerts.yaml`)

Aussi dans le package, hors poussée : **`tab5_screen_presence_wifi`** allume l'écran quand le capteur de présence détecte quelqu'un (ou au retour du téléphone) s'il est éteint, et l'éteint après **15 min** sans présence (ou au départ du téléphone) s'il est allumé et que le réveil ne sonne pas. Écran éteint, le firmware met LVGL en pause ; un toucher ou une tape sur la dalle le rallume.

Et **`tab5_theme_jour_nuit`** (« Tab5 — day/night theme », 3.6) : elle tient l'interrupteur « Nuit (thème auto) » de la tablette sur `sun.sun`, allumé au coucher du soleil, éteint à son lever, et de nouveau à chaque connexion de la tablette et au démarrage de Home Assistant. Elle ne compte que si « Clair ou sombre » de la tablette est sur « Auto » (clair le jour, sombre la nuit). Pour décider vous-même (capteur de luminosité, heure du coucher…), coupez cette automatisation et pilotez « Nuit (thème auto) » depuis la vôtre. L'interrupteur est trouvé par `sensor.tab5_tablette` (attribut `theme_nuit`) : rien à choisir.

Les températures, les lumières, le PC, la TV, le téléphone et les plantes ne passent **pas** par ce package : depuis la 3.0, le blueprint `tab5_emplacements.yaml` les pousse (`tab5_maj_emplacements`). La tablette ne s'abonne plus à aucune entité de votre maison.

**Plus de renvoi périodique d'un état inchangé (26/09/2026) :** météo actuelle, probabilités, clim et volet repartaient toutes les 10 min en plus de leurs poussées au changement (576 appels par jour, chacun repeint par l'appareil). La poussée complète ne les envoie plus qu'à la (re)connexion et au démarrage de Home Assistant (la tablette se reconnecte souvent avant que les automatisations soient actives, et son `esphome.tab5_connected` est alors perdu).

**Pas de pause entre les envois (01/10/2026) :** l'automatisation envoie ses blocs à la suite. Les `delay: 1s` entre les blocs dataient de juillet, quand une poussée faisait une vingtaine d'appels en boucle ; leur raison (ne pas saturer le socket TCP de la tablette en même temps que le flux audio) n'a jamais été mesurée, et avec 8 envois groupés ils ne faisaient que retarder l'écran de 6 s à chaque redémarrage. Les payloads groupés restent découpés en blocs : la tablette refuse un payload de plus de 2048 octets.

---

**Scripts.** Depuis la 3.0, le Tab5 n'appelle plus de script pour vos appareils : ses commandes vont au blueprint (voir plus bas). Le blueprint appelle encore `script.tab5_volet_action` (package du volet) et `script.tab5_tv_app` (package TV) ; les scripts d'agenda, de réveil et d'acquittement sont lancés par `packages/tab5_evenements.yaml` quand la tablette le demande (voir plus bas). La tablette elle-même n'appelle plus aucune action ([ADR-0025](../docs/decisions/0025-events-only.md)).

Il contient aussi les **scripts de poussée** `tab5_push_alertes` (sections 1, 7 et 7b : vigilance Météo-France, bandeau info, rotateur d'alertes HA — tous lus dans `sensor.tab5_alertes`, `packages/tab5_alerts.yaml`), `tab5_push_meteo` et `tab5_push_volet`. Ceux-là sont appelés *par les automatisations*, pas par le Tab5 : chaque bloc n'existe qu'une fois au lieu d'être recopié dans la poussée complète et dans son automatisation au changement.

**Capteur de template** (désormais dans `packages/tab5_meteo_sources.yaml`, voir plus bas). `Tab5 Rain in the next hour` transforme la prévision de pluie en **code**, `@niveau,début` (niveau -1 pas de données, 0 sec, 1 à 4 faible à très forte, 5 intensité inconnue ; début = epoch UTC de la pluie, 0 s'il pleut déjà). Depuis le lot 4c (27/09/2026), le Tab5 écrit lui-même la phrase, dans sa langue (« Averses dans 12 mn » / “Showers in 12 min”), et décompte les minutes avec sa propre horloge : le capteur ne change plus qu'avec les données Météo-France, plus à chaque minute. Le bandeau info et le rotateur d'alertes HA partent aussi en codes (`@ha|…`, `@maj:`, `@indispo:`). **Déployer ce package après le firmware du lot 4c** : un firmware plus ancien afficherait les codes tels quels.

**Zones optionnelles (lot 5, [ADR-0018](../docs/decisions/0018-optional-zones-confirmed-by-ha.md)).** Depuis la 3.0, c'est le blueprint qui répond à la demande des zones de la tablette : un emplacement vide, ou une entité qui n'existe pas, disparaît de l'écran. Les poussées de ce package suivent la même règle : `tab5_push_volet` n'envoie rien sans volet. Voir [Adapter à sa maison](../docs/installation/adapt-to-your-home.md#version-française).

**Plus de garde-fou `input_boolean.is_primary_active` (3.8).** Toutes les poussées dépendaient de ce reste d'une ancienne installation à deux instances ([ADR-0008](../docs/decisions/0008-single-ha-instance.md)) ; resté à `off`, il figeait l'écran sans aucune erreur. Il est retiré, avec `force_primary_active_on_boot` et sa garde de santé : plus rien ne conditionne les poussées.

L'exemple de réponse de l'assistant (moteur → popup Assistant) est passé dans `snippets/tab5_assist_reponse_exemple.yaml` : dans un package, il aurait été actif chez tout le monde.

L'agenda de travail ne répond plus : `sensor.tab5_jours_de_travail` (« Tab5 · work days »), écrit par la poussée complète à chaque lecture réussie, donne les derniers jours connus ; un jour jamais lu part « travaillé, sans horaire ».

---

### `blueprints/automation/tab5/tab5_emplacements.yaml` — choisir ses appareils (depuis la 3.0)
Le Tab5 ne connaît plus aucune entité de votre maison ([ADR-0019](../docs/decisions/0019-logical-slots-blueprint.md)) : ce **blueprint** relie ses emplacements à vos entités. Importez-le (*Paramètres → Automatisations et scènes → Blueprints → Importer un blueprint*, puis collez son URL GitHub) ou copiez-le dans `config/blueprints/automation/tab5/`, puis créez **une automatisation par tablette**. Toutes les entrées sont facultatives :
- **pièces 1 à 5** (firmware 3.2 et plus, [ADR-0023](../docs/decisions/0023-rooms-generic-tiles.md)) : un nom et jusqu'à cinq appareils chacune, dans l'ordre des tuiles — une pièce par page de la rangée du bas (pièce 1 = accueil). Lumières, interrupteurs, volets et vannes, lecteurs, scènes/scripts/boutons, capteurs, capteurs binaires, personnes et serrures, clim. Une personnalisation facultative par appareil : nom, icône, comportement (allumer seulement, confirmer, lecture seule) ;
- TV et sa télécommande, batterie du téléphone, température et humidité de la pièce, seconde température (serre), clim, pots 1 à 5 (le capteur d'humidité ; conductivité, éclairement, température et batterie sont pris sur le même appareil), agenda de travail ;
- le **réglage 3.x** de l'accueil (section repliée « Ancien accueil ») : lumières 1 à 3, PC, volet. Un firmware 3.0/3.1 n'utilise que lui ; un firmware 3.2 aussi, tant que la pièce 1 est vide ;
- la **météo** (facultative, depuis le 03/10/2026, [discussion #278](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/discussions/278)) : l'entité météo des prévisions, la source de la pluie dans l'heure et celle des vigilances. Laissée vide, rien ne change : les listes « Tab5 · … » de `tab5_meteo_sources` décident, comme avant. Remplie, l'automatisation **écrit** son choix dans ces listes à son enregistrement et au démarrage de Home Assistant ; elles restent la seule chose que lisent les capteurs et les poussées, l'écran suit donc sans autre réglage. **Le blueprint prime tant que le champ est rempli** : une liste changée à la main revient au choix du blueprint, avec une notification ; videz le champ pour choisir de nouveau dans la liste. Les listes valent pour toute la maison : avec plusieurs tablettes, remplissez cette section dans une seule automatisation ;
- l'**énergie** (facultative, depuis le 04/10/2026, [ADR-0028](../docs/decisions/0028-solar-energy-popup.md), [discussion #278](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/discussions/278)) : les capteurs d'une installation solaire — puissance solaire, énergie solaire produite (kWh, le compteur du tableau Énergie de HA : il donne le total du jour et les barres), avec plusieurs onduleurs ou chaînes de panneaux les autres capteurs de puissance et compteurs dans « Autres puissances solaires » et « Autres énergies solaires produites » (additionnés : un onduleur indisponible la nuit est ignoré, un compteur sans donnée sur une période y compte pour 0), puissance du réseau (+ achat, − vente ; case « Inverser » sinon, ou un second capteur pour la vente), consommation de la maison (calculée si vide), niveau, puissance (+ charge) et température de la batterie. Laissée vide, rien ne change. Remplie, placez l'un de ces capteurs dans une pièce (le capteur solaire, par exemple) : sa tuile montre sa valeur et ouvre au toucher le **popup Énergie** ; « Aller à l'écran → Énergie » l'ouvre aussi. Il faut le package `tab5_energie` ci-dessous. Avec la **puissance crête** des panneaux (kWc, 0 = aucune), le blueprint pousse aussi la production en pourcentage de cette crête (clé `solaire` de `tab5_maj_emplacements`, avec tous les états, puis avec les mesures de 5 minutes si le capteur a changé) : une icône du bandeau d'état la montre par sa couleur ;
- les **caméras** (facultatives, depuis le 09/10/2026, [ADR-0049](../docs/decisions/0049-cameras-popup.md), [discussion #278](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/discussions/278)) : jusqu'à seize entités `camera`, dans l'ordre des pages du popup, et « Adresse de Home Assistant » (vide par défaut : la tablette appelle `http://<l'adresse d'où Home Assistant se connecte>:8123` ; à remplir en https, sur un autre port ou derrière un proxy, par exemple `https://ha.example.com`). Le **popup Caméras** montre une image fixe de chacune, rafraîchie toutes les 5 s tant qu'il est ouvert ; il s'ouvre par « Aller à l'écran → Caméras » ou un geste (« Caméras · Cameras »). Ni package ni script.

L'automatisation :
- lit la version de la tablette (`sw_version` de l'appareil, trouvé par son modèle) : à partir de 3.2.0, elle décrit les pièces par `tab5_maj_tuiles` (`pR|nom;tRT|type|icône|options|complément|nom;…`) à la (re)connexion, au rechargement des automatisations, au démarrage de Home Assistant et à la demande des zones, puis pousse l'état de chaque tuile (`tRT|état|valeur|couleur`, dans `tab5_maj_emplacements`). En dessous de 3.2.0, ou si la version est illisible, elle n'appelle jamais `tab5_maj_tuiles` (une action absente est une erreur que `continue_on_error` n'attrape pas) ;
- pousse les emplacements 3.x par `tab5_maj_emplacements` (`clé|état|valeur;…`) : tous à la (re)connexion et au démarrage de Home Assistant, lumières, PC et TV à chaque changement visible, les mesures (et les capteurs placés dans une pièce) groupées toutes les 5 minutes ; la clim par `tab5_maj_clim`, et un volet qui signale sa course par `tab5_maj_volet_etat` ;
- exécute les commandes de l'écran (événements `esphome.tab5_action` : bascule, luminosité, couleur, consigne, mode, touches et applications de la TV, volet…) : un emplacement 3.x sur l'entité choisie, une tuile (`tRT`) ou une pièce (`pR`, « Tout éteindre ») selon le domaine de l'entité de la tuile — jamais sur une entité qu'aucune tuile ne porte. Un événement n'exige pas l'option « autoriser l'appareil à effectuer des actions Home Assistant » ;
- répond à la demande des zones (`esphome.tab5_zones`, [ADR-0018](../docs/decisions/0018-optional-zones-confirmed-by-ha.md)) : un emplacement vide, ou une entité qui n'existe pas, disparaît de l'écran ;
- répond au popup Énergie (`esphome.tab5_energie`, la vue montrée) : lance `script.tab5_energie` avec les capteurs de sa section « Énergie », ou répond « aucun capteur choisi » si elle est vide.
- répond au popup Caméras (`esphome.tab5_cameras`) : `tab5_maj_cameras` avec l'adresse et, pour chaque caméra de sa section « Caméras » qui en a une, son nom, son `entity_picture` (l'URL avec le jeton du moment), sa pièce (`area_name`, ADR-0057) et, si elle est `unavailable`, depuis quand ; une liste vide si la section est vide.
- répond au popup Température (`esphome.tab5_historique`, la température et la vue montrées, [ADR-0032](../docs/decisions/0032-temperature-history-popup.md)) : lance `script.tab5_historique` avec le capteur de cet emplacement, sa sonde d'humidité s'il en a une ([ADR-0047](../docs/decisions/0047-room-climate-chart.md)) et la case « La seconde température est dehors · The second temperature is outdoors ».

Aucun placeholder : le fichier est générique. Changer d'appareil (ou de météo) = modifier l'automatisation dans l'interface de HA, ni flash ni redémarrage. Le bloc entre `# >>> icones` et `# <<< icones` (la palette des icônes) est écrit par `tools/gen_tuiles_icones.py` ; les déclencheurs des pièces et de la rangée (`# >>> déclencheurs des pièces`, `# >>> déclencheurs de la rangée`), par `tools/gen_blueprint_emplacements.py`.

### `packages/tab5_evenements.yaml` — les demandes de la tablette (événements seulement)
Depuis l'[ADR-0025](../docs/decisions/0025-events-only.md), le firmware n'appelle plus aucune action de Home Assistant : l'option « Autoriser l'appareil à effectuer des actions Home Assistant » n'est plus nécessaire. La tablette envoie des événements `esphome.tab5_*`, et l'unique automatisation de ce package (`tab5_evenements`, `mode: parallel`) traduit chacun en une action **fixe**, pour un appareil de modèle `tab5-ha-hmi` seulement, sur les entités de cette tablette (trouvées par `device_entities`, aucune entité à régler) :

| Événement (données) | Action |
|---|---|
| `tab5_reveil_annonce` | `script.tab5_reveil_annonce` (plus bas) |
| `tab5_annonce` (`message`) | `assist_satellite.announce` sur le satellite de la tablette (rendez-vous, « Volet arrêté ») |
| `tab5_calendrier_mois` (`annee`, `mois`), `tab5_calendrier_jour` (`date`) | `script.tab5_calendrier_mois` / `_jour` (plus bas) |
| `tab5_alerte_lue` (`alert_id`) | `script.tab5_dismiss_alert` (plus bas) |
| `tab5_voix_stop` | `media_player.media_stop` sur le lecteur de la tablette |
| `tab5_mode_assistant` (`option`) | `select.select_option` sur le select de pipeline de la tablette, seulement si l'option existe |
| `tab5_maj_ecran` | « MAJ Écran » : `automation.trigger` de la poussée complète (trouvée par son id, `tab5_ha_hmi_updater`) |
| `tab5_recharger_automatisations` | `automation.reload` |
| `tab5_redemarrage_ha_confirme` | `homeassistant.restart` — envoyé seulement par « Confirmer » de l'écran de confirmation de la tablette |

Aucun nom d'action ni d'entité ne vient de l'événement. Un script absent (package non installé) ou une option absente sont ignorés sans bruit. **À déployer avant un firmware plus récent que la 3.1** ; avec une 3.1 ou plus ancienne (qui appelle encore les actions), il attend simplement. Voir [Passer d'une 3.1 à la suite](../docs/installation/updates.md#passer-dune-31-à-la-suite). Aucun placeholder : le fichier est générique.

### `packages/tab5_meteo_sources.yaml`
Adaptateurs météo (lot 4c-2, 27/09/2026). Deux listes choisissent la source **dans Home Assistant, sans YAML** : « Tab5 · next-hour rain source » (Météo-France / Vigie / OpenWeatherMap / Buienradar / DWD / Met.no / Open-Meteo / Aucune) et « Tab5 · weather warnings source » (Météo-France / Vigie / MeteoAlarm / DWD / CAP Alerts / Aucune). Deux capteurs normalisés ramènent n'importe quelle source à ce que lit le Tab5, et les poussées ne lisent qu'eux :
- `sensor.tab5_pluie_dans_l_heure` : état = code de pluie `@niveau,début`, attribut `barres` = les 9 barres. Capteur à déclencheurs : il lance `openweathermap.get_minute_forecast` (série à la minute en mm/h, lue dans le cache de l'intégration, sans appel d'API en plus) ou, depuis le 29/09/2026, `rest_command.tab5_pluie` du même package pour cinq services sans clé interrogés à `zone.home` arrondi à 0,01° (radars Buienradar, DWD par Bright Sky, Met.no Nowcast ; modèle Open-Meteo au pas de 15 min ; depuis le 22/11/2026 Vigie, la PIAF de Météo-France en France métropolitaine et le modèle Open-Meteo ailleurs), seulement quand ils sont choisis — et Vigie quand la liste est restée sur Météo-France (son choix par défaut) sans capteur de pluie Météo-France (Open-Meteo du 02/10/2026, un utilisateur hors de France, au 24/11/2026, [ADR-0084](../docs/decisions/0084-vigie-default-rain-source.md)) : le capteur lit sa propre variable `source`, jamais la liste, et son attribut `source` montre la source vraiment utilisée (« Open-Meteo » quand Vigie n'a rien donné et que Home Assistant a demandé à Open-Meteo en direct, [ADR-0085](../docs/decisions/0085-vigie-rain-open-meteo-fallback.md)). Chaque réponse devient une même série (début, durée, mm/h) que lisent l'état et les barres. Seuils : < 0,1 sec, < 2,5 faible, < 7,6 modérée, < 50 forte, au-delà très forte ;
- `sensor.tab5_vigilance` : état = niveau global (Vert / Jaune / Orange / Rouge ; `unknown` tant que la source choisie ne répond pas : capteur Météo-France ou MeteoAlarm indisponible, première région du DWD ou toutes les entités de CAP Alerts indisponibles, ou Vigie muette, ou pas de capteur sûr pour la ville Météo-France choisie ; « pas d'alerte » d'une source qui répond reste Vert), attribut `phenomenes` = 11 niveaux. Le niveau de Météo-France est lu dans ses deux écritures (`green` / `yellow` / `orange` / `red` depuis Home Assistant 2026.12, en français avant). Les codes MeteoAlarm sont rangés dans les cases du Tab5 (vent, neige-verglas, orages, brouillard, canicule, grand froid, submersion et danger marin, feux de forêt, avalanches, pluie, inondation) ; il n'expose qu'une alerte à la fois. Le DWD (29/09/2026 : toutes les alertes de la région, préavis écartés par leur `urgency`, car les identifiants suivent la langue de HA) et CAP Alerts (HACS, une entité par alerte ; case tirée du type de phénomène MeteoAlarm ou de l'icône que déduit l'intégration) passent par la macro `tab5_vigilance` de `custom_templates/tab5_vigilance.jinja`, importée dans leur seule branche : alertes en cours ou qui commencent dans les 24 h, niveau global = la plus forte. Vigie (23/11/2026, intégration `vigie` de [Axellum/vigie-api](https://github.com/Axellum/vigie-api)) passe par la même macro : l'état de son capteur « niveau maximal » et son attribut `by_phenomenon` (wind, flood, thunderstorm, rain, snow-ice, cold, coastal, heat, avalanche, fog, fire chacun dans sa case du Tab5 ; `other` ne fait que monter le niveau global) ; les vigilances comptées sont celles de Vigie (en cours ou annoncées).

- **Source des prévisions** (lot 4c-3) : la liste « Tab5 · forecast source » propose les entités `weather.*` (choix gardé dans `input_text.tab5_meteo_previsions` ; vide ou disparue : la ville Météo-France, sinon la première entité météo). Les trois choix peuvent aussi se faire dans la section « Météo » du blueprint, qui les écrit alors dans ces listes (voir le blueprint plus haut) ; depuis le 30/11/2026, cette section règle aussi le seuil des alertes de vigilance (« Tab5 · alerts: weather warnings from ») et sept capteurs trouvés tout seuls sinon, écrits dans les textes « Tab5 · chosen … » (indice UV, risque de gel, risque de neige, écart à la normale, vigilances, pluie Météo-France, zone de la pluie), que `sensor.tab5_sources_meteo` lit avant sa propre détection (attribut `choisis` ; une entité disparue ou mal tapée rend la main à la détection). Les entités des fournisseurs sont trouvées par `sensor.tab5_sources_meteo` (à déclencheurs) : les capteurs Météo-France du même appareil que la ville (pluie, vigilance et UV à leur contenu ; gel et neige à leur nom, anglais avant Home Assistant 2026.12, anglais ou français sur une installation plus récente), la météo OpenWeatherMap, le binary_sensor MeteoAlarm (par son attribution), les capteurs DWD et CAP Alerts (attributs `dwd` et `cap` : ceux de l'intégration, sinon reconnus à leurs attributs), le capteur « niveau maximal » de Vigie (attribut `vigie` : sur l'appareil de l'entité météo choisie si elle est de Vigie, sinon du premier lieu surveillé ; reconnu à ses options `none` / `yellow` / `orange` / `red`, jamais à son identifiant, qui suit la langue de HA). `sensor.tab5_meteo` donne sa condition (état) et `temperature`, `humidite`, `uv`, `gel`, `neige`, ainsi que ce que l'entité sait fournir (`type_jours` = daily, twice_daily ou hourly ; `heures_ok`). La poussée complète ne demande que les types gérés et regroupe par date les demi-journées ou les heures.

OpenWeatherMap (prévisions et pluie) a été essayé sur l'installation de l'auteur le 27/09/2026 ; la branche MeteoAlarm et le regroupement des demi-journées et des heures n'ont été testés qu'avec des données simulées dans le moteur de modèles de Home Assistant. Le DWD a été ajouté à l'installation de l'auteur le 29/09/2026 (un jour sans alerte) ; ses alertes et CAP Alerts ont été testés avec des données simulées (moteur de modèles, CI d'installation à neuf). Vigie : le capteur a été trouvé sur l'installation de l'auteur le 23/11/2026 (un jour sans vigilance, moteur de modèles de Home Assistant) ; ses vigilances ont été testées avec des données simulées (moteur de modèles, CI d'installation à neuf). Installation : [fournisseurs météo](../docs/installation/weather.md#version-française).

### `packages/tab5_health.yaml`
Package de surveillance santé : six automations de garde qui alertent quand le pipeline de push se dégrade silencieusement, ou quand la batterie de la tablette s'épuise, et trois capteurs qui gardent des statistiques longues de fiabilité. Le Tab5 étant push-only (voir `docs/decisions/0001-push-only-zero-polling.md`), un écran figé ne lève aucune erreur par lui-même — ces automations sont le filet de sécurité côté HA.

Ce qui est surveillé :
- **Une nouvelle heure de démarrage sur `Tab5 Uptime`** (un horodatage, publié une fois par démarrage depuis le 26/09/2026) — reboot inattendu de l'appareil (brownout, crash firmware, coupure d'alimentation) ; une simple coupure Wi-Fi sans reboot revient avec la même heure de démarrage et ne déclenche *pas* ; un redémarrage demandé non plus (depuis le 27/09/2026 : mise à jour, bouton « Redémarrage Système », changement de langue, reset par l'USB, lus dans `Tab5 Raison du redémarrage`), et la notification donne la raison
- **`HA API Status` off/unavailable depuis plus de 2 min** — appareil injoignable, toutes les poussées échouent pendant la coupure
- **Une automation Tab5 journalise « Error rendering »** — une action de poussée n'a pas pu rendre son template et `continue_on_error` l'a sautée en silence (incident réel du 18/09/2026 : Météo-France a retiré `templow` du 15ᵉ jour). Exige `system_log: fire_event: true` dans `configuration.yaml` (redémarrage nécessaire) — sans lui la garde est chargée mais ne se déclenche jamais. Exclure `system_log_event` du recorder. Au plus une notification par heure tant que l'erreur se répète
- **Le journal des démarrages et des coupures envoyé par le Tab5** (`esphome.tab5_journal`, depuis le 26/09/2026) — le firmware (`Tab5/ecran/tab5_journal.cpp`) garde ses erreurs, et ses avertissements tant que HA n'est pas connecté, dans une mémoire qui survit aux redémarrages logiciels et aux plantages (plus une copie NVS quand le Wi-Fi manque depuis 90 s, pour les coupures de courant), et les envoie à la reconnexion de HA pour : un reset anormal ou un rapport de plantage (celui d'ESPHome : PC et pile d'appels des deux cœurs), un Wi-Fi absent 90 s ou plus (lien du co-processeur Wi-Fi, ou routeur), un démarrage qui n'a jamais joint HA, une erreur (ESPHome ou ESP-IDF, pilote ESP-Hosted compris) après la connexion à HA, ou HA joint plus de 90 s après le démarrage. Les lignes d'avant la première connexion à HA ne sont que du contexte : un démarrage normal n'envoie rien, une absence de HA avec Wi-Fi présent non plus. Notification persistante à chaque fois ; téléphone seulement si `grave` (reset anormal, plantage, ou Wi-Fi absent 90 s). Aucun prérequis `system_log`
- **Des fichiers Home Assistant plus anciens que le firmware** (depuis le 29/09/2026) — `sensor.tab5_version_des_fichiers_ha` porte la release de l'archive d'où viennent ces fichiers (« dépôt » s'ils sont copiés depuis le dépôt : jamais comparés) ; `binary_sensor.tab5_fichiers_ha_en_retard` s'allume quand la tablette tourne une version X.Y plus récente (majeure ou mineure : une version corrective seule ne compte pas, elle peut ne demander qu'un fichier). Notification persistante seulement, retirée quand les versions se rejoignent
- **Une batterie faible, envoyée par le Tab5** (`esphome.tab5_batterie_faible`, depuis le 08/10/2026) — quand la tablette tourne sur sa batterie, le firmware envoie l'événement quand le niveau passe sous 20 %, puis sous 10 % (une fois par seuil, ré-armé à 30 % ou quand la charge reprend), avec `niveau` (en %) et `seuil` (« 20 » ou « 10 »). Notification persistante (celle de 10 % remplace celle de 20 %) et téléphone : « Tab5 : batterie faible » ou « batterie presque vide », avec le niveau
- **Une coupure de sécurité du chargeur, envoyée par le Tab5** (`esphome.tab5_securite_chargeur`, depuis le 16/10/2026) — le firmware coupe le chargeur de sa batterie quand le CPU chauffe trop (55 °C), quand la tension dépasse celle d'une batterie 2S pleine (8,45 V) ou quand aucun courant de charge ne passe pendant 30 s (charge dans le vide, sans batterie), avec `cause` (« thermique », « tension », « courant »), `mesure` (°C, V ou A) et `verrouille` (« oui » : deuxième coupure dans l'heure, chargeur bloqué jusqu'au redémarrage de la tablette). Notification persistante et téléphone : « Tab5 : chargeur coupé par sécurité », avec la raison. L'entité `Tab5 Sécurité chargeur` reste allumée tant qu'un verrou est posé

Statistiques longues de fiabilité (depuis le 09/10/2026) : le recorder ne garde les états que quelques jours, et `Tab5 Uptime` (un horodatage) comme la raison du démarrage (un texte) n'ont pas de statistiques. Trois capteurs de modèle à déclencheurs, avec un `state_class`, comblent le manque ; HA garde leurs statistiques longue durée sans limite de temps :
- `sensor.tab5_redemarrages` « Tab5 · restarts » (`total_increasing`) — +1 à chaque événement `tab5_sante_redemarrage`, émis par la garde « reboot inattendu » pour chaque redémarrage qu'elle reconnaît, demandé ou non (une coupure Wi-Fi sans reboot, un redémarrage de HA ou l'arrivée de la tablette dans HA n'arrivent jamais jusque-là)
- `sensor.tab5_redemarrages_inattendus` « Tab5 · unexpected restarts » (`total_increasing`) — le même événement quand la garde classe le redémarrage comme inattendu (la variable même qui décide de sa notification : aucune logique recopiée)
- `sensor.tab5_fonctionnement_continu` « Tab5 · continuous uptime » (`duration`, `measurement`, heures) — temps depuis le dernier démarrage, toutes les 15 min et quand l'heure de démarrage change ; indisponible quand la tablette l'est

Les deux compteurs retrouvent leur état après un redémarrage de HA (capteurs de modèle à déclencheurs) et ajoutent 0 au démarrage de HA et au rechargement des modèles ; si une valeur restaurée manquait un jour, `total_increasing` lit la baisse comme une remise à zéro et la somme des statistiques continue de monter.

Notes de conception :
- Les gardes notifient via un seul script, `script.tab5_health_notify` (notification persistante + `notify.notify`) : les canaux s'adaptent à un seul endroit ; chaque canal porte `continue_on_error: true`, un canal en échec ne bloque pas l'autre
- Aucun template n'utilise `now()` brut — la détection repose sur les fenêtres `for:` des déclencheurs et sur `trigger.from_state` / `trigger.to_state` ; la durée de fonctionnement lit l'instant de son propre déclencheur (`trigger.now`, `trigger.to_state.last_updated`)
- Les comparaisons numériques utilisent des défauts `| float(0)` (sécurité au boot)

C'est un *package* HA autonome ; activez d'abord les packages dans `configuration.yaml` :

```yaml
homeassistant:
  packages: !include_dir_named packages
```

Seul `notify.notify` peut demander à être adapté (le canal de notification). Les entités de la tablette ne sont plus nommées dans le fichier : les gardes lisent les miroirs `sensor.tab5_demarrage` et `binary_sensor.tab5_connectee` (`packages/tab5_reglages.yaml`) ; l'arrivée d'une nouvelle tablette n'est pas prise pour un redémarrage.

---

### `packages/tab5_calendar.yaml`
Backend du **popup calendrier** du firmware (appui long sur l'horloge). Deux scripts demandés *par l'appareil* (événements `esphome.tab5_calendrier_mois` / `_jour`, lancés par `packages/tab5_evenements.yaml`), tous deux `mode: queued` (`max: 10` ; `restart` jusqu'au 28/09/2026, qui ne laissait aboutir qu'une des trois demandes que la tablette envoie d'affilée — le mois affiché et ses voisins) :

- **`tab5_calendrier_mois`** (`annee`, `mois`) — lit les quatre agendas choisis dans les listes « Tab5 · … calendar » (travail, jours fériés, rendez-vous, anniversaires ; un agenda laissé sur « Not set » est sauté) sur le mois demandé et repousse `esphome.<device>_tab5_maj_calendrier_mois` : chaîne de 62 hex (2 par jour — bits : travail / férié / vacances scolaires / RDV / anniversaire) + 31 champs d'heures de travail séparés par `|` + un champ `details` (lignes de détail jour séparées par `~` — exigé par le firmware depuis le schéma du 25/07/2026, envoyé vide ici)
- **`tab5_calendrier_jour`** (`date`) — construit les lignes de détail du jour (`type|texte;...`, max 6) et pousse `esphome.<device>_tab5_maj_calendrier_jour`

Les vacances scolaires viennent de l'agenda choisi dans « Tab5 · school holidays calendar » (tous ses événements ; en France, le fichier ICS du ministère pour votre zone par l'intégration Remote Calendar, voir [docs/installation.md](../docs/installation/home-assistant-files.md#version-française)) ; jusqu'au 29/09/2026, d'une table fixe de la zone A. Les événements de travail sont ceux dont le titre contient un mot de « Tab5 · work event keyword » (sans casse ; vide = tout l'agenda de travail). Le calendrier Google des jours fériés mélange vrais fériés et fêtes civiles, d'où la liste blanche `feries_connus` ; un agenda de l'intégration Jours fériés ne contient que des jours fériés, tous retenus. Même installation package que ci-dessus.

Les quatre macros Jinja partagées par ses templates (`ev_start`, `ev_end`, `ev_summary`, `couvre` — une seule normalisation d'un événement `calendar.get_events`, journée entière ou horodaté) vivent dans `custom_templates/tab5_calendar.jinja`. Déployez ce fichier dans le `config/custom_templates/` de HA et appelez `homeassistant.reload_custom_templates` (ou redémarrez) **avant** de charger le package : sans lui, les deux scripts échouent à leur ligne d'import.

---

### `packages/tab5_energie.yaml` — le popup Énergie (facultatif)
Ce qui alimente le **popup Énergie** du firmware ([ADR-0028](../docs/decisions/0028-solar-energy-popup.md)). Un script, `tab5_energie` (`mode: restart`), lancé par le blueprint quand la tablette ouvre le popup ou change de vue, avec les capteurs de la section « Énergie » du blueprint. Il pousse :
- l'historique de la vue montrée (`tab5_maj_energie_historique`) : la production solaire de chaque heure du jour, des 30 derniers jours ou des 12 derniers mois, en kWh, lue dans les **statistiques du recorder** (`recorder.get_statistics` ; ni entrée auxiliaire, ni écriture de plus en base ; popup ouvert, redemandées au plus toutes les 5 minutes depuis la 3.8). Le capteur d'énergie produite doit avoir des statistiques (`state_class` `total_increasing` ou `total`, comme pour le tableau Énergie) ; sans lui, pas de graphique, les cartes remplissent le popup ;
- l'instantané (`tab5_maj_energie`) : solaire, maison, réseau, batterie et production du jour, de nouveau à chaque changement d'un capteur choisi (5 s au plus souvent), tant que l'« Écran courant » de la tablette vaut « Énergie » (15 minutes au plus).

Rien n'est poussé quand le popup est fermé. Sans ce package, le popup attend (« En attente de Home Assistant »). Avec deux tablettes qui l'ouvrent en même temps, la dernière demande l'emporte.

---

### `packages/tab5_voitures.yaml` — analyse des charges des voitures (facultatif, pas encore poussé à la tablette)
Les calculs pour **une ou deux voitures électriques** du popup Énergie ([ADR-0074](../docs/decisions/0074-car-charges-analysis.md)). Les intégrations Tesla de Home Assistant (Tesla Fleet, Teslemetry) donnent la batterie, la puissance de charge et l'énergie ajoutée à la charge en cours — pas la liste des charges, la part du soleil dans une charge, les kWh par heure ni le bilan du mois : ce package les calcule à partir des **statistiques du recorder**, comme le popup Énergie. Un script, `tab5_voitures_analyse` (`mode: queued`), qui **lit et répond** : il ne pousse rien à la tablette (un lot suivant le fait), n'appelle rien de l'intégration de la voiture et ne la réveille donc jamais. Aucune entité n'est créée.

Champs : `capteurs` (un dictionnaire, comme pour `tab5_energie` : `solaires` les capteurs de puissance solaire, `maison` le capteur de puissance de la maison, `maison_inclut_voitures` vrai par défaut — votre capteur de maison compte la charge des voitures, par exemple parce que la borne est sur le compteur de la maison —, `voitures` une ou deux voitures : `rang` « 1 » / « 2 », `nom`, `puissance_charge`, `odometre` facultatif, `energie_ajoutee` facultatif et non utilisé) et `jour` (`AAAA-MM-JJ`, aujourd'hui par défaut). Pour l'essayer à la main : *Outils de développement → Actions → `script.tab5_voitures_analyse`*, qui affiche la réponse. La puissance de charge peut être en W ou en kW (le script la demande en W au recorder).

La réponse, des chaînes dans les formats que prendront les services de la tablette : `charges`, `charges_1`, `charges_2` (jusqu'à 6 lignes `rang|jour|heure|minutes|kWh|% soleil` séparées par `;`, la plus récente d'abord : les deux voitures ensemble, puis chacune), `jour_debut` et `jour_1`, `jour_2` (24 kWh, un par heure locale du jour, vide = aucune ligne pour la voiture cette heure), `bilan_debut` et `bilan` (le mois : par voiture kWh, % soleil, km, kWh/100 km, kWh pris au réseau ; puis la part des voitures dans la maison), `trajets_1`, `trajets_2` (la page « Trajets » du popup Voitures, [ADR-0083](../docs/decisions/0083-cars-popup-trips-page.md), vide sans compteur : `début|compteur km|km du mois|kWh/100 km|7 km par jour|7 kWh par jour`, les jours du plus ancien au dernier, qui est aujourd'hui, un nombre vide = aucun relevé — un jour sans ligne n'est jamais « 0 km » ; les jours viennent des statistiques journalières du recorder pour le compteur, en km quelle que soit l'unité du capteur), `precision`.

**Comment ça compte.** Une voiture *charge* dans un créneau quand sa puissance moyenne dépasse **100 W** ; des créneaux espacés de **30 minutes** au plus font une seule charge (un trou de données ou une pause sous un nuage ne la coupe pas). Le soleil disponible pour les voitures dans un créneau est la puissance solaire moins celle de la maison hors voitures (jamais sous 0), partagé entre les voitures qui chargent ensemble ; la part d'une charge est l'énergie du soleil sur son énergie. Aucun capteur solaire choisi : vide ; pas de capteur de maison ou aucune ligne pour lui pendant la charge : `nan` (« -- » sur la tablette). Les kWh/100 km sont l'énergie chargée sur les kilomètres du mois (odomètre, au-delà de 20 km seulement) : une **approximation**, pas la consommation de la voiture.

**Précision, selon les statistiques que Home Assistant garde encore** (`precision` dans la réponse) :

| Statistiques trouvées | Début et fin d'une charge | Durée | kWh | Part du soleil |
|---|---|---|---|---|
| lignes de 5 minutes (les `purge_keep_days` derniers jours, 10 par défaut) | à 5 minutes | à 5 minutes | exacts | créneau par créneau |
| lignes horaires seules (charges plus anciennes, ou `purge_keep_days` court) | arrondi à l'heure | heures entières touchées, jusqu'à 2 h de trop | exacts | à partir de moyennes horaires : un nuage court disparaît, la part tend à être plus haute |
| les deux (charge à cheval sur la limite) | chaque morceau comme ci-dessus | | exacts | |

Limites : la puissance de charge n'est pas ce que fournit le réseau (pertes de charge) ; une batterie de maison ne compte pas comme du soleil ; une charge hors de chez soi que rapporte la voiture est listée, avec une part du soleil sans valeur ; le calcul parcourt des milliers de lignes (0,3 s pour 10 000 sur un PC, non mesuré sur un Raspberry Pi) : à lancer à l'ouverture du popup, puis au plus toutes les 5 minutes. Les capteurs de la voiture doivent avoir des statistiques (`state_class` `measurement` pour la puissance, `total_increasing` pour l'odomètre) ; l'odomètre et la pression des pneus sont **désactivés par défaut** dans les intégrations Tesla, et une voiture endormie peut laisser ses capteurs indisponibles (pas de ligne : un trou). **Non vérifié sur un vrai Home Assistant ni avec une vraie voiture.**

---

### `packages/tab5_historique.yaml` — le popup Température
Ce qui alimente le **popup Température** du firmware ([ADR-0032](../docs/decisions/0032-temperature-history-popup.md)), ouvert par un appui long sur l'une des deux températures de l'accueil. Un script, `tab5_historique` (`mode: parallel`), lancé par le blueprint avec le capteur de cet emplacement ; il pousse `tab5_maj_historique` **une fois** par demande :
- la courbe de la vue montrée : moyenne, minimum et maximum de chaque heure (24 h), de chaque tranche de trois heures (7 jours) ou de chaque jour (30 jours), lus dans les **statistiques longue durée du recorder** (`recorder.get_statistics` ; ni entrée auxiliaire, ni écriture de plus en base). Le capteur doit avoir un `state_class` (les thermomètres ont `measurement`) ; sans, le popup dit « Aucun historique » ;
- pour la seconde température, la prévision de l'entité météo de la tablette (`sensor.tab5_meteo`, `weather.get_forecasts`) : heure par heure si elle la fournit, par jour sinon et pour 30 jours ;
- avec une sonde d'humidité pour cet emplacement (« Salon — humidité », ou « Humidité de la pièce » ; [ADR-0047](../docs/decisions/0047-room-climate-chart.md)), sa courbe, tirée des mêmes statistiques et tracée avec la température. Cette sonde doit aussi avoir un `state_class` ; sans, le popup montre la température seule.

Rien n'est poussé quand le popup est fermé. Sans ce package, le popup attend (« En attente de Home Assistant »).

---

### `packages/tab5_lecteur.yaml` — le popup Musique
Le côté HA du **popup Musique** du firmware ([ADR-0050](../docs/decisions/0050-music-player.md)) : un lecteur de musique pour n'importe quel `media_player` (Apple TV, TV, Freebox, enceinte, la tablette elle-même…). Les lecteurs proposés sont ceux choisis dans la liste « Tab5 · music players » (`tab5_reglages.yaml`, six au plus ; chaque choix en ajoute ou en retire un). Le lecteur affiché est celui choisi sur la tablette (une pastille, ou l'appui long d'une tuile `med` par le blueprint), sinon le premier de la liste qui joue ; un lecteur de la liste qui se met à jouer est affiché quand celui en cours ne joue pas.
- `script.tab5_lecteur_pousser` (`mode: restart`, 0,4 s d'attente pour qu'une rafale de changements parte en une fois) pousse `tab5_maj_lecteur` : la liste, puis le lecteur affiché — titre, artiste, album, application, position (avancée jusqu'à l'envoi ; la tablette l'avance pendant la lecture, HA ne pousse pas chaque seconde), durée, volume, sourdine, aléatoire, répétition, les commandes qu'il sait faire (`supported_features`) et son `entity_picture`. Poussé quand le lecteur affiché change, quand la liste change, à la connexion de la tablette et à l'ouverture du popup.
- `script.tab5_lecteur_commande`, lancé par `tab5_evenements.yaml` à l'événement `esphome.tab5_lecteur` : lecture / pause, précédent, suivant, aléatoire, répétition, sourdine, volume, position, allumer, choisir un lecteur. Il n'agit que sur un lecteur de la liste (par son index) ou sur celui affiché : aucun nom d'action ni d'entité ne vient de l'événement.
- La pochette est téléchargée par la tablette depuis Home Assistant en **http** (l'adresse de HA vue par la tablette, port 8123) : un Home Assistant servi seulement en https n'envoie pas de pochette, la note de musique s'affiche à la place.

Sans ce package, le popup attend (« En attente de Home Assistant ») et la barre « en lecture » ne paraît jamais.

---

### `packages/tab5_musique.yaml` — la musique de toute la maison (pages Pièces et Bibliothèque)
Le côté HA des pages **Pièces** et **Bibliothèque** du popup Musique ([ADR-0067](../docs/decisions/0067-hifi-music-assistant.md)), de la plus petite maison à la plus grande, sans rien régler. **Music Assistant est facultatif** : quand son intégration (`music_assistant`) est là, les pièces sont ses lecteurs (huit au plus, triés par nom) et la Bibliothèque, la file et le transfert sont offerts ; sans lui, les pièces sont les lecteurs de la liste « Tab5 · music players » (six) et il n'y a pas de Bibliothèque. Le `config_entry_id` de Music Assistant est trouvé, jamais écrit.
- Une seule liste des pièces, dans `custom_templates/tab5_musique.jinja` (`tab5_musique_entites()`), lue par la poussée et par les commandes : un index désigne la même pièce des deux côtés. Déployez ce fichier et appelez `homeassistant.reload_custom_templates` **avant** de charger le package (comme `tab5_tablette.jinja`).
- `script.tab5_musique_pieces_pousser` (`mode: restart`, 1 s d'attente) pousse `tab5_maj_musique_pieces` : pour chaque pièce son nom, son genre (TV, enceinte, écran, groupe), son état, son volume, sa sourdine, le meneur de son groupe, ce qu'elle sait faire et le titre en cours ; et le contexte (Music Assistant présent, le lecteur montré — `sensor.tab5_lecteur_montre` de `tab5_lecteur.yaml` —, la taille de sa file et l'élément suivant, par `music_assistant.get_queue`). Poussé quand le miroir `sensor.tab5_musique_signature` change, à la connexion d'une tablette et à l'ouverture des pages.
- `script.tab5_musique_commande`, lancé par `tab5_evenements.yaml` à l'événement `esphome.tab5_musique` : parcourir la bibliothèque (`music_assistant.get_library` : favoris de tous les genres, playlists, albums, artistes, radios, podcasts, dix par page), ouvrir un artiste / album / playlist / podcast (`media_player.browse_media` d'un lecteur Music Assistant), jouer maintenant / ensuite / à la fin / en mode radio (`music_assistant.play_media`), montrer une pièce sur « Lecture » (`script.tab5_lecteur_montrer`), grouper / séparer (`media_player.join` / `unjoin`, « Tout ici » / « Tout séparer »), envoyer la musique dans une pièce (`music_assistant.transfer_queue`), volume, sourdine, marche, sources. Les listes repartent vers la tablette qui a demandé, par `script.tab5_musique_liste_envoyer` (`tab5_maj_musique_liste`). Seule une pièce de la liste (son index) ou le lecteur montré est touché ; une référence n'est acceptée que comme URI de Music Assistant (`^[a-z0-9_-]+://[^|;\s]+$`) ; chaque action a `continue_on_error`.
- **Récents** (`sensor.tab5_musique_recente`) : Home Assistant ne peut pas demander à Music Assistant ce qu'il a joué (son tri `last_played` ne suit pas les radios, et son API exige un jeton) ; le package retient donc les 20 derniers éléments qu'il a vus jouer sur un lecteur Music Assistant, restaurés au démarrage.
- Les pochettes sont demandées petites (proxy d'images de Music Assistant en `size=160`, images Google en `=w160-h160`) ; une pochette absente est normale (bien des logos de radio échouent en amont).
- Le nom des pièces est celui des lecteurs dans Home Assistant : renommez une entité pour une carte plus courte.

Sans ce package (ou avec un firmware plus ancien que ce contrat), pas de page Pièces ni Bibliothèque ; le popup Musique de `tab5_lecteur.yaml` marche comme avant.

---

### `packages/tab5_suivi.yaml` — le popup Suivi
Le côté HA du **popup Suivi** du firmware et du contenu « capteur » à gauche de l'horloge ([ADR-0054](../docs/decisions/0054-tracked-sensors.md)) : n'importe quel capteur numérique à suivre (un cours de bourse, une température, une puissance…). Les capteurs sont ceux choisis dans la liste « Tab5 · tracked sensors » (`tab5_reglages.yaml`, six au plus, seulement les capteurs à `state_class: measurement` ; chaque choix en ajoute ou en retire un ; le premier est celui montré à gauche de l'horloge).
- `script.tab5_suivi_pousser` (`mode: restart`) lit `recorder.get_statistics` (moyennes horaires des 24 dernières heures, en UTC) et pousse `tab5_maj_suivi` : pour chaque capteur son nom, sa valeur, son unité, sa variation (le `change_pct` de l'entité quand elle en a un, sinon l'écart depuis la première heure) et la courbe ramenée de 0 à 100. Aucun entity_id n'arrive à la tablette.
- Automatisation `tab5_suivi` : à un changement d'un capteur suivi (le miroir « Tab5 · tracked sensors signature »), pousse tout de suite, attend cinq minutes et ne pousse à nouveau que si quelque chose a changé entre-temps — une poussée toutes les cinq minutes au plus. Automatisation `tab5_suivi_immediat` : tout de suite quand la liste change, à la connexion de la tablette, à « MAJ Écran », au démarrage de HA et toutes les heures (la courbe avance).

Sans ce package, le popup et la carte à gauche de l'horloge attendent (« En attente de Home Assistant »).

---

### `packages/tab5_llm.yaml` — un serveur IA local (réglages facultatifs)
Des capteurs pour un serveur d'inférence local — **Ollama**, **llama.cpp** (`llama-server`) ou **LM Studio** — sans toucher au firmware ([guide](../docs/serveur-ia.md#version-française)). Choisir le serveur dans « Tab5 · AI server type » (« None » par défaut : aucune requête) et taper son adresse dans « Tab5 · AI server address » (`http://hôte:port`).
- `sensor.tab5_serveur_ia_releve` (à déclencheurs, toutes les 30 s, seulement quand un serveur est choisi) appelle `rest_command.tab5_serveur_ia` (GET, 5 s au plus) : Ollama `/api/ps` ; llama.cpp `/health`, `/props`, `/metrics` (avec `--metrics`), `/slots` ; LM Studio `/api/v1/models` (0.4 et plus). État `aucun` / `ok` / `chargement` / `hors_ligne` / `erreur`, la raison dans l'attribut `raison`.
- Capteurs visibles : `binary_sensor.tab5_serveur_ia_en_ligne`, `sensor.tab5_serveur_ia_modele` (modèles chargés), et trois à `state_class: measurement`, proposés dans « Tab5 · tracked sensors » : `sensor.tab5_serveur_ia_vram` (Gio, Ollama), `sensor.tab5_serveur_ia_vitesse` (tokens/s, llama.cpp avec `--metrics`), `sensor.tab5_serveur_ia_requetes` (llama.cpp). Une valeur que le serveur ne donne pas reste indisponible, jamais inventée (Ollama n'a pas de compteur global de tokens/s).
- Matériel (température et VRAM du GPU, RAM, puissance) : pas ici ; l'intégration Glances ou System Monitor, dont on choisit les capteurs dans « Tab5 · tracked sensors ».
- **Actions du popup Serveur IA** ([ADR-0060](../docs/decisions/0060-ai-server-actions.md)) : `sensor.tab5_serveur_ia_actions` dit quels boutons la tablette montre, actifs ou grisés — décharger le modèle (Ollama : `POST /api/generate` avec `keep_alive: 0` par modèle chargé ; LM Studio : `POST /api/v1/models/unload` par instance ; llama.cpp : aucun), réveiller le PC (`wake_on_lan.send_magic_packet` sur « Tab5 · AI server MAC address », vide par défaut), redémarrer le service (le script ou le bouton choisi dans « Tab5 · AI server, restart », « Not set » par défaut). `script.tab5_serveur_ia_action` (mode `single`, une action toutes les 5 s au plus) n'exécute qu'une action offerte à cet instant ; la tablette la demande par l'événement `esphome.tab5_serveur_ia_action` (`tab5_evenements.yaml`). La clé vide `wake_on_lan:` charge l'intégration Wake on LAN ; une autre déjà dans `configuration.yaml` ne fait pas doublon.

---

### `packages/tab5_serveur_ia.yaml` — le popup Serveur IA
Backend du **popup Serveur IA** du firmware ([ADR-0059](../docs/decisions/0059-local-llm-server-popup.md)) : une vue en direct d'un serveur de LLM local. Le package ne parle à aucun serveur : il lit les capteurs choisis dans dix listes « Tab5 · AI server, … » (état, modèle, tokens/s, requêtes en cours, requêtes en file, VRAM utilisée, VRAM totale, température du GPU, RAM, puissance ; un choix chacune, « Not set » par défaut, jamais devinés ; chaque liste ne propose que les capteurs qui conviennent). Ils peuvent venir de `tab5_llm.yaml` ci-dessus, de Glances, de System Monitor, d'une prise mesurée…
- `sensor.tab5_poussee_serveur_ia` (état = le nombre de listes réglées) assemble le payload dans son attribut `payload` : unités converties (unités de données en Gio écrits « Go », °F en °C, kW en W), valeurs arrondies pour qu'un bruit de mesure ne pousse pas, pourcentage de VRAM calculé, niveau de la température du GPU selon **deux seuils à un seul endroit** (80 et 90 °C, valeurs prudentes non vérifiées pour chaque GPU). Sans capteur « requêtes en file », l'attribut `en_attente` du capteur des requêtes en cours sert (la forme de `tab5_llm.yaml`).
- Automatisation `tab5_serveur_ia` (mode `single`) : pousse `tab5_maj_serveur_ia` quand le payload change, **deux secondes au moins entre deux poussées**, de nouveau après l'attente s'il a changé entre-temps. Automatisation `tab5_serveur_ia_immediat` : tout de suite quand une liste change, à la connexion de la tablette, à « MAJ Écran » et au démarrage de HA. `script.tab5_serveur_ia_pousser` ne pousse que si la tablette est connectée.
- L'attribut payload écrit une ligne dans le recorder à chaque changement : exclure `sensor.tab5_poussee_serveur_ia` du recorder si la taille de la base compte.

Sans ce package, le popup attend (« En attente de Home Assistant ») et la roue de navigation ne le propose pas.

---

### `packages/tab5_froid.yaml` — réfrigérateurs et congélateurs
Le côté HA du **popup Frigos et congélateurs** du firmware, de ses alertes de la carte centrale et de l'icône qui clignote sur l'horloge ([ADR-0055](../docs/decisions/0055-fridge-freezer-monitoring.md)). Les appareils sont les capteurs de température choisis dans les listes « Tab5 · fridges » et « Tab5 · freezers » (`packages/tab5_reglages.yaml`, quatre au plus en tout, seulement des capteurs à `state_class: measurement` ; jamais devinés).
- `script.tab5_froid_calculer` (`mode: queued`) est l'endroit où Home Assistant décide : **seuils à un seul endroit**, la variable `seuils` en tête du script (réfrigérateur 0 à 5 °C ; attention quand la moyenne de 15 min en sort ; grave au-dessus de 8 °C pendant 30 min ou à 10 °C ; congélateur -18 °C au plus, attention au-dessus de -15 °C, grave au-dessus de -12 °C pendant 30 min ou à -10 °C ; une montée de 2 / 4 °C depuis le plus bas des 30 dernières minutes est « porte ouverte ? », encore là après 20 min sans redescendre « porte mal fermée » ; aucune mesure depuis 30 min « capteur muet »). Il lit `recorder.get_statistics` (5 min et horaires), garde l'état dans `sensor.tab5_froid` (capteur de modèle à déclencheur, restauré au redémarrage, mis à jour par l'événement `tab5_froid_bilan`) et pousse `tab5_maj_froid` quand la tablette est connectée.
- Automatisation `tab5_froid` : à un changement d'un capteur (le miroir « Tab5 · cold storage signature »), calcule tout de suite, puis au plus une fois par minute. Automatisation `tab5_froid_immediat` : toutes les cinq minutes, quand une liste change, à la connexion de la tablette, à « MAJ Écran » et au démarrage de HA.
- Alertes : la source « froid » de `custom_templates/tab5_alertes.jinja` (Orange en attention, Rouge au niveau grave), abonnement « Tab5 · alerts: fridges and freezers ».

Sans ce package, le popup attend (« En attente de Home Assistant ») et l'icône ne s'allume jamais.

---

### `packages/tab5_reveil.yaml`
Ce que Home Assistant apporte au **réveil** du firmware — et rien de plus. **Le réveil lui-même ne dépend pas de ce fichier** : l'appareil calcule son heure depuis l'horloge SNTP et les horaires de travail qu'il garde déjà en cache, et sonne une mélodie synthétisée localement. Arrêtez HA, le réveil sonne quand même ; seuls le briefing parlé et les rappels de rendez-vous manquent. Ne jamais déplacer ici la décision de sonner.

- **`tab5_rdv_prochains`** — pousse les rendez-vous *horodatés* des 24 prochaines heures vers `esphome.<device>_tab5_maj_rdv_prochains`, au format `epoch|titre~epoch|titre~…` (8 maximum). Les événements de travail (mot de « Tab5 · work event keyword ») sont exclus : leurs horaires servent déjà à calculer l'heure de réveil, et ce ne sont pas des rendez-vous. **C'est l'appareil qui tient le compte à rebours**, donc une coupure HA entre la poussée et l'échéance ne fait rien rater.
- **`tab5_reveil_annonce`** — le briefing parlé du matin (heure, horaires du jour, prochain rendez-vous, température) dans la langue de l'écran (select « Langue » : français, anglais, allemand, néerlandais, espagnol, italien ou turc), demandé *par le firmware* (événement `esphome.tab5_reveil_annonce`, via `packages/tab5_evenements.yaml`) quand `switch.tab5_alarm_tts` est actif, et uniquement au premier déclenchement — pas aux répétitions.
- **automation `tab5_rdv_push`** — entretient la liste : toutes les 5 min, sur changement de calendrier, sur `esphome.tab5_connected` (sinon la liste reste vide après un redémarrage de la tablette), et quand le délai d'annonce change.

Les agendas sont les listes « Tab5 · appointments calendar » et « Tab5 · work calendar » ; le satellite qui parle est celui de la tablette détectée. Rien à modifier. **L'heure du réveil vient de l'agenda de travail** (poussé avec les prévisions jours) : laissé sur « Not set », tous les jours sont des jours de repos. Même installation package que ci-dessus.

---

### `packages/tab5_alerts.yaml`
Backend des **alertes HA** — panneaux 4 à 7 de la carte centrale rotative, et la vigilance du bandeau info. Le capteur « Tab5 Alerts » (`sensor.tab5_alertes` ; logique dans `custom_templates/tab5_alertes.jinja`, règles en tête du fichier, testées par `tests/test_alertes_ha.py`) suit quatre sources : les mises à jour (`update.*` à « on » ; Home Assistant Core, Supervisor et OS en rouge), les capteurs binaires `problem`, les entités indisponibles depuis 10 minutes (une alerte, avec leur nombre) et la vigilance (jaune et plus). Son état est le nombre d'alertes à lire ; ses attributs sont la mémoire : alertes en cours (`suivi`), alertes lues (`lues`) et les 30 dernières alertes (`historique` : apparue, lue, terminée).

Une alerte = une source + une **révision** : HA envoie « id#révision » et la tablette renvoie celle qu'elle montrait au tap (événement `esphome.tab5_alerte_lue` → `packages/tab5_evenements.yaml` → `script.tab5_dismiss_alert` → événement interne `tab5_alertes_lue`). Lue, une alerte ne revient que si elle change (une version plus récente, un autre niveau ou d'autres phénomènes de vigilance, une nouvelle entité indisponible) ou si elle s'arrête vraiment puis recommence. « S'arrête vraiment » : revenue à la normale depuis 5 minutes, ou disparue depuis une heure ; une source indisponible ou inconnue n'arrête jamais une alerte, et rien ne s'arrête pendant les 15 minutes qui suivent le démarrage de Home Assistant. Revenue à la normale, une alerte non lue quitte l'écran tout de suite. `alert_id` « * » marque tout comme lu. La mémoire survit aux redémarrages et aux plantages : le capteur restaure ses attributs, et une automatisation écrit les états restaurés sur le disque dès qu'une alerte est lue (Home Assistant ne le fait que toutes les 15 minutes et à l'arrêt propre).

**Abonnements** (listes « Tab5 · alerts: … », page Réglages du tableau de bord de la tablette) : mises à jour (All / Home Assistant only / None : toutes, Home Assistant seulement, aucune), vigilance à partir de Yellow, Orange ou Red (jaune, orange, rouge ; ou None), capteurs `problem`, entités indisponibles, entités à l'étiquette « Tab5 · alerte » (allumées, ouvertes, déverrouillées, bloquées ou déclenchées : une porte, une fuite, une serrure — créez l'étiquette dans Home Assistant et posez-la sur l'entité), piles sous 10 à 30 % (capteurs `battery` ; une pile reste en alerte jusqu'à 10 % au-dessus du seuil ; les téléphones de l'application mobile ne comptent pas), réfrigérateurs et congélateurs (`packages/tab5_froid.yaml`). Une liste plutôt qu'un interrupteur : sans `initial`, une liste démarre sur sa première option, puis Home Assistant restaure votre choix. Se désabonner masque tout de suite les alertes de cette source ; elles restent suivies, donc se réabonner ne fait pas revenir ce qui était déjà lu.

L'automation « push léger » (`tab5_ha_hmi_alerts_push` dans `packages/tab5_push.yaml`) repousse les sections 1, 7 et 7b dès que les alertes à lire changent. Aussi ici : `sensor.tab5_unavailable_count` (vue Santé du tableau de bord, compté toutes les 5 min). `input_text.tab5_alerts_dismissed` est l'ancienne liste des ids masqués : lue une fois, quand le capteur démarre sans mémoire, puis plus jamais écrite. La purge nocturne des ids périmés a disparu : le capteur oublie lui-même une alerte terminée.

---

### `optionnel/volet_serre_tracking.yaml` — optionnel
**Pas installé par défaut** (`tab5_optionnel/` dans l'archive de la release) : copiez-le dans `config/packages/` seulement pour un volet qui ne signale ni sa position ni sa course, puis choisissez-le dans « Tab5 · shutter with simulated travel ». Une fois un volet choisi là, le blueprint confie les boutons de ce volet à `script.tab5_volet_action` ; sur « Not set » (le défaut), chaque volet est commandé directement.

Tout ce qu'il faut pour un volet dont le moteur ne renvoie **ni position ni fin de course** (module Tuya bas de gamme typique) : les deux helpers (un `input_boolean` armé pendant la durée de course mesurée, un `input_text` qui porte le libellé affiché à l'écran), le script central `tab5_volet_action` appelé par le Tab5, `tab5_volet_updater`, qui pousse le libellé vers `tab5_maj_volet_etat`, et `volet_serre_track_direct_cover`, qui met les helpers à jour quand le volet est commandé autrement (interface HA, automatisation lever/coucher, autre intégration) pour que l'écran suive.

Réglez la durée de course de votre volet dans « Tab5 · shutter travel time » (en secondes, 26 par défaut) : un seul script, `tab5_volet_course`, chronomètre la course pour le Tab5 comme pour l'automatisation de suivi direct.

Après un redémarrage de Home Assistant, le volet garde son dernier état connu (depuis le 25/12/2026 ; avant, il revenait à « fermé »). Si Home Assistant s'est arrêté pendant une course, la position est inconnue : l'écran le montre entrouvert jusqu'à la commande suivante.

### `packages/tab5_micro_absence.yaml`
Coupe le mot d'activation du Tab5 (« Ok Nabu ») **quand personne n'est à la maison**, et le rallume au retour. Sinon il écoute 24 h/24 (trames de 10 ms, modèle + détection de voix : 5 à 15 % d'un cœur plus le bus I2S et l'ADC du micro, estimation), pour rien quand l'appartement est vide.

- Présence = `zone.home` (nombre de personnes suivies à la maison) : aucun identifiant personnel dans le fichier. Pour ne suivre qu'une personne, remplacer par une condition sur votre `person.*`.
- Coupure après **10 min** de maison vide (un saut du GPS ne fait rien), rallumage **dès** le retour.
- Un choix manuel est respecté : le micro n'est rallumé que si c'est cette automation qui l'a coupé (`input_boolean.tab5_micro_coupe_absence`).
- Un départ ou un retour manqué pendant que la tablette était hors ligne est rattrapé à sa reconnexion ou au redémarrage de HA.
- Le réveil arme quand même son « Stop » vocal pendant la sonnerie, micro coupé ou non (côté firmware, rien à faire).

Après le déploiement : recharger **Entrées booléennes** et **Automatisations**.

### `packages/tab5_mesure_conso.yaml` — test de consommation
Un script lancé à la main, pour une tablette **avec sa batterie** : *Paramètres → Automatisations et scènes → Scripts → « Tab5 — consumption test »* (ou le bouton « Test de consommation » du tableau de bord de la tablette). Débrancher l'USB avant, et ne plus toucher la tablette pendant environ 1 h. Il passe par 11 cas de 5 minutes (écran 100 / 50 / 10 % et éteint, « Okay Nabu » coupé, haut-parleur coupé, un thème très sombre et le même thème en mode clair, économie d'énergie « Toujours », tout coupé, le premier cas rejoué), lit « Tab5 Consommation » toutes les 5 s sans compter les 45 premières secondes de chaque cas, puis remet vos réglages et affiche une notification avec un tableau à copier, en anglais : puissance moyenne, minimale et maximale par cas, écart au premier cas, niveau et tension de la batterie, température du cœur, énergie consommée et, si le niveau a baissé d'au moins 5 points, une autonomie approximative par cas.

- La tablette et ses entités sont trouvées par son appareil, comme pour les autres packages : rien à choisir. « Tab5 Batterie » et « Tab5 Tension batterie » sont désactivées par défaut dans Home Assistant : les activer pour avoir les colonnes du niveau et de la tension.
- Depuis le firmware 3.8.0-rc.3, le script allume « Tab5 Mesure de consommation », qui lit la batterie toutes les 2 s au lieu d'une fois par minute (retour à la normale à la fin, au bout de 2 h au plus, ou au redémarrage). Avec un firmware plus ancien, une lecture par minute : la colonne « Readings » le montre.
- Il s'arrête, et remet les réglages, dès que la tablette est branchée. Un script arrêté à la main ne les remet pas : la notification du début les écrit.
- *Essai à blanc* : les mêmes cas, 1 min chacun, sans batterie et sans rien mesurer, pour vérifier que la tablette suit.

Après le déploiement : recharger **Scripts**.

### `custom_templates/tab5_dashboard.jinja` — le tableau de bord de la tablette (facultatif)
Pas un package : une macro Jinja qui **écrit** un tableau de bord Home Assistant pour la tablette, avec les entity_id de votre maison (ils changent d'une maison à l'autre : pièce, nom de l'appareil, nom de l'entité). La tablette est trouvée par le modèle de son appareil, chaque entité par la fin de son identifiant, les selects qu'ajoute Home Assistant (pipeline Assist, mots d'activation, fin de la parole) par leurs options, car leur identifiant suit la langue de Home Assistant. Trois vues : **Tab5** (luminosité, volume, écran affiché, réveil, rendez-vous, assistant vocal ; des pastilles d'alerte seulement quand quelque chose cloche), **Réglages** (un tableau « En bref » de ce qui est choisi, puis chaque réglage et chaque liste « Tab5 · … ») et **Santé** (liaison, courbes de performances, réseau, poussées, alertes de santé). Une carte n'apparaît que si son entité existe.

*Outils de développement → Modèle* : `{% from 'tab5_dashboard.jinja' import tab5_dashboard %}{{ tab5_dashboard() }}`, puis collez le résultat dans l'éditeur de configuration brute d'un tableau de bord ; le détail dans [docs/installation.md, étape 7](../docs/installation/dashboard.md#version-française). `tests/test_tableau_de_bord.py` vérifie que chaque entité du firmware a sa carte et que chaque entité citée existe ; le job CI « HA neuf » la rend dans un vrai Home Assistant et enregistre le tableau de bord.

---

## Adapter à votre setup

**Rien à modifier dans les fichiers** ([ADR-0024](../docs/decisions/0024-packages-without-placeholders.md)). Après l'installation ([docs/installation.md, étape 4](../docs/installation/home-assistant-files.md#version-française)), choisissez vos sources dans HA (*Paramètres → Appareils et services → Entités*, chercher « Tab5 · ») :

| Liste | Package | Ce qu'elle règle |
|-------|---------|------------------|
| Tab5 · forecast source | `tab5_meteo_sources` | prévisions et météo du moment (n'importe quelle `weather.*`) ; aussi dans la section « Météo » du blueprint, qui prime alors |
| Tab5 · next-hour rain source / des vigilances | `tab5_meteo_sources` | Météo-France, Vigie, OpenWeatherMap, Buienradar, DWD, Met.no, Open-Meteo / Vigie, MeteoAlarm, DWD, CAP Alerts, ou Aucune |
| Tab5 · chosen UV index / freeze chance / snow chance / gap to normal / weather warnings / Météo-France rain sensor, chosen rain zone (texte) | `tab5_meteo_sources` | vide : trouvé tout seul ; une entité : prise à la place (cartes UV, Gel et Neige, page « Normale », vigilances de la source choisie, pluie dans l'heure, coordonnées envoyées aux sources de pluie sans clé) ; aussi dans la section « Météo » du blueprint |
| Tab5 · work calendar | `tab5_reglages` | planning, jours de repos, heure du réveil ; ses autres événements sont des rendez-vous |
| Tab5 · work event keyword (texte) | `tab5_reglages` | quels événements de l'agenda de travail sont du travail (vide = tous) |
| Tab5 · appointments calendar / des anniversaires / des jours fériés / des vacances scolaires | `tab5_reglages` | popup calendrier, rappels, briefing du matin |
| Tab5 · chat pipeline | `tab5_reglages` | le pipeline Assist du mode « Discu » (« Not set » masque ses boutons) |
| Tab5 · phone, Tab5 · presence sensor | `tab5_reglages` | allumage / extinction de l'écran |
| Tab5 · Samsung TV, Tab5 · TV address | `tab5_tv` | boutons d'applications du popup TV (API REST Tizen, port 8001) |
| Tab5 · alerts: updates / vigilance à partir de / capteurs « problème » / entités indisponibles / étiquette « Tab5 · alerte » / piles sous | `tab5_alerts` | ce qui s'affiche en alerte sur la carte centrale (tout par défaut, piles sous 20 %) |
| Tab5 · shutter with simulated travel | `optionnel/volet_serre_tracking` | le volet dont la course est simulée |
| Tab5 · shutter travel time (nombre) | `optionnel/volet_serre_tracking` | la durée de sa course complète, en secondes (26 par défaut) |

Les noms d'actions suivent le nom ESPHome de chaque écran (`esphome.tab5_ha_hmi_…` pour le `tab5-ha-hmi` par défaut) : chaque poussée boucle sur les tablettes connectées et lit le préfixe de chacune sur son capteur « Préfixe des actions » (`tab5_destinataires()` dans `custom_templates/tab5_tablette.jinja`, [ADR-0063](../docs/decisions/0063-several-screens.md)). Plusieurs écrans montrent le même affichage ; rien à régler. Ce qui lit les entités d'un écran (présence, thème, nuit, micro, santé, briefing du réveil) le fait pour chaque écran par `tab5_cibles()` / `tab5_entite()`, et `sensor.tab5_ecrans` (« Tab5 · screens ») les liste ([ADR-0071](../docs/decisions/0071-screen-registry.md)). Capteur de présence, extinction de nuit et lecteurs de musique peuvent changer d'un écran à l'autre : choisir l'écran dans « Tab5 · screen to set », puis sa valeur dans les listes « Tab5 · this screen · … » (« Same as home » par défaut ; [ADR-0072](../docs/decisions/0072-screen-settings.md)).

**Contributeurs.** `python tools/render_ha_config.py` ne fait plus que copier les fichiers publics dans `HomeAssistant_Config/rendered/`. `--check` reste le garde-fou de fuite (pre-commit, et la CI avec le secret `HA_PLACEHOLDERS`) : il échoue si une valeur de votre `placeholders.yaml` gitignoré (vos identifiants réels, une ligne `nom: valeur`, modèle `placeholders.example.yaml`) ou un placeholder `VOTRE_…` apparaît dans un fichier public, sans jamais afficher la valeur. L'archive des releases est construite par `tools/publication/archive_ha.py`.

Après avoir remplacé les fichiers sur une installation existante : **Outils de développement → YAML**, rechargez les templates personnalisés, **Entrées de texte**, **Entités de template**, puis **Scripts**, **Automatisations** et **Commandes REST** (ou redémarrez HA). Le Tab5 reçoit son premier push quelques secondes après sa connexion à l'API.

---

## Comment fonctionne le push (résumé rapide)

```
Changement d'état HA (ex: l'entité météo se met à jour)
  ↓
Déclencheur d'automatisation se déclenche
  ↓
HA appelle : action: esphome.tab5_ha_hmi_tab5_maj_previsions_jours_bulk
             data:
               payload: "0|Auj 30|sunny|16.0|28.0|0|0|0|09h00 - 17h30;1|Ven 31|..."
  ↓
ESPHome reçoit l'appel de service (Tab5/paquets/tab5-api-logic.yaml)
  ↓
La fonction C++ parse_and_update_jours_bulk() s'exécute et met à jour tous les labels LVGL en une passe
```

Le nom vu par HA est `esphome.<nom_appareil>_<service>` — avec le `name: tab5-ha-hmi` livré, `tab5_maj_previsions_jours_bulk` devient `esphome.tab5_ha_hmi_tab5_maj_previsions_jours_bulk`. Donnez à chaque écran son nom (`tab5_nom`, [ADR-0063](../docs/decisions/0063-several-screens.md)) : les packages appellent `esphome.{{ tablette }}_…` une fois par tablette connectée, le préfixe lu sur la tablette elle-même.

L'appareil ne poll jamais. Il reçoit seulement. Quand rien ne change dans HA, l'appareil utilise un CPU quasi nul.
