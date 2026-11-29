# Step 1 — Home Assistant files

## English · [Français](#version-française)

---

Everything the screen shows comes from these files: automations, « Tab5 · » lists and a blueprint, all in one archive, **`tab5_home_assistant.zip`**, attached to each [release](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases). **Nothing to fill in**: every value of your home is picked afterwards in Home Assistant, with the mouse ([ADR-0024](../decisions/0024-packages-without-placeholders.md)). Pick how to put them in place:

<div class="deux-chemins">
<p><a class="chemin recommande" href="#with-hacs"><strong>With HACS</strong> <em>recommended</em><br>Four steps, then updated in one click at each release.</a></p>
<p><a class="chemin" href="#by-hand"><strong>By hand</strong><br>Unzip one archive into <code>config/</code>, again at each release.</a></p>
</div>

## With HACS

A small integration, « Tab5 », installed by [HACS](https://hacs.xyz), puts the files in place and keeps them up to date (from 3.7.0, [ADR-0035](../decisions/0035-hacs-integration-ha-files.md)). HACS must already be installed; on Home Assistant 2026.11 and later it is built in, as the *Marketplace*: steps 2 and 3 change there, and need no restart (tried by the CI on a new Home Assistant 2026.11.3 with 3.10.0, [`marketplace-ha.yml`](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/actions/workflows/marketplace-ha.yml)).

<div class="fil" markdown>

<div class="etapes" markdown>

1. **One line in `configuration.yaml`**, if it is not there yet:

    ```yaml
    homeassistant:
      packages: !include_dir_named packages
    ```

    If `homeassistant:` already exists, add only the `packages:` line under it, indented like the others.

2. **Add Tab5 to HACS.** <a class="md-button md-button--primary" href="https://my.home-assistant.io/redirect/hacs_repository/?owner=Axellum&repository=M5-Tab5-ESPHome-LVGL&category=integration">Open Tab5 in HACS</a>

    My Home Assistant asks for your Home Assistant address the first time, then HACS offers to add the repository: *Add*. Without the button: *⋮ (top right of HACS) → Custom repositories*, repository `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL`, type **Integration**, *Add*, then search for **Tab5**.

    **Home Assistant 2026.11 and later (Marketplace)**: *Settings → Marketplace → Add from link* (upper-right corner), `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL`, *Add*. The first time, it asks you to connect GitHub: a code to type on github.com, once (Home Assistant never sees your password). The button above is not tried with the Marketplace.

3. **Download, then restart.** *Download* on the Tab5 page of HACS, then *Settings → ⋮ → Restart Home Assistant*. **With the Marketplace**: open Tab5 in its list, *Install*, check the version, *Install*; no restart, go on to step 4.

4. **Add the integration.** *Settings → Devices & services → Add integration → Tab5*. **Downloading is not enough**: until this step the integration does not run at all. Leave « Then update the tablet » ticked: the firmware of the same version then follows the files at each release ([updates](updates.md#home-assistant-files)).

</div>

<div class="animation" markdown>

![HACS step by step: the ⋮ menu and Custom repositories, the repository with the Integration type and Add, Download on the Tab5 page, then Tab5 in Add integration](../images/installation/hacs.webp)

In the animation: **1–2** *⋮ → Custom repositories* · **3–4** the repository, type *Integration*, *Add* · **5** *Download* · **6** *Add integration → Tab5*.

</div>

</div>

<div class="reussi" markdown>

**It worked if** a notification « Tab5: Home Assistant files 3.x.y » says how many files were added, and *Settings → Devices & services → Entities*, searched for **« Tab5 · »**, lists the « Tab5 · forecast source »… entities. No other restart needed. Your own packages, templates and blueprints are never touched, and removing the integration leaves the files in place.

</div>

<details markdown>
<summary>It does not work?</summary>

- **HACS shows a box with a title only, or « Repository not found »**: reload the page ([known incident](../troubleshooting.md#adding-tab5-to-hacs--repository-not-found--or-an-empty-box-2026-10-07)).
- **« Got more than 8190 bytes » in the log**: update Home Assistant to 2026.10.4 or later, or put the files in [by hand](#by-hand) ([known incident](../troubleshooting.md#hacs--download-failed---400---got-more-than-8190-bytes-when-reading--2026-10-24)).
- **Downloaded, but no notification and no « Tab5 · » entity**: step 4 is missing, or the `packages:` line of step 1 ([known incident](../troubleshooting.md#tab5-integration-hacs-downloaded-but-nothing-happens)).
- **HACS does not offer a pre-release**: HACS offers full releases only, pre-releases only once beta versions are switched on for this repository in HACS.

</details>

### Then: the setup assistant

From 3.8, once the files are in place, *Settings → System → Repairs* shows « Tab5: set up the tablet from your rooms » ([ADR-0052](../decisions/0052-setup-assistant-rooms.md), [ADR-0053](../decisions/0053-setup-assistant-home-lists.md)). From your Home Assistant areas, it fills in the automation of [step 6](devices.md) for you: up to five rooms with their lights, covers, sensors and climate, then the *Home* and *Calendars and people* pages. Every page comes filled in: check, change what you like, *Submit*. It writes the automation into `automations.yaml` (saved first in `tab5_sauvegardes/automatisations/`) and reloads the automations; an existing automation of the blueprint only changes if you tick « Replace the rooms and home inputs of the existing automation ». If `automations.yaml` cannot be written safely, nothing is written and a notification gives the YAML to paste. It needs your devices assigned to areas. Start it again any time: *Settings → Devices & services → Tab5 → Configure*, box « Start the setup assistant ».

![The Configure box of the Tab5 integration, with « Start the setup assistant » outlined](../images/installation/assistant_configuration.webp)

Nothing else to do on this page: go to **[step 2, install the firmware](flash.md)**.

## By hand

Three parts, A to C; each release then asks the same again ([updates](updates.md#home-assistant-files)).

### A. Download and unzip

Download `tab5_home_assistant.zip` from the latest release (*Assets*, at the bottom of the release) and unzip it into Home Assistant's `config/` folder, the one holding `configuration.yaml`: Samba share, or the File editor or Studio Code Server add-on. It adds three folders:

| Folder | What it holds |
|---|---|
| `packages/` | the automations and scripts that feed the screen, and the « Tab5 · » lists of step 5 |
| `custom_templates/` | the dashboard of step 7, and the reader of some weather warnings |
| `blueprints/automation/tab5/` | the blueprint of step 6 |

> [!WARNING]
> **The folders go straight into `config/`.** Some tools unzip into a new folder named after the archive (`tab5_home_assistant/`). The three folders must sit directly in `config/`, next to `configuration.yaml`. A `packages/` folder you already have keeps its files: the archive only adds its own.

A fourth folder, `tab5_optionnel/`, is not loaded: see [a shutter that reports nothing](#a-shutter-that-reports-nothing).

### B. One line in configuration.yaml

The only YAML you write (skip it if it is already there):

```yaml
homeassistant:
  packages: !include_dir_named packages
```

If `homeassistant:` already exists, add only the `packages:` line under it, indented like the lines already there.

### C. Check, then restart

*Developer tools → YAML → Check configuration*, then **restart** Home Assistant (*Settings → ⋮ → Restart Home Assistant*).

<div class="reussi" markdown>

**It worked if** *Settings → Devices & services → Entities*, searched for **« Tab5 · »**, lists the « Tab5 · forecast source », « Tab5 · work calendar »… entities. You will set them at step 5, once the tablet is there.

</div>

## Optional extras

**Render alert.** From 3.8, the alert raised when a push to the tablet fails to render (`packages/tab5_health.yaml`) also needs `system_log: fire_event: true` in `configuration.yaml`, then a restart. HACS cannot add it for you; without it, that one alert stays silent and everything else works.

### A shutter that reports nothing

`tab5_optionnel/volet_serre_tracking.yaml` is only for a shutter that reports neither its position nor its travel (the author's Tuya motor): copy it into `packages/`, reload, and pick the shutter in « Tab5 · shutter with simulated travel ». It is not installed by default: the shutter picked in that list no longer gets the blueprint's commands but the package's script, which times its travel. Set that time in « Tab5 · shutter travel time » (seconds, 26 by default; from 3.8). Left on « Not set », the package changes nothing. With HACS, copy it from `config/custom_components/tab5/fichiers/tab5_optionnel/`: once it is in `packages/`, the integration updates it with the others.

## Where these files come from

The same files are in the repository (`HomeAssistant_Config/packages/`, `custom_templates/`, `blueprints/`, `optionnel/`); [`HomeAssistant_Config/README.md`](../../HomeAssistant_Config/README.md) says what each package does. They are exactly what runs on the author's Home Assistant since 2026-09-26, with no per-home edit since 2026-09-28: there are no private versions, and nothing to merge into `automations.yaml` or `scripts.yaml`.

Already installed and updating? [Updates](updates.md#home-assistant-files).

**Next: [step 2, install the firmware](flash.md).**

---

## Version Française

---

Tout ce que l'écran affiche vient de ces fichiers : automatisations, listes « Tab5 · » et un blueprint, réunis dans une archive, **`tab5_home_assistant.zip`**, jointe à chaque [release](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases). **Rien à remplir** : chaque valeur de votre maison se choisit ensuite dans Home Assistant, à la souris ([ADR-0024](../decisions/0024-packages-without-placeholders.md)). Choisissez comment les poser :

<div class="deux-chemins">
<p><a class="chemin recommande" href="#avec-hacs"><strong>Avec HACS</strong> <em>recommandé</em><br>Quatre étapes, puis mis à jour en un clic à chaque release.</a></p>
<p><a class="chemin" href="#à-la-main"><strong>À la main</strong><br>Décompresser une archive dans <code>config/</code>, à refaire à chaque release.</a></p>
</div>

## Avec HACS

Une petite intégration, « Tab5 », installée par [HACS](https://hacs.xyz), pose les fichiers et les tient à jour (depuis la 3.7.0, [ADR-0035](../decisions/0035-hacs-integration-ha-files.md)). HACS doit déjà être installé ; avec Home Assistant 2026.11 et plus récent, il est intégré sous le nom de *Marketplace* : les étapes 2 et 3 y changent, sans redémarrage (essayé par la CI sur un Home Assistant 2026.11.3 neuf avec la 3.10.0, [`marketplace-ha.yml`](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/actions/workflows/marketplace-ha.yml)).

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Une ligne dans `configuration.yaml`**, si elle n'y est pas déjà :

    ```yaml
    homeassistant:
      packages: !include_dir_named packages
    ```

    Si `homeassistant:` existe déjà, ajoutez seulement la ligne `packages:` dessous, en retrait comme les autres.

2. **Ajoutez Tab5 à HACS.** <a class="md-button md-button--primary" href="https://my.home-assistant.io/redirect/hacs_repository/?owner=Axellum&repository=M5-Tab5-ESPHome-LVGL&category=integration">Ouvrir Tab5 dans HACS</a>

    My Home Assistant demande l'adresse de votre Home Assistant la première fois, puis HACS propose d'ajouter le dépôt : *Add* (ajouter). Sans le bouton : *⋮ (en haut à droite de HACS) → Custom repositories* (dépôts personnalisés), dépôt `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL`, type **Integration**, *Add*, puis cherchez **Tab5**.

    **Home Assistant 2026.11 et plus récent (Marketplace)** : *Paramètres → Marketplace → Add from link* (ajouter depuis un lien, en haut à droite), `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL`, *Add*. La première fois, il demande de relier GitHub : un code à saisir sur github.com, une seule fois (Home Assistant ne voit jamais votre mot de passe). Le bouton ci-dessus n'est pas essayé avec le Marketplace.

3. **Téléchargez, puis redémarrez.** *Download* (télécharger) sur la page de Tab5 dans HACS, puis *Paramètres → ⋮ → Redémarrer Home Assistant*. **Avec le Marketplace** : ouvrez Tab5 dans sa liste, *Install*, vérifiez la version, *Install* ; pas de redémarrage, passez à l'étape 4.

4. **Ajoutez l'intégration.** *Paramètres → Appareils et services → Ajouter une intégration → Tab5*. **La télécharger ne suffit pas** : avant cette étape, l'intégration ne tourne pas du tout. Laissez « Mettre ensuite la tablette à jour » coché : le firmware de la même version suit alors les fichiers à chaque release ([mises à jour](updates.md#fichiers-home-assistant)).

</div>

<div class="animation" markdown>

![HACS pas à pas : le menu ⋮ et Custom repositories, le dépôt avec le type Integration et Add, Download sur la page Tab5, puis Tab5 dans Ajouter une intégration](../images/installation/hacs.webp)

Dans l'animation (Home Assistant en anglais) : **1–2** *⋮ → Custom repositories* · **3–4** le dépôt, type *Integration*, *Add* · **5** *Download* · **6** *Ajouter une intégration → Tab5*.

</div>

</div>

<div class="reussi" markdown>

**C'est bon si** une notification « Tab5 : fichiers Home Assistant 3.x.y » dit combien de fichiers ont été posés, et que *Paramètres → Appareils et services → Entités*, en cherchant **« Tab5 · »**, liste les entités « Tab5 · forecast source »… Pas d'autre redémarrage. Vos propres packages, modèles et blueprints ne sont jamais touchés, et retirer l'intégration laisse les fichiers en place.

</div>

<details markdown>
<summary>Ça ne marche pas ?</summary>

- **HACS montre une boîte avec un titre seul, ou « Dépôt introuvable »** : rechargez la page ([incident connu](../troubleshooting.md#ajout-de-tab5-dans-hacs---dépôt-introuvable--ou-une-boîte-vide-07102026)).
- **« Got more than 8190 bytes » dans le journal** : mettez Home Assistant à jour en 2026.10.4 ou plus, ou posez les fichiers [à la main](#à-la-main) ([incident connu](../troubleshooting.md#hacs---download-failed---400---got-more-than-8190-bytes-when-reading--24102026)).
- **Téléchargée, mais ni notification ni entité « Tab5 · »** : il manque l'étape 4, ou la ligne `packages:` de l'étape 1 ([incident connu](../troubleshooting.md#intégration-tab5-hacs--téléchargée-mais-rien-ne-se-passe)).
- **HACS ne propose pas une pré-release** : HACS ne propose que les releases complètes, les pré-releases seulement une fois les versions bêta activées pour ce dépôt dans HACS.

</details>

### Ensuite : l'assistant de configuration

Depuis la 3.8, une fois les fichiers en place, *Paramètres → Système → Corrections* affiche « Tab5 : configurer la tablette depuis vos pièces » ([ADR-0052](../decisions/0052-setup-assistant-rooms.md), [ADR-0053](../decisions/0053-setup-assistant-home-lists.md)). À partir de vos pièces de Home Assistant, il remplit pour vous l'automatisation de l'[étape 6](devices.md#version-française) : jusqu'à cinq pièces avec leurs lumières, volets, capteurs et climatisation, puis les pages *Maison* et *Agendas et personnes*. Chaque page arrive remplie : vérifiez, changez ce que vous voulez, *Valider*. Il écrit l'automatisation dans `automations.yaml` (sauvegardé avant dans `tab5_sauvegardes/automatisations/`) et recharge les automatisations ; une automatisation du blueprint déjà là ne change que si vous cochez « Remplacer les pièces et les entrées de la maison de l'automatisation existante ». Si `automations.yaml` ne peut pas être écrit sans risque, rien n'est écrit et une notification donne le YAML à coller. Il faut vos appareils rattachés à des pièces. Relancez-le quand vous voulez : *Paramètres → Appareils et services → Tab5 → Configurer*, case « Lancer l'assistant de configuration ».

![La boîte Configurer de l'intégration Tab5, avec « Start the setup assistant » (lancer l'assistant d'installation) encadré](../images/installation/assistant_configuration.webp)

Rien d'autre à faire sur cette page : passez à l'**[étape 2, installer le firmware](flash.md#version-française)**.

## À la main

Trois parties, A à C ; chaque release redemande la même chose ([mises à jour](updates.md#fichiers-home-assistant)).

### A. Télécharger et décompresser

Téléchargez `tab5_home_assistant.zip` depuis la dernière release (*Assets*, en bas de la release) et décompressez-la dans le dossier `config/` de Home Assistant, celui de `configuration.yaml` : partage Samba, ou le module File editor ou Studio Code Server. Elle y ajoute trois dossiers :

| Dossier | Ce qu'il contient |
|---|---|
| `packages/` | les automatisations et scripts qui alimentent l'écran, et les listes « Tab5 · » de l'étape 5 |
| `custom_templates/` | le tableau de bord de l'étape 7, et le lecteur de certaines vigilances |
| `blueprints/automation/tab5/` | le blueprint de l'étape 6 |

> [!WARNING]
> **Les dossiers vont directement dans `config/`.** Certains outils décompressent dans un nouveau dossier au nom de l'archive (`tab5_home_assistant/`). Les trois dossiers doivent être directement dans `config/`, à côté de `configuration.yaml`. Un dossier `packages/` que vous avez déjà garde ses fichiers : l'archive n'ajoute que les siens.

Un quatrième dossier, `tab5_optionnel/`, n'est pas chargé : voir [un volet qui ne signale rien](#un-volet-qui-ne-signale-rien).

### B. Une ligne dans configuration.yaml

La seule ligne de YAML à écrire (rien à faire si elle y est déjà) :

```yaml
homeassistant:
  packages: !include_dir_named packages
```

Si `homeassistant:` existe déjà, ajoutez seulement la ligne `packages:` dessous, en retrait comme les lignes déjà là.

### C. Vérifier, puis redémarrer

*Outils de développement → YAML → Vérifier la configuration*, puis **redémarrez** Home Assistant (*Paramètres → ⋮ → Redémarrer Home Assistant*).

<div class="reussi" markdown>

**C'est bon si** *Paramètres → Appareils et services → Entités*, en cherchant **« Tab5 · »**, liste les entités « Tab5 · forecast source », « Tab5 · work calendar »… Vous les réglerez à l'étape 5, une fois la tablette là.

</div>

## En plus, si besoin

**Alerte de rendu.** Depuis la 3.8, l'alerte levée quand une poussée vers la tablette ne se rend pas (`packages/tab5_health.yaml`) demande aussi `system_log: fire_event: true` dans `configuration.yaml`, puis un redémarrage. HACS ne peut pas l'ajouter pour vous ; sans elle, cette seule alerte reste muette, tout le reste marche.

### Un volet qui ne signale rien

`tab5_optionnel/volet_serre_tracking.yaml` ne sert qu'à un volet qui ne signale ni sa position ni sa course (le moteur Tuya de l'auteur) : copiez-le dans `packages/`, rechargez, et choisissez le volet dans « Tab5 · shutter with simulated travel ». Il n'est pas installé par défaut : le volet choisi dans cette liste ne reçoit plus les commandes du blueprint mais celles du script du package, qui chronomètre sa course. Réglez cette durée dans « Tab5 · shutter travel time » (en secondes, 26 par défaut ; depuis la 3.8). Laissée sur « Not set », la liste ne change rien. Avec HACS, copiez-le depuis `config/custom_components/tab5/fichiers/tab5_optionnel/` : une fois dans `packages/`, l'intégration le met à jour avec les autres.

## D'où viennent ces fichiers

Les mêmes fichiers sont dans le dépôt (`HomeAssistant_Config/packages/`, `custom_templates/`, `blueprints/`, `optionnel/`) ; [`HomeAssistant_Config/README.md`](../../HomeAssistant_Config/README.md#version-française) dit le rôle de chaque package. Ils sont exactement ce qui tourne sur le Home Assistant de l'auteur depuis le 26/09/2026, sans aucune retouche propre à sa maison depuis le 28/09/2026 : pas de version privée, rien à fusionner dans `automations.yaml` ou `scripts.yaml`.

Déjà installé, et vous mettez à jour ? [Mises à jour](updates.md#fichiers-home-assistant).

**Ensuite : [étape 2, installer le firmware](flash.md#version-française).**
