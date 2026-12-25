### Modifié

- **Vigilances inconnues : l'écran le dit** : quand la source des vigilances ne répond pas, la date devient grise et la carte centrale montre un nuage gris et « Vigilances inconnues », dans la langue de la tablette ; avant, l'écran était celui d'un jour sans vigilance. Le bouton « Alertes » de la roue ne s'allume pas pour cela. Demande le firmware et `packages/tab5_push.yaml` ; l'un sans l'autre, rien ne change.
- **« Vigilances : pas de capteur pour la ville choisie » arrive après 15 minutes** au lieu de 24 heures : seul un réglage corrige ce cas. Une source en panne n'est toujours annoncée sur la carte qu'après 24 heures. Fichier de Home Assistant : `custom_templates/tab5_alertes.jinja`.
