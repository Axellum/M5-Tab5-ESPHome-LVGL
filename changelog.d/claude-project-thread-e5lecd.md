### Corrigé

- **Réveil calé sur le travail à l'heure du mauvais jour** : quand l'horloge de la tablette
  retardait sur celle de Home Assistant à minuit, même d'une seconde, les horaires de travail
  étaient datés de la veille et le réveil prenait celui du lendemain, parfois toute la journée.
  Il se recale maintenant à l'envoi suivant de Home Assistant, dix minutes plus tard au plus.
  Pareil quand les prévisions arrivent avant que la tablette ait l'heure.
