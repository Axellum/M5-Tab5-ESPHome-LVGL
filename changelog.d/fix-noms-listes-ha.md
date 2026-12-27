### Corrigé

- **Fenêtres vides : le nom des listes à chercher dans Home Assistant est le bon** : Serveur IA, Suivi, Musique et Frigos citent « Tab5 · AI server », « Tab5 · tracked sensors », « Tab5 · music players », « Tab5 · fridges » et « Tab5 · freezers », comme Home Assistant les affiche, dans toutes les langues. Un test (`tests/test_noms_ha_cites.py`) compare chaque nom cité par l'écran, dans les sept langues, aux vrais noms.
