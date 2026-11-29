# Step 4 — Add the tablet to Home Assistant

## English · [Français](#version-française)

---

Home Assistant gives the tablet its encryption key, and keeps it: nothing to copy. It can only do so during the tablet's **pairing window, the 30 minutes after it starts**. Two clicks are enough.

<div class="etapes" markdown>

1. **Open the discovered device.** Within 30 minutes of the tablet's start: *Settings → Devices & services*. The tablet shows up as discovered, ESPHome integration.

2. **Configure, then Submit.** *Configure*, then *Submit*. Home Assistant creates the key, gives it to the tablet and keeps it.

</div>

A tablet Home Assistant already knows, installed again with an erase (« Erase device » ticked, or « Erase User Data »), shows up under « Discovered » with a *Reconfigure* button: Home Assistant waits for that confirmation before it gives the tablet back its key ([reinstalled with an erase](../troubleshooting.md#home-assistant-no-longer-connects-after-a-reinstall-with-erase-2026-10-19)).

<div class="reussi" markdown>

**It worked if** the tablet is listed under *Settings → Devices & services → ESPHome*, and its device page shows its controls, sensors and configuration. That page is where every [tablet setting](settings.md) lives.

![The tablet's device page in Home Assistant: device info, controls, sensors, activity and the Configuration card (screen to show, light or dark, language…)](../images/installation/ha_appareil_en.png)

</div>

<details markdown>
<summary>It does not work?</summary>

- **The 30 minutes are over**: restart the tablet (a short press on its reset button, or unplug it): the window opens again for 30 minutes. Once the tablet has its key, it never opens again.
- **The tablet was already in Home Assistant, and was erased**: Home Assistant waits for a confirmation and no longer connects: [reinstalled with an erase](../troubleshooting.md#home-assistant-no-longer-connects-after-a-reinstall-with-erase-2026-10-19).
- **The tablet is not discovered**: *Settings → Devices & services → Add integration → ESPHome*, then type the tablet's IP address ([step 3](wifi.md#good-to-know)) and port 6053. Same result: Home Assistant gives it its key. The fresh-install test of the project adds the tablet this way.

</details>

## Nothing else to allow

The tablet never calls a Home Assistant action: it sends events, which `packages/tab5_evenements.yaml` (from step 1) turns into a fixed list of actions, for a Tab5 only ([ADR-0025](../decisions/0025-events-only.md)). The option « Allow the device to perform Home Assistant actions » stays unticked.

Only a firmware 3.1 or older still needs it ticked (*ESPHome → Configure*): voice, calendar and alarm clock use it on those versions. See [upgrading from 3.1](updates.md#upgrading-from-31).

**Next: [step 5, your sources](sources.md).**

---

## Version Française

---

Home Assistant donne sa clé de chiffrement à la tablette, et la garde : rien à recopier. Il ne peut le faire que pendant la **fenêtre d'appairage de la tablette, les 30 minutes qui suivent son démarrage**. Deux clics suffisent.

<div class="etapes" markdown>

1. **Ouvrez l'appareil découvert.** Dans les 30 minutes qui suivent le démarrage de la tablette : *Paramètres → Appareils et services*. La tablette apparaît comme découverte, intégration ESPHome.

2. **Configurer, puis Valider.** *Configurer*, puis *Valider*. Home Assistant crée la clé, la donne à la tablette et la garde.

</div>

Une tablette que Home Assistant connaît déjà, réinstallée avec effacement (« Erase device » coché, ou « Erase User Data »), apparaît sous « Découvertes » avec un bouton *Reconfigurer* : Home Assistant attend cette confirmation avant de lui redonner sa clé ([réinstallée avec effacement](../troubleshooting.md#home-assistant-ne-se-reconnecte-plus-après-une-réinstallation-avec-effacement-19102026)).

<div class="reussi" markdown>

**C'est bon si** la tablette est listée dans *Paramètres → Appareils et services → ESPHome*, et que la page de son appareil montre ses contrôles, ses capteurs et sa configuration. C'est sur cette page que vivent tous les [réglages de la tablette](settings.md#version-française).

![La page de l'appareil de la tablette dans Home Assistant : informations, contrôles, capteurs, activité et la carte Configuration (écran à afficher, clair ou sombre, langue…)](../images/installation/ha_appareil_fr.png)

</div>

<details markdown>
<summary>Ça ne marche pas ?</summary>

- **Les 30 minutes sont passées** : redémarrez la tablette (un appui court sur son bouton reset, ou débranchez-la) : la fenêtre se rouvre pour 30 minutes. Une fois sa clé reçue, elle ne s'ouvre plus.
- **La tablette était déjà dans Home Assistant, et a été effacée** : Home Assistant attend une confirmation et ne se connecte plus : [réinstallée avec effacement](../troubleshooting.md#home-assistant-ne-se-reconnecte-plus-après-une-réinstallation-avec-effacement-19102026).
- **La tablette n'est pas découverte** : *Paramètres → Appareils et services → Ajouter une intégration → ESPHome*, puis tapez l'adresse IP de la tablette ([étape 3](wifi.md#bon-à-savoir)) et le port 6053. Même résultat : Home Assistant lui donne sa clé. Le test d'installation à neuf du projet ajoute la tablette de cette façon.

</details>

## Rien d'autre à autoriser

La tablette n'appelle jamais d'action de Home Assistant : elle envoie des événements, que `packages/tab5_evenements.yaml` (de l'étape 1) traduit en une liste fixe d'actions, pour un Tab5 seulement ([ADR-0025](../decisions/0025-events-only.md)). L'option « Autoriser l'appareil à effectuer des actions Home Assistant » reste décochée.

Seul un firmware 3.1 ou plus ancien en a encore besoin (*ESPHome → Configurer*) : la voix, le calendrier et le réveil s'en servent sur ces versions. Voir [passer d'une 3.1 à la suite](updates.md#passer-dune-31-à-la-suite).

**Ensuite : [étape 5, vos sources](sources.md#version-française).**
