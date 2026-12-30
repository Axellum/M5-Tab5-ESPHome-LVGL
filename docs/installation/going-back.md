# Going back to the previous version

## English · [Français](#version-française)

---

An update went wrong and you want the version from before: put back **the Home Assistant files, then the tablet's firmware, both of the same version**. Allow about half an hour, a computer with Chrome or Edge, and a USB-C cable that carries data. The « Firmware » entity in Home Assistant cannot do it: it only offers the latest version.

> [!NOTE]
> These steps were checked against the project's code and its published files. Step 2 was played on a Home Assistant 2026.12.3, from 3.13.0-rc.1 to 3.12.1. Going back over USB is **still to be tried on a real tablet**.

## Is it worth it?

First unplug the tablet, wait ten seconds, plug it back in (with a battery: a double click on its button turns it off, one click turns it on), then look at the [known incidents](../troubleshooting.md). Go back if the tablet stays unusable: it freezes, restarts by itself, or a function you need no longer works.

**What you keep and what you lose**, as long as you never erase the tablet:

| | |
|---|---|
| **Kept** | the tablet's Wi-Fi, its link with Home Assistant (nothing to pair again), your « Tab5 · » lists, your rooms and tiles, the history |
| **To set again** | from 3.13 (its betas included) to 3.12.1 or older, the tablet's own small settings: alarm clock, language, theme, screen auto-off, charge limit… They go back to their factory value, or to the one they had before the update ([why](https://esphome.io/blog/2026/12/16/esphome-2026-12/)). **Write them down first**, from the tablet's device page in Home Assistant. Tablet unavailable? Open each setting: its history shows the last value |
| **Lost** | what the newer version had added, and the changes you made by hand in the project's files |

**Do not go back to an older Home Assistant**: the older versions of the tablet work with the current one. One exception: if your weather warnings come from Météo-France, do not go below the 3.12.1 files, or Home Assistant 2026.12 and later would show a red warning as green.

## 1. Find the version and its files

1. Which version did you have before? With the « Tab5 » integration, open the `tab5_sauvegardes` folder in [Home Assistant's `config` folder](README.md#where-is-the-config-folder): take the most recent dated folder whose name does not end with the version you have now (the entity « Tab5 · HA files version » shows it): `20261226-221500_3.12.1` means 3.12.1. Otherwise, take the version just below yours that is not marked « Pre-release » on the [releases page](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases).
2. On that page, open that version, unfold *Assets* at the bottom, and download two files:
    - `tab5_home_assistant.zip`;
    - the `.factory.bin` of your device (not needed on a Tab5 that leaves a beta for the current stable version): `tab5-ha-hmi-st7123.factory.bin`, `…-st7121…`, `…-ili9881c…` or `…-waveshare-7b…`. Take the display chip you chose at the installation; it is also on the [sticker on the back](flash.md#from-the-install-page).

## 2. Put the Home Assistant files back

The same steps whether you installed with the Marketplace, HACS or by hand. In the Marketplace or HACS, do **not** pick an older version: both advise against it for going back.

You need the `config` folder open on your computer. With Home Assistant OS, that means *Samba share* ([how](README.md#where-is-the-config-folder)): *File editor* is not enough here.

1. Copy the `packages`, `custom_templates` and `blueprints` folders of `config` into a new folder of your computer, just in case. Unzip `tab5_home_assistant.zip` into **another, empty folder**.
2. Copy the **files**, folder by folder, and accept to replace those already there: the archive's `packages` files into `config/packages`, those of `custom_templates` into `config/custom_templates`, and `tab5_emplacements.yaml` into `config/blueprints/automation/tab5`. On a Mac, never drag a whole folder: « Replace » would delete your own files in it.
3. In `config/packages` and `config/custom_templates`, look for files starting with `tab5_` that are not in the unzipped archive: the newer version added them. Move them out of `config`, unless you created them yourself. From 3.13.0-rc.1 to 3.12.1 there are none.
4. *Settings → Tools → YAML → Check configuration*, then *Settings → ⋮ → Restart Home Assistant*.

**It worked if** the entity « Tab5 · HA files version » shows the version you wanted. Until the tablet follows, a notification may ask you to update these files: do not follow it, it goes away once the tablet is back on the older version.

Two special cases: if you imported the blueprint from its address, also copy `tab5_emplacements.yaml` from the archive over the one in `config/blueprints/automation/Axellum/`; if you use the optional shutter file `volet_serre_tracking.yaml`, copy it from `tab5_optionnel` into `config/packages`.

## 3. Put the firmware back

**Your Tab5 is on a beta and you want the current stable version?** Use the [install page](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/): your display chip, « Stable », *Connect and install*, *Update*, then *Install* to confirm. If it asks « Erase device », leave the box unticked. Then go to step 4.

**For any other version, on a Tab5**, use Espressif's tool (the maker of the chip), which takes a file from your computer:

1. Plug the tablet into the computer and open [ESP Tool](https://espressif.github.io/esptool-js/) in Chrome or Edge.
2. *Connect*, then pick « USB JTAG/serial debug unit ». Failure? Put the tablet in [download mode](flash.md#if-it-does-not-work), **reload the page (F5)** and press *Connect* again.
3. In *Flash Address*, replace `0x1000` with **`0x0`**. In *File*, pick your `.factory.bin`.
4. Leave *Erase all* unticked and never press *Erase Flash*: either one erases the Wi-Fi, the Home Assistant key and every setting.
5. *Program*, and wait for « Leaving... » in the black box: it is done. A line « Error » instead: **reload the page (F5)** and start again from item 2, without erasing. If the tablet does not restart, press its power button briefly.

**On a Waveshare 7B**, the browser never got through on the author's board; this goes through a small program, esptool:

1. Install [Python](https://www.python.org/downloads/). On Windows, accept what it offers to set up.
2. Open a terminal in the folder of the downloaded file. Windows: open that folder in the file explorer, type `cmd` in its address bar, *Enter*. Mac: open *Terminal*, type `cd`, **then a space**, drop the folder on the window, *Enter*.
3. Plug the computer into the board's « USB TO UART » port and find that port's name. Windows: Device Manager, « Ports », for example `COM10`. Mac: type `ls /dev/cu.*` in the terminal; the name is the whole line, `/dev/cu.` included. Several names? Unplug the board and look again: the one that disappears is the board's.
4. Type these two lines, with your port instead of `COM10` (on a Mac, `python3` instead of `python`; on Windows, `py` if `python` is not found). « Hash of data verified » says it worked:

    ```bash
    python -m pip install esptool
    python -m esptool --port COM10 --baud 921600 write-flash 0x0 tab5-ha-hmi-waveshare-7b.factory.bin
    ```

You compile your own firmware? Compile the older version again from its tag and send it as usual ([updates over Wi-Fi](build.md#updates-over-wi-fi)): with the same signing key, the tablet accepts it.

## 4. Check, then wait for the fix

- The home screen comes back and fills up. In Home Assistant, the « Firmware » entity shows the older version as installed.
- **Set the alarm clock again before the night**, then the settings you wrote down. **In 3.12.1 and 3.13.0-rc.1, it rings off by your time zone**, and perhaps in older versions: in France, one hour late in winter, two in summer. Set it earlier by as much (west of Greenwich, later), and try it once in the daytime.
- If the faulty version is a stable one, the « Firmware » entity offers it again: **do not press *Update***. Open it and press *Skip*: Home Assistant then stops offering this version, and *Update all* no longer installs it. Do the same for « Tab5 — fichiers HA · HA files » if it is offered. With the « Tab5 » integration, do not tick « Install the files of this version again now » either: it would put the newer files back.
- You left a beta? Also switch the beta files off, or the next ones will be offered to you. Marketplace: Tab5's ⋮ menu → *Exclude pre-releases*. HACS: turn off the « Pre-release » switch [you had turned on](updates.md#trying-a-beta).
- You have a Tab5 [dashboard](dashboard.md) and had accepted its update in *Repairs*? It stays the newer one. If some of its cards show an error, put the old one back: its copy is in `config/tab5_sauvegardes/tableaux/`, in a file whose name ends with the older version. Copy its whole content into the dashboard's *Raw configuration editor* ([where it is](dashboard.md)), in place of what is there, then *Save*.
- When a newer version comes out, update as usual ([updates](updates.md)), then **check the alarm clock and the settings again**: those you had in the faulty version may come back.

Tell what went wrong in an [issue](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/issues), with both version numbers: that is how it gets fixed.

**The tablet is unavailable in Home Assistant after this?** It was probably erased: [reinstalled with an erase](../troubleshooting.md#home-assistant-no-longer-connects-after-a-reinstall-with-erase-2026-10-19).

---

## Version Française

---

Une mise à jour s'est mal passée et vous voulez la version d'avant : remettez **les fichiers Home Assistant, puis le firmware de la tablette, tous deux de la même version**. Comptez une demi-heure, un ordinateur avec Chrome ou Edge et un câble USB-C qui transmet les données. L'entité « Firmware » de Home Assistant ne sait pas le faire : elle ne propose que la dernière version.

> [!NOTE]
> Ces étapes ont été vérifiées dans le code du projet et ses fichiers publiés. L'étape 2 a été jouée dans un Home Assistant 2026.12.3, de la 3.13.0-rc.1 à la 3.12.1. Le retour par l'USB reste **à essayer sur une vraie tablette**.

## Est-ce la peine ?

Débranchez d'abord la tablette, attendez dix secondes, rebranchez-la (avec une batterie : un double clic sur son bouton l'éteint, un clic la rallume), puis regardez les [incidents connus](../troubleshooting.md#version-française). Revenez en arrière si elle reste inutilisable : elle se fige, redémarre toute seule, ou une fonction dont vous avez besoin ne marche plus.

**Ce que vous gardez et ce que vous perdez**, tant que vous n'effacez jamais la tablette :

| | |
|---|---|
| **Gardé** | le Wi-Fi de la tablette, son lien avec Home Assistant (rien à associer de nouveau), vos listes « Tab5 · », vos pièces et vos tuiles, l'historique |
| **À régler de nouveau** | d'une 3.13 (bêtas comprises) à une 3.12.1 ou plus ancienne, les petits réglages de la tablette elle-même : réveil, langue, thème, extinction de l'écran, limite de charge… Ils reviennent à leur valeur d'usine, ou à celle d'avant la mise à jour ([pourquoi](https://esphome.io/blog/2026/12/16/esphome-2026-12/), en anglais). **Notez-les avant**, depuis la page de l'appareil dans Home Assistant. Tablette indisponible ? Ouvrez chaque réglage : son historique montre la dernière valeur |
| **Perdu** | ce que la version plus récente avait ajouté, et ce que vous aviez changé à la main dans les fichiers du projet |

**Ne revenez pas à un Home Assistant plus ancien** : les anciennes versions de la tablette marchent avec l'actuel. Une exception : si vos vigilances viennent de Météo-France, ne descendez pas sous les fichiers de la 3.12.1, sinon une vigilance rouge s'affiche en vert avec Home Assistant 2026.12 et suivants.

## 1. Trouver la version et ses fichiers

1. Quelle version aviez-vous avant ? Avec l'intégration « Tab5 », ouvrez le dossier `tab5_sauvegardes` dans le [dossier `config` de Home Assistant](README.md#où-trouver-le-dossier-config) : prenez le dossier daté le plus récent dont le nom ne se termine pas par la version que vous avez maintenant (l'entité « Tab5 · HA files version » la donne) : `20261226-221500_3.12.1` veut dire la 3.12.1. Sinon, prenez la version juste en dessous de la vôtre qui n'est pas marquée « Pre-release » sur la [page des releases](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases).
2. Sur cette page, ouvrez cette version, dépliez *Assets* tout en bas, et téléchargez deux fichiers :
    - `tab5_home_assistant.zip` ;
    - le `.factory.bin` de votre appareil (inutile sur un Tab5 qui quitte une bêta pour la stable du moment) : `tab5-ha-hmi-st7123.factory.bin`, `…-st7121…`, `…-ili9881c…` ou `…-waveshare-7b…`. Prenez la puce d'écran choisie à l'installation ; elle est aussi sur l'[autocollant au dos](flash.md#depuis-la-page-dinstallation).

## 2. Remettre les fichiers Home Assistant

Les mêmes étapes que vous ayez installé par le Marketplace, HACS ou à la main. Dans le Marketplace ou HACS, ne choisissez **pas** une version plus ancienne : tous deux le déconseillent pour revenir en arrière.

Il faut le dossier `config` ouvert sur votre ordinateur. Avec Home Assistant OS, cela passe par *Samba share* ([comment](README.md#où-trouver-le-dossier-config)) : *File editor* ne suffit pas ici.

1. Copiez les dossiers `packages`, `custom_templates` et `blueprints` de `config` dans un nouveau dossier de votre ordinateur, par précaution. Décompressez `tab5_home_assistant.zip` dans **un autre dossier, vide**.
2. Copiez les **fichiers**, dossier par dossier, en acceptant de remplacer ceux qui y sont : ceux de `packages` dans `config/packages`, ceux de `custom_templates` dans `config/custom_templates`, et `tab5_emplacements.yaml` dans `config/blueprints/automation/tab5`. Sur un Mac, ne glissez jamais un dossier entier : « Remplacer » effacerait vos propres fichiers.
3. Dans `config/packages` et `config/custom_templates`, cherchez les fichiers commençant par `tab5_` qui ne sont pas dans l'archive décompressée : la version plus récente les avait ajoutés. Sortez-les de `config`, sauf si vous les avez créés vous-même. De la 3.13.0-rc.1 à la 3.12.1, il n'y en a aucun.
4. *Paramètres → Outils → YAML → Vérifier la configuration*, puis *Paramètres → ⋮ → Redémarrer Home Assistant*.

**C'est bon si** l'entité « Tab5 · HA files version » affiche la version voulue. Tant que la tablette n'a pas suivi, une notification peut demander de mettre ces fichiers à jour : ne la suivez pas, elle disparaît une fois la tablette revenue à l'ancienne version.

Deux cas particuliers : si vous avez importé le blueprint par son adresse, copiez aussi `tab5_emplacements.yaml` de l'archive par-dessus celui de `config/blueprints/automation/Axellum/` ; si vous utilisez le fichier de volet facultatif `volet_serre_tracking.yaml`, copiez-le de `tab5_optionnel` dans `config/packages`.

## 3. Remettre le firmware

**Votre Tab5 est en bêta et vous voulez la version stable du moment ?** Passez par la [page d'installation](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/) : votre puce d'écran, « Stable », *Connecter et installer*, *Update*, puis *Install* pour confirmer. Si elle demande « Erase device », laissez la case décochée. Allez ensuite à l'étape 4.

**Pour toute autre version, sur un Tab5**, prenez l'outil d'Espressif (le fabricant de la puce), en anglais, qui accepte un fichier de votre ordinateur :

1. Branchez la tablette à l'ordinateur et ouvrez [ESP Tool](https://espressif.github.io/esptool-js/) dans Chrome ou Edge.
2. *Connect*, puis choisissez « USB JTAG/serial debug unit ». Échec ? Mettez la tablette en [mode téléchargement](flash.md#si-ça-ne-marche-pas), **rechargez la page (F5)** et refaites *Connect*.
3. Dans *Flash Address*, remplacez `0x1000` par **`0x0`**. Dans *File*, choisissez votre `.factory.bin`.
4. Laissez *Erase all* décoché et n'appuyez jamais sur *Erase Flash* : l'un comme l'autre efface le Wi-Fi, la clé de Home Assistant et tous les réglages.
5. *Program*, et attendez « Leaving... » dans le cadre noir : c'est fini. Une ligne « Error » à la place : **rechargez la page (F5)** et reprenez au point 2, sans effacer. Si la tablette ne redémarre pas, appuyez brièvement sur son bouton d'alimentation.

**Sur une Waveshare 7B**, le navigateur n'est jamais passé sur la carte de l'auteur ; on passe par un petit programme, esptool :

1. Installez [Python](https://www.python.org/downloads/). Sous Windows, acceptez ce qu'il propose de mettre en place.
2. Ouvrez un terminal dans le dossier du fichier téléchargé. Windows : ouvrez ce dossier dans l'explorateur de fichiers, tapez `cmd` dans sa barre d'adresse, *Entrée*. Mac : ouvrez *Terminal*, tapez `cd`, **puis une espace**, déposez le dossier sur la fenêtre, *Entrée*.
3. Branchez l'ordinateur au port « USB TO UART » de la carte et trouvez le nom de ce port. Windows : Gestionnaire de périphériques, « Ports », par exemple `COM10`. Mac : tapez `ls /dev/cu.*` dans le terminal ; le nom est la ligne entière, `/dev/cu.` compris. Plusieurs noms ? Débranchez la carte et regardez de nouveau : celui qui disparaît est le sien.
4. Tapez ces deux lignes, avec votre port à la place de `COM10` (sur un Mac, `python3` à la place de `python` ; sous Windows, `py` si `python` est introuvable). « Hash of data verified » dit que c'est bon :

    ```bash
    python -m pip install esptool
    python -m esptool --port COM10 --baud 921600 write-flash 0x0 tab5-ha-hmi-waveshare-7b.factory.bin
    ```

Vous compilez votre firmware ? Recompilez l'ancienne version depuis son tag et envoyez-la comme d'habitude ([mises à jour par le Wi-Fi](build.md#mises-à-jour-par-le-wi-fi)) : avec la même clé de signature, la tablette l'accepte.

## 4. Vérifier, puis attendre la correction

- L'accueil revient et se remplit. Dans Home Assistant, l'entité « Firmware » donne l'ancienne version comme installée.
- **Réglez de nouveau le réveil avant la nuit**, puis les réglages notés. **Dans la 3.12.1 et la 3.13.0-rc.1, il sonne décalé de votre fuseau horaire**, et peut-être aussi dans les plus anciennes : en France, une heure trop tard en hiver, deux en été. Réglez-le d'autant plus tôt (à l'ouest de Greenwich, plus tard), et essayez-le une fois en journée.
- Si la version fautive est une stable, l'entité « Firmware » la propose de nouveau : **n'appuyez pas sur *Mettre à jour***. Ouvrez-la et appuyez sur *Ignorer* : Home Assistant ne propose plus cette version, et *Tout mettre à jour* ne l'installe plus. Faites de même pour « Tab5 — fichiers HA · HA files » si elle est proposée. Avec l'intégration « Tab5 », ne cochez pas non plus « Réinstaller maintenant les fichiers de cette version » : cela remettrait les fichiers plus récents.
- Vous quittez une bêta ? Désactivez aussi les fichiers bêta, sinon les suivants vous seront proposés. Marketplace : menu ⋮ de Tab5 → *Exclure les versions préliminaires* (*Exclude pre-releases* en 2026.11). HACS : éteignez l'interrupteur « Pre-release » [que vous aviez allumé](updates.md#essayer-une-bêta).
- Vous avez un [tableau de bord](dashboard.md#version-française) Tab5 et aviez accepté sa mise à jour dans *Corrections* ? Il reste le plus récent. Si des cartes y montrent une erreur, remettez l'ancien : sa copie est dans `config/tab5_sauvegardes/tableaux/`, dans un fichier dont le nom finit par l'ancienne version. Copiez tout son contenu dans l'*Éditeur de configuration brute* du tableau de bord ([où il est](dashboard.md#version-française)), à la place de ce qui s'y trouve, puis *Enregistrer*.
- Quand une version plus récente sort, mettez à jour comme d'habitude ([mises à jour](updates.md#version-française)), puis **vérifiez encore le réveil et les réglages** : ceux que vous aviez dans la version fautive peuvent revenir.

Dites ce qui n'allait pas dans un [ticket](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/issues), avec les deux numéros de version : c'est ainsi que ça se corrige.

**La tablette est indisponible dans Home Assistant après cela ?** Elle a sans doute été effacée : [réinstallée avec effacement](../troubleshooting.md#home-assistant-ne-se-reconnecte-plus-après-une-réinstallation-avec-effacement-19102026).
