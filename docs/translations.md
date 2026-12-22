# Screen language & translations

## English · [Français](#version-française)

---

The Tab5 screen speaks **French** (the source language), **English**, **German**, **Dutch**, **Spanish**, **Italian** or **Turkish**. Everything the screen shows or the tablet says follows the chosen language: popups, cards, dates, the alarm clock and its spoken reminders, and the eight games. Two exceptions: the **quiz questions** of Trial Poursuite stay French (more than 720 of them), and the **console names** (Fil d'Or, Roi Noir…) are proper names, kept as they are.

Every language was written by an AI, like the rest of the project. The author checked the French; the English, and the German, Dutch, Spanish, Italian and Turkish translations (made with Claude from the French and English texts) have not been reviewed yet. Corrections are welcome: an issue, or a pull request on `Tab5/lang/en.yaml`, `de.yaml`, `nl.yaml`, `es.yaml`, `it.yaml` or `tr.yaml`. The Home Assistant integration (HACS) speaks the same seven languages, from the server language: `custom_components/tab5/translations/*.json`, `messages.py` and the `TEXTES` / `LIBELLES` tables of `assistant.py`, translated the same way and not reviewed either.

## Choosing the language

- **On the tablet:** the gear button, the *Appearance* page (*Apparence* in French), then the language; the tablet asks to confirm and restarts.
- **From Home Assistant:** the tablet exposes a select entity **« Language »** (Configuration; « Langue » on a new tablet, until its entities have their English names). Pick `Français`, `English`, `Deutsch`, `Nederlands`, `Español`, `Italiano` or `Türkçe`: the tablet restarts and comes back in the new language. It remembers the choice.
- **Spoken sentences** (alarm reminders, « shutter stopped ») follow the screen language, but the voice that reads them is the one of the tablet's voice pipeline in Home Assistant: give it a voice of the same language.
- **The Home Assistant dashboard** written by `custom_templates/tab5_dashboard.jinja` (labels and explanations of the Tab5, Settings and Health views) follows the screen language too, when you write it again after changing the language ([installation](installation/dashboard.md)). Its German, Dutch, Spanish, Italian and Turkish texts were written by an AI too and have not been reviewed.
- **The tablet's entities in Home Assistant** (its device page) have English names in every language since 3.9.0-rc.8, once the repair « Tab5: switch the entities to their English names » of the Tab5 integration has run (before it, they keep their old French names). The firmware keeps its French names: Home Assistant identifies an ESPHome entity by that name, so the translation is done in Home Assistant's registry, with the history. The dashboard above shows the settings and sensors with labels in the screen language ([settings](installation/settings.md)).
- **Default of a first boot:** `tab5_langue: English` in `Tab5/user_entities.yaml` (the native name of the language). Without that line, French.

What does **not** change: the entity names in the firmware (« Écran courant »…). Renaming them would break your history and automations, so they stay as they are in every language; Home Assistant shows them under their English names (« Current screen »…) once its entities are migrated (above). The **options of the menus** (select) and the **text states** Home Assistant reads are in **English** in every screen language since 2026-10-24 (« Fixed time », « Home », « Upside down »…; [ADR-0070](decisions/0070-home-assistant-reads-english.md)): the tablet keeps the index of each choice, so a choice made before stays, but an automation that writes or tests the old French text is to be updated. Since lot 4c, Home Assistant no longer sends sentences: it sends **codes** (rain level and start time, update and error counts…), and the tablet writes the sentence in its own language — « Averses dans 12 mn » or “Showers in 12 min”, counted down on the tablet's clock. Forecast day labels are translated when shown. What stays as HA sends it: your own data (calendar event titles, update names, sensor names).

## How it works

It works like gettext: **the French text written in the code is the key.**

- In C++ and YAML lambdas, a displayed text goes through `tr("Calendrier")`, which returns `Calendar` in English and the French text itself in French. In a language that is not complete yet, a missing text shows in English (French if English lacks it too): `tools/gen_i18n.py` writes that fallback into the generated tables.
- Texts laid out by the YAML (`text: "Calendrier"`) keep their French text; `i18n_apply_boot()` translates them once at the end of the setup, before the first frame.
- A word with two meanings gets a context: `tr_ctx("mardi", "M")` → `T`, `tr_ctx("mercredi", "M")` → `W`, `tr_ctx("echecs", "Dame")` → `Queen` but `tr_ctx("dames", "Dame")` → `King`.
- Word order that changes with the language goes through a template: `tr_fill("{jour} {quantieme} {mois}", …)` → `{jour}, {mois} {quantieme}` in English.
- A text kept in a table (`static const char* const kModes[] = {…}`) is marked `tr_noop("Joueur contre Tab")` and translated where it is shown, `tr(kModes[i])`. `tr_noop()` translates nothing; it only tells `tools/i18n_keys.py` that the text is a key.

Each language is one file, `Tab5/lang/<code>.yaml`: a flat mapping `"French text": "translation"`. `tools/gen_i18n.py` turns them into `Tab5/socle/tab5_i18n_data.h` (generated, committed).

## Adding a language

1. Copy `Tab5/lang/en.yaml` to `Tab5/lang/<code>.yaml` (for example `pt.yaml`).
2. Change `_langue` (the native name, as shown in the select: `Português`), `_code` (`pt`) and `_index` (**the next free number**: the tablet stores the index, so existing languages never move). Remove `_statut: complet` until the translation is complete: missing texts then show in English, so a partial language is usable (English stays complete for that reason).
3. Translate the right-hand side of each line. Keep the `%d`/`%s` in the same order and the `{names}` as they are.
4. Add the native name at the **end** of the `options:` of the select « Langue » (`Tab5/paquets/tab5-ha-controls.yaml`).
5. Run:

   ```bash
   python tools/gen_i18n.py        # regenerates Tab5/socle/tab5_i18n_data.h
   python tools/i18n_keys.py       # lists the texts still missing, per language
   python -m pytest tests/test_i18n.py
   ```

6. The Home Assistant dashboard (`HomeAssistant_Config/custom_templates/tab5_dashboard.jinja`) has its own table: add the language to `code` (top of the macro) and its translation to each entry of `TRADUCTIONS` (end of the file); `tests/test_tableau_de_bord.py` lists what is missing.

**Characters:** the screen fonts carry Latin-1, the Windows-1252 punctuation and the Turkish letters Ğ ğ İ ı Ş ş (`&latin1` in `Tab5/paquets/tab5-styles.yaml`). That covers English, German, Spanish, Italian, Portuguese, Dutch, Turkish and the Nordic languages. Polish, Czech, Cyrillic or Greek need that glyph set extended first: it costs flash on every text font (the five Turkish letters added 2,464 bytes to the firmware); the names Home Assistant sends for the tiles and the voice assistant's request and answer are filtered to the same set, a no-break or thin space becoming a space (`kHorsLatin1` in `Tab5/socle/tab5_core.cpp`, kept equal by `tests/test_tuiles_firmware.py`); `tests/test_i18n.py` refuses a translation whose characters the fonts don't have — they would show as empty boxes.

## Rules for contributors

- A new text **on the screen** is written in French in the code, wrapped in `tr()` (C++, lambdas) or laid out by the YAML, and gets its line in each complete language file. `tests/test_i18n.py` fails if a complete language (English, German, Dutch, Spanish, Italian, Turkish) misses it. Keep the literal on the same line as `tr(`: the key finder reads one line at a time.
- The French text itself must use only characters the fonts carry: the tests check French too.
- Never translate what Home Assistant reads: entity `name:` and payload codes (`En_mouvement`, `Rouge`…) never change; select options and text-sensor states are written in **English** for every screen language ([ADR-0070](decisions/0070-home-assistant-reads-english.md)) — in the YAML, or computed by `tr()` under the `I18nPourHa` guard (`tab5_i18n.h`). A select is read and published by its **index**, never by its text. A HA value shown on screen is translated **at display time**: `tr(state.c_str())`.
- A key that no longer matches any text of the code fails the tests: change the key when you change the French text.

---

## Version Française

L'écran du Tab5 parle **français** (la langue source), **anglais**, **allemand**, **néerlandais**, **espagnol**, **italien** ou **turc**. Tout ce que l'écran affiche ou que la tablette dit suit la langue choisie : popups, cartes, dates, le réveil et ses rappels parlés, et les huit jeux. Deux exceptions : les **questions du quiz** de Trial Poursuite restent en français (plus de 720), et les **noms des consoles** (Fil d'Or, Roi Noir…) sont des noms propres, gardés tels quels.

Toutes les langues ont été écrites par une IA, comme le reste du projet. L'auteur a relu le français ; l'anglais, et les traductions allemande, néerlandaise, espagnole, italienne et turque (faites avec Claude à partir des textes français et anglais), ne sont pas encore relus. Les corrections sont bienvenues : une issue, ou une pull request sur `Tab5/lang/en.yaml`, `de.yaml`, `nl.yaml`, `es.yaml`, `it.yaml` ou `tr.yaml`. L'intégration Home Assistant (HACS) parle les mêmes sept langues, d'après la langue du serveur : `custom_components/tab5/translations/*.json`, `messages.py` et les tables `TEXTES` / `LIBELLES` d'`assistant.py`, traduits de la même façon et pas relus non plus.

## Choisir la langue

- **Sur la tablette :** le bouton engrenage, la page *Apparence*, puis la langue ; la tablette demande confirmation et redémarre.
- **Depuis Home Assistant :** la tablette expose un select **« Language »** (Configuration ; « Langue » sur une tablette neuve, tant que ses entités n'ont pas leurs noms anglais). Choisissez `Français`, `English`, `Deutsch`, `Nederlands`, `Español`, `Italiano` ou `Türkçe` : la tablette redémarre et revient dans la nouvelle langue. Elle garde ce choix.
- **Les phrases parlées** (rappels du réveil, « Volet arrêté ») suivent la langue de l'écran, mais la voix qui les lit est celle du pipeline vocal de la tablette dans Home Assistant : donnez-lui une voix de la même langue.
- **Le tableau de bord Home Assistant** écrit par `custom_templates/tab5_dashboard.jinja` (libellés et explications des vues Tab5, Réglages et Santé) suit aussi la langue de l'écran, quand vous le réécrivez après avoir changé de langue ([installation](installation/dashboard.md#version-française)). Ses textes allemands, néerlandais, espagnols, italiens et turcs ont eux aussi été écrits par une IA et ne sont pas relus.
- **Les entités de la tablette dans Home Assistant** (sa page d'appareil) ont des noms anglais dans toutes les langues depuis la 3.9.0-rc.8, une fois passée la réparation « Tab5 : passer les entités à leurs noms anglais » de l'intégration Tab5 (avant elle, elles gardent leurs anciens noms français). Le firmware garde ses noms français : Home Assistant reconnaît une entité ESPHome à ce nom, la traduction se fait donc dans le registre de Home Assistant, historique compris. Le tableau de bord ci-dessus montre les réglages et les capteurs avec des libellés dans la langue de l'écran ([réglages](installation/settings.md#version-française)).
- **Au premier démarrage :** `tab5_langue: English` dans `Tab5/user_entities.yaml` (le nom de la langue dans la langue elle-même). Sans cette ligne, le français.

Ce qui **ne change pas** : les noms d'entités du firmware (« Écran courant »…). Les renommer casserait votre historique et vos automatisations : ils restent tels quels dans toutes les langues ; Home Assistant les montre sous leur nom anglais (« Current screen »…) une fois ses entités migrées (plus haut). Les **options des menus** (select) et les **états texte** que lit Home Assistant sont en **anglais** dans toutes les langues de l'écran depuis le 24/10/2026 (« Fixed time », « Home », « Upside down »… ; [ADR-0070](decisions/0070-home-assistant-reads-english.md)) : la tablette garde l'index de chaque choix, un choix fait avant reste donc, mais une automatisation qui écrit ou teste l'ancien texte français est à mettre à jour. Depuis le lot 4c, Home Assistant n'envoie plus de phrases mais des **codes** (niveau et heure de début de la pluie, nombre de mises à jour et d'erreurs…), et la tablette écrit la phrase dans sa langue — « Averses dans 12 mn » ou “Showers in 12 min”, décomptée avec sa propre horloge. Les libellés des jours des prévisions sont traduits à l'affichage. Ce qui reste tel que HA l'envoie : vos propres données (titres des événements du calendrier, noms des mises à jour et des capteurs).

## Comment ça marche

Comme gettext : **le texte français écrit dans le code est la clé.**

- En C++ et dans les lambdas YAML, un texte affiché passe par `tr("Calendrier")`, qui rend `Calendar` en anglais, et le texte français lui-même en français. Dans une langue pas encore complète, un texte manquant s'affiche en anglais (en français si l'anglais ne l'a pas non plus) : `tools/gen_i18n.py` écrit ce repli dans les tables générées.
- Les textes posés par le YAML (`text: "Calendrier"`) gardent leur texte français ; `i18n_apply_boot()` les traduit une fois en fin de setup, avant la première image.
- Un mot à deux sens reçoit un contexte : `tr_ctx("mardi", "M")` → `T`, `tr_ctx("mercredi", "M")` → `W`, `tr_ctx("echecs", "Dame")` → `Queen` mais `tr_ctx("dames", "Dame")` → `King`.
- Un ordre des mots qui change avec la langue passe par un modèle : `tr_fill("{jour} {quantieme} {mois}", …)` → `{jour}, {mois} {quantieme}` en anglais.
- Un texte rangé dans une table (`static const char* const kModes[] = {…}`) est marqué `tr_noop("Joueur contre Tab")` et traduit là où il s'affiche, `tr(kModes[i])`. `tr_noop()` ne traduit rien : il signale seulement à `tools/i18n_keys.py` que le texte est une clé.

Chaque langue est un fichier, `Tab5/lang/<code>.yaml` : un mapping plat `"texte français": "traduction"`. `tools/gen_i18n.py` en fait `Tab5/socle/tab5_i18n_data.h` (généré, versionné).

## Ajouter une langue

1. Copiez `Tab5/lang/en.yaml` en `Tab5/lang/<code>.yaml` (par exemple `pt.yaml`).
2. Changez `_langue` (le nom dans la langue elle-même, tel qu'affiché dans le select : `Português`), `_code` (`pt`) et `_index` (**le numéro suivant** : la tablette mémorise l'index, les langues existantes ne bougent donc jamais). Retirez `_statut: complet` tant que la traduction n'est pas finie : les textes manquants s'affichent alors en anglais, donc une langue partielle est utilisable (c'est pourquoi l'anglais doit rester complet).
3. Traduisez la partie droite de chaque ligne. Gardez les `%d`/`%s` dans le même ordre et les `{noms}` tels quels.
4. Ajoutez le nom natif à la **fin** des `options:` du select « Langue » (`Tab5/paquets/tab5-ha-controls.yaml`).
5. Lancez :

   ```bash
   python tools/gen_i18n.py        # régénère Tab5/socle/tab5_i18n_data.h
   python tools/i18n_keys.py       # liste les textes qui manquent encore, par langue
   python -m pytest tests/test_i18n.py
   ```

6. Le tableau de bord Home Assistant (`HomeAssistant_Config/custom_templates/tab5_dashboard.jinja`) a sa propre table : ajoutez la langue à `code` (haut de la macro) et sa traduction à chaque entrée de `TRADUCTIONS` (fin du fichier) ; `tests/test_tableau_de_bord.py` liste ce qui manque.

**Caractères :** les polices de l'écran portent le Latin-1, la ponctuation Windows-1252 et les lettres turques Ğ ğ İ ı Ş ş (`&latin1` dans `Tab5/paquets/tab5-styles.yaml`). Ça couvre l'anglais, l'allemand, l'espagnol, l'italien, le portugais, le néerlandais, le turc et les langues nordiques. Le polonais, le tchèque, le cyrillique ou le grec demandent d'abord d'étendre ce jeu de glyphes : ça coûte de la flash sur chaque police de texte (les cinq lettres turques ont ajouté 2 464 octets au firmware) ; les noms que Home Assistant envoie pour les tuiles, la demande et la réponse de l'assistant vocal sont filtrés au même jeu, une espace insécable ou fine devenant une espace (`kHorsLatin1` dans `Tab5/socle/tab5_core.cpp`, tenu égal par `tests/test_tuiles_firmware.py`) ; `tests/test_i18n.py` refuse une traduction dont les polices n'ont pas les caractères — ils s'afficheraient en carrés vides.

## Règles pour contribuer

- Un nouveau texte **à l'écran** s'écrit en français dans le code, passe par `tr()` (C++, lambdas) ou est posé par le YAML, et reçoit sa ligne dans chaque fichier de langue complet. `tests/test_i18n.py` échoue si une langue complète (anglais, allemand, néerlandais, espagnol, italien, turc) ne l'a pas. Gardez le littéral sur la même ligne que `tr(` : l'outil qui relève les clés lit ligne par ligne.
- Le texte français lui-même ne doit utiliser que des caractères des polices : les tests vérifient aussi le français.
- Ne jamais traduire ce que lit Home Assistant : le `name:` d'une entité et les codes des payloads (`En_mouvement`, `Rouge`…) ne changent jamais ; les options de select et les états de text_sensor s'écrivent en **anglais** pour toutes les langues de l'écran ([ADR-0070](decisions/0070-home-assistant-reads-english.md)) — dans le YAML, ou calculés par `tr()` sous la garde `I18nPourHa` (`tab5_i18n.h`). Un select se lit et se publie par son **index**, jamais par son texte. Une valeur HA affichée à l'écran se traduit **au moment de l'affichage** : `tr(etat.c_str())`.
- Une clé qui ne correspond plus à aucun texte du code fait échouer les tests : changez la clé quand vous changez le texte français.
