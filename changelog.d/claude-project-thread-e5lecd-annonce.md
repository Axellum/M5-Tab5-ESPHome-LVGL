### Corrigé

- **Météo du moment absente après un démarrage** : quand Home Assistant se connectait juste à
  la fin des 30 secondes d'attente de la tablette, elle ne lui demandait pas ses données : les
  prévisions pouvaient manquer dix minutes, la météo du moment et le volet jusqu'à leur
  prochain changement. Elle lui laisse maintenant jusqu'à 10 secondes de plus pour être prêt.
