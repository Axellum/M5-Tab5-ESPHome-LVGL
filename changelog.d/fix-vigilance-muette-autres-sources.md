### Corrigé

- **Vigilances par MeteoAlarm, DWD et CAP Alerts : une coupure n'est plus lue comme « Vert »** : quand la source choisie ne répond plus (toutes ses entités sont indisponibles), `sensor.tab5_vigilance` vaut désormais `unknown`, comme avec Météo-France et Vigie. Une vigilance déjà présente dans les alertes de l'écran y reste pendant la coupure, au lieu de disparaître puis de revenir comme une nouvelle alerte. Une source qui répond « pas d'alerte » met toujours fin à l'alerte. Fichiers de Home Assistant à mettre à jour : `packages/tab5_meteo_sources.yaml` et `custom_templates/tab5_vigilance.jinja` ; aucun firmware à mettre à jour.
- **MeteoAlarm : une alerte marine a sa case** : le type 14 colore « vagues-submersion », comme avec CAP Alerts ; il ne montait que le niveau global.
