### Ajouté

- **Style des heures de la météo, « Classique » ou « Nuages »** : réglable dans Réglages ▸ Apparence et dans Home Assistant (« Tab5 Style météo »). « Nuages » montre, sur les tuiles des heures et la page « Aujourd'hui » de la météo, les nuages par étage, la lumière, la pluie et le vent. « Classique », l'écran d'avant, reste au départ. Une donnée que Home Assistant n'envoie pas n'est pas dessinée. [ADR-0088](docs/decisions/0088-weather-styles.md).
- **Vent, nuages et lumière par heure** : le package `tab5_push.yaml` les ajoute à la fin de chaque heure envoyée, quand la source météo les donne. Un firmware d'avant les ignore : la tablette et Home Assistant se mettent à jour dans l'ordre qu'on veut.
