### Corrigé

- **Musique : la pochette est celle du morceau affiché** : quand deux morceaux s'enchaînaient
  pendant un téléchargement, la pochette du premier restait sous le titre du second jusqu'au
  morceau suivant. La dernière demandée est maintenant chargée ensuite. Une pochette refusée
  aussitôt est redemandée une fois, 10 s après, Home Assistant présent ; avant, elle restait
  une note de musique. Une adresse qui ne répond pas n'est jamais redemandée.
- **Musique : sans Home Assistant, un appui ne change plus rien à l'écran** : lecture, volume,
  muet, lecteur choisi, pièces et groupes montraient l'effet d'une commande qui n'était jamais
  partie, jusqu'à la reconnexion. Si Home Assistant disparaît d'un coup (panne de courant,
  réseau), la tablette ne le sait qu'au bout de 2 à 3 minutes ; d'ici là, rien ne change.
