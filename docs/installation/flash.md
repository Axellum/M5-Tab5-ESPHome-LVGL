# Step 2 — Install the firmware

## English · [Français](#version-française)

---

The firmware installs from the [install page](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/), over USB: nothing to compile, it is built and signed by the project ([ADR-0022](../decisions/0022-published-firmware-pages-channels.md)). You need a computer with **Chrome or Edge** and a **USB-C cable that carries data**. Pick how to install:

<div class="deux-chemins">
<p><a class="chemin recommande" href="#from-the-install-page"><strong>From the install page</strong> <em>recommended</em><br>Four steps in the browser, nothing to compile.</a></p>
<p><a class="chemin" href="build.md"><strong>Compile it yourself</strong><br>Your own changes: build your own firmware.</a></p>
</div>

**You have a Waveshare ESP32-P4 7B** (another board, 7-inch)? Skip this page's first part: it has [its own steps](#on-a-waveshare-7b).

## From the install page

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Open the install page.** Open the [install page](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/) in **Chrome or Edge, on a computer**: it talks to the tablet through Web Serial, which other browsers and phones lack (the page says so in place of its button). Plug the tablet into the computer with a **USB-C cable that carries data**.

2. **Pick your display chip.** It is printed on the sticker on the back of the tablet, just above the Espressif logo. Each one has its own firmware ([hardware revisions](../hardware.md#hardware-revisions)):

    | Display chip | Units made | With this firmware |
    |---|---|---|
    | ST7123 | October 2025 → April 2026 | the author's unit, used every day |
    | ST7121 | since April 2026 | the author's second tablet since 21 Oct 2026, and another user's unit since October 2026 |
    | ILI9881C | May → October 2025 | built, never tested |

    A unit labelled « ST7123 » may carry an ST7121: if you are unsure, try one, then the other.

    The page also lists the Waveshare 7B, but [its own steps](#on-a-waveshare-7b) are those that worked.

3. **Pick the channel.** **Stable**, unless you want to try the next version before everyone (**Beta**). [More on channels](#3-pick-the-channel).

4. **Connect and install.** Press *Connect and install*. The browser lists the serial ports: the tablet is « USB JTAG/serial debug unit ». If several ports have that name, unplug the tablet: the one that disappears is the tablet's. Then:

    - **A new tablet** (it comes with M5Stack's demo): *Install*, tick « Erase device », *Next*, then *Install* again.
    - **A tablet already installed**: *Update*, without erasing: it keeps its Wi-Fi, its Home Assistant key and its settings. If the page offers *Install* instead (it does not recognise the firmware on the tablet), leave « Erase device » unticked in the box that follows: an erase also takes the Home Assistant key and the screen settings, and Home Assistant then waits for a confirmation ([reinstalled with an erase](../troubleshooting.md#home-assistant-no-longer-connects-after-a-reinstall-with-erase-2026-10-19)).

    It takes a few minutes: keep the page in front and the cable plugged in until « Installation complete! ». Press *Next*: the same window goes on to the Wi-Fi, that is [step 3](wifi.md). An updated tablet keeps its Wi-Fi: close the window, step 3 is not needed.

</div>

<div class="animation" markdown>

![The install page step by step: the board picked, Connect and install, Install in the window, Erase device, then the confirmation](../images/installation/page_installation_en.webp)

In the animation: **1** your display chip · **2** *Connect and install*, then the port in Chrome's own list (not shown) · **3** *Install* (*Update* on a tablet already installed) · **4** *Erase device*, then *Next*: tick it on a new tablet, **never on a tablet already installed** · **5** *Install* again to confirm.

</div>

</div>

<div class="reussi" markdown>

**It worked if** the window says « Installation complete! », then offers to set the Wi-Fi after *Next*. Closing the window restarts the tablet once: that is normal.

**On the tablet's screen**: a loading bar, then the home screen, in French. It is almost empty for now, and that is normal: the clock needs the Wi-Fi ([step 3](wifi.md)) to know the time, and the weather, the rooms and the tiles come with steps 4 to 6.

</div>

### The screen is in French

It is the language of a new tablet. Six others are ready, and you change it on the tablet itself, without Home Assistant:

1. Once the home screen has been there for half a minute, tap the **gear** button, top right.
2. Tap **« Apparence »** (appearance), at the bottom of the window.
3. Under **« Langue »** (language), tap **‹** or **›** until your language shows, then tap its name: each one is written in its own language (*English*, *Deutsch*, *Nederlands*, *Español*, *Italiano*, *Türkçe*).
4. Tap **« Confirmer »** (confirm): the tablet restarts in that language.

You can also change it later in Home Assistant, on the tablet's device page: the entity is called « Langue » on a new tablet, « Language » once its entities have their English names ([tablet settings](settings.md)).

<a id="if-it-does-not-work"></a>

<details markdown>
<summary>It does not work?</summary>

- **No port in the list**: check first that the tablet is on, with its screen lit (if not, press its power button once). A cable that only charges shows no port: try another cable, then another USB port of the computer. Still nothing: put the tablet in download mode (next item). One user got there by unplugging the cable, pressing that button, then plugging the cable back in.
- **« Failed to initialize… holding the BOOT button »**: the Tab5 has no BOOT button. Hold its only button, the power one, for about 2 s, until the internal green LED blinks fast, then release it: the tablet is in download mode. Start *Connect and install* again; at the end, a short press on that button restarts it.
- **The same message on the Waveshare 7B**: follow [its own steps](#on-a-waveshare-7b). On 29 Oct 2026 the page never got through on the author's board: « Failed to initialize » on its « USB » port, « Possible serial noise » on « USB TO UART », and the same in download mode (BOOT and RESET).
- **The install is complete, but the window does not offer the Wi-Fi** (only *Install* and *Logs & Console*): the tablet did not answer in time. Do not install again: close the window, wait for the home screen, then *Connect and install* again and *Connect to Wi-Fi*, or [use a phone](wifi.md#without-a-cable-with-a-phone).
- **No *Install* button**: the same version is already on the tablet. To start from scratch, « Erase User Data » (in red, at the bottom) erases everything, Wi-Fi, key and settings included (alarm clock, brightness…: note them in Home Assistant first), then installs again; Home Assistant then asks for a confirmation ([reinstalled with an erase](../troubleshooting.md#home-assistant-no-longer-connects-after-a-reinstall-with-erase-2026-10-19)).
- **« This browser has no Web Serial »**: Chrome or Edge, on a computer.
- **The screen is not right after the install**: the wrong display chip, maybe: a sticker saying « ST7123 » may hide an ST7121. Install the other one (*Update*, without erasing).

Other cases already met on this tablet: [known incidents](../troubleshooting.md).

</details>

## On a Waveshare 7B

On the author's board, the browser did not get through on 29 Oct 2026; a small free program, **esptool**, did. Seven steps, nothing to compile, on a computer with Windows or a Mac (Linux: [see below](#7b-not-working)). Only for the **ESP32-P4-WIFI6-Touch-LCD-7B**: the firmware of a Tab5 does not suit it, nor the reverse.

> [!NOTE]
> The « erase » and « write » commands of step 5 and the Wi-Fi of step 6 are those that worked on the author's board, with esptool 5.3.1 on Windows. The rest was checked against the published files and esptool 5.7.0, and is **still to be tried on a real 7B**.

<div class="etapes" markdown>

1. **Download the firmware**: [tab5-ha-hmi-waveshare-7b.factory.bin](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases/latest/download/tab5-ha-hmi-waveshare-7b.factory.bin), the latest stable version (about 5 MB; on the beta, [take its own file](#7b-not-working)). Leave it in your downloads folder, and keep its name.

2. **Install Python**, the program esptool needs: [python.org/downloads](https://www.python.org/downloads/), the big button. On Windows, accept what it offers to set up.

3. **Open a terminal in the folder of that file**, a window where you type commands. Open it after installing Python, not before.

    - *Windows*: open the downloads folder in the file explorer, click in its address bar, type `cmd`, then *Enter*.
    - *Mac*: open *Terminal*, type `cd`, then a space, drop the downloads folder on the window, then *Enter*.

4. **Plug in the board and find its port.** First unplug any other tablet or electronic board from the computer. This one has two USB-C ports: take the one marked **« USB TO UART »**, with a cable that carries data. Then look for the port's name:

    - *Windows*: right-click the Start button, *Device Manager*, unfold *Ports (COM & LPT)*. The name is `COM` and a number, for example `COM10`.
    - *Mac*: type `ls /dev/cu.*` in the terminal, then *Enter*. The name is a whole line, `/dev/cu.` included.

    **Make sure it is the right one**, even if there is only one name: unplug the board and look again, the name that disappears is the board's. Plug it back in. No name disappears: [see below](#7b-not-working).

5. **Check the board, then install.** Type these lines one at a time, each followed by *Enter*, and wait for the end of each. Put **your port** in place of `COM10`; on a Mac, type `python3` in place of `python`.

    ```bash
    python -m pip install esptool
    python -m esptool --port COM10 chip-id
    ```

    The first line installs esptool. The second changes nothing on the board: it must show **« ESP32-P4 »** and a **« revision » of v3.1 or higher** (v3.2 on the author's). **Another chip, or a lower revision? Stop there**: it is another board (the author's Tab5s show v1.3), or a 7B with an older chip, on which this firmware cannot start. An error message instead? [See below](#7b-not-working).

    Right revision? Go on (the last line is long: copy it whole, it ends with `.factory.bin`):

    ```bash
    python -m esptool --port COM10 --baud 921600 erase-flash
    python -m esptool --port COM10 --baud 921600 write-flash 0x0 tab5-ha-hmi-waveshare-7b.factory.bin
    ```

    The first line erases the board, factory demo included, and ends with « Flash memory erased successfully ». The second writes the firmware and says « Hash of data verified ». The board then restarts by itself; otherwise, press its RESET button.

    **This project's firmware is already on the board?** Skip the « erase-flash » line: it would also erase the Wi-Fi, the Home Assistant key and the settings.

6. **Give it your Wi-Fi.** Move the cable to the other USB-C port, **« USB »**: the Wi-Fi window answers only there. The board restarts: wait for the home screen. Open the [install page](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/) in Chrome or Edge, pick « Waveshare ESP32-P4 7B », *Connect and install*, choose the port (« USB JTAG/serial debug unit » on a Tab5; to be confirmed here), then *Connect to Wi-Fi* (do **not** press *Install*). Or without a cable, [with a phone](wifi.md#without-a-cable-with-a-phone).

7. **Carry on with the guide**: [step 4, add it to Home Assistant](add-to-home-assistant.md), within 30 minutes of its start. From then on it is like a Tab5, and its updates come from Home Assistant.

</div>

<div class="reussi" markdown>

**It worked if** the screen shows a loading bar, then the home screen, in French and almost empty: that is normal ([change the language](#the-screen-is-in-french)).

</div>

<a id="7b-not-working"></a>

<details markdown>
<summary>It does not work on the 7B?</summary>

- **`python` is not found, or opens the Microsoft Store**: close the terminal, open a new one (step 3). On Windows, still nothing: type `py` in place of `python`.
- **No port shows up**: try another cable (one that only charges shows none), then another USB port of the computer. Still nothing: install the driver of the board's USB chip, a CH343 ([Windows and Mac, explained by Adafruit](https://learn.adafruit.com/how-to-install-drivers-for-wch-usb-to-serial-chips-ch9102f-ch9102)), then unplug the board and plug it back in.
- **« Could not open COM10, the port is busy or doesn't exist »**: the name is wrong, or another program uses the port. Close the install page and any other window that talks to the board, then type the line again.
- **« Failed to connect »**: hold BOOT, press and release RESET, release BOOT, then type the line again. Press RESET at the end.
- **It stops midway**: type the same line again with `115200` in place of `921600`: slower, but it copes better with a poor cable.
- **« No such file »** (the file is not found): the terminal is not in the right folder (step 3), or the browser renamed the file, for example with « (1) »: give it back its name.
- **Home Assistant already knew this board**: after the erase, it asks for a confirmation ([reinstalled with an erase](../troubleshooting.md#home-assistant-no-longer-connects-after-a-reinstall-with-erase-2026-10-19)).
- **On Linux**: `python3 -m venv esp`, then `esp/bin/pip install esptool`, and `esp/bin/python` in place of `python`. The port is often `/dev/ttyACM0`. « Permission denied »: add yourself to the group that owns the port (`dialout` on Debian and Ubuntu), then log in again.
- **You want the beta**: not 3.13.0-rc.1, whose firmware can crash at startup on this board ([details](../troubleshooting.md#waveshare-7b-crash-at-startup-update-undone-2026-12-28)); 3.12.1 does not have this fault. For another beta, its file is in *Assets*, at the bottom of the version marked « Pre-release » on the [releases page](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases), with its `tab5_home_assistant.zip` ([more](#3-pick-the-channel)).

</details>

## 3. Pick the channel

**Stable** unless you want to try the next version before everyone (**Beta**, which moves on to the next stable one). The tablet's updates then show up in Home Assistant ([updates](updates.md)). A tablet on Beta gets the next betas, then the stable version, and stays on Stable from then on: to try another beta after that, install again and pick Beta. To switch channels later, install again from the page, without erasing. On Beta, also take `tab5_home_assistant.zip` from that pre-release (*Assets* on its [releases page](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases)), or let the HACS integration do it with beta versions switched on: the files of the stable release do not have what the pre-release adds on the Home Assistant side. **On a Waveshare 7B, do not take 3.13.0-rc.1**: it can crash at startup there ([details](../troubleshooting.md#waveshare-7b-crash-at-startup-update-undone-2026-12-28)).

## Check a download (optional)

From the release after 3.8.0-rc.3, each release carries a `SHA256SUMS` file and a signed attestation of where its files were built (the GitHub account, the repository, the commit). To check a file you downloaded by hand, from the folder holding it:

```bash
sha256sum -c SHA256SUMS --ignore-missing
gh attestation verify tab5-ha-hmi-st7123.ota.bin --repo Axellum/M5-Tab5-ESPHome-LVGL
```

The install page and the tablet do not need this: the tablet only accepts a firmware signed with the project key ([ADR-0020](../decisions/0020-no-secret-firmware-signed-ota.md)), and the page checks the SHA-256 of the manifest.

**Next: [step 3, Wi-Fi](wifi.md).**

---

## Version Française

---

Le firmware s'installe depuis la [page d'installation](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/), par l'USB : rien à compiler, il est compilé et signé par le projet ([ADR-0022](../decisions/0022-published-firmware-pages-channels.md)). Il vous faut un ordinateur avec **Chrome ou Edge** et un **câble USB-C qui transmet les données**. Choisissez comment installer :

<div class="deux-chemins">
<p><a class="chemin recommande" href="#depuis-la-page-dinstallation"><strong>Depuis la page d'installation</strong> <em>recommandé</em><br>Quatre étapes dans le navigateur, rien à compiler.</a></p>
<p><a class="chemin" href="build.md#version-française"><strong>Le compiler soi-même</strong><br>Vos propres changements : compiler son propre firmware.</a></p>
</div>

**Vous avez une Waveshare ESP32-P4 7B** (une autre carte, 7 pouces) ? Sautez le début de cette page : elle a [ses propres étapes](#sur-une-waveshare-7b).

## Depuis la page d'installation

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Ouvrez la page d'installation.** Ouvrez la [page d'installation](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/) dans **Chrome ou Edge, sur un ordinateur** : elle parle à la tablette par Web Serial, que les autres navigateurs et les téléphones n'ont pas (la page le dit à la place de son bouton). Branchez la tablette à l'ordinateur avec un **câble USB-C qui transmet les données**.

2. **Choisissez votre puce d'écran.** Elle est écrite sur l'autocollant au dos de la tablette, juste au-dessus du logo Espressif. Chacune a son firmware ([révisions matérielles](../hardware.md#révisions-matérielles)) :

    | Puce d'écran | Fabriquées | Avec ce firmware |
    |---|---|---|
    | ST7123 | octobre 2025 → avril 2026 | celle de l'auteur, utilisée tous les jours |
    | ST7121 | depuis avril 2026 | la deuxième tablette de l'auteur depuis le 21/10/2026, et celle d'un autre utilisateur depuis octobre 2026 |
    | ILI9881C | mai → octobre 2025 | compilée, jamais essayée |

    Une tablette étiquetée « ST7123 » peut porter une ST7121 : dans le doute, essayez l'une, puis l'autre.

    La page propose aussi la Waveshare 7B, mais [ses propres étapes](#sur-une-waveshare-7b) sont celles qui ont marché.

3. **Choisissez le canal.** **Stable**, sauf si vous voulez essayer la prochaine version avant tout le monde (**Bêta**). [Plus de détails sur les canaux](#3-choisir-le-canal).

4. **Connectez et installez.** Appuyez sur *Connecter et installer*. Le navigateur liste les ports série : la tablette s'appelle « USB JTAG/serial debug unit ». Si plusieurs ports portent ce nom, débranchez la tablette : celui qui disparaît est le sien. Ensuite :

    - **Une tablette neuve** (elle porte la démo de M5Stack) : *Install*, cochez « Erase device » (effacer l'appareil), *Next* (suivant), puis encore *Install*.
    - **Une tablette déjà installée** : *Update*, sans effacer : elle garde son Wi-Fi, sa clé de Home Assistant et ses réglages. Si la page propose *Install* à la place (elle ne reconnaît pas le firmware de la tablette), laissez « Erase device » décoché dans la boîte qui suit : un effacement emporte aussi la clé de Home Assistant et les réglages de l'écran, et Home Assistant attend ensuite une confirmation ([réinstallée avec effacement](../troubleshooting.md#home-assistant-ne-se-reconnecte-plus-après-une-réinstallation-avec-effacement-19102026)).

    Comptez quelques minutes : gardez la page au premier plan et le câble branché jusqu'à « Installation complete! » (installation terminée). Appuyez sur *Next* : la même fenêtre passe au Wi-Fi, c'est l'[étape 3](wifi.md#version-française). Une tablette mise à jour garde son Wi-Fi : fermez la fenêtre, l'étape 3 est inutile.

</div>

<div class="animation" markdown>

![La page d'installation pas à pas : la carte choisie, Connecter et installer, Install dans la fenêtre, Erase device, puis la confirmation](../images/installation/page_installation_fr.webp)

Dans l'animation : **1** votre puce d'écran · **2** *Connecter et installer*, puis le port dans la liste de Chrome (non montrée) · **3** *Install* (*Update* sur une tablette déjà installée) · **4** *Erase device* (effacer l'appareil), puis *Next* (suivant) : à cocher sur une tablette neuve, **jamais sur une tablette déjà installée** · **5** encore *Install* pour confirmer.

</div>

</div>

<div class="reussi" markdown>

**C'est bon si** la fenêtre dit « Installation complete! », puis propose de régler le Wi-Fi après *Next*. Fermer la fenêtre redémarre la tablette une fois : c'est normal.

**Sur l'écran de la tablette** : une barre de chargement, puis l'accueil, en français. Il est presque vide pour l'instant, et c'est normal : l'horloge attend le Wi-Fi ([étape 3](wifi.md#version-française)) pour avoir l'heure, et la météo, les pièces et les tuiles arrivent avec les étapes 4 à 6.

</div>

### L'écran est en français

C'est la langue d'une tablette neuve. Six autres sont prêtes, et le changement se fait sur la tablette même, sans Home Assistant :

1. Quand l'accueil est affiché depuis une demi-minute, touchez le bouton **engrenage**, en haut à droite.
2. Touchez **« Apparence »**, en bas de la fenêtre.
3. Sous **« Langue »**, touchez **‹** ou **›** jusqu'à la vôtre, puis touchez son nom : chacune est écrite dans sa langue (*English*, *Deutsch*, *Nederlands*, *Español*, *Italiano*, *Türkçe*).
4. Touchez **« Confirmer »** : la tablette redémarre dans cette langue.

Elle se change aussi plus tard dans Home Assistant, sur la page de l'appareil de la tablette : l'entité s'appelle « Langue » sur une tablette neuve, « Language » une fois ses entités passées à leurs noms anglais ([réglages de la tablette](settings.md#version-française)).

<a id="si-ça-ne-marche-pas"></a>

<details markdown>
<summary>Ça ne marche pas ?</summary>

- **Aucun port dans la liste** : vérifiez d'abord que la tablette est allumée, écran éclairé (sinon, appuyez une fois sur son bouton d'alimentation). Un câble qui ne fait que charger ne montre aucun port : essayez un autre câble, puis un autre port USB de l'ordinateur. Toujours rien : mettez la tablette en mode téléchargement (point suivant). Un utilisateur y est arrivé en débranchant le câble, en appuyant sur ce bouton, puis en rebranchant le câble.
- **« Failed to initialize… holding the BOOT button »** : le Tab5 n'a pas de bouton BOOT. Maintenez son seul bouton, celui d'alimentation, environ 2 s, jusqu'à ce que la LED verte interne clignote vite, puis relâchez-le : la tablette est en mode téléchargement. Relancez *Connecter et installer* ; à la fin, un appui court sur ce bouton la redémarre.
- **Le même message sur la Waveshare 7B** : suivez [ses propres étapes](#sur-une-waveshare-7b). Le 29/10/2026, la page n'est jamais passée sur la carte de l'auteur : « Failed to initialize » par son port « USB », « Possible serial noise » par « USB TO UART », et pareil en mode téléchargement (BOOT et RESET).
- **L'installation est terminée, mais la fenêtre ne propose pas le Wi-Fi** (seulement *Install* et *Logs & Console*) : la tablette n'a pas répondu à temps. Ne réinstallez pas : fermez la fenêtre, attendez l'accueil, puis de nouveau *Connecter et installer* et *Connect to Wi-Fi*, ou [passez par un téléphone](wifi.md#sans-câble-avec-un-téléphone).
- **Pas de bouton *Install*** : la même version est déjà sur la tablette. Pour repartir de zéro, « Erase User Data » (en rouge, en bas) efface tout, Wi-Fi, clé et réglages compris (réveil, luminosité… : notez-les d'abord dans Home Assistant), puis réinstalle ; Home Assistant demande ensuite une confirmation ([réinstallée avec effacement](../troubleshooting.md#home-assistant-ne-se-reconnecte-plus-après-une-réinstallation-avec-effacement-19102026)).
- **« Ce navigateur ne gère pas Web Serial »** : Chrome ou Edge, sur un ordinateur.
- **L'écran n'est pas normal après l'installation** : peut-être la mauvaise puce d'écran : un autocollant « ST7123 » peut cacher une ST7121. Installez l'autre (*Update*, sans effacer).

Autres cas déjà rencontrés sur cette tablette : [incidents connus](../troubleshooting.md#version-française).

</details>

## Sur une Waveshare 7B

Sur la carte de l'auteur, le navigateur n'est pas passé le 29/10/2026 ; un petit programme gratuit, **esptool**, oui. Sept étapes, rien à compiler, sur un ordinateur Windows ou un Mac (Linux : [voir plus bas](#7b-ne-marche-pas)). Seulement pour l'**ESP32-P4-WIFI6-Touch-LCD-7B** : le firmware d'un Tab5 ne lui va pas, ni l'inverse.

> [!NOTE]
> Les commandes « erase » et « write » de l'étape 5 et le Wi-Fi de l'étape 6 sont ceux qui ont marché sur la carte de l'auteur, avec esptool 5.3.1 sous Windows. Le reste a été vérifié sur les fichiers publiés et avec esptool 5.7.0, et reste **à essayer sur une vraie 7B**.

<div class="etapes" markdown>

1. **Téléchargez le firmware** : [tab5-ha-hmi-waveshare-7b.factory.bin](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases/latest/download/tab5-ha-hmi-waveshare-7b.factory.bin), la dernière version stable (environ 5 Mo ; en bêta, [prenez son fichier à elle](#7b-ne-marche-pas)). Laissez-le dans votre dossier Téléchargements, sans changer son nom.

2. **Installez Python**, le programme dont esptool a besoin : [python.org/downloads](https://www.python.org/downloads/), le gros bouton. Sous Windows, acceptez ce qu'il propose de mettre en place.

3. **Ouvrez un terminal dans le dossier de ce fichier**, une fenêtre où l'on tape des commandes. Ouvrez-le après avoir installé Python, pas avant.

    - *Windows* : ouvrez le dossier Téléchargements dans l'explorateur de fichiers, cliquez dans sa barre d'adresse, tapez `cmd`, puis *Entrée*.
    - *Mac* : ouvrez *Terminal*, tapez `cd`, puis une espace, déposez le dossier Téléchargements sur la fenêtre, puis *Entrée*.

4. **Branchez la carte et trouvez son port.** Débranchez d'abord de l'ordinateur toute autre tablette ou carte électronique. Celle-ci a deux ports USB-C : prenez celui marqué **« USB TO UART »**, avec un câble qui transmet les données. Cherchez ensuite le nom du port :

    - *Windows* : clic droit sur le bouton Démarrer, *Gestionnaire de périphériques*, dépliez *Ports (COM et LPT)*. Le nom est `COM` suivi d'un numéro, par exemple `COM10`.
    - *Mac* : tapez `ls /dev/cu.*` dans le terminal, puis *Entrée*. Le nom est une ligne entière, `/dev/cu.` compris.

    **Vérifiez que c'est le bon**, même s'il n'y a qu'un nom : débranchez la carte et regardez de nouveau, le nom qui disparaît est le sien. Rebranchez-la. Aucun nom ne disparaît : [voir plus bas](#7b-ne-marche-pas).

5. **Vérifiez la carte, puis installez.** Tapez ces lignes une à la fois, chacune suivie de *Entrée*, en attendant la fin de chacune. Mettez **votre port** à la place de `COM10` ; sur un Mac, tapez `python3` à la place de `python`.

    ```bash
    python -m pip install esptool
    python -m esptool --port COM10 chip-id
    ```

    La première ligne installe esptool. La seconde ne change rien sur la carte : elle doit montrer **« ESP32-P4 »** et une **« revision » v3.1 ou plus** (v3.2 sur celle de l'auteur). **Une autre puce, ou une révision plus basse ? Arrêtez-vous là** : c'est une autre carte (les Tab5 de l'auteur montrent v1.3), ou une 7B à la puce plus ancienne, sur laquelle ce firmware ne peut pas démarrer. Un message d'erreur à la place ? [Voir plus bas](#7b-ne-marche-pas).

    La bonne révision ? Continuez (la dernière ligne est longue : copiez-la en entier, elle finit par `.factory.bin`) :

    ```bash
    python -m esptool --port COM10 --baud 921600 erase-flash
    python -m esptool --port COM10 --baud 921600 write-flash 0x0 tab5-ha-hmi-waveshare-7b.factory.bin
    ```

    La première ligne efface la carte, démo d'usine comprise, et finit par « Flash memory erased successfully ». La seconde écrit le firmware et dit « Hash of data verified ». La carte redémarre ensuite toute seule ; sinon, appuyez sur son bouton RESET.

    **La carte a déjà le firmware de ce projet ?** Sautez la ligne « erase-flash » : elle effacerait aussi le Wi-Fi, la clé de Home Assistant et les réglages.

6. **Donnez-lui votre Wi-Fi.** Passez le câble sur l'autre port USB-C, **« USB »** : la fenêtre du Wi-Fi ne répond que là. La carte redémarre : attendez l'accueil. Ouvrez la [page d'installation](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/) dans Chrome ou Edge, choisissez « Waveshare ESP32-P4 7B », *Connecter et installer*, le port (« USB JTAG/serial debug unit » sur un Tab5 ; à confirmer ici), puis *Connect to Wi-Fi* (n'appuyez **pas** sur *Install*). Ou sans câble, [avec un téléphone](wifi.md#sans-câble-avec-un-téléphone).

7. **Reprenez le guide** : [étape 4, l'ajouter à Home Assistant](add-to-home-assistant.md#version-française), dans les 30 minutes qui suivent son démarrage. Ensuite, tout se passe comme sur un Tab5, et ses mises à jour arrivent par Home Assistant.

</div>

<div class="reussi" markdown>

**C'est bon si** l'écran montre une barre de chargement, puis l'accueil, en français et presque vide : c'est normal ([changer la langue](#lécran-est-en-français)).

</div>

<a id="7b-ne-marche-pas"></a>

<details markdown>
<summary>Ça ne marche pas sur la 7B ?</summary>

- **`python` est introuvable, ou ouvre le Microsoft Store** : fermez le terminal, ouvrez-en un nouveau (étape 3). Sous Windows, toujours rien : tapez `py` à la place de `python`.
- **Aucun port n'apparaît** : essayez un autre câble (celui qui ne fait que charger n'en montre aucun), puis un autre port USB de l'ordinateur. Toujours rien : installez le pilote de la puce USB de la carte, une CH343 ([Windows et Mac, expliqué par Adafruit](https://learn.adafruit.com/how-to-install-drivers-for-wch-usb-to-serial-chips-ch9102f-ch9102), en anglais), puis débranchez et rebranchez la carte.
- **« Could not open COM10, the port is busy or doesn't exist »** : le nom est faux, ou un autre programme occupe le port. Fermez la page d'installation et toute autre fenêtre qui parle à la carte, puis retapez la ligne.
- **« Failed to connect »** : maintenez BOOT, appuyez sur RESET et relâchez-le, relâchez BOOT, puis retapez la ligne. Appuyez sur RESET à la fin.
- **Ça s'arrête en route** : retapez la même ligne avec `115200` à la place de `921600` : plus lent, mais plus tolérant avec un câble médiocre.
- **« No such file »** (fichier introuvable) : le terminal n'est pas dans le bon dossier (étape 3), ou le navigateur a renommé le fichier, par exemple avec « (1) » : redonnez-lui son nom.
- **Home Assistant connaissait déjà cette carte** : après l'effacement, il demande une confirmation ([réinstallée avec effacement](../troubleshooting.md#home-assistant-ne-se-reconnecte-plus-après-une-réinstallation-avec-effacement-19102026)).
- **Sous Linux** : `python3 -m venv esp`, puis `esp/bin/pip install esptool`, et `esp/bin/python` à la place de `python`. Le port est souvent `/dev/ttyACM0`. « Permission denied » : ajoutez-vous au groupe qui possède le port (`dialout` sous Debian et Ubuntu), puis reconnectez-vous.
- **Vous voulez la bêta** : pas la 3.13.0-rc.1, dont le firmware peut planter au démarrage sur cette carte ([détails](../troubleshooting.md#waveshare-7b--plantage-au-démarrage-mise-à-jour-annulée-28122026)) ; la 3.12.1 n'a pas ce défaut. Pour une autre bêta, son fichier est dans *Assets*, en bas de la version marquée « Pre-release » sur la [page des releases](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases), avec son `tab5_home_assistant.zip` ([plus de détails](#3-choisir-le-canal)).

</details>

## 3. Choisir le canal

**Stable**, sauf si vous voulez essayer la prochaine version avant tout le monde (**Bêta**, qui passe à la stable suivante). Les mises à jour de la tablette arrivent ensuite dans Home Assistant ([mises à jour](updates.md#version-française)). Une tablette en Bêta reçoit les bêtas suivantes, puis la stable, et reste ensuite en Stable : pour essayer une autre bêta après cela, réinstallez en choisissant Bêta. Pour changer de canal plus tard, réinstallez depuis la page, sans effacer. En Bêta, prenez aussi `tab5_home_assistant.zip` de cette pré-release (*Assets* sur la [page des releases](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases)), ou laissez l'intégration HACS le faire avec les versions bêta activées : les fichiers de la stable n'ont pas ce que la pré-release ajoute côté Home Assistant. **Sur une Waveshare 7B, ne prenez pas la 3.13.0-rc.1** : elle peut y planter au démarrage ([détails](../troubleshooting.md#waveshare-7b--plantage-au-démarrage-mise-à-jour-annulée-28122026)).

## Vérifier un téléchargement (facultatif)

À partir de la release qui suit la 3.8.0-rc.3, chaque release porte un fichier `SHA256SUMS` et une attestation signée de l'endroit où ses fichiers ont été construits (le compte GitHub, le dépôt, le commit). Pour vérifier un fichier téléchargé à la main, depuis le dossier qui le contient :

```bash
sha256sum -c SHA256SUMS --ignore-missing
gh attestation verify tab5-ha-hmi-st7123.ota.bin --repo Axellum/M5-Tab5-ESPHome-LVGL
```

La page d'installation et la tablette n'en ont pas besoin : la tablette n'accepte qu'un firmware signé par la clé du projet ([ADR-0020](../decisions/0020-no-secret-firmware-signed-ota.md)), et la page contrôle le SHA-256 du manifeste.

**Ensuite : [étape 3, le Wi-Fi](wifi.md#version-française).**
