### Modifié

- **Home Assistant 2026.9 au minimum** (2026.8 avant) : le firmware est compilé avec ESPHome
  2026.12, qui le demande. Mettre Home Assistant à jour **avant** la tablette : un Home Assistant
  plus ancien prend toutes ses entités pour des neuves et les recrée. Le blueprint et `hacs.json`
  annoncent ce minimum, la CI l'essaie (2026.9.4).
