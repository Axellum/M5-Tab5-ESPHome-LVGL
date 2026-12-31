# ADR-0088: Weather styles: « Classique » or « Nuages »

**Status:** Accepted (2026-12-27, the author's choice on a board of the three styles of the Vigie app; days added on 2026-12-30, drawing chosen by the author on a render of the 7B).
**Date:** 2026-12-27

## Context

The Vigie app draws its hours in three styles: « Classique », « Nuages » (clouds by level, light, rain, wind) and « Ciel dessiné » (the sky painted). The tablet had one: five tiles per page of hours, and the « Aujourd'hui » page of the Weather popup ([ADR-0043](0043-weather-popup.md)). It receives fifteen hours, each with its time, condition, temperature and rain, nothing about the wind, the clouds or the light.

## Decision

- **A select « Tab5 Style météo »** (Classic by default, Clouds, and Painted sky since [ADR-0091](0091-painted-sky.md)), kept in memory, in Home Assistant and in Settings › Apparence next to the theme. One choice for the home screen's hours and days and the popup's page. The popup's page of days follows it too since 2026-12-31 (below); its other pages do not change.
- **« Classique » is untouched**: its tiles and constants stay, and nothing is created until the other style is chosen.
- **« Nuages »**: three strips (high, middle, low clouds; the more opaque, the more cloud), the curve of temperatures, the light as a dotted line, the rain as a veil, the wind (arrow towards where it blows, mean, gust). One object drawn in `LV_EVENT_DRAW_MAIN` (`TraceHeures`, `Tab5/ecran/tab5_style_meteo.cpp`), shared by the two screens; the texts are labels.
- **The same service, eight optional fields** at the end of each hour of `tab5_maj_previsions_heures_bulk`: mean wind and gust (km/h), direction (degrees, where it comes from), clouds in % (total, low, middle, high), light (W/m²). A firmware from before reads its five fields and ignores the rest; a Home Assistant from before sends five and the rest is unknown. Both orders of update work, the contract does not change.
- **The days of the home screen (2026-12-30)**, `Tab5/ecran/tab5_style_jours.cpp`: no icon. The three strips spread over the day, 0 h to 24 h; under them, drops where it rains, more of them the more it rains (flakes for snow, a bolt at the wettest moment of a storm); one curve, the temperature hour by hour, going from one card to the next, with the high and the low of each day written at their hour; the rain of the day and the wind at the bottom; three short lines for fog. **Hours without clouds by level** (the last days of a forecast, or a source that does not give them) get one strip made from the announced condition: gold for its share of sun, grey for the rest. The night is not greyed: drawn and dropped by the author.
- **The curve never passes for what it is not.** Solid between two known hours, up to 3 unknown hours in a row (the rule of the Vigie card). Beyond, pale dashes through the low and the high of the day, set at 6 h and 15 h: true figures, assumed hours, so no dot on them. Today, the high and the low are those of the hours left, as in Vigie. A day without forecast leaves a hole. Vigie knows 14 days of hours, its Home Assistant integration passes on 72 hours: the dashes start there, and move back by themselves the day it passes on more (fourteen days of hours read from it on 2026-12-31).
- **Eight optional fields at the end of each day** of `tab5_maj_previsions_jours_bulk`: wind (km/h), direction (degrees), rain of the day (mm), then eight characters each, one per 3 h: high, middle, low clouds (0 to 9) and strength of the rain (0 to 4, from 0.1, 1, 3 and 6 mm), `-` = unknown; then the temperature of the 24 hours, one character each (0-9, A-Z, a-z: 0 to 61, from 5 degrees below the low of the day to 5 above its high, so a third of a degree for a usual day), for the first fourteen days (ten until 2026-12-31). Home Assistant makes them from the hourly forecast, which it now asks for before sending the days; what the day's total has left after the last known hour is spread over the rest of the day. Fifteen full days stay under the 2,048 bytes of the service (tested).
- **The popup's page of days (2026-12-31)** is the page of the hours with one column per day, at the author's request: same card, same strips, same margins, same three styles, the same widgets even. The strips and the curve are those of the home cards, moved to `Tab5/ecran/tab5_frise_jours.*`. It shows the days the source gives, 14 at most (15 are received, the first one is yesterday's after midnight), and its tab says how many.
- **An unknown value is never drawn, never 0.** Without clouds by level, one strip (the total); without any, the icon alone; one unknown light among the hours, no dotted line; no wind, no arrow, and the room goes back to the curve.
- **Home layouts ([ADR-0090](0090-home-layouts.md))**: « Alerts » leaves the hour tiles where they are, so « Nuages » shows there; « Today » moves and enlarges hours and days and keeps its own cards (the popup still follows the style), and « Nuages » comes back when one leaves it.
- **Names read in the forecast**: the wind, its gust, its bearing and `cloud_coverage` are Home Assistant's own. Clouds by level and light have no field there: the package reads `cloud_coverage_low`, `cloud_coverage_mid`, `cloud_coverage_high` and `solar_irradiance` if the weather integration adds them (Home Assistant passes unknown keys of a forecast through, read in `_convert_forecast`, 2026.9.0). Vigie's integration does not add them yet.

« Ciel dessiné » came next, on the popup's page: [ADR-0091](0091-painted-sky.md).

## Consequences

- Rain announced by a day whose amount is unknown still shows (one drop every other 3 h): without the icon nothing else would say it.
- The wind and the sky alone never write the flash memory, for the days as for the hours (`previsions_meme_base()`).
- Until Vigie's integration gives the clouds by level and the light, « Nuages » shows one strip and no dotted line at home.
- On the 7B (1024×600), the fonts do not shrink: the popup's strips are tighter and the gusts are not shown; on the home tiles the gust gives way when the three texts do not fit.
- Look approved by the author on a 7B (hours on 2026-12-30, days on 2026-12-31). **Not verified**: the drawing time on a device.
