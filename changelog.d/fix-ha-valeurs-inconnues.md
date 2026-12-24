### Corrigé

- **Un agenda de travail en panne ne coupe plus le réveil** : quand Home Assistant n'arrivait plus à lire l'agenda choisi, les quinze jours passaient en « repos » et le réveil calé sur le travail restait silencieux. L'écran garde maintenant les derniers jours reçus (météo comprise, avec leur date) et ses rendez-vous, et le briefing du matin ne dit plus « pas de travail aujourd'hui » sans le savoir. Agenda supprimé pour de bon : remettre « Tab5 · work calendar » sur « Not set ».
- **Plus de valeurs inventées** : une clim qui ne donne pas sa température affichait 20 °C, un gel, une neige ou un indice UV inconnus affichaient 0. L'écran montre « -- ».
- **Congélateur trop chaud, capteur muet** : l'alerte reste rouge jusqu'à la mesure suivante, au lieu de redescendre à l'orange quand le capteur se tait.
