### Corrigé

- **Waveshare 7B : plantage au démarrage, surtout juste après une mise à jour** : un défaut
  d'ESP-IDF 6.1 ([espressif/esp-idf#19369](https://github.com/espressif/esp-idf/issues/19369))
  pouvait arrêter la carte avant l'affichage. Après une mise à jour, elle revenait alors seule à
  l'ancienne version. Le réglage du cache en cause est remis à sa valeur de départ. Le firmware
  du Tab5 n'a pas ce défaut et ne change pas.
