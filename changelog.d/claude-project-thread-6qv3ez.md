### Corrigé

- **Serveur IA, côté Home Assistant** (`packages/tab5_llm.yaml` et `tab5_serveur_ia.yaml`, sans
  nouveau firmware) :
    - un serveur hors ligne, ou dont le modèle est inconnu, affiche « — » et non plus « Aucun
      modèle chargé » ;
    - « Redémarrer » touché pendant qu'un déchargement attend un serveur planté part vraiment (il
      était perdu, jusqu'à 10 s par modèle) et arrête le reste du déchargement ;
    - une lecture demandée pendant une autre ne fait plus passer la fenêtre à « État inconnu »,
      et « None » choisi à ce moment-là est bien pris en compte ;
    - serveur éteint depuis 10 minutes : une lecture toutes les 5 minutes au lieu de 30 secondes,
      dix fois moins d'erreurs dans le journal de Home Assistant (et une seule requête au lieu de
      quatre pour llama.cpp). Un PC allumé à la main peut mettre jusqu'à 5 minutes à repasser
      « En ligne ».
