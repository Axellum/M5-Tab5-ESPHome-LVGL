### Modifié

- **CI plus rapide** : le rendu hors tablette et les écrans sous sanitizers ouvrent les écrans
  avec quatre tablettes virtuelles côte à côte (`tools/rendu/en_parallele.py`), les tests Python
  tournent sur tous les cœurs (`pytest -n auto`), et ccache garde enfin les fichiers compilés
  avec un en-tête précompilé (ESPHome 2026.12). Mêmes captures, mêmes tests, même firmware.
