### Ajouté

- **Installation par le Marketplace de Home Assistant 2026.11, essayée** : le guide [Fichiers Home Assistant](docs/installation/home-assistant-files.md#with-hacs) donne les étapes avec le Marketplace (HACS intégré à HA) : *Paramètres → Marketplace → Add from link*, le lien du dépôt, la connexion GitHub une fois, *Install*, puis l'intégration, sans redémarrage. Un nouveau test (`.github/workflows/marketplace-ha.yml`, `tools/installation_ha/verifier_marketplace.py`) installe chaque semaine et après chaque publication la dernière release publiée par le Marketplace dans un Home Assistant 2026.11.3 neuf, comme un utilisateur : constaté avec la 3.10.0 le 29/11/2026 (fichiers actifs, aucun redémarrage).

### Modifié

- **CI** : `installation-ha.yml` et `integration-hacs.yml` passent de Home Assistant 2026.11.0 à 2026.11.3 (dernier correctif de la série).
