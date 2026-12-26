### Corrigé

- **Démo web avec ESPHome 2026.12** : la tablette virtuelle du navigateur ne se compilait plus, car ESPHome ne passe plus par PlatformIO pour elle ; `tab5-demo-web.zip` manquait à la 3.13.0-rc.1. `tools/web/preparer_build.py` demande maintenant les options et les bibliothèques à ESPHome, `Tab5/web/web_main.cpp` suit la nouvelle forme de ses actions, et une PR qui change la version d'ESPHome essaie aussi la démo.
