# ADR-0092: Full-screen windows: one frame, tabs at the bottom, one selector

**Status:** Accepted (2026-12-31, the author's choice of one rule among three drawn; tried by the author on the Waveshare 7B the same day, Music the next day; not yet on the Tab5).
**Date:** 2026-12-31
**Amends:** [ADR-0009](0009-modal-shell-header.md) (the frame), [ADR-0046](0046-popups-a-pages.md) (the page names)

## Context

ADR-0009 gave every popup the same frame, but not the same page: names of pages on the title line in one popup and none in another, an accent border here and a filled button there, cards of different heights, the title crowded by its options. On a 7-inch screen the 15 px of dashboard left around the card, its border and its title bar with an icon cost room and showed nothing. The author asked for « a uniform style » and chose, among three rules drawn on four pages each (light and dark), « Full screen ».

## Decision

1. **A window is a page, not a card.** It takes the whole screen (`modal_card_w/h` = the screen) with the background of the theme (role `PAGE`, never `BG`, dark under the light page of four themes; `style_fenetre`): no border, no radius, no dashboard around it. The scrim below stays opaque and no longer closes anything: there is nothing left outside the window to tap. The day detail of the calendar keeps its card over its window. Music, a small card at first, follows the rule since the evening of the same day, asked for by the author.
2. **The header is a title and a cross**: a large title at the left margin, without an icon, and a square cross at the right margin (`modal_header.yaml`, tokens `modal_croix`, `modal_option_x/y`).
3. **Page names are at the bottom**, centred, in a hollow track (`pages_piste.yaml`, then the `pages_onglet.yaml` buttons), near the thumb and never in the way of the title. `pages_onglets()` (`tab5_pages.cpp`) gives each tab the width of its name, and narrows them all when seven languages or seven rooms do not fit. A window without pages has no track and keeps that height for its body (`corps_h`); a window with pages gets `page_h`.
4. **One selector everywhere**: choices sit in a track, the active one is filled with the accent (`choix_peindre()`), for the pages as for a setting. In the Settings, Yes / No becomes a switch (`reglage_bascule.yaml`), the alarm keeps its two buttons, with their explanation, for now; a long list is walked with ‹ › around its name (`fleche_btn.yaml`: theme, language, month, shutters of a room).
5. **Relief means « tap me »**: what is only read has no card of its own (state of the battery, System page); what can be tapped is raised. The empty part of a slider is hollow like a track: one style for all of them, `style_reglette`, solid with a thin line around it (2027-01-01), because LVGL's own theme leaves that part at 20 % and because the track alone is lost on the cards or the buttons of several themes.
6. **Two colours computed for each theme** (`tools/gen_themes.py`): `PAGE`, the background of the windows, and `PISTE`, the track, always darker or lighter enough than the page to be seen, both checked for the contrast of the text on the 32 themes in both modes (`tests/test_themes.py`).

What does not change: the home screen, the 32 themes, the instant changes of page, the swipe, the registry of the modals (ADR-0013), every entity, every service and every event exchanged with Home Assistant.

## Consequences

- Changing the title, the cross, the track or a tab = one file, as before; `tools/check_tab5_modal_chrome.py` watches the new frame.
- The bodies of the windows with pages lose 62 px of height on the Tab5 (598 to 536) for the tabs and win the width of the frame: their places go through `hauteur_page()` / `page_h`.
- The list of the shutters of a room, on the left of the window, is replaced by ‹ name ›: one shutter at a time, larger, drawn with its position. The two shortcuts of its rows go with it (a tap on the round icon to open or close at once, a long press for the wheel, ADR-0036): both stay on the tile of the home screen and in the House window.
- A language is no longer one button per language: ‹ › shows a language, a tap on its name asks before restarting.
- The glyphs of the title icons left `mdi_font_32`.
- Music ([ADR-0050](0050-music-player.md)) wins the most: a cover of 456 px on the Tab5 (360 before, and still on the 7B), its commands enlarged with it, the full names of the categories in the seven languages, covers of 160 px in the Library. Its page names left the title line, and with them the only tabs the scrim had to give taps back to.
- **Not verified**: the look and the touch on a real Tab5; on any real tablet, the sliders of 2027-01-01.
