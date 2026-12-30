# Updates

## English · [Français](#version-française)

---

**Always the same order: Home Assistant if it is too old, then the Home Assistant files, then the tablet.** Allow about ten minutes. Your Wi-Fi, your settings, your rooms and your tiles stay.

**An update went wrong?** [Going back to the previous version](going-back.md), Home Assistant files and firmware.

## Update, step by step

Read first the « To do » block of the new version, on the [releases page](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases): it says if this one asks for anything more. Coming from 3.2 or older? Also read [the last sections of this page](#upgrading-from-32).

1. **Look at the version of Home Assistant**: *Settings → About*. Older than 2026.9? Update it first ([why](#home-assistant-first)).
2. **The Home Assistant files.** They are the « Tab5 » you added at step 1 of the guide.

    - **Marketplace or HACS**: *Settings → System → Updates*, line « Tab5 — fichiers HA · HA files », *Update*. Only this line for now: the tablet comes after the restart. Then restart Home Assistant: *Settings → ⋮ → Restart Home Assistant*.
      **The line is not there?** Home Assistant can take two days to see new files. Do not start with the tablet: open Tab5 in the Marketplace, ⋮ → *Refresh information* (HACS: open Tab5, ⋮ → *Update information*), then come back.
    - **By hand**: copy the files of the new `tab5_home_assistant.zip` ([how](#files-put-by-hand)).

    With the Marketplace or HACS, a notification « Tab5: Home Assistant files X.Y.Z » then says what changed. Nothing after five minutes? Look in *Settings → System → Repairs* ([what to do](../troubleshooting.md#tab5-integration-hacs-a-message-in-repairs)).
3. **The tablet.** Leave it switched on and plugged in, on its Wi-Fi.

    - **You left « Then update the tablet » ticked** when adding Tab5: nothing to do, it updates by itself once its files are in place. It can take up to 6 hours, the time Home Assistant takes to notice the new version.
    - **Otherwise**, or if you do not want to wait: *Settings → System → Updates*, the round-arrow button (top right), then the tablet's line, « M5Stack Tab5 Home Assistant HMI » or the name you gave it, *Update*.

    It downloads the new version, then restarts by itself. An update cut off halfway changes nothing: the tablet keeps the old version, and you can try again.
4. **The dashboard**, if you made one: with the Marketplace or HACS, *Settings → System → Repairs* offers to update it when it needs it. By hand: [redo its steps 2 and 3](dashboard.md#good-to-know).

**It worked if** the tablet comes back to its home screen, and if its « Firmware » entity and « Tab5 · HA files version » show the same version (*Settings → Devices & services → Entities*, search for **tab5**, then tap each of the two).

**No line for the tablet?** It is already up to date, or unavailable. If it has no « Firmware » entity at all, you compile your firmware yourself: [it updates another way](build.md#updates-over-wi-fi).

## Home Assistant first

From 3.13, its betas included, the tablet needs **Home Assistant 2026.9.0 or newer**. Update Home Assistant **before** the tablet: with an older one, Home Assistant would take every entity of the tablet for a new one, remove the old ones and create them again. What you built on them in the interface (statistics, trends, template helpers) would be deleted ([ESPHome's announcement](https://esphome.io/blog/2026/12/16/esphome-2026-12/)). In the right order, there is nothing to do.

## Trying a beta

A beta is the next version, offered before everyone else gets it. It can have faults: **do not put it on a tablet your home depends on**, for instance your only alarm clock. Changing your mind means [going back](going-back.md), about half an hour.

> [!NOTE]
> These steps were checked in the code of the project, HACS and Home Assistant. They are **still to be tried on a real tablet**.

**Is there a beta right now?** Only if the version at the very top of the [releases page](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases) is marked « Pre-release ». Otherwise, there is nothing to try.

> [!WARNING]
> **On a Waveshare 7B, do not install 3.13.0-rc.1**: it can crash while starting ([known incident](../troubleshooting.md#waveshare-7b-crash-at-startup-update-undone-2026-12-28)). Stay on 3.12.1 until a later version is out.

You need Home Assistant 2026.9.0 or newer, a computer with Chrome or Edge, and a USB-C cable that carries data. Make a backup first: *Settings → System → Backups*.

1. **Allow the beta files.**

    - **Marketplace**: *Settings → Marketplace*, open Tab5, ⋮ → *Include pre-releases*, then *Include*.
    - **HACS**: *Settings → Devices & services → HACS*, open the Tab5 device. Its « Pre-release » switch is hidden at first: unfold the disabled entities, tap « Pre-release », *Enable*. Wait a minute, reload the page, then turn the switch on.
    - **By hand**: open that version at the top of the releases page and take its `tab5_home_assistant.zip`, under *Assets*.
2. **Install these files**, as in step 2 of [the update](#update-step-by-step), restart included.
3. **Install the beta on the tablet**, by USB: a tablet on Stable is never offered a beta in Home Assistant. Open the [install page](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/), pick your display chip, « Beta », *Connect and install*, *Update*, then *Install* to confirm. If it asks « Erase device », **leave the box unticked**. On a 7B: [with the beta's file](flash.md#on-a-waveshare-7b), without the « erase-flash » line.

**It worked if** the « Firmware » entity and « Tab5 · HA files version » both show the beta's number.

**What comes next?** The following betas arrive in Home Assistant, like any update. So does the stable version that ends them, and **the tablet is then back on Stable**. Then switch the beta files off too ([how](going-back.md#4-check-then-wait-for-the-fix)), or those of the next beta would arrive without the tablet. To try another beta later, start again from step 1. To leave the beta before that: [going back](going-back.md).

A fault? Say it in an [issue](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/issues), with the version number: that is what betas are for.

## Home Assistant files

### What a release asks of you

The « To do » block of each release's notes uses three words: **required** (something breaks without it), **recommended** (it brings the fixes), **optional** (only for a case the notes name). When they say « compatible both ways », the order between the files and the tablet does not matter.

| How you installed | At each update | Only if the notes ask for it |
|---|---|---|
| **Marketplace or HACS** | *Update*, then restart Home Assistant: **2 gestures**. The tablet follows by itself if « Then update the tablet » is ticked. | the [dashboard](dashboard.md): one confirmation in *Repairs* (3 gestures for a dashboard made with 3.9.1 or older) |
| **By hand** | the files (download, copy), the reload (2), the tablet (1): **5 gestures** | the [dashboard](dashboard.md): 3 gestures |

`tab5_hacs.zip`, on the release page, is for HACS and the Marketplace: never download it by hand. You put the files by hand and want to stop? [Add the integration](home-assistant-files.md#with-hacs).

### What the integration does

After an update and a restart, « Tab5 »:

- saves the current files in `config/tab5_sauvegardes/` (the 5 latest backups are kept);
- puts the new ones in place. A Tab5 file you had edited by hand is replaced too: the notification names it, and its copy stays in the backup;
- checks the configuration, and puts the previous files back if the new ones break it;
- reloads everything, then says what changed in a notification;
- if « Then update the tablet » is ticked, installs the firmware of the same version as soon as the tablet's « Firmware » entity offers it. It tries 3 times, 15 minutes apart, then says so in *Settings → System → Repairs*.

**It must have been added** in *Settings → Devices & services*: downloaded only, it does nothing ([known incident](../troubleshooting.md#tab5-integration-hacs-downloaded-but-nothing-happens)). To put this version's files back after a mistake: *Settings → Devices & services → Tab5 → Configure*, « Install the files of this version again now ».

The Marketplace replaces HACS from Home Assistant 2026.11; what HACS had installed stays. The project tries a first installation through it automatically, every week. **Not tried yet: an update through the Marketplace.**

### Files put by hand

They do not update themselves. Copy those of the new `tab5_home_assistant.zip` over the old ones ([as at step 1](home-assistant-files.md#by-hand)), then restart Home Assistant. Without a restart: *Settings → Tools → YAML → All YAML configuration*, then the action `homeassistant.reload_custom_templates`.

You imported the blueprint from its address? Also copy `tab5_emplacements.yaml` from the archive over the one in `config/blueprints/automation/Axellum/`.

You forgot them? When the tablet has a newer version, Home Assistant says so: notification « Tab5 : fichiers Home Assistant à mettre à jour ». Three exceptions: a difference in the last number only (3.12.0 and 3.12.1), two betas of the same version or a beta and its stable version, and files copied from the repository, which have no version.

### Putting older files back by hand

To go back to a whole older version, tablet included, follow [this page](going-back.md) instead: it is simpler. Here, only the integration's backups.

At each update, the integration keeps the files it replaces or removes in `config/tab5_sauvegardes/`, in a folder named after the date, the time and the version replaced: `20261012-081530_3.7.0` holds 3.7.0 files. Inside, the same folders as in `config/` (`packages/`, `custom_templates/`, `blueprints/`). Only the 5 latest folders are kept. A refused update (*Settings → System → Repairs*) leaves one too, holding the files still in place; trying the same files again does not add an identical folder.

1. Copy the content of the most recent folder into `config/`, replacing the files there (Samba share, File editor or Studio Code Server). To go back further, copy the folders one after the other, from the most recent to the one you want: each one holds only the files that changed at its update.
2. A file added by the newer version is in no backup, so it stays. To remove it, compare `config/packages/` with the `tab5_home_assistant.zip` of the version you go back to.
3. *Settings → Tools → YAML → Check configuration*, then restart Home Assistant.

The integration then leaves these files alone: it installs its files once per version, when the Marketplace or HACS brings a new one, or when « Install the files of this version again now » is ticked (that puts the newer files back). The next version installed this way replaces them, names them as edited by hand, and keeps them in a new backup. While the files are older than the integration, « Then update the tablet » waits: it starts the firmware only once « Tab5 · HA files version » shows the integration's version.

## Upgrading from 3.2

Replace the Home Assistant files with those of the new `tab5_home_assistant.zip` (or install the update of the [HACS integration](#home-assistant-files)), then check three lists ([step 5](sources.md)):

1. **Work calendar holding other events?** Type your word in « Tab5 · work event keyword » (the author: `Travail`). Up to 3.2, only titles containing « Travail » counted; left empty, every event of the work calendar now counts as work.
2. **School holidays** no longer come from a table of the French Zone A: pick a calendar in « Tab5 · school holidays calendar ».
3. **Discussion mode**: pick its pipeline in « Tab5 · chat pipeline ». Up to 3.2, the tablet asked for a pipeline named exactly « Discussion LLM ».

The lists keep their entity ids, so your dashboards and automations need nothing.

## Upgrading from 3.1

After 3.1 the tablet no longer calls Home Assistant actions: it sends events, which the new package `packages/tab5_evenements.yaml` turns into actions ([ADR-0025](../decisions/0025-events-only.md)). In this order:

1. **Home Assistant files first**: replace them with those of `tab5_home_assistant.zip`, which bring `tab5_evenements.yaml`, and set the « Tab5 · … » lists as told in [coming from packages with placeholders](#coming-from-packages-with-placeholders-310-and-earlier). A 3.1 tablet sends none of these events: the package just waits, nothing changes.
2. **Then the firmware** (« Firmware » entity, or your own build).
3. **Then untick** « Allow the device to perform Home Assistant actions » (*ESPHome → Configure*): the tablet no longer needs it, and without it Home Assistant refuses any action the device would ask for.

A new firmware **without** the package does not crash and logs nothing, but what it asks Home Assistant is lost: the calendar popup shows only its local grid (no work hours, holidays or appointments; a tapped day stays on « Chargement... »), nothing is spoken (appointments, alarm briefing, « Volet arrêté »), the Domotique / Discussion buttons no longer change the pipeline, a dismissed alert is hidden on the tablet only, until its next restart, and « MAJ Écran », « Recharger autos » and « Redémarrer HA » do nothing.

## Coming from packages with placeholders (3.1.0 and earlier)

Replace the files, then set each list to your old value: `VOTRE_EMAIL_gmail_com` → « Tab5 · work calendar », `calendar.famille` → rendez-vous, `calendar.anniversaires` and the public-holiday calendar (usually picked by default), `VOTRE_TELEPHONE` → téléphone, `VOTRE_CAPTEUR_PRESENCE` → capteur de présence, `VOTRE_TV` → TV Samsung, and the IP of the `tab5_tv_app_url` line of `secrets.yaml` → « Tab5 · TV address » (the line can then go). The weather choice is kept. Keep `volet_serre_tracking.yaml` in `config/packages/` if you use it, and pick your shutter in its list.

**Set « Tab5 · work calendar » before the new automations run**: reload *Input texts* and *Template entities* first, choose, then reload *Scripts*, *Automations* and *RESTful Command*. Until it is set, every day counts as a rest day, and the alarm clock follows.

## Upgrading from 2.x

3.0 changes how the tablet is protected ([ADR-0020](../decisions/0020-no-secret-firmware-signed-ota.md)). Once, in person (items 3 and 4 below must happen within 30 minutes of the tablet's start):

1. **Before flashing**, set up Home Assistant for 3.0: the blueprint of [step 6](devices.md) (the tablet no longer knows your entities, [ADR-0019](../decisions/0019-logical-slots-blueprint.md)).
2. **Signing key** ([build your own firmware](build.md#3-create-your-firmware-signing-key)), then compile: `esphome compile tab5-ha-hmi.yaml`.
3. **Flash.** The 2.x firmware refuses a plain upload, so this one goes out encrypted with your old key (`api_encryption_key` of your `secrets.yaml`, never printed):
   ```bash
   python tools/migrer_vers_3.py --host 192.168.x.x --port COM3
   ```
   `--port` is the tablet's USB port (`COM…` on Windows, `/dev/ttyACM0` on Linux; `python -m serial.tools.list_ports -v` lists them, the tablet's serial number is its MAC address). Or over USB only: `esphome upload tab5-ha-hmi.yaml --device COM3`.
4. **Wi-Fi.** 2.x had the credentials compiled in, 3.0 does not. With `--port`, the script gives them back right after the restart, over USB (Improv, `wifi_ssid` and `wifi_password` of the same `secrets.yaml`, never printed): no phone, no access point. Without it, the tablet starts without network and opens « Tab5 Fallback AP »: join it and pick your network, or use the web flasher's Wi-Fi button over USB ([step 3](wifi.md)).
5. **Home Assistant** notifies that the tablet « disabled transport encryption » (*Settings → Devices & services*, re-authentication): confirm. HA then gives it a new key by itself. The entities, automations and history stay the same.

Then `secrets.yaml` can go (keep the old key only if you may flash 2.x again), and `tab5_fuseau` is ignored.

---

## Version Française

---

**Toujours le même ordre : Home Assistant s'il est trop ancien, puis les fichiers Home Assistant, puis la tablette.** Comptez une dizaine de minutes. Votre Wi-Fi, vos réglages, vos pièces et vos tuiles restent.

**Une mise à jour s'est mal passée ?** [Revenir à la version précédente](going-back.md#version-française), fichiers Home Assistant et firmware.

## Mettre à jour, pas à pas

Lisez d'abord le bloc « À faire » de la nouvelle version, sur la [page des releases](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases) : il dit si celle-ci demande autre chose. Vous venez d'une 3.2 ou plus ancienne ? Lisez aussi [les dernières parties de cette page](#passer-dune-32-à-la-suite).

1. **Regardez la version de Home Assistant** : *Paramètres → À propos*. Plus ancienne que la 2026.9 ? Mettez-le à jour en premier ([pourquoi](#home-assistant-dabord)).
2. **Les fichiers Home Assistant.** C'est le « Tab5 » ajouté à l'étape 1 du guide.

    - **Marketplace ou HACS** : *Paramètres → Système → Mises à jour*, ligne « Tab5 — fichiers HA · HA files », *Mettre à jour*. Seulement cette ligne pour l'instant : la tablette vient après le redémarrage. Redémarrez ensuite Home Assistant : *Paramètres → ⋮ → Redémarrer Home Assistant*.
      **La ligne n'y est pas ?** Home Assistant peut mettre deux jours à voir de nouveaux fichiers. Ne commencez pas par la tablette : ouvrez Tab5 dans le Marketplace, ⋮ → *Actualiser les informations* (HACS : ouvrez Tab5, ⋮ → *Update information*), puis revenez.
    - **À la main** : copiez les fichiers du nouveau `tab5_home_assistant.zip` ([comment](#fichiers-posés-à-la-main)).

    Avec le Marketplace ou HACS, une notification « Tab5 : fichiers Home Assistant X.Y.Z » dit ensuite ce qui a changé. Rien après cinq minutes ? Regardez dans *Paramètres → Système → Corrections* ([que faire](../troubleshooting.md#intégration-tab5-hacs--un-message-dans-corrections)).
3. **La tablette.** Laissez-la allumée et branchée, sur son Wi-Fi.

    - **Vous aviez laissé « Mettre ensuite la tablette à jour » coché** en ajoutant Tab5 : rien à faire, elle se met à jour seule une fois ses fichiers en place. Cela peut prendre jusqu'à 6 heures, le temps que Home Assistant voie la nouvelle version.
    - **Sinon**, ou pour ne pas attendre : *Paramètres → Système → Mises à jour*, bouton en forme de flèche ronde (en haut à droite), puis la ligne de la tablette, « M5Stack Tab5 Home Assistant HMI » ou le nom que vous lui avez donné, *Mettre à jour*.

    Elle télécharge la nouvelle version, puis redémarre toute seule. Une mise à jour coupée en route ne change rien : la tablette garde l'ancienne version, et vous pouvez recommencer.
4. **Le tableau de bord**, si vous en avez fait un : avec le Marketplace ou HACS, *Paramètres → Système → Corrections* propose de le mettre à jour quand il en a besoin. À la main : [refaites ses points 2 et 3](dashboard.md#bon-à-savoir).

**C'est bon si** la tablette revient à son accueil, et si son entité « Firmware » et « Tab5 · HA files version » donnent la même version (*Paramètres → Appareils et services → Entités*, cherchez **tab5**, puis touchez chacune des deux).

**Pas de ligne pour la tablette ?** Elle est déjà à jour, ou indisponible. Si elle n'a pas du tout d'entité « Firmware », vous compilez votre firmware vous-même : [elle se met à jour autrement](build.md#mises-à-jour-par-le-wi-fi).

## Home Assistant d'abord

À partir de la 3.13, bêtas comprises, la tablette demande **Home Assistant 2026.9.0 ou plus récent**. Mettez Home Assistant à jour **avant** elle : un Home Assistant plus ancien prendrait chaque entité de la tablette pour une nouvelle, supprimerait les anciennes et les recréerait. Ce que vous avez construit dessus dans l'interface (statistiques, tendances, modèles) serait supprimé ([l'annonce d'ESPHome](https://esphome.io/blog/2026/12/16/esphome-2026-12/), en anglais). Dans le bon ordre, il n'y a rien à faire.

## Essayer une bêta

Une bêta est la prochaine version, proposée avant tout le monde. Elle peut avoir des défauts : **ne la mettez pas sur une tablette dont la maison dépend**, par exemple votre seul réveil. Changer d'avis, c'est [revenir en arrière](going-back.md#version-française), une demi-heure environ.

> [!NOTE]
> Ces étapes ont été vérifiées dans le code du projet, de HACS et de Home Assistant. Elles restent **à essayer sur une vraie tablette**.

**Y a-t-il une bêta en ce moment ?** Seulement si la version tout en haut de la [page des releases](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases) est marquée « Pre-release ». Sinon, il n'y a rien à essayer.

> [!WARNING]
> **Sur une Waveshare 7B, n'installez pas la 3.13.0-rc.1** : elle peut planter au démarrage ([incident connu](../troubleshooting.md#waveshare-7b--plantage-au-démarrage-mise-à-jour-annulée-28122026)). Restez en 3.12.1 jusqu'à la sortie d'une version plus récente.

Il vous faut Home Assistant 2026.9.0 ou plus récent, un ordinateur avec Chrome ou Edge et un câble USB-C qui transmet les données. Faites d'abord une sauvegarde : *Paramètres → Système → Sauvegardes*.

1. **Autorisez les fichiers bêta.**

    - **Marketplace** : *Paramètres → Marketplace*, ouvrez Tab5, ⋮ → *Inclure les versions préliminaires*, puis *Inclure* (*Include pre-releases*, *Include* en 2026.11).
    - **HACS** : *Paramètres → Appareils et services → HACS*, ouvrez l'appareil Tab5. Son interrupteur « Pre-release » est caché au départ : dépliez les entités désactivées, touchez « Pre-release », *Activer*. Attendez une minute, rechargez la page, puis allumez l'interrupteur.
    - **À la main** : ouvrez cette version, en haut de la page des releases, et prenez son `tab5_home_assistant.zip`, sous *Assets*.
2. **Installez ces fichiers**, comme au point 2 de [la mise à jour](#mettre-à-jour-pas-à-pas), redémarrage compris.
3. **Installez la bêta sur la tablette**, par l'USB : une tablette en Stable ne se voit jamais proposer de bêta dans Home Assistant. Ouvrez la [page d'installation](https://axellum.github.io/M5-Tab5-ESPHome-LVGL/install/), choisissez votre puce d'écran, « Bêta », *Connecter et installer*, *Update*, puis *Install* pour confirmer. Si elle demande « Erase device », **laissez la case décochée**. Sur une 7B : [avec le fichier de la bêta](flash.md#sur-une-waveshare-7b), sans la ligne « erase-flash ».

**C'est bon si** l'entité « Firmware » et « Tab5 · HA files version » donnent toutes deux le numéro de la bêta.

**Et ensuite ?** Les bêtas suivantes arrivent dans Home Assistant, comme toute mise à jour. La version stable qui les termine aussi, et **la tablette est alors revenue en Stable**. Coupez à ce moment-là aussi les fichiers bêta ([comment](going-back.md#4-vérifier-puis-attendre-la-correction)), sinon ceux de la bêta suivante arriveraient sans la tablette. Pour essayer une autre bêta plus tard, reprenez au point 1. Pour quitter la bêta avant : [revenir en arrière](going-back.md#version-française).

Un défaut ? Dites-le dans un [ticket](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/issues), avec le numéro de version : les bêtas servent à cela.

## Fichiers Home Assistant

### Ce qu'une release vous demande

Le bloc « À faire » des notes de chaque release emploie trois mots : **requis** (quelque chose casse sans), **recommandé** (il apporte les corrections), **facultatif** (seulement pour un cas que les notes nomment). Quand elles disent « compatible dans les deux sens », l'ordre entre les fichiers et la tablette n'a pas d'importance.

| Comment vous avez installé | À chaque mise à jour | Seulement si les notes le demandent |
|---|---|---|
| **Marketplace ou HACS** | *Mettre à jour*, puis redémarrer Home Assistant : **2 gestes**. La tablette suit toute seule si « Mettre ensuite la tablette à jour » est coché. | le [tableau de bord](dashboard.md#version-française) : une confirmation dans *Corrections* (3 gestes pour un tableau fait avec la 3.9.1 ou plus ancienne) |
| **À la main** | les fichiers (télécharger, copier), le rechargement (2), la tablette (1) : **5 gestes** | le [tableau de bord](dashboard.md#version-française) : 3 gestes |

`tab5_hacs.zip`, sur la page de la release, est pour HACS et le Marketplace : ne le téléchargez jamais à la main. Vous posez les fichiers à la main et voulez arrêter ? [Ajoutez l'intégration](home-assistant-files.md#avec-hacs).

### Ce que fait l'intégration

Après une mise à jour et un redémarrage, « Tab5 » :

- garde les fichiers actuels dans `config/tab5_sauvegardes/` (les 5 dernières sauvegardes sont gardées) ;
- pose les nouveaux. Un fichier du Tab5 que vous aviez modifié à la main est remplacé lui aussi : la notification le nomme, et sa copie reste dans la sauvegarde ;
- vérifie la configuration, et remet les anciens fichiers si les nouveaux la cassent ;
- recharge le tout, puis dit ce qui a changé dans une notification ;
- si « Mettre ensuite la tablette à jour » est coché, installe le firmware de la même version dès que l'entité « Firmware » de la tablette le propose. Elle essaie 3 fois, à 15 minutes d'écart, puis le dit dans *Paramètres → Système → Corrections*.

**Elle doit avoir été ajoutée** dans *Paramètres → Appareils et services* : seulement téléchargée, elle ne fait rien ([incident connu](../troubleshooting.md#intégration-tab5-hacs--téléchargée-mais-rien-ne-se-passe)). Pour remettre les fichiers de cette version après une erreur : *Paramètres → Appareils et services → Tab5 → Configurer*, « Réinstaller maintenant les fichiers de cette version ».

Le Marketplace remplace HACS à partir de Home Assistant 2026.11 ; ce que HACS avait installé reste. Le projet y essaie une première installation automatiquement, chaque semaine. **Pas encore essayé : une mise à jour par le Marketplace.**

### Fichiers posés à la main

Ils ne se mettent pas à jour seuls. Copiez ceux du nouveau `tab5_home_assistant.zip` par-dessus les anciens ([comme à l'étape 1](home-assistant-files.md#à-la-main)), puis redémarrez Home Assistant. Sans redémarrer : *Paramètres → Outils → YAML → Toute la configuration YAML*, puis l'action `homeassistant.reload_custom_templates`.

Vous avez importé le blueprint par son adresse ? Copiez aussi `tab5_emplacements.yaml` de l'archive par-dessus celui de `config/blueprints/automation/Axellum/`.

Vous les avez oubliés ? Quand la tablette a une version plus récente, Home Assistant le dit : notification « Tab5 : fichiers Home Assistant à mettre à jour ». Trois exceptions : un écart sur le dernier chiffre seulement (3.12.0 et 3.12.1), deux bêtas de la même version ou une bêta et sa version stable, et les fichiers copiés depuis le dépôt, qui n'ont pas de version.

### Remettre à la main des fichiers plus anciens

Pour revenir à toute une version plus ancienne, tablette comprise, suivez plutôt [cette page](going-back.md#version-française) : c'est plus simple. Ici, il ne s'agit que des sauvegardes de l'intégration.

À chaque mise à jour, l'intégration garde les fichiers qu'elle remplace ou retire dans `config/tab5_sauvegardes/`, dans un dossier nommé d'après la date, l'heure et la version remplacée : `20261012-081530_3.7.0` contient des fichiers de la 3.7.0. Dedans, les mêmes dossiers que dans `config/` (`packages/`, `custom_templates/`, `blueprints/`). Seuls les 5 derniers dossiers sont gardés. Une mise à jour refusée (*Paramètres → Système → Corrections*) en laisse un aussi, avec les fichiers restés en place ; un nouvel essai des mêmes fichiers n'ajoute pas de dossier identique.

1. Copiez le contenu du dossier le plus récent dans `config/`, en remplaçant les fichiers qui y sont (partage Samba, File editor ou Studio Code Server). Pour remonter plus loin, copiez les dossiers l'un après l'autre, du plus récent à celui que vous voulez : chacun ne contient que les fichiers changés à sa mise à jour.
2. Un fichier ajouté par la version plus récente n'est dans aucune sauvegarde : il reste. Pour le retirer, comparez `config/packages/` avec le `tab5_home_assistant.zip` de la version où vous revenez.
3. *Paramètres → Outils → YAML → Vérifier la configuration*, puis redémarrez Home Assistant.

L'intégration laisse ensuite ces fichiers tranquilles : elle installe ses fichiers une fois par version, quand le Marketplace ou HACS en apporte une nouvelle, ou quand « Réinstaller maintenant les fichiers de cette version » est coché (cela remet les fichiers plus récents). La version suivante installée ainsi les remplace, les nomme comme modifiés à la main, et les garde dans une nouvelle sauvegarde. Tant que les fichiers sont plus anciens que l'intégration, « Mettre ensuite la tablette à jour » attend : le firmware n'est lancé qu'une fois que « Tab5 · HA files version » donne la version de l'intégration.

## Passer d'une 3.2 à la suite

Remplacez les fichiers Home Assistant par ceux du nouveau `tab5_home_assistant.zip` (ou installez la mise à jour de l'[intégration de HACS](#fichiers-home-assistant)), puis vérifiez trois listes ([étape 5](sources.md#version-française)) :

1. **Votre agenda de travail contient d'autres événements ?** Tapez votre mot dans « Tab5 · work event keyword » (l'auteur : `Travail`). Jusqu'à la 3.2, seuls les titres contenant « Travail » comptaient ; laissé vide, tout l'agenda de travail compte désormais comme du travail.
2. **Les vacances scolaires** ne viennent plus d'une table de la zone A : choisissez un agenda dans « Tab5 · school holidays calendar ».
3. **Mode Discussion** : choisissez son pipeline dans « Tab5 · chat pipeline ». Jusqu'à la 3.2, la tablette demandait un pipeline nommé exactement « Discussion LLM ».

Les listes gardent leurs identifiants d'entité : vos tableaux de bord et automatisations n'ont rien à changer.

## Passer d'une 3.1 à la suite

Après la 3.1, la tablette n'appelle plus d'action de Home Assistant : elle envoie des événements, que le nouveau package `packages/tab5_evenements.yaml` traduit en actions ([ADR-0025](../decisions/0025-events-only.md)). Dans cet ordre :

1. **Les fichiers Home Assistant d'abord** : remplacez-les par ceux de `tab5_home_assistant.zip`, qui apportent `tab5_evenements.yaml`, et réglez les listes « Tab5 · … » comme le dit [vous aviez les packages à placeholders](#vous-aviez-les-packages-à-placeholders-310-et-avant). Une tablette en 3.1 n'envoie aucun de ces événements : le package attend, rien ne change.
2. **Puis le firmware** (entité « Firmware », ou votre propre compilation).
3. **Puis décochez** « Autoriser l'appareil à effectuer des actions Home Assistant » (*ESPHome → Configurer*) : la tablette n'en a plus besoin, et sans elle Home Assistant refuse toute action que l'appareil demanderait.

Un firmware récent **sans** le package ne plante pas et n'écrit rien au journal, mais ce qu'il demande à Home Assistant se perd : le popup calendrier n'affiche que sa grille locale (ni horaires, ni fériés, ni rendez-vous ; un jour touché reste sur « Chargement... »), rien n'est dit (rendez-vous, briefing du réveil, « Volet arrêté »), les boutons Domotique / Discussion ne changent plus le pipeline, une alerte touchée n'est masquée que sur la tablette, jusqu'à son prochain redémarrage, et « MAJ Écran », « Recharger autos » et « Redémarrer HA » ne font rien.

## Vous aviez les packages à placeholders (3.1.0 et avant)

Remplacez les fichiers, puis réglez chaque liste sur votre ancienne valeur : `VOTRE_EMAIL_gmail_com` → « Tab5 · work calendar », `calendar.famille` → rendez-vous, `calendar.anniversaires` et l'agenda des jours fériés (en général choisis par défaut), `VOTRE_TELEPHONE` → téléphone, `VOTRE_CAPTEUR_PRESENCE` → capteur de présence, `VOTRE_TV` → TV Samsung, et l'IP de la ligne `tab5_tv_app_url` de `secrets.yaml` → « Tab5 · TV address » (la ligne peut ensuite partir). Le choix météo est gardé. Gardez `volet_serre_tracking.yaml` dans `config/packages/` si vous l'utilisez, et choisissez votre volet dans sa liste.

**Réglez « Tab5 · work calendar » avant que les nouvelles automatisations tournent** : rechargez d'abord *Entrées de texte* et *Entités basées sur modèle*, choisissez, puis rechargez *Scripts*, *Automatisations* et *RESTful Command*. Tant qu'il n'est pas choisi, tous les jours comptent comme des jours de repos, et le réveil suit.

## Passer à la 3.0

La 3.0 change la façon dont la tablette est protégée ([ADR-0020](../decisions/0020-no-secret-firmware-signed-ota.md)). Une fois, sur place (les points 3 et 4 ci-dessous doivent tenir dans les 30 minutes qui suivent le démarrage de la tablette) :

1. **Avant de flasher**, préparez Home Assistant pour la 3.0 : le blueprint de l'[étape 6](devices.md#version-française) (la tablette ne connaît plus vos entités, [ADR-0019](../decisions/0019-logical-slots-blueprint.md)).
2. **Clé de signature** ([compiler son propre firmware](build.md#3-créer-votre-clé-de-signature-du-firmware)), puis compilez : `esphome compile tab5-ha-hmi.yaml`.
3. **Flashez.** Le firmware 2.x refuse un envoi en clair : celui-ci part donc chiffré avec votre ancienne clé (`api_encryption_key` de votre `secrets.yaml`, jamais affichée) :
   ```bash
   python tools/migrer_vers_3.py --host 192.168.x.x --port COM3
   ```
   `--port` est le port USB de la tablette (`COM…` sous Windows, `/dev/ttyACM0` sous Linux ; `python -m serial.tools.list_ports -v` les liste, le numéro de série de la tablette est son adresse MAC). Ou seulement par USB : `esphome upload tab5-ha-hmi.yaml --device COM3`.
4. **Wi-Fi.** La 2.x avait les identifiants compilés, la 3.0 non. Avec `--port`, le script les lui redonne juste après le redémarrage, par l'USB (Improv, `wifi_ssid` et `wifi_password` du même `secrets.yaml`, jamais affichés) : ni téléphone ni point d'accès. Sans lui, la tablette démarre sans réseau et ouvre « Tab5 Fallback AP » : connectez-vous-y et choisissez votre réseau, ou utilisez le bouton Wi-Fi du flasheur web par l'USB ([étape 3](wifi.md#version-française)).
5. **Home Assistant** signale que la tablette « a désactivé le chiffrement du transport » (*Paramètres → Appareils et services*, réauthentification) : confirmez. HA lui donne ensuite une nouvelle clé tout seul. Les entités, les automatisations et l'historique restent les mêmes.

Ensuite, `secrets.yaml` peut partir (gardez l'ancienne clé seulement si vous risquez de reflasher une 2.x), et `tab5_fuseau` est ignoré.
