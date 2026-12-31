# ADR-0091: A third weather style, « Ciel dessiné »: the sky of the next hours, painted

**Status:** Accepted (2026-12-31: tried on a real 7B and approved by the author).
**Date:** 2026-12-29

## Context

[ADR-0088](0088-weather-styles.md) left « Ciel dessiné » for later. The author's Méridien firmware (Waveshare 7B) already paints such a sky, and a sketch of the popup's page was drawn from it.

## Decision

- **A third value of the same select** (« Tab5 Style météo »: Classic, Clouds, Painted sky; Classic by default) and a third button in Settings › Apparence.
- **The « Aujourd'hui » page of the Weather popup** shows one sky for the next hours: day and night from the sunrise and sunset, stars, the sun's arc and the light under it, three layers of clouds, drops or flakes, the water at the foot, the curve of temperatures, and a band for the wind (colour: its strength).
- **Few numbers.** The time, one temperature and one wind out of two, the rain only at the peak of each shower. The rest is under the finger: touching or sliding on the sky picks an hour, and the card above shows it (condition, temperature, wind and gusts, rain); touching it again goes back to now. Pages are therefore changed by their names or by a swipe on the card above, not on the sky.
- **The page of days (2026-12-31)** paints the same sky by 3-hour slices, one column per day: total of the rain, wind, low and high of each day. A rain whose hours are unknown is spread over its day, a storm has one bolt, at its wettest slice; a day without forecast stays plain. A touch picks a day; a swipe scrolls the days beyond the seventh ([ADR-0088](0088-weather-styles.md)), then changes page. Each page keeps its own image, so changing pages is instant: twice the memory below while this style is chosen.
- **Painted once per forecast, in slices.** The painter (`Tab5/socle/tab5_ciel.cpp`) is pure and tested on a PC. It fills an RGB565 buffer in PSRAM, columns by columns, about 6 ms at a time in an LVGL timer, once the three calls of a forecast have arrived. Drawing the page afterwards only copies this image. A new sky is painted in a second buffer and takes the place of the old one when it is complete, texts included: the screen never shows half of each; the same forecast sent again is not painted again. A buffer (about 0.9 MB on the Tab5, 0.6 MB on the 7B for the hours, almost twice that for fourteen days, an image wider than the screen that scrolls) exists only while the style is chosen, the second one only while painting; if there is none to show, the page shows « Nuages ».
- **The sun of the day** is an optional record at the end of the first block of `tab5_maj_previsions_heures_bulk`: `soleil|07:12|21:40|62` (local sunrise, sunset, height at noon in degrees), `soleil|jour` or `soleil|nuit` near the poles, `soleil|` when Home Assistant has no `sun.sun`. An older firmware skips it (fewer than five fields), so both orders of update work and the contract does not change. **The package does not send it yet**: that change to `tab5_push.yaml` goes with a later update of Home Assistant.
- **An unknown value is never drawn as 0.** No clouds by level: one layer, the total; no total: what the condition says. Both are decided hour by hour; the layers need at least the middle and the low ones. No wind: a darker band than a calm one. No light: the arc alone. No sunrise or sunset: neither arc nor dawn; the night comes from the night conditions, else from a light of zero, else from the clock (7 pm to 7 am), and the golden area is the expected light out of 1000 W/m². The step between two hours is read, not assumed: some sources give one every three hours.
- **The colours of the sky do not follow the theme**: it is a picture, with a dark edge around its texts. The frame of the chosen hour does.
- **The home screen shows « Nuages »** with this style, hours and days, so that it is neither empty nor different from today; a light sky on the tiles remains possible.

## Consequences

- **Measured on a 7B** (2026-12-31, one painting): 115 ms for the whole sky, 6 ms for the longest slice. **Not tried on a Tab5**, whose image is larger.
- Without the change to `tab5_push.yaml`, the sky has its clouds, its night, its light and its rain, but no arc and no dawn.
