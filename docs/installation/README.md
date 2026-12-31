# Install the tablet

## English · [Français](#version-française)

---

Seven steps, in this order: nothing to compile, the firmware installs from the browser. Steps 1 to 6 are needed, step 7 is optional.

> **Just want to see it first?** The [demo mode](../demo_mode.md) shows the full dashboard on a flashed tablet, with no Home Assistant at all.

[<img src="../images/home-assistant-screen-install-esphome-video.webp" width="320" loading="lazy" alt="Video: installing the Home Assistant screen with ESPHome from the browser, the blueprint and the 7-inch screen">](https://youtu.be/6OZMtD_UTSs)

▶ **Prefer a video?** [Install it in 7 steps, nothing to compile](https://youtu.be/6OZMtD_UTSs) (1 min 43, English texts on screen, subtitles in seven languages).

## What you need

- An **M5Stack Tab5**, with or without its battery (the « Tab5 Kit » is the one sold with it), and the name of its **display chip**: it is printed on the sticker on the back, above the Espressif logo (ST7123, ST7121 or ILI9881C, see [hardware revisions](../hardware.md#hardware-revisions)). The 7-inch **Waveshare ESP32-P4 7B** also runs it: in step 2, it has [its own steps](flash.md#on-a-waveshare-7b) ([about this board](../waveshare-7b.md)).
- A **computer with Chrome or Edge** (the install page talks to the tablet through Web Serial) and a **USB-C cable that carries data**: with a charge-only cable, no port shows up.
- **Home Assistant 2026.9 or newer**, any installation method. If yours is older, or if your tablet already runs an older firmware of this project, [update Home Assistant first](updates.md#home-assistant-first).
- **A way into Home Assistant's `config` folder**, the one that holds the file `configuration.yaml` ([how to reach it](#where-is-the-config-folder)). With the Marketplace or [HACS](home-assistant-files.md#with-hacs), you only add one line to that file: the « Tab5 » integration puts the other files in place, then updates them in one click at each release.
- A **2.4 GHz Wi-Fi network**: the tablet's Wi-Fi 6 chip is listed for 2.4 GHz only ([M5Stack Tab5 page](https://docs.m5stack.com/en/core/Tab5)). A router that merges both bands under one name needs nothing; with separate names, pick the 2.4 GHz one.
- A **USB-C power source**. M5Stack gives no input rating; a 5 V / 2 A charger is advice, not a requirement, and the author's tablet runs from a PC's USB port ([power](../tab5-battery.md#power-supply)).
- Optional: a weather integration (Met.no comes with Home Assistant), your calendars, a Home Assistant voice assistant (see [the two voice modes](settings.md#voice-assistant-the-two-modes)).

### Where is the config folder?

- **Home Assistant OS** (Home Assistant Green, Raspberry Pi, virtual machine…): install one of its apps, called « add-ons » in older versions.
    - *Samba share* shows the folder on your computer, the simplest way to unzip an archive into it. *Settings → Apps → Samba share → Install*; give it a user name and a password in its *Configuration* tab, then *Start*. On Windows, type `\\` and the name of your Home Assistant (*Settings → System → Network*) in the address bar of the file explorer; on a Mac, *Finder → Connect to Server*, `smb://` and that name. Open the `config` folder.
    - *File editor* or *Studio Code Server* open the files in the browser: enough to add one line to `configuration.yaml`.
- **Home Assistant Container** has no apps: `config` is the folder of your computer that you gave to the container.
- Not sure? *Settings → System → Repairs → ⋮ → System information*, « Configuration directory » ([Home Assistant's own page](https://www.home-assistant.io/docs/configuration/)).

### Which version does this guide describe?

This site follows the project day by day: it may describe a function that is in the beta, or not published yet, while the install page gives you the latest stable version. Something described here is not on your screen? Compare the versions before looking for a fault:

- **yours**: in Home Assistant, the tablet's « Firmware » entity, and « Tab5 · HA files version » for the files;
- **what came after it**: the [changelog](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/blob/main/CHANGELOG.md) (in French), newest first; « Unreleased » is not in a stable version yet, but may already be in the beta;
- **the guide as it was for your version** (3.7.0 or later): put your version in this address, for example 3.12.1: `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/tree/v3.12.1/docs/installation`

## The seven steps

| Step | Where | What you do |
|---|---|---|
| [1. Home Assistant files](home-assistant-files.md) | Home Assistant | let the Marketplace or HACS install the files (or unzip one archive), add one line to `configuration.yaml` |
| [2. Install the firmware](flash.md) | the install page, over USB | pick your display chip, *Connect and install*; choose the [screen language](flash.md#the-screen-is-in-french) |
| [3. Wi-Fi](wifi.md) | the same window, or a phone | give the tablet your network |
| [4. Add the tablet to Home Assistant](add-to-home-assistant.md) | Home Assistant | *Add* the discovered device, within 30 minutes |
| [5. Your sources](sources.md) | Home Assistant | weather, calendars, phone, music players… in the « Tab5 · » lists |
| [6. Your devices](devices.md) | Home Assistant | one automation made from the blueprint (a ready-made automation with a form to fill in): rooms and tiles |
| [7. A dashboard](dashboard.md) (optional) | Home Assistant | every setting of the tablet in one dashboard |

**Why Home Assistant first:** the tablet gets everything it shows from these files, and asks them for the rest through events. Without them it does not crash, but nothing of your home reaches the screen.

The screenshots of Home Assistant's own pages (device page, entity table, automation and template editors) come from the project's fresh-install test: a new Home Assistant with test devices, where these steps are run for real whenever the Home Assistant files or the tablet's API change. The numbered animations of steps 1, 2, 3 and 6 and of the settings were recorded on the author's own Home Assistant and screens, in English, on 29 Oct 2026: each number points to the line of the same number under the image.

## After the installation

Everything else is set in Home Assistant, with the mouse: the « Tab5 · » lists for your sources (step 5), **one automation made from the blueprint** for your rooms, tiles, sensors, cameras, what each zone of the home screen shows and what each gesture does (step 6). Each field is optional and explained; a change reaches the screen at once, without a flash.

- [Tablet settings](settings.md): theme, language, alarm clock, sound…
- [Adapt to your home](adapt-to-your-home.md): rooms, solar energy, what disappears when you don't have it.
- [Weather providers](weather.md): outside France, or another rain or warning source.
- [Updates](updates.md): firmware from Home Assistant, Home Assistant files, coming from an older version.
- [Going back to the previous version](going-back.md), when an update goes wrong.
- [Removing everything](uninstall.md): a clean Home Assistant, and the tablet as it came.
- [Build your own firmware](build.md), instead of step 2.

## First installation: nothing shows up?

| What you see | What to check |
|---|---|
| No « Tab5 · » entity in Home Assistant | The three folders went straight into `config/` (not into a `tab5_home_assistant/` folder), the `packages:` line is in `configuration.yaml`, and Home Assistant was restarted: [step 1](home-assistant-files.md#a-download-and-unzip). |
| Home Assistant does not find the tablet | The tablet has its Wi-Fi ([step 3](wifi.md)), and it started less than 30 minutes ago: restart it to open the window again ([step 4](add-to-home-assistant.md)). |
| The screen is in French | That is the default. On the tablet itself: gear button, « Apparence », ‹ or › until your language shows, tap its name, « Confirmer » ([the screen is in French](flash.md#the-screen-is-in-french)). |
| The clock shows, but no weather, rooms or tiles | Normal until steps 5 and 6 are done: the « Tab5 · forecast source » list ([step 5](sources.md), [weather providers](weather.md)) and the blueprint ([step 6](devices.md)). |

Something went wrong? [Known incidents](../troubleshooting.md).

---

## Version Française

---

Sept étapes, dans cet ordre : rien à compiler, le firmware s'installe depuis le navigateur. Les étapes 1 à 6 sont nécessaires, la 7 est facultative.

> **Envie de voir d'abord ?** Le [mode démo](../demo_mode.md#version-française) montre le tableau de bord complet sur une tablette flashée, sans aucun Home Assistant.

[<img src="../images/home-assistant-screen-install-esphome-video.webp" width="320" loading="lazy" alt="Vidéo : installer l'écran Home Assistant avec ESPHome depuis le navigateur, le blueprint et l'écran 7 pouces">](https://youtu.be/6OZMtD_UTSs)

▶ **Plutôt en vidéo ?** [L'installer en 7 étapes, sans rien compiler](https://youtu.be/6OZMtD_UTSs) (1 min 43, textes à l'écran en anglais, sous-titres en sept langues dont le français).

## Ce qu'il faut

- Un **M5Stack Tab5**, avec ou sans sa batterie (le « Tab5 Kit » est celui vendu avec), et le nom de sa **puce d'écran** : il est écrit sur l'autocollant au dos, au-dessus du logo Espressif (ST7123, ST7121 ou ILI9881C, voir les [révisions matérielles](../hardware.md#révisions-matérielles)). La **Waveshare ESP32-P4 7B** de 7 pouces le fait tourner aussi : à l'étape 2, elle a [ses propres étapes](flash.md#sur-une-waveshare-7b) ([tout sur cette carte](../waveshare-7b.md#version-française)).
- Un **ordinateur avec Chrome ou Edge** (la page d'installation parle à la tablette par Web Serial) et un **câble USB-C qui transmet les données** : avec un câble de charge seule, aucun port n'apparaît.
- **Home Assistant 2026.9 ou plus récent**, toute méthode d'installation. Si le vôtre est plus ancien, ou si votre tablette a déjà un ancien firmware de ce projet, [mettez d'abord Home Assistant à jour](updates.md#home-assistant-dabord).
- **Un accès au dossier `config` de Home Assistant**, celui qui contient le fichier `configuration.yaml` ([comment y accéder](#où-trouver-le-dossier-config)). Avec le Marketplace ou [HACS](home-assistant-files.md#avec-hacs), vous n'ajoutez qu'une ligne à ce fichier : l'intégration « Tab5 » pose les autres, puis les met à jour en un clic à chaque release.
- Un **réseau Wi-Fi en 2,4 GHz** : la puce Wi-Fi 6 de la tablette est donnée pour le 2,4 GHz seul ([fiche M5Stack du Tab5](https://docs.m5stack.com/en/core/Tab5)). Une box qui réunit les deux bandes sous un même nom n'exige rien ; avec deux noms distincts, choisissez celui du 2,4 GHz.
- Une **source d'alimentation USB-C**. M5Stack ne donne aucune valeur d'entrée ; un chargeur 5 V / 2 A est un conseil, pas une exigence, et la tablette de l'auteur tourne sur un port USB de PC ([alimentation](../tab5-battery.md#alimentation)).
- Facultatif : une intégration météo (Met.no vient avec Home Assistant), vos agendas, un assistant vocal Home Assistant (voir [les deux modes vocaux](settings.md#assistant-vocal--les-deux-modes)).

### Où trouver le dossier config

- **Home Assistant OS** (Home Assistant Green, Raspberry Pi, machine virtuelle…) : installez une de ses applications, appelées « modules complémentaires » dans les versions plus anciennes.
    - *Samba share* montre le dossier sur votre ordinateur, le plus simple pour y décompresser une archive. *Paramètres → Applications → Samba share → Installer* ; donnez-lui un nom d'utilisateur et un mot de passe dans son onglet *Configuration*, puis *Démarrer*. Sous Windows, tapez `\\` et le nom de votre Home Assistant (*Paramètres → Système → Réseau*) dans la barre d'adresse de l'explorateur de fichiers ; sur un Mac, *Finder → Se connecter au serveur*, `smb://` et ce nom. Ouvrez le dossier `config`.
    - *File editor* ou *Studio Code Server* ouvrent les fichiers dans le navigateur : assez pour ajouter une ligne à `configuration.yaml`.
- **Home Assistant Container** n'a pas d'applications : `config` est le dossier de votre ordinateur que vous avez donné au conteneur.
- Un doute ? *Paramètres → Système → Corrections → ⋮ → Informations système*, « Configuration directory » (dossier de configuration) ([la page de Home Assistant](https://www.home-assistant.io/docs/configuration/), en anglais).

### Quelle version ce guide décrit-il ?

Ce site suit le projet au jour le jour : il peut décrire une fonction qui est dans la bêta, ou pas encore publiée, alors que la page d'installation vous donne la dernière version stable. Une chose décrite ici n'est pas sur votre écran ? Comparez les versions avant de chercher une panne :

- **la vôtre** : dans Home Assistant, l'entité « Firmware » de la tablette, et « Tab5 · HA files version » pour les fichiers ;
- **ce qui est venu après** : le [journal des changements](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/blob/main/CHANGELOG.md), le plus récent d'abord ; « Unreleased » n'est pas encore dans une version stable, mais peut déjà être dans la bêta ;
- **le guide tel qu'il était pour votre version** (à partir de la 3.7.0) : mettez votre version dans cette adresse, par exemple 3.12.1 : `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/tree/v3.12.1/docs/installation`

## Les sept étapes

| Étape | Où | Ce que vous faites |
|---|---|---|
| [1. Fichiers Home Assistant](home-assistant-files.md#version-française) | Home Assistant | laisser le Marketplace ou HACS poser les fichiers (ou décompresser une archive), ajouter une ligne à `configuration.yaml` |
| [2. Installer le firmware](flash.md#version-française) | la page d'installation, par l'USB | choisir sa puce d'écran, *Connecter et installer* ; choisir la [langue de l'écran](flash.md#lécran-est-en-français) |
| [3. Wi-Fi](wifi.md#version-française) | la même fenêtre, ou un téléphone | donner son réseau à la tablette |
| [4. Ajouter la tablette à Home Assistant](add-to-home-assistant.md#version-française) | Home Assistant | *Ajouter* l'appareil découvert, dans les 30 minutes |
| [5. Vos sources](sources.md#version-française) | Home Assistant | météo, agendas, téléphone, lecteurs de musique… dans les listes « Tab5 · » |
| [6. Vos appareils](devices.md#version-française) | Home Assistant | une automatisation créée depuis le blueprint (une automatisation toute prête, avec un formulaire à remplir) : pièces et tuiles |
| [7. Un tableau de bord](dashboard.md#version-française) (facultatif) | Home Assistant | tous les réglages de la tablette dans un tableau de bord |

**Pourquoi Home Assistant d'abord :** la tablette reçoit de ces fichiers tout ce qu'elle affiche, et leur demande le reste par des événements. Sans eux elle ne plante pas, mais rien de votre maison n'arrive à l'écran.

Les captures des pages de Home Assistant lui-même (page de l'appareil, table des entités, éditeurs d'automatisation et de modèle) viennent du test d'installation à neuf du projet : un Home Assistant neuf avec des appareils de test, où ces étapes sont rejouées pour de vrai à chaque changement des fichiers Home Assistant ou de l'API de la tablette. Les animations numérotées des étapes 1, 2, 3 et 6 et des réglages ont été enregistrées sur le Home Assistant et les écrans de l'auteur, en anglais, le 29/10/2026 : chaque numéro renvoie à la ligne du même numéro sous l'image.

## Après l'installation

Tout le reste se règle dans Home Assistant, à la souris : les listes « Tab5 · » pour vos sources (étape 5), **une automatisation créée depuis le blueprint** pour vos pièces, tuiles, capteurs, caméras, ce que montre chaque zone de l'accueil et ce que fait chaque geste (étape 6). Chaque champ est facultatif et expliqué ; un changement arrive aussitôt à l'écran, sans flash.

- [Réglages de la tablette](settings.md#version-française) : thème, langue, réveil, son…
- [Adapter à sa maison](adapt-to-your-home.md#version-française) : pièces, énergie solaire, ce qui disparaît quand on ne l'a pas.
- [Fournisseurs météo](weather.md#version-française) : hors de France, ou une autre source de pluie ou de vigilances.
- [Mises à jour](updates.md#version-française) : le firmware depuis Home Assistant, les fichiers Home Assistant, depuis une ancienne version.
- [Revenir à la version précédente](going-back.md#version-française), quand une mise à jour se passe mal.
- [Tout retirer](uninstall.md#version-française) : un Home Assistant propre, et la tablette comme à l'achat.
- [Compiler son propre firmware](build.md#version-française), à la place de l'étape 2.

## Première installation : rien n'apparaît ?

| Ce que vous voyez | Ce qu'il faut vérifier |
|---|---|
| Aucune entité « Tab5 · » dans Home Assistant | Les trois dossiers sont directement dans `config/` (pas dans un dossier `tab5_home_assistant/`), la ligne `packages:` est dans `configuration.yaml`, et Home Assistant a redémarré : [étape 1](home-assistant-files.md#a-télécharger-et-décompresser). |
| Home Assistant ne trouve pas la tablette | La tablette a son Wi-Fi ([étape 3](wifi.md#version-française)) et elle a démarré il y a moins de 30 minutes : redémarrez-la pour rouvrir la fenêtre ([étape 4](add-to-home-assistant.md#version-française)). |
| L'écran est en français, et vous en voulez une autre | C'est la langue par défaut. Sur la tablette même : bouton engrenage, « Apparence », ‹ ou › jusqu'à votre langue, touchez son nom, « Confirmer » ([la langue de l'écran](flash.md#lécran-est-en-français)). |
| L'horloge s'affiche, mais ni météo, ni pièces, ni tuiles | Normal tant que les étapes 5 et 6 ne sont pas faites : la liste « Tab5 · forecast source » ([étape 5](sources.md#version-française), [fournisseurs météo](weather.md#version-française)) et le blueprint ([étape 6](devices.md#version-française)). |

Un souci ? [Incidents connus](../troubleshooting.md#version-française).
