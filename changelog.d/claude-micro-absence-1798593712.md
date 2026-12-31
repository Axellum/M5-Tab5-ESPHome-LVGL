### Corrigé

- **« Okay Nabu » ne se coupe plus tout seul** quand Home Assistant ne suit personne (aucun
  téléphone relié à une personne) : il croyait la maison vide et coupait le mot de réveil à
  chaque connexion de la tablette. Si aucune personne n'est reliée à un appareil, un micro coupé
  ainsi se rallume à la connexion suivante de la tablette. Fichiers Home Assistant seulement.
- **Un retour pendant que la tablette est hors ligne** : le mot de réveil se rallume maintenant
  quand elle se reconnecte ; il restait coupé.
