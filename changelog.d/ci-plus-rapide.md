### Modifié

- **CI plus rapide** : le rendu hors tablette et les écrans sous sanitizers ouvrent les écrans
  avec plusieurs tablettes virtuelles côte à côte (`tools/rendu/en_parallele.py`), et les tests
  Python tournent sur tous les cœurs (`pytest -n auto`). Mêmes captures, mêmes tests, même firmware.
- **Sanitizers** : un écran qui ne s'ouvre pas fait maintenant échouer la tâche (avant, un simple
  avertissement), et le doigt virtuel du rendu ne perd plus un appui quand le dessin est lent.
