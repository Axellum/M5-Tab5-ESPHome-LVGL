### Corrigé

- **Prévisions : plus de « 0 ° » inventé** : une température que la source ne donne pas s'affiche « -- » (tuiles, fenêtre Météo, courbe à gauche de l'horloge), un jour sans prévision n'a plus de ligne dans la fenêtre Météo, et « -0 ° » s'écrit « 0 ° ».
- **Tuiles : plus de code de Home Assistant à l'écran** : un capteur de texte montre le mot de Home Assistant (« Premier croissant » au lieu de « waxing_crescent »), dans la langue de Home Assistant, et une date se lit « 28 Déc, 6 h 30 ». Le mot demande le firmware **et** les fichiers Home Assistant de cette version ; la date, le firmware seul.
- **Tuile − / + : un ventilateur sans réglage de vitesse obéit** : + l'allume, − l'éteint ; Home Assistant refusait l'ordre jusque-là.
- **Fenêtres vides : le nom des listes à chercher dans Home Assistant est le bon** : Serveur IA, Suivi, Musique et Frigos citent « Tab5 · AI server », « Tab5 · tracked sensors », « Tab5 · music players », « Tab5 · fridges » et « Tab5 · freezers », comme Home Assistant les affiche, dans les sept langues. Un test (`tests/test_noms_ha_cites.py`) compare chaque nom cité par l'écran aux vrais noms.
