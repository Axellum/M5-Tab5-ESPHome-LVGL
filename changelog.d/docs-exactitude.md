### Modifié

- **Guide d'installation relu pour une première fois** : où trouver le dossier `config` de
  Home Assistant, l'intégration « Tab5 » par le Marketplace (Home Assistant 2026.11 et
  suivants) ou par HACS, les fichiers avant la tablette, ce que l'écran affiche après
  l'installation, et comment changer la langue sur la tablette même. La
  [page d'installation](web/install/index.html) suit le même ordre.
- **Home Assistant 2026.9 au minimum**, écrit partout : ESPHome 2026.12 le demande. Mettez
  Home Assistant à jour **avant** la tablette, sinon ses entités sont recréées comme neuves
  ([mises à jour](docs/installation/updates.md#home-assistant-dabord)).
- **Moins de copies dans la documentation** : les mesures en watts sont dans
  [consumption.md](docs/consumption.md) seulement, les listes « Tab5 · » dans
  [sources.md](docs/installation/sources.md), les règles de code dans
  [Tab5/AGENTS.md](Tab5/AGENTS.md), le rôle de chaque fichier C++ dans la
  [cartographie](CARTOGRAPHIE_TAB5.md).

### Corrigé

- **Documentation remise d'accord avec le code**, en anglais et en français : versions,
  nombre de pièces, d'appareils et de pages, pages du popup Énergie, options « None » et
  « Not set », révisions d'écran, dates et mesures. `tests/test_doc_comptes.py` compare
  maintenant au code les limites, les nombres de pages et les versions minimales écrits.
