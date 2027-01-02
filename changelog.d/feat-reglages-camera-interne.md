### Ajouté

- **Caméra interne du Tab5 : réglable sur la tablette et dans Home Assistant** (firmware compilé avec `-s tab5_camera_interne oui`) : nouvel interrupteur général « Tab5 Caméra », **coupé par défaut** et gardé au redémarrage. Coupé, aucune image ne sort plus (au bout d'une demi-seconde), ni aperçu, ni Home Assistant, ni mouvement ; ce qui s'arrête dans le capteur est écrit dans la [notice Caméras](docs/notice/cameras.md). Les Réglages gagnent une page « Caméra » : Caméra, Détection de mouvement et Réveil de l'écran, dans les sept langues, les mêmes interrupteurs que dans Home Assistant. Sans la caméra dans le firmware, cette page n'existe pas.
- **Présence : la tablette ou un capteur de Home Assistant (Frigate par exemple), au choix** : expliqué dans la notice et dans la vue Réglages du tableau de bord, où la liste « Presence sensor » est maintenant à côté des réglages de la caméra.

### Modifié

- **Après mise à jour, la caméra interne est coupée** : la remettre sur Oui dans Réglages ▸ Caméra ou dans Home Assistant.

### Corrigé

- **Caméra de la tablette et capteur de présence de Home Assistant ne se contredisent plus** : Home Assistant n'éteint plus l'écran, après 15 min sans présence ou au départ du téléphone, pendant que la tablette voit bouger, si son « Réveil de l'écran » est sur Oui ; au départ du téléphone, il attend la fin du mouvement puis éteint. Sur Non, avec le capteur de la tablette choisi comme capteur de présence, c'est Home Assistant qui allume l'écran, la nuit aussi. Détection arrêtée ou pièce noire, le capteur « Tab5 Caméra Mouvement » dit « inconnu » et non plus « pas de mouvement », qui faisait croire la pièce vide. Côté Home Assistant : `tab5_tablette.jinja` à mettre à jour d'abord, puis l'action `homeassistant.reload_custom_templates`, puis `packages/tab5_push.yaml` ; dans l'autre ordre, l'écran ne s'éteindrait plus au départ du téléphone (l'intégration HACS suit déjà cet ordre).
- **Mouvement vu par la caméra** : l'image analysée ne peut plus être remplacée pendant sa lecture, ce qui pouvait fausser le calcul du mouvement (défaut lu dans le code, jamais constaté).
