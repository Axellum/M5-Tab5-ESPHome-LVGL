### Corrigé

- **Écran figé puis redémarrage (cause probable)** : après des heures de marche, la tablette pouvait se figer 15 secondes puis redémarrer seule. Un relevé la montre arrêtée dans la rotation matérielle de l'image. Un défaut de l'ESP32-P4, contourné en partie seulement par ESP-IDF 6.1.1 ([esp-idf#19462](https://github.com/espressif/esp-idf/issues/19462)), peut empêcher certaines tailles de zone de finir. Les zones redessinées sont maintenant des multiples de 8 pixels, ce qui évite ces tailles. À confirmer par un essai de plusieurs jours sur la tablette.
