# Step 4 — Add the tablet to Home Assistant

## English · [Français](#version-française)

---

Home Assistant gives the tablet its encryption key, and keeps it: nothing to copy. It can only do so during the tablet's **pairing window, the 30 minutes after it starts**. Two clicks add the tablet; a voice window then opens, which you can close.

<div class="etapes" markdown>

1. **Open the discovered device.** Within 30 minutes of the tablet's start: *Settings → Devices & services*. The tablet shows up as discovered, ESPHome integration, under the name « M5Stack Tab5 Home Assistant HMI » (the Waveshare 7B too).

2. **Add, then Submit.** *Add* on its card, then *Submit*. Home Assistant creates the key, gives it to the tablet and keeps it.

3. **Close the voice window.** « Voice Satellite setup » opens by itself and looks for updates for a few seconds; if it is updating the tablet, let it finish. When it says « Say 'Okay Nabu' to wake the device up », close it with the ✕ at the top left: the tablet is already added, and its voice is set [later](settings.md). *Skip* leads to more pages, and those have no ✕: if you are there, go back with the arrow at the top left until the ✕ returns.

</div>

![On the left, the discovered tablet in Home Assistant with its Add button. On the right, the Voice Satellite setup window, « Say 'Okay Nabu' to wake the device up », with the ✕ at the top left and Skip at the top right](../images/installation/ha_ajouter_tablette_en.png)

A tablet Home Assistant already knows, installed again with an erase (« Erase device » ticked, or « Erase User Data »), shows up under « Discovered » with a *Reconfigure* button: Home Assistant waits for that confirmation before it gives the tablet back its key ([reinstalled with an erase](../troubleshooting.md#home-assistant-no-longer-connects-after-a-reinstall-with-erase-2026-10-19)).

<div class="reussi" markdown>

**It worked if** the clock on the tablet takes the time zone of Home Assistant, the tablet is listed under *Settings → Devices & services → ESPHome*, and its device page shows its controls, sensors and configuration. That page is where every [tablet setting](settings.md) lives.

![The tablet's device page in Home Assistant: device info, controls, sensors, activity and the Configuration card (screen to show, light or dark, language…)](../images/installation/ha_appareil_en.png)

</div>

<details markdown>
<summary>It does not work?</summary>

- **The 30 minutes are over**: restart the tablet (on the Tab5, a short press on its power button; or unplug it): the window opens again for 30 minutes. Once the tablet has its key, it never opens again.
- **The tablet was already in Home Assistant, and was erased**: Home Assistant waits for a confirmation and no longer connects: [reinstalled with an erase](../troubleshooting.md#home-assistant-no-longer-connects-after-a-reinstall-with-erase-2026-10-19).
- **The tablet is not discovered**: *Settings → Devices & services → Add integration → ESPHome*, then type the tablet's IP address ([step 3](wifi.md#good-to-know)) and port 6053. Same result: Home Assistant gives it its key. The fresh-install test of the project adds the tablet this way.

</details>

## Give its entities their English names

A new tablet shows up with French entity names (« Langue », « Réveil », « Zones masquées »…), whatever the language of its screen. With the « Tab5 » integration of [step 1](home-assistant-files.md#with-hacs), *Settings → System → Repairs* offers « Tab5: switch the entities to their English names »: open it, *Submit*. The rest of this guide uses those names (« Language », « Alarm », « Hidden zones »…). It is optional, and works later too: the entities keep their history. Files copied by hand do not offer it: the entities then keep their French names, and everything works the same ([more](settings.md)).

## Nothing else to allow

The tablet never calls a Home Assistant action: it sends events, which `packages/tab5_evenements.yaml` (from step 1) turns into a fixed list of actions, for a Tab5 only ([ADR-0025](../decisions/0025-events-only.md)). The option « Allow the device to perform Home Assistant actions » stays unticked.

Only a firmware 3.1 or older still needs it ticked (*ESPHome → Configure*): voice, calendar and alarm clock use it on those versions. See [upgrading from 3.1](updates.md#upgrading-from-31).

**Next: [step 5, your sources](sources.md).**

---

## Version Française

---

Home Assistant donne sa clé de chiffrement à la tablette, et la garde : rien à recopier. Il ne peut le faire que pendant la **fenêtre d'appairage de la tablette, les 30 minutes qui suivent son démarrage**. Deux clics ajoutent la tablette ; une fenêtre sur la voix s'ouvre ensuite, que vous pouvez fermer.

<div class="etapes" markdown>

1. **Ouvrez l'appareil découvert.** Dans les 30 minutes qui suivent le démarrage de la tablette : *Paramètres → Appareils et services*. La tablette apparaît comme découverte, intégration ESPHome, sous le nom « M5Stack Tab5 Home Assistant HMI » (la Waveshare 7B aussi).

2. **Ajouter, puis Valider.** *Ajouter* sur sa carte, puis *Valider*. Home Assistant crée la clé, la donne à la tablette et la garde.

3. **Fermez la fenêtre de la voix.** « Voice Satellite setup » s'ouvre toute seule et cherche des mises à jour pendant quelques secondes ; si elle met la tablette à jour, laissez-la finir. Quand elle affiche « Dire « Okay Nabu » pour réveiller l'appareil », fermez-la avec la ✕ en haut à gauche : la tablette est déjà ajoutée, et sa voix se règle [plus tard](settings.md#version-française). *Ignorer* mène à d'autres pages, qui n'ont pas de ✕ : si vous y êtes, revenez en arrière avec la flèche en haut à gauche jusqu'à retrouver la ✕.

</div>

![À gauche, la tablette découverte dans Home Assistant, avec son bouton Ajouter. À droite, la fenêtre Voice Satellite setup, « Dire « Okay Nabu » pour réveiller l'appareil », avec la ✕ en haut à gauche et Ignorer en haut à droite](../images/installation/ha_ajouter_tablette_fr.png)

Une tablette que Home Assistant connaît déjà, réinstallée avec effacement (« Erase device » coché, ou « Erase User Data »), apparaît sous « Découvertes » avec un bouton *Reconfigurer* : Home Assistant attend cette confirmation avant de lui redonner sa clé ([réinstallée avec effacement](../troubleshooting.md#home-assistant-ne-se-reconnecte-plus-après-une-réinstallation-avec-effacement-19102026)).

<div class="reussi" markdown>

**C'est bon si** l'horloge de la tablette prend le fuseau horaire de Home Assistant, que la tablette est listée dans *Paramètres → Appareils et services → ESPHome*, et que la page de son appareil montre ses contrôles, ses capteurs et sa configuration. C'est sur cette page que vivent tous les [réglages de la tablette](settings.md#version-française).

![La page de l'appareil de la tablette dans Home Assistant : informations, contrôles, capteurs, activité et la carte Configuration (écran à afficher, clair ou sombre, langue…)](../images/installation/ha_appareil_fr.png)

</div>

<details markdown>
<summary>Ça ne marche pas ?</summary>

- **Les 30 minutes sont passées** : redémarrez la tablette (sur le Tab5, un appui court sur son bouton d'alimentation ; ou débranchez-la) : la fenêtre se rouvre pour 30 minutes. Une fois sa clé reçue, elle ne s'ouvre plus.
- **La tablette était déjà dans Home Assistant, et a été effacée** : Home Assistant attend une confirmation et ne se connecte plus : [réinstallée avec effacement](../troubleshooting.md#home-assistant-ne-se-reconnecte-plus-après-une-réinstallation-avec-effacement-19102026).
- **La tablette n'est pas découverte** : *Paramètres → Appareils et services → Ajouter une intégration → ESPHome*, puis tapez l'adresse IP de la tablette ([étape 3](wifi.md#bon-à-savoir)) et le port 6053. Même résultat : Home Assistant lui donne sa clé. Le test d'installation à neuf du projet ajoute la tablette de cette façon.

</details>

## Donner leurs noms anglais à ses entités

Une tablette neuve arrive avec des entités aux noms français (« Langue », « Réveil », « Zones masquées »…), quelle que soit la langue de l'écran. Avec l'intégration « Tab5 » de l'[étape 1](home-assistant-files.md#avec-hacs), *Paramètres → Système → Corrections* propose « Tab5 : passer les entités à leurs noms anglais » : ouvrez-la, *Valider*. La suite de ce guide emploie ces noms (« Language », « Alarm », « Hidden zones »…). C'est facultatif, et possible plus tard : les entités gardent leur historique. Avec des fichiers copiés à la main, elle n'est pas proposée : les entités gardent leurs noms français, et tout marche pareil ([en savoir plus](settings.md#version-française)).

## Rien d'autre à autoriser

La tablette n'appelle jamais d'action de Home Assistant : elle envoie des événements, que `packages/tab5_evenements.yaml` (de l'étape 1) traduit en une liste fixe d'actions, pour un Tab5 seulement ([ADR-0025](../decisions/0025-events-only.md)). L'option « Autoriser l'appareil à effectuer des actions Home Assistant » reste décochée.

Seul un firmware 3.1 ou plus ancien en a encore besoin (*ESPHome → Configurer*) : la voix, le calendrier et le réveil s'en servent sur ces versions. Voir [passer d'une 3.1 à la suite](updates.md#passer-dune-31-à-la-suite).

**Ensuite : [étape 5, vos sources](sources.md#version-française).**
