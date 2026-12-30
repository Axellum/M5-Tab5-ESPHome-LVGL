# Step 1 — Home Assistant files

## English · [Français](#version-française)

---

Everything the screen shows comes from these files: automations, « Tab5 · » lists and a blueprint, all in one archive, **`tab5_home_assistant.zip`**, attached to each [release](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases). **Nothing to fill in**: every value of your home is picked afterwards in Home Assistant, with the mouse ([ADR-0024](../decisions/0024-packages-without-placeholders.md)). These automations and lists are *packages*: files that Home Assistant reads on top of `configuration.yaml`. The *blueprint* is a ready-made automation with a form to fill in, at step 6. Pick how to put them in place:

<div class="deux-chemins">
<p><a class="chemin recommande" href="#with-hacs"><strong>With the Marketplace or HACS</strong> <em>recommended</em><br>Four steps, then updated in one click at each release.</a></p>
<p><a class="chemin" href="#by-hand"><strong>By hand</strong><br>Unzip one archive into <code>config/</code>, again at each release.</a></p>
</div>

## With HACS

A small integration, « Tab5 », installed by the Marketplace or [HACS](https://hacs.xyz), puts the files in place and keeps them up to date (from 3.7.0, [ADR-0035](../decisions/0035-hacs-integration-ha-files.md)). Which one do you have?

- **Home Assistant 2026.11 or later**: the [*Marketplace*](https://www.home-assistant.io/integrations/marketplace/), built into Home Assistant, replaces HACS. Nothing to install first. The project's CI tries this installation every week on a new Home Assistant ([`marketplace-ha.yml`](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/actions/workflows/marketplace-ha.yml)).
- **An older Home Assistant**: HACS, which must already be installed ([how to install it](https://hacs.xyz/docs/use/download/download/)).

Steps 1 and 4 are the same for both.

<div class="fil" markdown>

<div class="etapes" markdown>

1. **One line in `configuration.yaml`** ([where is this file?](README.md#where-is-the-config-folder)), if it is not there yet:

    ```yaml
    homeassistant:
      packages: !include_dir_named packages
    ```

    If `homeassistant:` already exists, add only the `packages:` line under it, indented like the others.

2. **Add Tab5.**

    **Marketplace**: *Settings → Marketplace*. The first time, it warns that its content comes from the community: tick « I understand the risks and agree », *Continue*. Then *Add from link* (upper-right corner; only its icon on a narrow screen), « GitHub link »: `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL`, *Add*. The first time, it asks you to connect GitHub: a code to type on github.com, once (Home Assistant never sees your password).

    ![The « Add from a GitHub link » window of the Marketplace, with the address of the Tab5 repository in « GitHub link » and the Add button](../images/installation/ha_marketplace_en.png)

    **HACS**: <a class="md-button md-button--primary" href="https://my.home-assistant.io/redirect/hacs_repository/?owner=Axellum&repository=M5-Tab5-ESPHome-LVGL&category=integration">Open Tab5 in HACS</a>

    My Home Assistant asks for your Home Assistant address the first time, then HACS offers to add the repository: *Add*. Without the button: *⋮ (top right of HACS) → Custom repositories*, repository `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL`, type **Integration**, *Add*, then search for **Tab5**. From Home Assistant 2026.11, this same button opens the Marketplace; if it asks for GitHub, connect it, then press the button again.

3. **Install it.**

    **Marketplace**: open Tab5 in its list, *Install*, check the version, *Install*. No restart, even if you have just added the line of step 1. If no « Tab5 · » entity shows up after step 4, restart Home Assistant once (*Settings → ⋮ → Restart Home Assistant*).

    **HACS**: *Download* on the Tab5 page, then *Settings → ⋮ → Restart Home Assistant*.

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
- **HACS does not offer a pre-release**: it offers full releases only, unless you turn on the « Pre-release » switch of its Tab5 device; that switch is a disabled entity, to enable first. In the Marketplace: Tab5's menu → *Include pre-releases*. More in [updates](updates.md).

</details>

### The setup assistant waits for step 6

*Settings → System → Repairs* may already show « Tab5: set up the tablet from your rooms ». Leave it there for now: it fills in the automation of [step 6](devices.md#with-the-setup-assistant), and it needs the tablet in Home Assistant first (step 4) to read its name.

Nothing else to do on this page: go to **[step 2, install the firmware](flash.md)**.

## By hand

Three parts, A to C; each release then asks the same again ([updates](updates.md#home-assistant-files)).

### A. Download and unzip

Download `tab5_home_assistant.zip` from the latest release (*Assets*, at the bottom of the release) and unzip it into Home Assistant's `config/` folder, the one holding `configuration.yaml` ([how to reach it](README.md#where-is-the-config-folder); *Samba share* is the simplest here). It adds three folders:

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

*Settings → Tools → YAML → Check configuration*, then **restart** Home Assistant (*Settings → ⋮ → Restart Home Assistant*).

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

Tout ce que l'écran affiche vient de ces fichiers : automatisations, listes « Tab5 · » et un blueprint, réunis dans une archive, **`tab5_home_assistant.zip`**, jointe à chaque [release](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/releases). **Rien à remplir** : chaque valeur de votre maison se choisit ensuite dans Home Assistant, à la souris ([ADR-0024](../decisions/0024-packages-without-placeholders.md)). Ces automatisations et ces listes sont des *packages* : des fichiers que Home Assistant lit en plus de `configuration.yaml`. Le *blueprint* est une automatisation toute prête, avec un formulaire à remplir, à l'étape 6. Choisissez comment les poser :

<div class="deux-chemins">
<p><a class="chemin recommande" href="#avec-hacs"><strong>Avec le Marketplace ou HACS</strong> <em>recommandé</em><br>Quatre étapes, puis mis à jour en un clic à chaque release.</a></p>
<p><a class="chemin" href="#à-la-main"><strong>À la main</strong><br>Décompresser une archive dans <code>config/</code>, à refaire à chaque release.</a></p>
</div>

## Avec HACS

Une petite intégration, « Tab5 », installée par le Marketplace ou [HACS](https://hacs.xyz), pose les fichiers et les tient à jour (depuis la 3.7.0, [ADR-0035](../decisions/0035-hacs-integration-ha-files.md)). Lequel avez-vous ?

- **Home Assistant 2026.11 ou plus récent** : le [*Marketplace*](https://www.home-assistant.io/integrations/marketplace/), intégré à Home Assistant, remplace HACS. Rien à installer avant. La CI du projet essaie cette installation chaque semaine sur un Home Assistant neuf ([`marketplace-ha.yml`](https://github.com/Axellum/M5-Tab5-ESPHome-LVGL/actions/workflows/marketplace-ha.yml)).
- **Un Home Assistant plus ancien** : HACS, qui doit déjà être installé ([comment l'installer](https://hacs.xyz/docs/use/download/download/), en anglais).

Les étapes 1 et 4 sont les mêmes pour les deux.

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Une ligne dans `configuration.yaml`** ([où est ce fichier ?](README.md#où-trouver-le-dossier-config)), si elle n'y est pas déjà :

    ```yaml
    homeassistant:
      packages: !include_dir_named packages
    ```

    Si `homeassistant:` existe déjà, ajoutez seulement la ligne `packages:` dessous, en retrait comme les autres.

2. **Ajoutez Tab5.**

    **Marketplace** : *Paramètres → Marketplace*. La première fois, il prévient que son contenu vient de la communauté : cochez « Je comprends et j'accepte les risques », *Continuer*. Puis *Ajouter grâce à un lien* (en haut à droite ; seulement son icône sur un écran étroit), « Lien GitHub » : `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL`, *Ajouter*. La première fois, il demande de relier GitHub : un code à saisir sur github.com, une seule fois (Home Assistant ne voit jamais votre mot de passe).

    ![La fenêtre « Ajouter grâce à un lien Github » du Marketplace, avec l'adresse du dépôt Tab5 dans « Lien GitHub » et le bouton Ajouter](../images/installation/ha_marketplace_fr.png)

    **HACS** : <a class="md-button md-button--primary" href="https://my.home-assistant.io/redirect/hacs_repository/?owner=Axellum&repository=M5-Tab5-ESPHome-LVGL&category=integration">Ouvrir Tab5 dans HACS</a>

    My Home Assistant demande l'adresse de votre Home Assistant la première fois, puis HACS propose d'ajouter le dépôt : *Add* (ajouter). Sans le bouton : *⋮ (en haut à droite de HACS) → Custom repositories* (dépôts personnalisés), dépôt `https://github.com/Axellum/M5-Tab5-ESPHome-LVGL`, type **Integration**, *Add*, puis cherchez **Tab5**. À partir de Home Assistant 2026.11, ce même bouton ouvre le Marketplace ; s'il demande GitHub, reliez-le, puis rappuyez sur le bouton.

3. **Installez-la.**

    **Marketplace** : ouvrez Tab5 dans sa liste, *Installer*, vérifiez la version, *Installer*. Pas de redémarrage, même si vous venez d'ajouter la ligne de l'étape 1. Si aucune entité « Tab5 · » n'apparaît après l'étape 4, redémarrez Home Assistant une fois (*Paramètres → ⋮ → Redémarrer Home Assistant*).

    **HACS** : *Download* (télécharger) sur la page de Tab5, puis *Paramètres → ⋮ → Redémarrer Home Assistant*.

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
- **HACS ne propose pas une pré-release** : il ne propose que les releases complètes, sauf si vous allumez l'interrupteur « Pre-release » de son appareil Tab5 ; cet interrupteur est une entité désactivée, à activer d'abord. Dans le Marketplace : menu de Tab5 → *Inclure les versions préliminaires* (*Include pre-releases* en 2026.11). Plus de détails dans [les mises à jour](updates.md#version-française).

</details>

### L'assistant de configuration attend l'étape 6

*Paramètres → Système → Corrections* montre peut-être déjà « Tab5 : configurer la tablette depuis vos pièces ». Laissez-la là pour l'instant : elle remplit l'automatisation de l'[étape 6](devices.md#avec-lassistant-de-configuration), et il faut d'abord la tablette dans Home Assistant (étape 4) pour y lire son nom.

Rien d'autre à faire sur cette page : passez à l'**[étape 2, installer le firmware](flash.md#version-française)**.

## À la main

Trois parties, A à C ; chaque release redemande la même chose ([mises à jour](updates.md#fichiers-home-assistant)).

### A. Télécharger et décompresser

Téléchargez `tab5_home_assistant.zip` depuis la dernière release (*Assets*, en bas de la release) et décompressez-la dans le dossier `config/` de Home Assistant, celui de `configuration.yaml` ([comment y accéder](README.md#où-trouver-le-dossier-config) ; *Samba share* est le plus simple ici). Elle y ajoute trois dossiers :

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

*Paramètres → Outils → YAML → Vérifier la configuration*, puis **redémarrez** Home Assistant (*Paramètres → ⋮ → Redémarrer Home Assistant*).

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
