### Corrigé

- **Une application lancée sur une TV éteinte ne bloque plus les autres commandes** : après « Netflix », une lampe touchée ensuite attendait que la TV ait fini de s'allumer, 18 secondes ou plus si elle ne répondait pas. Elle réagit maintenant tout de suite, et l'application se lance dès que la TV est prête. Pendant ce démarrage, les touches de la télécommande partent aussi tout de suite, avant l'application. L'entrée « PC » attend toujours son tour. À faire : remplacer `packages/tab5_tv.yaml` et redémarrer Home Assistant.
