# Removing everything

## English · [Français](#version-française)

---

You are giving up on the tablet, giving it away, or want a clean Home Assistant again: this page removes what the seven steps added, first in Home Assistant, then on the tablet. Allow about half an hour. Your lights, sensors, calendars and your own files are not touched.

> [!NOTE]
> Steps 3 to 5 were played on a new Home Assistant 2026.12.3 holding the 3.12.1 files: nothing of the project was left at the end. The other steps come from the code and from the pages of Home Assistant, HACS, M5Stack and Waveshare; the tablet part is **still to be tried on a real tablet**.

**You only want to start over?** Do not remove anything: install the tablet again from the [install page](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/), with an erase ([how](flash.md#if-it-does-not-work); [on a 7B](flash.md#on-a-waveshare-7b)). **An update went wrong?** [Go back to the previous version](going-back.md).

Make a backup of Home Assistant first: *Settings → System → Backups*.

## 1. The automation, the dashboard and the tablet

Leave the tablet on, connected to its Wi-Fi: Home Assistant then also takes back the key it gave it.

1. *Settings → Automations & scenes*: delete the automation made from the blueprint (step 6 of the installation), one per tablet: ⋮ at the end of its line, *Delete*.
2. *Settings → Dashboards*: delete the Tab5 dashboard, if you made one.
3. *Settings → Devices & services → ESPHome*: on the line of the tablet, ⋮ → *Delete*. Its entities go with it. Home Assistant may then offer the tablet again under « Discovered »: leave it there, it goes away once the tablet is erased.

## 2. The « Tab5 » integration

Nothing to do here if you had unzipped the files by hand.

- **Marketplace** (Home Assistant 2026.11 or later): *Settings → Marketplace*, open Tab5, ⋮ in the upper-right corner → *Uninstall*, then *Delete and uninstall* ([Home Assistant's page](https://www.home-assistant.io/integrations/marketplace/)). If Tab5 stays listed under the repositories added from a link, remove it there too.
- **HACS**: first *Settings → Devices & services → Tab5*, ⋮ → *Delete*; then, in HACS, ⋮ at the end of the Tab5 line → *Remove* ([HACS's page](https://www.hacs.xyz/docs/use/repositories/dashboard/)).

If Home Assistant asks for a restart, wait for the end of step 3. **The files stay**: the integration never deletes them by itself, that is the next step.

## 3. The files

Open [Home Assistant's `config` folder](README.md#where-is-the-config-folder), with *Samba share* for instance, and delete:

| In | Delete |
|---|---|
| `packages/` | the files starting with `tab5_`, and `volet_serre_tracking.yaml` if you had copied it there |
| `custom_templates/` | the files starting with `tab5_` |
| `blueprints/automation/` | the `tab5` folder; if you had imported the blueprint from its address, also `tab5_emplacements.yaml` in the `Axellum` folder |
| `config/` itself | the `tab5_optionnel` folder, if you had unzipped the files by hand |

Three things to look at before deleting:

- **A `tab5_…` file that you created yourself** is yours: keep it. In doubt, copy the folders to your computer first.
- **`tab5_sauvegardes/`** holds the old copies of your files, of your automations and of your dashboards that the integration had replaced. Delete it last, once everything else works.
- **The line `packages: !include_dir_named packages`** of `configuration.yaml`: leave it if the `packages` folder still holds files of yours. Left with an empty folder, it does no harm. Same for `system_log: fire_event: true`: remove it only if you had added it for the tablet.

Then *Developer tools → YAML → Check configuration*, and *Settings → ⋮ → Restart Home Assistant*.

## 4. The names left behind

After the restart, Home Assistant still remembers the « Tab5 · » lists, scripts and automations (about 180), marked with a red icon: it no longer finds them.

1. *Settings → Devices & services → Entities*, search **tab5**.
2. Tap the button with ticked lines, left of the search (« Enter selection mode »), then tick the box at the top of the list: every line is selected. **Untick those that are yours**, if you gave « tab5 » to something else.
3. ⋮, top right → *Delete selected*, then *Delete*.
4. Only if you had copied `volet_serre_tracking.yaml`: do the same with **volet_serre**.

If a line does not go away, its file is still there: look again at step 3.

## 5. Check

<div class="reussi" markdown>

**It worked if** searching **tab5** in the entities finds nothing any more, *Settings → System → Repairs* says nothing about Tab5, and your other automations work as before.

</div>

What you may have created yourself for the tablet is still there: a voice assistant, a calendar, the « Tab5 · alerte » label. Delete it if it is no longer useful.

## 6. The tablet

**You are giving it away or selling it? Erase it, a restart is not enough**: it keeps your Wi-Fi password and the settings of your home until then.

### A Tab5

1. Plug the tablet into a computer, with a USB-C cable that carries data, and open [ESP Tool](https://espressif.github.io/esptool-js/) in Chrome or Edge. It is made by Espressif, the maker of the chip.
2. *Connect*, then pick « USB JTAG/serial debug unit ». Failure? Put the tablet in [download mode](flash.md#if-it-does-not-work), reload the page and press *Connect* again.
3. Press *Erase Flash* and wait for the end. **Everything is erased**: the screen stays black, and that is normal.
4. To put M5Stack's demo back, the one of a new tablet, follow [M5Stack's page](https://docs.m5stack.com/en/guide/restore_factory/m5tab5): it goes through their program, M5Burner. Close the ESP Tool page first: two programs cannot use the same port.

This project locks nothing in the chip: any other firmware for the Tab5 can be installed over USB ([ADR-0020](../decisions/0020-no-secret-firmware-signed-ota.md)).

### A Waveshare 7B

1. Follow steps 2 to 4 of [the 7B installation](flash.md#on-a-waveshare-7b): Python, a terminal, the « USB TO UART » port.
2. Erase the board, with your port in place of `COM10` (on a Mac, `python3` in place of `python`):

    ```bash
    python -m pip install esptool
    python -m esptool --port COM10 --baud 921600 erase-flash
    ```

    « Flash memory erased successfully » says it is done.

3. To put Waveshare's demo back, download the « Factory Firmware » file of [their page](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-7B/Firmware-Flashing) and write it at the address `0x0`, with the tool that page describes. A copy of your own board saved before the first installation is only a fallback: on the author's board, a small part could not be read.

Something in the project made you give up? Say it in an [issue](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/issues): that is how it gets better.

---

## Version Française

---

Vous renoncez à la tablette, vous la donnez, ou vous voulez retrouver un Home Assistant propre : cette page retire ce que les sept étapes ont ajouté, d'abord dans Home Assistant, puis sur la tablette. Comptez une demi-heure. Vos lumières, vos capteurs, vos agendas et vos propres fichiers ne sont pas touchés.

> [!NOTE]
> Les étapes 3 à 5 ont été jouées sur un Home Assistant 2026.12.3 neuf, avec les fichiers de la 3.12.1 : à la fin, il ne restait rien du projet. Les autres viennent du code et des pages de Home Assistant, HACS, M5Stack et Waveshare ; la partie sur la tablette reste **à essayer sur une vraie tablette**.

**Vous voulez seulement repartir de zéro ?** Ne retirez rien : réinstallez la tablette depuis la [page d'installation](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/), avec effacement ([comment](flash.md#si-ça-ne-marche-pas) ; [sur une 7B](flash.md#sur-une-waveshare-7b)). **Une mise à jour s'est mal passée ?** [Revenez à la version précédente](going-back.md#version-française).

Faites d'abord une sauvegarde de Home Assistant : *Paramètres → Système → Sauvegardes*.

## 1. L'automatisation, le tableau de bord et la tablette

Laissez la tablette allumée et connectée à son Wi-Fi : Home Assistant lui reprend alors aussi la clé qu'il lui avait donnée.

1. *Paramètres → Automatisations et scènes* : supprimez l'automatisation faite depuis le blueprint (étape 6 de l'installation), une par tablette : ⋮ au bout de sa ligne, *Supprimer*.
2. *Paramètres → Tableaux de bord* : supprimez le tableau de bord Tab5, si vous en aviez fait un.
3. *Paramètres → Appareils et services → ESPHome* : sur la ligne de la tablette, ⋮ → *Supprimer*. Ses entités partent avec elle. Home Assistant peut alors proposer de nouveau la tablette sous « Découvertes » : laissez-la, elle disparaît une fois la tablette effacée.

## 2. L'intégration « Tab5 »

Rien à faire ici si vous aviez décompressé les fichiers à la main.

- **Marketplace** (Home Assistant 2026.11 ou plus récent) : *Paramètres → Marketplace*, ouvrez Tab5, ⋮ en haut à droite → *Uninstall* (désinstaller), puis *Delete and uninstall* (supprimer et désinstaller ; [page de Home Assistant](https://www.home-assistant.io/integrations/marketplace/), en anglais). Si Tab5 reste dans la liste des dépôts ajoutés par un lien, retirez-le aussi de là.
- **HACS** : d'abord *Paramètres → Appareils et services → Tab5*, ⋮ → *Supprimer* ; puis, dans HACS, ⋮ au bout de la ligne Tab5 → *Remove* (retirer ; [page de HACS](https://www.hacs.xyz/docs/use/repositories/dashboard/), en anglais).

Si Home Assistant demande à redémarrer, attendez la fin de l'étape 3. **Les fichiers restent** : l'intégration ne les efface jamais d'elle-même, c'est l'étape suivante.

## 3. Les fichiers

Ouvrez le [dossier `config` de Home Assistant](README.md#où-trouver-le-dossier-config), avec *Samba share* par exemple, et supprimez :

| Dans | Supprimez |
|---|---|
| `packages/` | les fichiers commençant par `tab5_`, et `volet_serre_tracking.yaml` si vous l'y aviez copié |
| `custom_templates/` | les fichiers commençant par `tab5_` |
| `blueprints/automation/` | le dossier `tab5` ; si vous aviez importé le blueprint par son adresse, aussi `tab5_emplacements.yaml` dans le dossier `Axellum` |
| `config/` même | le dossier `tab5_optionnel`, si vous aviez décompressé les fichiers à la main |

Trois choses à regarder avant de supprimer :

- **Un fichier `tab5_…` que vous avez créé vous-même** est à vous : gardez-le. Dans le doute, copiez d'abord les dossiers sur votre ordinateur.
- **`tab5_sauvegardes/`** garde les anciennes copies de vos fichiers, de vos automatisations et de vos tableaux de bord que l'intégration avait remplacés. Supprimez-le en dernier, quand tout le reste marche.
- **La ligne `packages: !include_dir_named packages`** de `configuration.yaml` : laissez-la si le dossier `packages` contient encore des fichiers à vous. Avec un dossier vide, elle ne gêne pas. De même pour `system_log: fire_event: true` : ne la retirez que si vous l'aviez ajoutée pour la tablette.

Puis *Outils de développement → YAML → Vérifier la configuration*, et *Paramètres → ⋮ → Redémarrer Home Assistant*.

## 4. Les noms qui restent

Après le redémarrage, Home Assistant se souvient encore des listes, scripts et automatisations « Tab5 · » (environ 180), marqués d'une icône rouge : il ne les trouve plus.

1. *Paramètres → Appareils et services → Entités*, cherchez **tab5**.
2. Touchez le bouton aux lignes cochées, à gauche de la recherche (« Passer en mode sélection »), puis cochez la case en haut de la liste : toutes les lignes sont choisies. **Décochez celles qui sont à vous**, si vous aviez donné le nom « tab5 » à autre chose.
3. ⋮ en haut à droite → *Supprimer la sélection*, puis *Supprimer*.
4. Seulement si vous aviez copié `volet_serre_tracking.yaml` : refaites de même avec **volet_serre**.

Une ligne ne part pas ? Son fichier est encore là : reprenez l'étape 3.

## 5. Vérifier

<div class="reussi" markdown>

**C'est bon si** chercher **tab5** dans les entités ne trouve plus rien, que *Paramètres → Système → Corrections* ne dit rien sur Tab5, et que vos autres automatisations marchent comme avant.

</div>

Ce que vous aviez peut-être créé vous-même pour la tablette est toujours là : un assistant vocal, un agenda, l'étiquette « Tab5 · alerte ». Supprimez-le s'il ne sert plus.

## 6. La tablette

**Vous la donnez ou la vendez ? Effacez-la, la redémarrer ne suffit pas** : jusque-là, elle garde le mot de passe de votre Wi-Fi et les réglages de votre maison.

### Un Tab5

1. Branchez la tablette à un ordinateur, avec un câble USB-C qui transmet les données, et ouvrez [ESP Tool](https://espressif.github.io/esptool-js/) (en anglais) dans Chrome ou Edge. Il est fait par Espressif, le fabricant de la puce.
2. *Connect*, puis choisissez « USB JTAG/serial debug unit ». Échec ? Mettez la tablette en [mode téléchargement](flash.md#si-ça-ne-marche-pas), rechargez la page et refaites *Connect*.
3. Appuyez sur *Erase Flash* et attendez la fin. **Tout est effacé** : l'écran reste noir, c'est normal.
4. Pour remettre la démo de M5Stack, celle d'une tablette neuve, suivez [la page de M5Stack](https://docs.m5stack.com/en/guide/restore_factory/m5tab5) (en anglais) : elle passe par leur programme, M5Burner. Fermez d'abord la page ESP Tool : deux programmes ne peuvent pas utiliser le même port.

Ce projet ne verrouille rien dans la puce : tout autre firmware pour le Tab5 s'installe par l'USB ([ADR-0020](../decisions/0020-no-secret-firmware-signed-ota.md)).

### Une Waveshare 7B

1. Suivez les étapes 2 à 4 de [l'installation de la 7B](flash.md#sur-une-waveshare-7b) : Python, un terminal, le port « USB TO UART ».
2. Effacez la carte, avec votre port à la place de `COM10` (sur un Mac, `python3` à la place de `python`) :

    ```bash
    python -m pip install esptool
    python -m esptool --port COM10 --baud 921600 erase-flash
    ```

    « Flash memory erased successfully » dit que c'est fait.

3. Pour remettre la démo de Waveshare, téléchargez le fichier « Factory Firmware » de [leur page](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-7B/Firmware-Flashing) (en anglais) et écrivez-le à l'adresse `0x0`, avec l'outil que cette page décrit. Une copie de votre propre carte, sauvegardée avant la première installation, n'est qu'un secours : sur la carte de l'auteur, une petite partie n'a pas pu être lue.

Quelque chose dans le projet vous a fait renoncer ? Dites-le dans un [ticket](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/issues) : c'est ainsi qu'il s'améliore.
