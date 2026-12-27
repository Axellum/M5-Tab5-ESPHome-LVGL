### Ajouté

- **Mémoire basse** : Home Assistant prévient (notification et téléphone) quand la mémoire
  interne libre de la tablette reste sous 100 Ko pendant 30 minutes, avant qu'elle ne redémarre
  seule. Rien à régler ; nouvelle entité « Tab5 · low memory ». Fichier
  `packages/tab5_health.yaml` seulement, firmware inchangé. Le seuil vient des mesures de
  [docs/performance.md](docs/performance.md), faites avant la 3.13.
