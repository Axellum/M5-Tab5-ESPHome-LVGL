# ADR-0088: Weather styles for the hours: « Classique » or « Nuages »

**Status:** Accepted (2026-12-27, the author's choice on a board of the three styles of the Vigie app).
**Date:** 2026-12-27

## Context

The Vigie app draws its hours in three styles: « Classique », « Nuages » (clouds by level, light, rain, wind) and « Ciel dessiné » (the sky painted). The tablet had one: five tiles per page of hours, and the « Aujourd'hui » page of the Weather popup ([ADR-0043](0043-weather-popup.md)). It receives fifteen hours, each with its time, condition, temperature and rain, nothing about the wind, the clouds or the light.

## Decision

- **A select « Tab5 Style météo »** (Classic by default, Clouds), kept in memory, in Home Assistant and in Settings › Apparence next to the theme. One choice for the home screen's hours and the popup's page. The days keep « Classique »: their sky hour by hour is not received.
- **« Classique » is untouched**: its tiles and constants stay, and nothing is created until the other style is chosen.
- **« Nuages »**: three strips (high, middle, low clouds; the more opaque, the more cloud), the curve of temperatures, the light as a dotted line, the rain as a veil, the wind (arrow towards where it blows, mean, gust). One object drawn in `LV_EVENT_DRAW_MAIN` (`TraceHeures`, `Tab5/ecran/tab5_style_meteo.cpp`), shared by the two screens; the texts are labels.
- **The same service, eight optional fields** at the end of each hour of `tab5_maj_previsions_heures_bulk`: mean wind and gust (km/h), direction (degrees, where it comes from), clouds in % (total, low, middle, high), light (W/m²). A firmware from before reads its five fields and ignores the rest; a Home Assistant from before sends five and the rest is unknown. Both orders of update work, the contract does not change.
- **An unknown value is never drawn, never 0.** Without clouds by level, one strip (the total); without any, the icon alone; one unknown light among the hours, no dotted line; no wind, no arrow, and the room goes back to the curve.
- **Home layouts ([ADR-0090](0090-home-layouts.md))**: « Alerts » leaves the hour tiles where they are, so « Nuages » shows there; « Today » moves and enlarges them and keeps its own cards (the popup still follows the style), and « Nuages » comes back when one leaves it.
- **Names read in the forecast**: the wind, its gust, its bearing and `cloud_coverage` are Home Assistant's own. Clouds by level and light have no field there: the package reads `cloud_coverage_low`, `cloud_coverage_mid`, `cloud_coverage_high` and `solar_irradiance` if the weather integration adds them (Home Assistant passes unknown keys of a forecast through, read in `_convert_forecast`, 2026.9.0). Vigie's integration does not add them yet.

« Ciel dessiné » is left for later, on the popup's page first, after the time to paint it has been measured on the tablet.

## Consequences

- Until Vigie's integration gives the clouds by level and the light, « Nuages » shows one strip and no dotted line at home.
- On the 7B (1024×600), the fonts do not shrink: the popup's strips are tighter and the gusts are not shown; on the home tiles the gust gives way when the three texts do not fit.
- **Not verified**: the drawing time on the tablet, and the look on a real screen.
