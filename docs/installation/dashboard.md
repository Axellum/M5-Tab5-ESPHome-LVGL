# Step 7 — A dashboard for the tablet (optional)

## English · [Français](#version-française)

---

Every setting of the tablet in one Home Assistant dashboard, written for your home by a macro that step 1 added (`custom_templates/tab5_dashboard.jinja`). The tablet's entity ids differ from one home to another (Home Assistant builds them from the room, the device name and the entity name), so the dashboard is not a fixed file: the macro writes it with your entities.

## Create it

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Add an empty dashboard.** *Settings → Dashboards → Add dashboard → New dashboard from scratch*, title **Tab5** (its address becomes `/dashboard-tab5`).

2. **Let the macro write it.** *Settings → Tools → Template*: replace the editor content with this line, then copy the whole *Result*.

    ```jinja
    {% from 'tab5_dashboard.jinja' import tab5_dashboard %}{{ tab5_dashboard() }}
    ```

3. **Paste it.** Open the Tab5 dashboard → pencil → ⋮ → *Raw configuration editor*: replace everything with the result, *Save*. The browser then warns that comments will not be saved: answer **OK**. *Cancel* saves nothing, and does not say so.

</div>

<div class="animation" markdown>

![The line typed in Settings → Tools → Template, and its Result: the YAML of the dashboard, starting with views:](../images/installation/ha_modele_en.png)

Step 2: the line, and its Result to copy.

</div>

</div>

<div class="reussi" markdown>

**It worked if** the Tab5 dashboard opens on its **Tab5** view, with two shortcuts, **Settings** and **Health**, that open the two others (in the language of the tablet's screen).

</div>

<details markdown>
<summary>It does not work?</summary>

- **« TemplateNotFound: tab5_dashboard.jinja »**: the macro is loaded when Home Assistant starts. Restart it, or run the action `homeassistant.reload_custom_templates`.
- **The result only says « Tablette introuvable… »** (French for “tablet not found”): the tablet is not in Home Assistant yet: [step 4](add-to-home-assistant.md).
- **The dashboard is still empty after *Save***: *Cancel* was chosen in the message about comments. Paste the result again, *Save*, **OK**.

</details>

### Options of the macro

Another address: `tab5_dashboard('dashboard-xxx')`. The labels and explanations follow the tablet's screen language (French, English, German, Dutch, Spanish, Italian or Turkish; English for any other); `tab5_dashboard(langue='English')` forces a language. **Several screens:** `{% from 'tab5_dashboard.jinja' import tab5_dashboard_ecrans %}{{ tab5_dashboard_ecrans() }}` writes the three views for each screen, named after it, on a path taken from its action prefix (`tab5`, `tab5-ha-hmi`…); with one screen it gives the same result as the line above.

## What it shows

- A **Tab5** view for daily use: brightness, volume, screen shown, alarm clock, appointments, voice assistant; alert badges only when something is wrong.
- A **Settings** view: how to set up the tablet, with links to its device page, its ESPHome connection, the screen slots automation and this guide; an « At a glance » table of what is chosen; what each section of the screen slots shows and how to set up solar panels; then the screen language, weather, calendars, home, voice and alarm settings, each with a short explanation.
- A **Health** view: what to check when something is wrong, with links to the tablet's device page, Home Assistant's logs and repairs and the troubleshooting page; an « At a glance » table of the connection, pushes, last start, firmware, Home Assistant files and health alerts; then performance graphs, network, pushes and health alerts, each with a short explanation.

![Tab5 view of the dashboard: brightness, volume and screen of the tablet, alarm clock, appointments and voice assistant](../images/ha_tableau_tab5.png)

![Health view of the dashboard: connection to Home Assistant, boot reason, Home Assistant files, loop time, free memory and processor temperature over 24 h](../images/ha_sante.png)

## Good to know

- A card only appears when its entity exists (TV, shutter, battery…). The battery entities are disabled by default: enable them if a battery is fitted.
- The rooms, tiles, sensors and solar panels are set in the blueprint automation of [step 6](devices.md). No template can read its choices, so the Settings view explains each section rather than showing it; the « Hidden zones » sensor (« Zones masquées » on a tablet [without the English names](add-to-home-assistant.md#give-its-entities-their-english-names)) says what is missing.
- Two settings stay on the tablet only: the text size of the assistant popup, and a custom choice of alarm days.
- **After an update that adds entities**, do items 2 and 3 again. With the HACS integration, from 3.10.0, you may not have to: when the Home Assistant files are newer than the dashboard, *Settings → System → Repairs* offers « Tab5: the … dashboard can be updated ». One confirmation rewrites it with the same address, language and tablet, and keeps the old one in `config/tab5_sauvegardes/tableaux/` (text to paste back into the raw configuration editor). **What you added to that dashboard by hand is replaced**: keep your own cards in a dashboard of your own. It needs a dashboard created as above (the integration cannot create it) and pasted from files that write its version marker (those of 3.10.0 and later); one pasted before that, so every dashboard made with 3.9.1 files or older, needs items 2 and 3 by hand once more, and a dashboard in YAML mode always does.

That's it: the tablet is installed. Next: its [settings](settings.md), or [adapt it to your home](adapt-to-your-home.md).

---

## Version Française

---

Tous les réglages de la tablette dans un tableau de bord Home Assistant, écrit pour votre maison par une macro que l'étape 1 a ajoutée (`custom_templates/tab5_dashboard.jinja`). Les entity_id de la tablette changent d'une maison à l'autre (Home Assistant les forme avec la pièce, le nom de l'appareil et celui de l'entité) : le tableau de bord n'est donc pas un fichier figé, la macro l'écrit avec vos entités.

## Le créer

<div class="fil" markdown>

<div class="etapes" markdown>

1. **Ajoutez un tableau de bord vide.** *Paramètres → Tableaux de bord → Ajouter un tableau de bord → Nouveau tableau de bord vide*, titre **Tab5** (son adresse devient `/dashboard-tab5`).

2. **Laissez la macro l'écrire.** *Paramètres → Outils → Modèle* : remplacez le contenu de l'éditeur par cette ligne, puis copiez tout le *Résultat*.

    ```jinja
    {% from 'tab5_dashboard.jinja' import tab5_dashboard %}{{ tab5_dashboard() }}
    ```

3. **Collez-le.** Ouvrez le tableau de bord Tab5 → crayon → ⋮ → *Éditeur de configuration brute* : remplacez tout par le résultat, *Enregistrer*. Le navigateur prévient alors que les commentaires ne seront pas enregistrés : répondez **OK**. *Annuler* n'enregistre rien, et ne le dit pas.

</div>

<div class="animation" markdown>

![La ligne tapée dans Paramètres → Outils → Modèle, et son Résultat : le YAML du tableau de bord, qui commence par views:](../images/installation/ha_modele_fr.png)

Étape 2 : la ligne, et son Résultat à copier.

</div>

</div>

<div class="reussi" markdown>

**C'est bon si** le tableau de bord Tab5 s'ouvre sur sa vue **Tab5**, avec deux raccourcis, **Réglages** et **Santé**, qui ouvrent les deux autres (dans la langue de l'écran de la tablette).

</div>

<details markdown>
<summary>Ça ne marche pas ?</summary>

- **« TemplateNotFound: tab5_dashboard.jinja »** : la macro est chargée au démarrage de Home Assistant. Redémarrez-le, ou lancez l'action `homeassistant.reload_custom_templates`.
- **Le résultat dit seulement « Tablette introuvable… »** : la tablette n'est pas encore dans Home Assistant : [étape 4](add-to-home-assistant.md#version-française).
- **Le tableau de bord reste vide après *Enregistrer*** : *Annuler* a été choisi dans le message sur les commentaires. Recollez le résultat, *Enregistrer*, **OK**.

</details>

### Options de la macro

Autre adresse : `tab5_dashboard('dashboard-xxx')`. Les libellés et les explications suivent la langue de l'écran de la tablette (français, anglais, allemand, néerlandais, espagnol, italien ou turc ; l'anglais pour une autre) ; `tab5_dashboard(langue='English')` force une langue. **Plusieurs écrans :** `{% from 'tab5_dashboard.jinja' import tab5_dashboard_ecrans %}{{ tab5_dashboard_ecrans() }}` écrit les trois vues pour chaque écran, à son nom, sur un chemin tiré du préfixe de ses actions (`tab5`, `tab5-ha-hmi`…) ; avec un seul écran, le résultat est celui de la ligne ci-dessus.

## Ce qu'il montre

- Une vue **Tab5** pour l'usage courant : luminosité, volume, écran affiché, réveil, rendez-vous, assistant vocal ; des pastilles d'alerte seulement quand quelque chose cloche.
- Une vue **Réglages** : comment régler la tablette, avec des liens vers la page de son appareil, sa connexion ESPHome, l'automatisation des emplacements et ce guide ; un tableau « En bref » de ce qui est choisi ; ce que montre chaque section des emplacements et comment régler des panneaux solaires ; puis la langue de l'écran, la météo, les agendas, la maison, la voix et le réveil, chacun avec une courte explication.
- Une vue **Santé** : que vérifier quand quelque chose cloche, avec des liens vers la page de la tablette, le journal et la page Corrections de Home Assistant et la page de dépannage ; un tableau « En bref » de la liaison, des poussées, du dernier démarrage, du firmware, des fichiers Home Assistant et des alertes de santé ; puis les courbes de performances, le réseau, les poussées et les alertes de santé, chacun avec une courte explication.

![Vue Tab5 du tableau de bord : luminosité, volume et écran de la tablette, réveil, rendez-vous et assistant vocal](../images/ha_tableau_tab5.png)

![Vue Santé du tableau de bord : liaison avec Home Assistant, raison du démarrage, fichiers Home Assistant, temps de boucle, mémoire libre et température du processeur sur 24 h](../images/ha_sante.png)

## Bon à savoir

- Une carte n'apparaît que si son entité existe (TV, volet, batterie…). Les entités de la batterie sont désactivées par défaut : activez-les si une batterie est montée.
- Les pièces, les tuiles, les capteurs et les panneaux solaires se règlent dans l'automatisation du blueprint de l'[étape 6](devices.md#version-française). Aucun modèle ne peut lire ses choix : la vue Réglages explique donc chaque section au lieu de la montrer ; le capteur « Hidden zones » (« Zones masquées » [sans les noms anglais](add-to-home-assistant.md#donner-leurs-noms-anglais-à-ses-entités)) dit ce qui manque.
- Deux réglages restent sur la tablette seulement : la taille du texte du popup de l'assistant, et un choix personnalisé des jours du réveil.
- **Après une mise à jour qui ajoute des entités**, refaites les points 2 et 3. Avec l'intégration de HACS, à partir de la 3.10.0, ce n'est peut-être pas nécessaire : quand les fichiers Home Assistant sont plus récents que le tableau de bord, *Paramètres → Système → Corrections* propose « Tab5 : le tableau de bord … peut être mis à jour ». Une confirmation le réécrit avec la même adresse, la même langue et la même tablette, et garde l'ancien dans `config/tab5_sauvegardes/tableaux/` (du texte à recoller dans l'éditeur de configuration brute). **Ce que vous y avez ajouté à la main est remplacé** : gardez vos propres cartes dans un tableau de bord à vous. Il faut un tableau de bord créé comme ci-dessus (l'intégration ne peut pas le créer) et collé depuis des fichiers qui écrivent son marqueur de version (ceux de la 3.10.0 et des suivantes) ; un tableau collé avant, donc tout tableau fait avec les fichiers de la 3.9.1 ou plus anciens, demande les points 2 et 3 à la main une dernière fois, et un tableau en mode YAML toujours.

C'est fini : la tablette est installée. Ensuite : ses [réglages](settings.md#version-française), ou l'[adapter à sa maison](adapt-to-your-home.md#version-française).
