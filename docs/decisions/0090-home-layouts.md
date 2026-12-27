# ADR-0090: Home screen layouts to choose from, and a first one with the alerts in large

**Status:** Proposed (2026-12-27, the author's choice of two sketches among eight; not yet seen on the tablet).
**Date:** 2026-12-27

## Context

The home screen has had one layout since the beginning: the clock in the middle, and under it a centre card of one line where the schedule, the rain, the warnings and the alerts take turns. An alert is thus shown one line high, a few seconds out of eight. The author chose two other layouts among several sketches, to be offered « a bit like the themes », the current home staying the default. This ADR covers the mechanism and the first of the two, « the alerts in large »; the second one (a side bar and the day in large) will be its own pull request.

The author's condition: the code must stay light. Limits were set **before** coding, per layout: at most 20 KB of flash, 2 KB of internal RAM and 100 KB of PSRAM, 10 % on the drawing of the screen; 0 pixel changed in the current layout; no new font nor image; nothing redrawn at rest.

## Decision

- **A setting of its own, not a theme**: the « Tab5 Interface » select (`Classic`, `Alerts`; the index is kept in flash), and « Interface » on the « Écran » page of the Settings popup. It combines with the 32 themes, the light / dark mode and the choice of the zone left of the clock, which it keeps for the day one goes back.
- **Nothing is duplicated: the widgets move.** `kPlaces` (`Tab5/ecran/tab5_interface.cpp`) gives the place of each of the 31 widgets of the home, in the Tab5's coordinates brought to the board by `acc_x()` / `acc_y()`. Every property changed goes through `changer()`, which notes what the widget had; leaving the layout gives everything back in the reverse order. A second home page was rejected: it would have doubled some 500 objects and every module that writes to them.
- **The centre card is hidden, not replaced**: its panels, its flags, its texts and its timers go on as before (`tab5_central.cpp` keeps the « read » logic, the priorities, the pages). The large card reads those texts back through narrow accessors (`central_alertes()`, `central_vigilance_a_lire()`, `central_info_reste()`, `vigilance_resume()`, `pluie_phrase_lue()`), so that Home Assistant pushes nothing more and the API contract does not change.
- **The large card**: one or two alerts to read, each on a band of its level's colour (the text takes, of the theme's background and text colours, the more contrasted one), the most serious first; a round button marks it as read (the same scripts as a tap on the centre card; the alert shown when the finger came down, not the one a turn may have put there since; no button for a warning Home Assistant gave no identifier), the rest of the band opens the Alerts popup. Beyond two they take turns, with their rank. Without an alert, the curve of the hours (`zone_graphique`, the existing one, stretched; its gradient becomes an A8 image tinted by its style, one byte per pixel instead of four: 56 KB rather than 224, and nothing more when the classic buffer is already there; the line of the curve is drawn once into that same image: redrawn as 84 round-ended segments at every frame, it alone cost half of what the layout added to the drawing). Below, two lines (one with two bands): the rain stays, the schedule, the message and the warnings already read take turns; the page title, the room name and the spoken answer replace them, as on the centre card. A swipe on the card changes the forecast page or the room, a long press opens the navigation wheel. A title that does not fit goes down to the next font, then to « … ».
- **Turns follow the centre card's** (`tab5_central_rotator_auto`): no second clock, no turn with the screen off or under a popup.
- **Only the shown layout costs anything**: the large card is an empty hidden object; its 24 objects, its state and its 250 ms timer exist only while it is shown. The timer computes a fingerprint of what should be shown and touches LVGL only when it changed.
- **Left out of this layout**: the compact music player and the tracked sensor (their zone is the voice controls' row; the tap on the second temperature, which shows the next one, does nothing here), the decorations and contrast pills of the themes, drawn around the classic layout.

## Consequences

- A layout more = a value at the end of `InterfaceAccueil`, an option at the end of the select, a button in the Settings, a table of places.
- A module that places a home widget itself must ask `interface_grande()`: the status bar, the clock's background, the curve, the Ok Nabu lines, the mini player and the theme decorations do.
- One glyph (check, F012C) was added to an existing font (`mdi_font_pas`); the alert titles use the 45 px font of the date rather than a new size.
- **Measured** (`main` 0ae27ed9 against the branch, same build folder, same options): 18.8 KB of flash, 496 bytes of internal RAM. The code runs from PSRAM (`CONFIG_SPIRAM_XIP_FROM_PSRAM`), so the classic layout pays those 18.8 KB there too, and nothing else. While « Alerts » is shown, about 90 KB of PSRAM in all, computed from the sizes and not read on the device: the code, 56 KB for the gradient of the curve (none if the classic chart was already shown), some 4 KB of state and 7 KB of objects.
- **Seen in the host captures**: eight screens in French and German, in light mode and on the 7B (one, two and six alerts, a warning, no alert, a room, a spoken answer, Capsule).
- **Not verified**: the drawing time (limit: 10 % more) and the look on the real tablet.
