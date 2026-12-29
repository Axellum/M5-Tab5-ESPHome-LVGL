### Corrigé

- **Waveshare 7B : plantage au démarrage, parfois** : un défaut
  d'ESP-IDF 6.1 ([espressif/esp-idf#19369](https://github.com/espressif/esp-idf/issues/19369))
  pouvait arrêter la carte avant l'affichage. Après une mise à jour, elle revenait alors seule à
  l'ancienne version. Ce défaut est contourné : le réglage du cache en cause est remis à sa valeur
  de départ. Dans le firmware du Tab5, ESP-IDF n'écrit pas ce réglage : rien n'y change.
  Essayé sur une vraie 7B : 203 démarrages sans plantage.
