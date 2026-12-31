### Modifié

- **Page des jours de la météo** : elle reprend la page « Aujourd'hui », une colonne par jour, dans le style choisi (« Classique », « Nuages » ou « Ciel dessiné »), avec une seule courbe de température d'un jour à l'autre. Elle montre les jours que la source météo donne, 14 au plus au lieu de 10, et son onglet dit combien. En « Ciel dessiné », on choisit un jour du doigt. [ADR-0088](docs/decisions/0088-weather-styles.md), [ADR-0091](docs/decisions/0091-painted-sky.md).
- **Températures heure par heure sur 14 jours** : le package `tab5_push.yaml` en envoyait dix. La tablette et Home Assistant se mettent à jour dans l'ordre qu'on veut ; sans lui, les derniers jours sont en pointillé.
