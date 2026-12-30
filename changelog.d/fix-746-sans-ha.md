### Corrigé

- **Voix : l'écran s'éteint de nouveau si Home Assistant se coupe pendant une conversation** :
  ESPHome ne signale alors ni fin ni erreur, la tablette se croyait en pleine réponse et
  l'extinction automatique ne jouait plus, la nuit comprise, jusqu'à la conversation suivante.
  La fenêtre de l'assistant ne reste plus sur « Écoute… » ou « Analyse… ».
- **Voix : sans Home Assistant, la tablette le dit** : « Okay Nabu » ou un toucher sur le micro
  ne donnait aucun signe. Le micro passe au rouge et la carte centrale écrit « Home Assistant
  ne répond pas ». Un écran éteint le reste. Si Home Assistant disparaît d'un coup (panne de
  courant, réseau), la tablette ne le sait qu'au bout de 2 à 3 minutes.
- **Icône de liaison** : quand le Wi-Fi marche mais que Home Assistant ne répond plus, l'icône en haut à
  gauche devient orange avec un « ! », au lieu de rester verte.
- **Serveur IA hors ligne** : la dernière courbe passe en gris, au lieu de rester en couleur comme une
  mesure en cours.
