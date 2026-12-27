### Corrigé

- **Un congélateur dont la sonde s'est figée ne reste plus « Conforme »** : quand sa pile meurt, une sonde laisse souvent sa dernière température dans Home Assistant, et la tablette la montrait sans fin. Après 24 heures sans aucun signe de la sonde, la fenêtre dit « Capteur muet », la vieille température disparaît et l'alerte orange s'affiche. Un redémarrage ou un arrêt de Home Assistant, ou une passerelle coupée (sonde « indisponible »), ne comptent pas comme un silence de la sonde. Un appareil déjà en alerte rouge reste rouge.
