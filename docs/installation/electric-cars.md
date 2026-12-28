# Connect your electric car to Home Assistant

## English · [Français](#version-française)

---

The Energy screen and the Cars window of the tablet show up to two electric cars ([what to pick in the blueprint](adapt-to-your-home.md#electric-cars-optional)). The tablet never talks to the car: it only reads the sensors that Home Assistant already has. So the first step is to get the car into Home Assistant, with the integration of its brand. This page says how, Tesla first, then the other brands.

What the tablet needs, in the order of the blueprint section « Énergie : voitures · Energy: cars »:

- **the battery level, in %**: the only required sensor, it makes the car appear;
- then, if the integration has them: the range, the charging state, the charging power, the energy added, the charge limit, the end of the charge, the odometer, the four tyre pressures, the cabin and outside temperatures, the lock, the Sentry switch and the software update.

A sensor the integration does not give stays empty: the screen shows « -- », or the page that needs it is not shown.

## Tesla

Home Assistant has three ways to reach a Tesla. All three are added the same way: **Settings → Devices & services → Add integration**, then the name. The car must be **paired with a « virtual key »** (a link the integration gives, opened in the Tesla app on the phone), otherwise its data does not update.

| Integration | What you need | Cost | Difficulty |
|---|---|---|---|
| [Teslemetry](https://www.home-assistant.io/integrations/teslemetry/) | an account at [teslemetry.com](https://teslemetry.com/) | paid subscription, per car ([prices](https://teslemetry.com/pricing)) | easy: sign in, follow the screen |
| [Tessie](https://www.home-assistant.io/integrations/tessie/) | an account at [tessie.com](https://tessie.com/) and its access token | paid subscription ([prices](https://tessie.com/pricing)) | easy: paste the token |
| [Tesla Fleet](https://www.home-assistant.io/integrations/tesla_fleet/) | a Tesla developer application with a payment card, and a web domain that hosts its public key | a $10 discount each month for individual developers, which the integration is made to stay within | technical: several steps |

**The simplest is Teslemetry or Tessie**: you create the account, add the integration, sign in, and pair the virtual key. **Tesla Fleet has no subscription** but asks for a developer application at Tesla (a Client ID and a Client Secret) and a public key file put on a web domain; the [Home Assistant page](https://www.home-assistant.io/integrations/tesla_fleet/) goes through every step.

Several cars on the same Tesla account come in together: each car is a device of its own in Home Assistant.

### Tesla Fleet without a domain of your own

- **The domain**: [FleetKey](https://fleetkey.net/), made by Teslemetry for this integration, hosts the public key on an address of your own (`xxxxx.fleetkey.net`). You only give it the public key. Its page gives the steps: the application's « Allowed Origin URL » is `https://fleetkey.net`, its « Allowed Redirect URI » `https://my.home-assistant.io/redirect/oauth`; when Home Assistant shows the public key and asks for the domain, paste the key in FleetKey, *Create*, and give the address to Home Assistant.
- **Home Assistant does not need to be on the internet**: the sign-in to Tesla goes through `my.home-assistant.io`, which sends your browser back to your Home Assistant (over Tailscale or a VPN too). Only the key file must be public, and FleetKey serves it.
- **The card**: the Home Assistant page says billing is optional, but [Tesla's billing page](https://developer.tesla.com/docs/fleet-api/billing-and-limits) says an application without a payment method is disabled. Add one in the developer portal; Tesla then gives the $10 discount each month.

### What to pick in the blueprint

The names below are those of the [Teslemetry](https://www.home-assistant.io/integrations/teslemetry/) and [Tesla Fleet](https://www.home-assistant.io/integrations/tesla_fleet/) pages; Home Assistant puts the car's name in front (« Model Y Battery level »).

| Blueprint field | Tesla entity |
|---|---|
| battery level | Battery level |
| range | Battery range |
| charging state | Charging |
| cable plugged in | Charge cable |
| charging power | Charger power |
| energy added | Charge energy added |
| charge limit | Charge limit |
| charge end | Time to full charge |
| odometer | Odometer — **disabled by default** |
| the four tyres | Tire pressure front left, … — **disabled by default** |
| cabin, outside temperature | Inside temperature, Outside temperature |
| lock | Lock |
| Sentry mode | Sentry mode |
| software update | Update |

**Enable what is disabled.** The odometer and the tyre pressures are off when the integration is added. On the car's device page (Settings → Devices & services → the integration → the car), open the disabled entities, pick one, then « Enable » in its settings. Without them, the State and Trips pages of the Cars window stay empty.

**Try with one car first.** Fill in the « Car 1 » fields, look at the screen, then add « Car 2 ». The two cars were built together but have only been tried with the demo data: no real Tesla has been seen on the screen yet.

Teslemetry does not wake a sleeping car to read it (its page says so; Tesla Fleet reads the car every 10 minutes while it is awake): while the car sleeps, the screen shows its last known values.

## Other brands

A car of another brand works the same way, as long as Home Assistant gets at least its battery level in %. Look for your brand in the [car integrations of Home Assistant](https://www.home-assistant.io/integrations/category/vehicles_transport/cars_evs/) first.

**Official integrations** (Settings → Devices & services → Add integration), a few examples:

| Brand | Integration | What you need |
|---|---|---|
| Renault, Dacia, Alpine | [Renault](https://www.home-assistant.io/integrations/renault/) | the account of the My Renault app |
| Škoda | [Škoda](https://www.home-assistant.io/integrations/skoda/) (Home Assistant 2026.11) | Škoda Connect, and an API key made in the MyŠkoda app (Profile → Smart Home) |
| Volvo | [Volvo](https://www.home-assistant.io/integrations/volvo/) | an API application on Volvo's developer portal |
| many brands | [A Better Routeplanner](https://www.home-assistant.io/integrations/abrp/) (Home Assistant 2026.11) | an ABRP account with the car in its garage; the values come from ABRP, not from the car |

**Community integrations**, when the brand has no official one: installed from the **Marketplace** (Home Assistant 2026.11 and later: *Settings → Marketplace*, or *Add from link* with the address of the repository) or with [HACS](https://hacs.xyz/) before 2026.11. Home Assistant does not check them: look at whether they are still kept up to date. All of these had a new version between 25 November and 2 December 2026:

- Hyundai and Kia: [kia_uvo](https://github.com/Hyundai-Kia-Connect/kia_uvo);
- Mercedes: [mbapi2020](https://github.com/ReneNulschDE/mbapi2020);
- Peugeot, Citroën, Opel, DS, Fiat, Jeep…: [Stellantis vehicles](https://github.com/andreadegiovine/homeassistant-stellantis-vehicles);
- Polestar: [polestar_api](https://github.com/pypolestar/polestar_api);
- BMW and Mini (through BMW CarData): [BavarianData](https://github.com/JustChr/BavarianData).

Volkswagen: the known community integration [says](https://github.com/robinostlund/homeassistant-volkswagencarnet) that Volkswagen blocked its sign-in; no working one was found.

**A charging station** integration (Wallbox, Zaptec, OCPP…) gives the charging power and the energy added, but usually not the car's battery: it can fill those two fields, not the one that makes the car appear.

The charging state is understood in Tesla's words and in other brands' words (charging, plugged in, unplugged), and so is a true / false sensor. The units come as they are (km or miles, bar or psi).

## Limits

- Written with AI, from the integrations' pages read on 3 December 2026; they change, their page is the reference.
- The author has no electric car: what this page says of the integrations is not tried on a real car.

---

## Version Française

---

L'écran Énergie et la fenêtre Voitures de la tablette montrent jusqu'à deux voitures électriques ([ce qu'il faut choisir dans le blueprint](adapt-to-your-home.md#voitures-électriques-facultatif)). La tablette ne parle jamais à la voiture : elle lit seulement les capteurs que Home Assistant a déjà. La première étape est donc de faire entrer la voiture dans Home Assistant, avec l'intégration de sa marque. Cette page dit comment, Tesla d'abord, puis les autres marques.

Ce dont la tablette a besoin, dans l'ordre de la section « Énergie : voitures · Energy: cars » du blueprint :

- **le niveau de la batterie, en %** : le seul capteur obligatoire, c'est lui qui fait apparaître la voiture ;
- puis, si l'intégration les a : l'autonomie, l'état de la charge, la puissance de charge, l'énergie ajoutée, la limite de charge, la fin de charge, le compteur kilométrique, les quatre pressions des pneus, les températures de la cabine et extérieure, le verrouillage, le mode Sentinelle et la mise à jour du logiciel.

Un capteur que l'intégration ne donne pas reste vide : l'écran affiche « -- », ou la page qui en a besoin n'est pas montrée.

## Tesla

Home Assistant a trois façons de joindre une Tesla. Les trois s'ajoutent de la même façon : **Paramètres → Appareils et services → Ajouter une intégration**, puis son nom. La voiture doit être **appairée avec une « clé virtuelle »** (un lien que donne l'intégration, ouvert dans l'application Tesla du téléphone), sinon ses données ne se mettent pas à jour.

| Intégration | Ce qu'il faut | Coût | Difficulté |
|---|---|---|---|
| [Teslemetry](https://www.home-assistant.io/integrations/teslemetry/) | un compte sur [teslemetry.com](https://teslemetry.com/) | abonnement payant, par voiture ([tarifs](https://teslemetry.com/pricing)) | facile : se connecter, suivre l'écran |
| [Tessie](https://www.home-assistant.io/integrations/tessie/) | un compte sur [tessie.com](https://tessie.com/) et son jeton d'accès | abonnement payant ([tarifs](https://tessie.com/pricing)) | facile : coller le jeton |
| [Tesla Fleet](https://www.home-assistant.io/integrations/tesla_fleet/) | une application de développeur Tesla avec une carte de paiement, et un nom de domaine qui héberge sa clé publique | une remise de 10 $ chaque mois pour les développeurs individuels, dans laquelle l'intégration est faite pour rester | technique : plusieurs étapes |

**Le plus simple est Teslemetry ou Tessie** : on crée le compte, on ajoute l'intégration, on se connecte et on appaire la clé virtuelle. **Tesla Fleet n'a pas d'abonnement**, mais demande une application de développeur chez Tesla (un Client ID et un Client Secret) et un fichier de clé publique posé sur un nom de domaine ; la [page de Home Assistant](https://www.home-assistant.io/integrations/tesla_fleet/) détaille chaque étape.

Plusieurs voitures du même compte Tesla arrivent ensemble : chaque voiture est un appareil à part dans Home Assistant.

### Tesla Fleet sans domaine à soi

- **Le domaine** : [FleetKey](https://fleetkey.net/), fait par Teslemetry pour cette intégration, héberge la clé publique sur une adresse à soi (`xxxxx.fleetkey.net`). On ne lui donne que la clé publique. Sa page donne les étapes : l'« Allowed Origin URL » de l'application est `https://fleetkey.net`, son « Allowed Redirect URI » `https://my.home-assistant.io/redirect/oauth` ; quand Home Assistant affiche la clé publique et demande le domaine, coller la clé dans FleetKey, *Create*, et donner l'adresse à Home Assistant.
- **Home Assistant n'a pas besoin d'être sur Internet** : la connexion à Tesla passe par `my.home-assistant.io`, qui renvoie le navigateur vers son Home Assistant (par Tailscale ou un VPN aussi). Seul le fichier de clé doit être public, et FleetKey le sert.
- **La carte** : la page de Home Assistant dit que la facturation est facultative, mais la [page de facturation de Tesla](https://developer.tesla.com/docs/fleet-api/billing-and-limits) dit qu'une application sans moyen de paiement est désactivée. En ajouter un dans le portail développeur ; Tesla accorde alors la remise de 10 $ chaque mois.

### Quoi choisir dans le blueprint

Les noms ci-dessous sont ceux des pages [Teslemetry](https://www.home-assistant.io/integrations/teslemetry/) et [Tesla Fleet](https://www.home-assistant.io/integrations/tesla_fleet/) (en anglais) ; Home Assistant met le nom de la voiture devant (« Model Y Battery level »).

| Champ du blueprint | Entité Tesla |
|---|---|
| niveau de la batterie | Battery level |
| autonomie | Battery range |
| état de la charge | Charging |
| câble branché | Charge cable |
| puissance de charge | Charger power |
| énergie ajoutée | Charge energy added |
| limite de charge | Charge limit |
| fin de charge | Time to full charge |
| compteur kilométrique | Odometer — **désactivé par défaut** |
| les quatre pneus | Tire pressure front left, … — **désactivés par défaut** |
| température de la cabine, extérieure | Inside temperature, Outside temperature |
| verrouillage | Lock |
| mode Sentinelle | Sentry mode |
| mise à jour du logiciel | Update |

**Activer ce qui est désactivé.** Le compteur kilométrique et les pressions des pneus sont éteints quand on ajoute l'intégration. Sur la page de l'appareil de la voiture (Paramètres → Appareils et services → l'intégration → la voiture), ouvrir les entités désactivées, en choisir une, puis « Activer » dans ses réglages. Sans eux, les pages État et Trajets de la fenêtre Voitures restent vides.

**Essayer d'abord avec une seule voiture.** Remplir les champs « Voiture 1 », regarder l'écran, puis ajouter « Voiture 2 ». Les deux voitures ont été faites ensemble mais n'ont été essayées qu'avec les données de démonstration : aucune vraie Tesla n'a encore été vue sur l'écran.

Teslemetry ne réveille pas une voiture endormie pour la lire (sa page le dit ; Tesla Fleet lit la voiture toutes les 10 minutes quand elle est réveillée) : pendant qu'elle dort, l'écran montre ses dernières valeurs connues.

## Autres marques

Une voiture d'une autre marque marche de la même façon, du moment que Home Assistant reçoit au moins son niveau de batterie en %. Chercher d'abord sa marque dans les [intégrations de voitures de Home Assistant](https://www.home-assistant.io/integrations/category/vehicles_transport/cars_evs/).

**Intégrations officielles** (Paramètres → Appareils et services → Ajouter une intégration), quelques exemples :

| Marque | Intégration | Ce qu'il faut |
|---|---|---|
| Renault, Dacia, Alpine | [Renault](https://www.home-assistant.io/integrations/renault/) | le compte de l'application My Renault |
| Škoda | [Škoda](https://www.home-assistant.io/integrations/skoda/) (Home Assistant 2026.11) | Škoda Connect, et une clé d'API créée dans l'application MyŠkoda (Profil → Smart Home) |
| Volvo | [Volvo](https://www.home-assistant.io/integrations/volvo/) | une application d'API sur le portail des développeurs de Volvo |
| beaucoup de marques | [A Better Routeplanner](https://www.home-assistant.io/integrations/abrp/) (Home Assistant 2026.11) | un compte ABRP avec la voiture dans son garage ; les valeurs viennent d'ABRP, pas de la voiture |

**Intégrations de la communauté**, quand la marque n'en a pas d'officielle : installées depuis le **Marketplace** (Home Assistant 2026.11 et plus récent : *Paramètres → Marketplace*, ou *Ajouter grâce à un lien* avec l'adresse du dépôt) ou avec [HACS](https://hacs.xyz/) avant la 2026.11. Home Assistant ne les vérifie pas : regarder si elles sont encore tenues à jour. Toutes celles-ci ont eu une nouvelle version entre le 25 novembre et le 2 décembre 2026 :

- Hyundai et Kia : [kia_uvo](https://github.com/Hyundai-Kia-Connect/kia_uvo) ;
- Mercedes : [mbapi2020](https://github.com/ReneNulschDE/mbapi2020) ;
- Peugeot, Citroën, Opel, DS, Fiat, Jeep… : [Stellantis vehicles](https://github.com/andreadegiovine/homeassistant-stellantis-vehicles) ;
- Polestar : [polestar_api](https://github.com/pypolestar/polestar_api) ;
- BMW et Mini (par BMW CarData) : [BavarianData](https://github.com/JustChr/BavarianData).

Volkswagen : l'intégration connue de la communauté [dit](https://github.com/robinostlund/homeassistant-volkswagencarnet) que Volkswagen a bloqué sa connexion ; aucune qui marche n'a été trouvée.

L'intégration d'**une borne de recharge** (Wallbox, Zaptec, OCPP…) donne la puissance de charge et l'énergie ajoutée, mais en général pas la batterie de la voiture : elle peut remplir ces deux champs, pas celui qui fait apparaître la voiture.

L'état de la charge est compris dans les mots de Tesla et dans ceux des autres marques (en charge, branchée, débranchée), et un capteur vrai / faux aussi. Les unités sont reprises telles quelles (km ou miles, bar ou psi).

## Limites

- Écrite avec l'IA, d'après les pages des intégrations lues le 3 décembre 2026 ; elles changent, leur page fait foi.
- L'auteur n'a pas de voiture électrique : ce que cette page dit des intégrations n'est pas essayé sur une vraie voiture.
