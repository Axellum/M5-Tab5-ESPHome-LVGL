### Corrigé

- **Un agenda de travail en panne ne coupe plus le réveil** : quand Home Assistant n'arrivait plus à lire l'agenda choisi, les quinze jours passaient en « repos » et le réveil calé sur le travail restait silencieux. Home Assistant retient maintenant les derniers jours travaillés qu'il a lus (`sensor.tab5_jours_de_travail`) et s'en sert ; un jour jamais lu fait sonner à l'heure fixe. L'écran garde aussi ses rendez-vous, et le briefing du matin ne dit plus « pas de travail aujourd'hui » sans le savoir. Agenda supprimé pour de bon : remettre « Tab5 · work calendar » sur « Not set ».
- **Plus de valeurs inventées** : une clim qui ne donne pas sa température affichait 20 °C, un gel, une neige ou un indice UV inconnus affichaient 0. L'écran montre « -- ».
- **Congélateur trop chaud, capteur muet** : l'alerte reste rouge jusqu'à la mesure suivante, au lieu de redescendre à l'orange quand le capteur se tait.
