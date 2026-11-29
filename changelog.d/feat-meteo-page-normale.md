**Contrat HA ↔ firmware** : le firmware d'abord (depuis v3.10.0).
**Contrat HA ↔ firmware** : le firmware d'abord (depuis v3.10.1-rc.1).

### Ajouté

- **Page « Normale » du popup Météo** ([ADR-0087](docs/decisions/0087-weather-popup-normal-page.md)) : aujourd'hui face aux normales du mois, d'après le capteur « Écart à la normale » de l'intégration Vigie (Météo-France, normales 1991-2020 de la station la plus proche, France seulement). Un titre à la couleur du jugement (« Plus doux que la normale de novembre », « Record de froid de novembre battu »…), les écarts du jour et de la nuit au dixième, un thermomètre gradué tous les 5° (normales du mois, la journée prévue, records de froid et de chaleur avec leur date, maxi prévu), la pluie du jour face au record en un jour, la station et sa distance. Sans normales (hors de France, sans Vigie), ni page ni onglet : le popup garde ses trois pages. Nouvelle action `tab5_maj_normale` (contrat 1.9.0), poussée avec la météo par `sensor.tab5_normale` (`packages/tab5_meteo_sources.yaml`, `packages/tab5_push.yaml`) ; textes dans les sept langues de l'écran, vrai signe moins (−) ajouté aux polices.
