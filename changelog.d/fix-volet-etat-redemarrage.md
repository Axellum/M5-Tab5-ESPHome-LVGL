### Corrigé

- **Le volet n'est plus affiché « fermé » après un redémarrage de Home Assistant** : le package optionnel `volet_serre_tracking.yaml` (volet qui ne signale pas sa position) garde maintenant le dernier état connu, même après un plantage. Si Home Assistant s'est arrêté pendant la course, l'écran montre le volet entrouvert jusqu'à la commande suivante.
