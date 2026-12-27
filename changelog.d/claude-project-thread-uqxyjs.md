### Corrigé

- **L'antenne Wi-Fi externe reste choisie après un redémarrage** : « WiFi Antenna » revenait sur « Internal » à chaque fois. Si l'antenne externe ne capte rien pendant deux minutes (absente, débranchée), la tablette essaie l'autre, à tour de rôle, sans changer le choix ; choisir de nouveau « External » la fait réessayer tout de suite.
- **Sans Internet, l'horloge interne du Tab5 est réglée par Home Assistant** : seule l'heure d'Internet y était écrite. Après une coupure de courant, la tablette retrouve l'heure et le réveil sonne, même si Home Assistant n'est pas encore revenu.
