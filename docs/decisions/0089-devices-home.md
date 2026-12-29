# ADR-0089: The devices as the home screen, a setting

**Status:** Accepted (2026-12-27, the author: « with what we already have », no new screen).
**Date:** 2026-12-27

## Context

Device mode ([ADR-0023](0023-rooms-generic-tiles.md)) already shows the rooms instead of the weather, but a restart or « Go to screen → Home » brought the weather back, and its central card showed the room's name only: no alert, no weather warning. A home that wants the devices first, or has no weather at all, could not use it as its home screen. Three new home screens were sketched; the author kept the existing one: the whole top of the weather home, and the existing device cards in place of the five weather cards.

## Decision

- **One select, « Tab5 Accueil au démarrage »** (`Weather`, the default, or `Devices`; on the Screen page of the Settings and in Home Assistant), kept by the tablet. With `Devices`, device mode is shown before the first image, when the backlight turns on again, when « Home » is asked for, and at once when the setting changes; each time on the home screen's own room, whatever the room left. The « HA » button still switches; nothing brings the devices back while the screen stays on.
- **The room's name becomes a ninth panel of the central rotator**, only with `Devices` and in device mode: one more turn after those of the weather home (planning, rain, weather warnings, info, Home Assistant alerts), which all stay, on every room; the spoken answer shows there too. A room just chosen shows its name first, at least 4 s; a new red alert still comes first. In the « Alerts » layout ([ADR-0090](0090-home-layouts.md)) the name is a line of the large card, with a turn of its own: following the hidden rotator, it was missing at start and at wake-up.
- **The rest of the top is the weather home's**: with `Devices`, the temperature zone keeps the home's temperatures instead of the room's ([ADR-0040](0040-room-climate.md)).
- **Everything else is the existing device mode, reused as is**: cards cut in two then in four beyond five devices ([ADR-0066](0066-rooms-count-cut-tiles.md)), swipe between rooms, wheel on a long press, − / + tile following the room's climate. The render compares both, room by room.
- **With `Weather`, nothing changes**, device mode opened by the button included: its central card keeps the room's name only.
- **`on_boot` is not touched**: the choice is restored by the select's own `setup()`, applied by the first drawing of the tiles (`tab5_zones_apply`).
- **« Weather » leaves the navigation wheel only when no weather entity exists**: a new zone `meteo` ([ADR-0018](0018-optional-zones-confirmed-by-ha.md)), declared absent by the blueprint when `sensor.tab5_sources_meteo` has an empty `meteo`. A source that is down keeps its name, so the entry stays; a forecast received brings it back. « Go to screen → Weather » still opens the popup.

## Consequences

- An older blueprint never sends `meteo`: the entry stays. An older firmware ignores the key.
- Without any device, `Devices` shows the weather until the first device arrives.
- **Not verified** on a real tablet: the restart and the wake-up.
