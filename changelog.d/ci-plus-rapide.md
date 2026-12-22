### Modifié

- **CI plus rapide** : le rendu hors tablette et les écrans sous sanitizers ouvrent les écrans
  avec plusieurs tablettes virtuelles côte à côte (`tools/rendu/en_parallele.py`), et les tests
  Python tournent sur tous les cœurs (`pytest -n auto`). Mêmes captures, mêmes tests, même firmware.
- **Sanitizers** : un écran qui ne s'ouvre pas fait maintenant échouer la tâche (avant, un simple
  avertissement : cinq écrans des voitures et de l'énergie n'y étaient pas ouverts).
