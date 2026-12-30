### Ajouté

- **Accueil au démarrage, « Météo » ou « Appareils »** : réglable dans Réglages ▸ Écran et dans Home Assistant (« Tab5 Accueil au démarrage »). Avec « Appareils », le mode appareils revient après un redémarrage, au réveil de l'écran et quand l'accueil est demandé, sous tout le haut de l'accueil habituel (planning, pluie, vigilance, alertes, températures) ; le nom de la pièce prend un tour de plus dans la carte centrale. « Météo », l'écran d'avant, reste au départ ; le bouton Home Assistant passe toujours de l'un à l'autre. [ADR-0089](docs/decisions/0089-devices-home.md).

### Modifié

- **Roue de navigation** : l'entrée « Météo » disparaît quand aucune météo n'est reliée à Home Assistant (blueprint « Tab5 — emplacements » à mettre à jour). Une météo en panne la garde.
