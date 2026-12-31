# -*- coding: utf-8 -*-
"""tools/rendu/ecrans.py — Les écrans que le rendu capture après les scènes du mode démo.

Chaque écran s'ouvre depuis l'accueil comme sur la dalle : appuis du doigt virtuel du
rendu (Toucher, Glisser : coordonnées LOGIQUES, celles des captures PNG, paysage
1280×720, portrait 720×1280 dans Neon Apron), ou select HA « Aller à l'écran » (Aller),
ou une poussée de HA (Service). tools/rendu/capturer.py joue les étapes, capture, joue
`fermer` puis revient à l'accueil par « Aller à l'écran » → Accueil, qui referme
fenêtres, sous-fenêtres et jeu en cours. Ce retour ne remet ni la page des prévisions
ni, avant la 3.2, le mode HA : un écran qui les change les rétablit dans `fermer`
(page 2, mode météo ; tests/test_rendu_ecrans.py le vérifie).

Les coordonnées viennent des captures et des positions déclarées dans Tab5/paquets/*.yaml,
Tab5/ui_components/*.yaml et les *_game.cpp (inventaire du 27/09/2026). Si la mise en
page change, capturer.py signale une capture identique à une autre : l'appui est tombé
à côté.

Module pur (stdlib, et tools/demo/scenarios.py), vérifié par tests/test_rendu_ecrans.py.
"""
from __future__ import annotations

import datetime as _dt
import sys
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "demo"))
from scenarios import (ENERGIE_INSTANTANE_VOITURES, ENERGIE_INSTANTANE_VOITURES_BATTERIE, JOURS_FR, NABU,  # noqa: E402
                       NABU_TROIS_LIGNES, NABU_UNE_LIGNE, PAGE_DE_LA_PIECE,
                       CHARGES, PIECES, PIECES_HUIT, PIECES_HUIT_NOMBRE, RANGEE, REGLABLES, SCENES, SERVEUR_IA_SCENES,
                       VOITURES, VOITURES_COMPLETES,
                       HeureForecast, JourForecast, Piece,
                       Tuile, build_alerte_payload, build_climat_pieces, build_energie_bilan, build_energie_payload,
                       build_etats_tuiles,
                       SOLEIL_DEMO, build_heures_bulk_payload, build_historique, build_jours_bulk_payload,
                       build_pluie_1h_bulk_payload, build_serveur_ia_payload, build_tuiles_payload,
                       build_charges_payload, build_conso_jour, build_energie_soleil, build_trajets_payload,
                       build_voiture_payload, build_zones_absentes, code_pluie,
                       CONSO_JOUR_RANGS, TRAJETS, VOITURE_BILAN, build_voiture_bilan,
                       NORMALE_BIARRITZ, build_normale_payload, temperatures_jour)


@dataclass(frozen=True)
class Toucher:
    """Appui du doigt en (x, y). `duree` en ms : 1000 et plus pour un appui long.
    `selon_langue` : ((suffixe, x, y), …), un autre point pour les captures de ce suffixe."""
    x: int
    y: int
    duree: int = 150
    apres: float = 0.6
    selon_langue: tuple = ()

    def point(self, suffixe: str) -> tuple[int, int]:
        return next(((x, y) for s, x, y in self.selon_langue if s == suffixe), (self.x, self.y))


def Long(x: int, y: int, apres: float = 0.8) -> Toucher:  # noqa: N802 — se lit comme une étape
    """Appui long (on_long_press d'LVGL : 400 ms par défaut, 1,2 s par sécurité)."""
    return Toucher(x, y, duree=1200, apres=apres)


@dataclass(frozen=True)
class Glisser:
    """Geste du doigt de (x1, y1) à (x2, y2), 300 ms. `dans_popup` : le geste reste dans
    un popup ouvert (pages des Réglages), il ne change ni les prévisions ni la pièce."""
    x1: int
    y1: int
    x2: int
    y2: int
    apres: float = 0.8
    dans_popup: bool = False


@dataclass(frozen=True)
class Aller:
    """Option du select HA « Aller à l'écran » (Tab5/paquets/tab5-ha-controls.yaml)."""
    option: str
    apres: float = 0.8


@dataclass(frozen=True)
class Service:
    """Action de l'API du rendu (tab5_maj_* comme HA, ou rendu_*) : `donnees` = paires."""
    nom: str
    donnees: tuple = ()
    apres: float = 0.8


@dataclass(frozen=True)
class Choisir:
    """Option d'un select de la tablette (nom et options de Tab5/paquets/*.yaml, jamais
    traduits : « Thème » → « Almanach imprimé »). Un thème se repeint à la boucle
    suivante : `apres` lui laisse le temps."""
    select: str
    option: str
    apres: float = 2.0


@dataclass(frozen=True)
class Attendre:
    secondes: float


@dataclass(frozen=True)
class Ecran:
    """Un écran à capturer : `nom` = nom du fichier (ASCII, tirets, sans suffixe de langue)."""
    nom: str
    etapes: tuple
    fermer: tuple = ()
    attente: float = 1.2
    portrait: bool = False
    # False : l'image change d'un run à l'autre sans que l'écran ait changé (graine tirée
    # de l'horloge monotone, qui n'est pas figée) ; capturée, mais pas comparée.
    stable: bool = True
    # True : capturé seulement s'il est nommé (`--seulement`) — un écran que le rendu ordinaire
    # n'a pas (caméra interne : `-s tab5_camera_interne oui`).
    a_la_demande: bool = False


# ---------------------------------------------------------------------------
# Données que HA pousserait, pour que les fenêtres ne soient pas vides. Date figée
# des captures : mardi 16 juin 2026, 07:45 à Paris (rendu-host.yml).
# ---------------------------------------------------------------------------

def _calendrier_juin_2026() -> tuple:
    """Arguments de tab5_maj_calendrier_mois : travail en semaine, un rendez-vous, un
    anniversaire, une fête, deux jours de vacances scolaires (codes : bits 1 travail,
    2 férié, 4 vacances, 8 rendez-vous, 16 anniversaire)."""
    codes, heures, details = [], [], []
    for jour in range(1, 32):
        code, horaire, lignes = 0, "", []
        if jour <= 30 and _dt.date(2026, 6, jour).weekday() < 5:
            code, horaire = 1, "09:00-17:30"
            lignes.append("travail|09:00-17:30")
        if jour == 18:
            code |= 8
            lignes.append("rdv|Dentiste 14:30")
        if jour == 21:
            lignes.append("fete|Fête de la musique")
        if jour == 24:
            code |= 16
            lignes.append("anniv|Anniversaire de Léa")
        if jour in (29, 30):
            code |= 4
            lignes.append("vacances|Vacances scolaires")
        codes.append(f"{code:02x}")
        heures.append(horaire)
        details.append(";".join(lignes))
    return (("annee", "2026"), ("mois", "6"), ("codes", "".join(codes)),
            ("heures", "|".join(heures)), ("details", "~".join(details)))


def _epoch(annee: int, mois: int, jour: int, heure: int, minute: int) -> int:
    """Epoch UTC d'une heure de Paris en juin (UTC+2)."""
    return int(_dt.datetime(annee, mois, jour, heure - 2, minute, tzinfo=_dt.timezone.utc).timestamp())


RDV = f"{_epoch(2026, 6, 18, 14, 30)}|Dentiste~{_epoch(2026, 6, 19, 9, 0)}|Réunion équipe"

REPONSE_ASSISTANT = (
    "**Demain à la maison** : ciel voilé, 24 °C l'après-midi.\n\n"
    "- Pluie : 10 % vers 18 h\n"
    "- Volet de la serre : fermé\n"
    "- Prochain rendez-vous : *Dentiste*, jeudi 14:30\n\n"
    "| Heure | Temp. | Pluie |\n|---|---|---|\n| 09:00 | 18 ° | 0 % |\n| 15:00 | 24 ° | 5 % |"
)

ALERTES_HA = "update.home_assistant_core_update|Rouge|@maj:Home Assistant Core;ha:unavailable|Orange|@indispo:3"
# Six alertes à lire (lot 3 des alertes, 06/10/2026) : en-tête « @n:6 » et les quatre
# premières, rangées par HA (rouge d'abord) ; chaque bandeau affiche son rang, « 2/6 ».
ALERTES_HA_SIX = ("@n:6;binary_sensor.fuite_cuisine#1|Rouge|Fuite cuisine;"
                  "update.home_assistant_core_update#1|Rouge|@maj:Home Assistant Core;"
                  "ha:indispo#1|Orange|@indispo:3;sensor.porte_entree_batterie#1|Orange|Porte entrée 12 %")

# Historique des alertes (popup « Alertes », lot 4 du plan des alertes du 06/10/2026),
# autour du jour figé : à lire, lue, terminée, d'aujourd'hui (l'heure seule) et des jours
# d'avant (« Lun 15 16 h 00 »). « apparue|lue|terminée|gravité|libellé », la plus récente
# d'abord, comme packages/tab5_push.yaml (script tab5_push_alertes_historique).
HISTORIQUE_ALERTES = ";".join(
    f"{_epoch(2026, 6, *a)}|{_epoch(2026, 6, *l) if l else 0}|{_epoch(2026, 6, *f) if f else 0}|{g}|{t}"
    for a, l, f, g, t in (
        ((16, 7, 31), None, None, "Rouge", "Fuite cuisine"),
        ((16, 6, 58), (16, 7, 20), None, "Rouge", "@maj:Home Assistant Core"),
        ((15, 16, 0), (15, 18, 5), (16, 6, 0), "Orange", "@vigi:Orange"),
        ((15, 9, 10), None, None, "Orange", "Porte entrée 12 %"),
        ((14, 21, 40), (14, 22, 2), (15, 8, 15), "Orange", "@indispo:3"),
        ((14, 18, 30), None, (14, 18, 52), "Orange", "Porte du garage"),
        ((12, 10, 0), (12, 10, 30), (13, 9, 0), "Orange", "@maj:ESPHome"),
        ((11, 14, 0), (11, 15, 0), (12, 6, 0), "Jaune", "@vigi:Jaune"),
    ))

# Vigilance de la scène 2 (orange), puis retour à celle de la scène 3, la dernière
# poussée par capturer.py. Heure figée : les codes de pluie sont ceux des scènes.
VIGILANCE_ORANGE = build_alerte_payload(phrase_pluie=code_pluie(*SCENES[1].pluie), **SCENES[1].alerte)
VIGILANCE_INCONNUE = build_alerte_payload(phrase_pluie=code_pluie(*SCENES[1].pluie), globale="unknown")
VIGILANCE_SCENE_3 = build_alerte_payload(phrase_pluie=code_pluie(*SCENES[2].pluie), **SCENES[2].alerte)


def _panneau(n: int) -> Service:
    """rendu_panneau : arrête le rotateur de la carte centrale sur le panneau n."""
    return Service("rendu_panneau", (("panneau", n),), apres=5.0)


# Interfaces de l'accueil « Alertes » et « Journée » (ADR-0090, select « Tab5 Interface »).
# Leurs lignes et leurs alertes ne tournent qu'avec le rotateur de la carte centrale, arrêté ici
# (rendu_panneau). Chaque écran revient à l'interface classique : les captures suivantes,
# comparées à leurs références, prouvent que tout est rendu à sa place.
INTERFACE_ALERTES = Choisir("Tab5 Interface", "Alerts")
INTERFACE_CLASSIQUE = Choisir("Tab5 Interface", "Classic")
INTERFACE_BOUTON_HA = (1197, 65)  # btn_control_ha, premier de la colonne de droite
INTERFACE_JOURNEE = Choisir("Tab5 Interface", "Today")
INTERFACE_JOURNEE_BOUTON_HA = (66, 60)  # le même, en haut de la barre de gauche
# Deux textes plus longs que leur bande (la première ligne, puis tout le texte).
ALERTES_HA_LONGUES = ("sensor.congelateur#1|Rouge|Congélateur du garage : température trop haute depuis deux heures;"
                      "binary_sensor.fenetre#1|Orange|Fenêtre de la chambre d'amis ouverte alors que le chauffage tourne")


def _alertes_ha(payload: str) -> Service:
    return Service("tab5_maj_alertes_ha_bulk", (("payload", payload),))


def _vigilance(payload: str, scene: int) -> tuple:
    """Phénomènes et bandeau info d'une scène de la démo."""
    texte, couleur, meteo_id = SCENES[scene].info_texte
    return (Service("tab5_maj_alerte_meteo_france", (("payload", payload),)),
            Service("tab5_maj_info_texte", (("texte", texte), ("couleur", couleur), ("meteo_id", meteo_id))))


# Accueil au démarrage (ADR-0089).
ACCUEIL_APPAREILS = Choisir("Tab5 Accueil au démarrage", "Devices")
ACCUEIL_METEO = (Choisir("Tab5 Accueil au démarrage", "Weather"), _panneau(3))
# Ce que Home Assistant envoie sans aucune entité météo (tab5_push.yaml, blueprint) : conditions
# inconnues, « @- » (pas de source de pluie), barres vides, zone « meteo » absente.
SANS_METEO = (
    Service("tab5_maj_zones", (("absentes", build_zones_absentes(frozenset({"meteo"}))),)),
    Service("tab5_maj_meteo_actuelle", (("condition", "unknown"), ("temperature", "nan"), ("humidite", "nan"))),
    Service("tab5_maj_alerte_meteo_france", (("payload", build_alerte_payload(phrase_pluie="@-")),)),
    Service("tab5_maj_pluie_1h_bulk", (("payload", "".join(f"{i}|0;" for i in range(9))),)),
)


# ---------------------------------------------------------------------------
# Écran principal (paysage 1280×720).
# ---------------------------------------------------------------------------

# Horloge en trois zones (09/10/2026, lot A, ui_components/horloge_zone.yaml) : heures
# (440..639 × 20..157), minutes (640..840 × 20..157), date (440..840 × 158..229). « auto » :
# heures court ligne suivante du panneau Ok Nabu (lot 3), long Réveil ; minutes court appareil suivant de la tuile − / +, long
# Réveil ; date court ligne suivante de la rangée, long Calendrier.
# tests/test_gestes.py les compare aux zones de Tab5/paquets/tab5-lvgl.yaml.
HEURES = (540, 90)
MINUTES = (740, 90)
DATE = (640, 195)
MICRO = (206, 145)            # long : Assistant vocal
DOMO, DISCU = (72, 150), (340, 150)
# Rangée du haut (06/10/2026 : fixe, avec ou sans TV) : HA (court : appareils, long :
# Énergie), engrenage (court : Réglages, long : Console système), manette (court :
# Arcade, long : télécommande TV). Le rendu pousse une maison complète (capturer.py,
# aucune zone absente) : la mini icône de la TV est sur la manette.
# tests/test_rendu_ecrans.py les compare aux boutons de Tab5/paquets/tab5-lvgl.yaml.
BOUTON_HA, BOUTON_SYS, BOUTON_TV = (917, 65), (1061, 65), (1205, 65)
# Rangée sous l'horloge (ADR-0031, zone btn_rangee) : court, ligne suivante ; long sur la
# ligne des plantes, Plantes.
SOUS_HORLOGE = (640, 270)
# Seconde température (btn_serre_games) : court, le contenu suivant de la zone à gauche de
# l'horloge (ADR-0051 : vocal, puis le graphique des prévisions ; l'Arcade avant le
# 10/10/2026, désormais par le tap du bouton manette, BOUTON_TV) ; long, son historique.
SERRE = (1172, 158)
# Température du salon (btn_reglables_liste, climate_card.yaml : carte en 855, 110, zone
# 4..196 × 31..95, centre 955, 173) : court, la roue de la clim (ADR-0048, ancrée plus bas) ;
# sans réglages reçus pour la clim (celle du blueprint avant « climr »), le carrousel des
# clims (popup Climatisation, ADR-0038).
# Tuile − / + (ADR-0033) : long sur la valeur entre − et + (CONSIGNE_CLIM,
# btn_clim_target_click), la liste ; ses lignes (reglables_liste.yaml : panneau en 740,
# 110, bord 2 + marge 6, lignes de 52 + 2).
SALON = (955, 173)
LIGNES_REGLABLES = tuple((1000, 110 + 2 + 6 + 54 * k + 26) for k in range(10))
CONSIGNE_CLIM = (1061, 251)   # court : Climatisation · long : la liste de la tuile − / +
TUILE_J1_TEMP = (390, 684)    # court : planning de ce jour, 6 s
CARTE_CENTRALE = (640, 375)   # long : la roue de navigation (ADR-0042), ancrée ici
# Long : Lumières. Avec les pièces (ADR-0023), les lampes T2 et T3 de la pièce de
# l'accueil (tools/demo/scenarios.py) : le popup liste les lumières de la pièce.
TUILES = {"chambre": (640, 572), "salon": (890, 572)}
# Long : le popup du volet (05/10/2026), sur le volet T1 de la même pièce (« Volet du
# salon », en train de s'ouvrir, 45 %). Sans position : un état poussé comme le ferait
# le blueprint (position nan), puis celui de la démo remis en place.
TUILE_VOLET = (390, 572)
VOLET_SANS_POSITION = Service("tab5_maj_emplacements", (("payload", "t01|closing|nan|;"),))
VOLET_DE_LA_DEMO = Service("tab5_maj_emplacements", (("payload", "t01|opening|45|;"),))
# Le volet dessiné (06/10/2026), tiré du doigt vers le bas : 150 px de la fenêtre de 504 px, de
# 45 % à 15 % (volet_cadre_rappel, tab5_tuiles_popups.cpp). Vertical : ni swipe de page ni bouton
# sous le doigt. Le relâcher envoie « position », que personne n'applique ici : la capture montre
# le volet là où le doigt l'a laissé. « Plein écran » (31/12/2026) : à gauche, x 39 à 664.
VOLET_TIRE = Glisser(350, 250, 350, 400)
# Onglets des fenêtres à pages : en bas, centrés, au milieu de leur piste (jetons onglets_y et
# onglets_h). Leurs centres suivent la largeur des noms (pages_onglets, tab5_pages.cpp ;
# tests/test_rendu_ecrans.py les recalcule). Un appui à cette hauteur EST un onglet pour
# vers_carte.py.
ONGLETS_CENTRE_Y = 670
# Lumières et Volets, une page par pièce (ADR-0046, 09/10/2026). La démo a des lumières au
# Salon, dans la Chambre d'amis et au Jardin (l'Applique de l'Entrée est en lecture seule), des
# volets au Salon et au Jardin. Le glissement part loin de l'arc et du volet dessiné (ils gardent
# leur geste) : des couleurs, du nombre du volet.
LUMIERES_SUIVANTE = Glisser(1150, 600, 450, 600, dans_popup=True)
VOLETS_SUIVANTE = Glisser(1180, 300, 480, 300, dans_popup=True)
# Nom de la troisième pièce (« Jardin », après « Salon » et « Chambre d'amis »).
LUMIERES_ONGLET_3 = (807, ONGLETS_CENTRE_Y)
# Première ligne des lampes (x 39, y 88, 360 × 77), sur le nom : l'appui long ouvre la roue de la
# tuile autour de sa pastille.
LUMIERES_LIGNE_0 = (39 + 220, 88 + 38)

# Roue d'actions rapides (ADR-0036, 07/10/2026) : l'appui long d'une lampe, d'un volet ou
# d'une clim pose un moyeu sur la tuile et deux anneaux de boutons au-dessus. Premier anneau :
# « Maison », les commandes et les familles de réglages, « Détails » (le popup complet) en
# dernier ; toucher une famille déplie ses choix sur le second, centré sur elle. Géométrie
# de disposer() (Tab5/ecran/tab5_roue.cpp) refaite à l'identique, tests/test_roue.py compare les
# constantes : un écran de popup touche le « Détails » calculé ici, un écran de roue une
# famille. Ancre en mode météo : le centre du bouton de la tuile.
ROUE_ECRAN = (1280, 720)
ROUE_JAUGE = 148
ROUE_RAYON = 180
ROUE_DIAMETRE = 72
ROUE_RAYON2 = 290
ROUE_DIAMETRE2 = 72
ROUE_MARGE = 12
ROUE_PAS_ANGLE = 30
ROUE_PAS_ANGLE2 = 20
ROUE_PIVOT = 5
ROUE_LEGENDE2 = 60
ROUE_LEGENDE_H = 28
ROUE_SIN5 = (0, 2856, 5690, 8481, 11207, 13848, 16383, 18794, 21062, 23170,
             25101, 26841, 28377, 29697, 30791, 31650, 32269, 32642, 32767)


def _roue_sin5(deg: int) -> int:
    deg %= 360
    signe = 1
    if deg >= 180:
        deg -= 180
        signe = -1
    if deg > 90:
        deg = 180 - deg
    return signe * ROUE_SIN5[deg // ROUE_PIVOT]


def _roue_echelle(r: int, v: int) -> int:
    """r · v / 32767 arrondi moitié loin de zéro, en entiers comme le C++."""
    p = r * v
    return (p + 16383) // 32767 if p >= 0 else -((-p + 16383) // 32767)


def roue_dessous(ya: int) -> bool:
    """La roue passe sous l'ancre quand le second anneau et ses mots n'y tiennent pas."""
    return ya - (ROUE_RAYON2 + ROUE_LEGENDE2 + ROUE_LEGENDE_H // 2) < 0


def _roue_disposer(xa: int, ya: int, n: int, rayon: int, pas: int, centre: int, r: int,
                   dessous: bool, ecran: tuple[int, int] = ROUE_ECRAN) -> list[tuple[int, int, int]]:
    """(x, y, angle) des n boutons, dans le sens horaire (de gauche à droite tant que
    l'éventail n'a pas pivoté) : disposer() de tab5_roue.cpp. `ecran` : celui de la carte
    (tools/rendu/vers_carte.py), le Tab5 par défaut."""
    largeur, hauteur = ecran
    decalage = 0
    for _ in range(180 // ROUE_PIVOT + 1):
        centres = []
        for i in range(n):
            a = centre + (n - 1) * pas // 2 - i * pas + decalage
            dy = _roue_echelle(rayon, _roue_sin5(a))
            centres.append((xa + _roue_echelle(rayon, _roue_sin5(a + 90)), ya + dy if dessous else ya - dy, a))
        gauche = min(x for x, _, _ in centres)
        droite = max(x for x, _, _ in centres)
        sens = 0
        if gauche - r < ROUE_MARGE:
            sens = -ROUE_PIVOT
        elif droite + r > largeur - ROUE_MARGE:
            sens = ROUE_PIVOT
        for _, y, a in centres:
            if sens == 0 and (y - r < ROUE_MARGE or y + r > hauteur - ROUE_MARGE):
                sens = ROUE_PIVOT if a < 90 else -ROUE_PIVOT
        if sens == 0:
            break
        decalage += sens
    return [(min(max(x, ROUE_MARGE + r), largeur - ROUE_MARGE - r),
             min(max(y, ROUE_MARGE + r), hauteur - ROUE_MARGE - r), a) for x, y, a in centres]


def _roue_ancre(xa: int, ya: int, ecran: tuple[int, int]) -> tuple[int, int]:
    """L'ancre, écartée d'un bord trop proche pour que la jauge reste entière (roue_ouvrir)."""
    r = ROUE_JAUGE // 2
    return min(max(xa, r), ecran[0] - r), min(max(ya, r), ecran[1] - r)


def roue_centres(xa: int, ya: int, n: int, ecran: tuple[int, int] = ROUE_ECRAN) -> list[tuple[int, int]]:
    """Centres des n boutons du premier anneau autour de l'ancre (xa, ya)."""
    xa, ya = _roue_ancre(xa, ya, ecran)
    return [(x, y) for x, y, _ in _roue_disposer(xa, ya, n, ROUE_RAYON, ROUE_PAS_ANGLE, 90,
                                                  ROUE_DIAMETRE // 2, roue_dessous(ya), ecran)]


def roue_choix_centres(xa: int, ya: int, n: int, famille: int, m: int,
                       ecran: tuple[int, int] = ROUE_ECRAN) -> list[tuple[int, int]]:
    """Centres des m choix du second anneau, déplié au-dessus du bouton `famille` des n du
    premier."""
    xa, ya = _roue_ancre(xa, ya, ecran)
    a = _roue_disposer(xa, ya, n, ROUE_RAYON, ROUE_PAS_ANGLE, 90, ROUE_DIAMETRE // 2, roue_dessous(ya), ecran)[famille][2]
    return [(x, y) for x, y, _ in _roue_disposer(xa, ya, m, ROUE_RAYON2, ROUE_PAS_ANGLE2, a,
                                                  ROUE_DIAMETRE2 // 2, roue_dessous(ya), ecran)]


def roue_reglages(tuile: tuple[int, int], n: int) -> Toucher:
    """Toucher de « Détails » (dernier des n boutons) de la roue de la tuile météo `tuile`."""
    return Toucher(*roue_centres(*tuile, n)[-1])


def roue_famille(tuile: tuple[int, int], n: int, i: int) -> Toucher:
    """Toucher du bouton i (une famille) des n de la roue de la tuile météo `tuile`."""
    return Toucher(*roue_centres(*tuile, n)[i])


# Premier anneau des tuiles de la démo, « Maison » et « Détails » compris. Lampe T2
# (variateur et couleur, allumée) : Maison, Éteindre, Luminosité, Blancs, Couleurs,
# Détails ; lampe T3 (variateur) : Maison, Allumer, Luminosité, Détails ; volet T1 :
# Maison, Ouvrir, Stop, Fermer, Position (s'il donne la sienne), Détails ; clim du
# blueprint (dernière scène : consigne 20, Silence et Oscillation actifs) : Maison, Arrêt,
# Mode, Consigne, Options, Détails.
ROUE_BOUTONS = {"chambre": 6, "salon": 4, "volet": 6, "volet-sans-position": 5, "clim": 6}
# Rang des familles touchées par les écrans de roue.
ROUE_LUMINOSITE = 2
ROUE_COULEURS = 4
ROUE_POSITION = 4
ROUE_MODE = 2
# Toucher hors des boutons (coin bas gauche, loin de toute roue) : il replie le second
# anneau, puis ferme la roue.
ROUE_FERMER = Toucher(60, 700)
# Roue de navigation (ADR-0042, 09/10/2026) : l'appui long de la carte centrale ouvre la
# même roue, ancrée en son centre, sur les écrans de la tablette. Premier anneau de la démo
# (aucune famille vide) : Alertes, Pièces, Appareils, Agenda, Tablette, Assistant.
ROUE_NAVIGATION = 6
NAV_ALERTES, NAV_PIECES, NAV_APPAREILS, NAV_AGENDA, NAV_TABLETTE, NAV_ASSISTANT = range(ROUE_NAVIGATION)


def nav(i: int) -> Toucher:
    """Toucher du bouton i du premier anneau de la roue de navigation."""
    return Toucher(*roue_centres(*CARTE_CENTRALE, ROUE_NAVIGATION)[i])


# Roue de la lampe T2 à 50 % (128/255) : le choix « 50 % » marqué.
LAMPE_A_50 = Service("tab5_maj_emplacements", (("payload", "t02|on|128|FF8C1A;"),))
LAMPE_DE_LA_DEMO = Service("tab5_maj_emplacements", (("payload", "t02|on|180|FF8C1A;"),))
# Roue du volet T1 arrêté à 50 % : le choix « 50 % » marqué.
VOLET_A_50 = Service("tab5_maj_emplacements", (("payload", "t01|open|50|;"),))
# Roue de la clim du blueprint (tuile T2 de la pièce de la page 4, option m, en
# ventilation) : ses capacités viennent de « climr » (ADR-0026), que la démo ne pousse pas.
# Les valeurs par défaut de la tablette (16-30 °C, pas 0,5, toutes les lettres), sans nom ;
# marqué : le mode de la dernière scène (ventilation).
CLIM_CAPACITES = Service("tab5_maj_emplacements", (("payload", "climr|16|30|0.5|°C|chdfebqsw;"),))
# Roue d'une clim (ADR-0048), ouverte par la température de la pièce (SALON) : « Clims ▸ »
# (au moins deux clims : la démo a celle du blueprint et la clim propre du Bureau),
# Éteindre, Mode, Consigne, Options, « Détails » (le carrousel sur elle). La clim du Bureau
# (« chdfq ») et celle du blueprint après « climr » ont les trois familles. La température
# est trop haute (la roue passerait dessous, serrée) : le moyeu se pose sur un point bas, à
# la verticale de la zone touchée ramenée dans [480, 800], en y 460 (clim_ancre_basse,
# tab5_tuiles_roue.cpp) ; l'éventail s'ouvre au-dessus, entier.
ROUE_CLIM_ANCRE = (min(max(SALON[0], 480), 800), 460)
ROUE_CLIM_TEMPERATURE = 6
ROUE_CLIMS = 0
ROUE_CLIM_DETAILS = Toucher(*roue_centres(*ROUE_CLIM_ANCRE, ROUE_CLIM_TEMPERATURE)[-1])
ROUE_CLIM_CLIMS = Toucher(*roue_centres(*ROUE_CLIM_ANCRE, ROUE_CLIM_TEMPERATURE)[ROUE_CLIMS])

# Gestes sur les prévisions (mode météo) : départ et arrivée entre deux tuiles, pas sur
# un bouton (un bouton garde l'appui et se déclencherait au relâché).
VERS_LA_GAUCHE = Glisser(1015, 520, 265, 520)   # page 2 → 3 → 4 (journalières)
VERS_LA_DROITE = Glisser(265, 520, 1015, 520)   # page 2 → 1 → 0 (horaires)
# En mode HA, les cartes de la pièce sont centrées (formule des zones, ADR-0018 et
# ADR-0023) : leur place dépend du nombre d'appareils, et à quatre cartes x = 265 tombe
# sur le bouton de la première. Seuls les bords (x < 25, x > 1255) restent libres
# quelle que soit la pièce.
# Rouleau des pièces (18/10/2026) : R + 1 vers la gauche, R − 1 vers la droite, la 5
# revient à la 1, pièces vides comprises.
HA_VERS_LA_GAUCHE = Glisser(1265, 520, 15, 520)   # pièce suivante (R + 1)
HA_VERS_LA_DROITE = Glisser(15, 520, 1265, 520)   # pièce précédente (R − 1)


# Tensions lues par l'INA226 chargeur coupé : une batterie 2S (détectée) et la tablette
# sans batterie, sur l'USB (1,9 V relevé chez l'auteur le 08/10/2026 ; sous 3,0 V = pas
# de batterie, tab5_batterie.h).
TENSION_BATTERIE = 7.6
TENSION_SANS_BATTERIE = 1.9


def _batterie(montee: bool, niveau: float = float("nan"), en_charge: bool = False,
              tension: float = TENSION_BATTERIE) -> Service:
    """rendu_batterie (Tab5/rendu/bouchons.yaml) : interrupteur « Tab5 Batterie montée »,
    niveau en %, état de charge et tension (V) de la batterie de la tablette (icône du
    bandeau ; une prise si la tension dit qu'il n'y a pas de batterie)."""
    return Service("rendu_batterie", (("montee", montee), ("niveau", niveau), ("en_charge", en_charge),
                                      ("tension", tension)))


# Retour à l'état par défaut (interrupteur éteint, aucune mesure) : les autres écrans
# restent sans l'icône de la batterie.
SANS_BATTERIE = (_batterie(False),)


def _solaire(pourcent: str) -> Service:
    """Production solaire du bandeau d'état, comme la pousse le blueprint (clé solaire de
    tab5_maj_emplacements, % de la puissance crête ; « nan » = aucune valeur)."""
    return Service("tab5_maj_emplacements", (("payload", f"solaire|{pourcent};"),))


# Retour sans l'icône solaire : les autres écrans restent sans elle.
SANS_SOLAIRE = (_solaire("nan"),)


def _appuis(maison: str, engrenage: str, manette: str) -> Service:
    """Appuis longs des trois boutons du haut, comme les pousse un blueprint d'avant le lot A
    (clé appuis de tab5_maj_emplacements seule ; codes de kCodesGestes ou « auto »)."""
    return Service("tab5_maj_emplacements", (("payload", f"appuis|{maison}|{engrenage}|{manette};"),))


def _gestes(*codes: str) -> Service:
    """Les 12 gestes de l'accueil comme les pousse le blueprint (09/10/2026, lot A : clé
    appuis puis clé gestes, dans l'ordre de l'enum Geste ; codes de kCodesGestes ou
    « auto »)."""
    assert len(codes) == 12, codes
    appuis = f"appuis|{codes[7]}|{codes[9]}|{codes[11]};"
    return Service("tab5_maj_emplacements", (("payload", appuis + "gestes|" + "|".join(codes) + ";"),))


# Le choix reste en NVS : retour à « auto » (les icônes d'avant) pour les autres écrans.
APPUIS_AUTO = (_appuis("auto", "auto", "auto"),)
GESTES_AUTO = (_gestes(*["auto"] * 12),)


def _appareils_meteo(montres: bool) -> Service:
    """rendu_appareils_meteo (Tab5/rendu/bouchons.yaml) : interrupteur « Tab5 Appareils sur
    la météo » (discussion #278). Éteint, les prévisions ne montrent pas les appareils."""
    return Service("rendu_appareils_meteo", (("montres", montres),))


# Retour à l'état par défaut (allumé) : les autres écrans montrent les appareils.
AVEC_APPAREILS = (_appareils_meteo(True),)


def _previsions_recues(il_y_a_min: int) -> Service:
    """rendu_previsions_recues (Tab5/rendu/bouchons.yaml) : dernière poussée des
    prévisions `il_y_a_min` minutes avant l'heure figée (mention « prévisions
    périmées » au-delà de 30 min, tab5_forecast.cpp ; 0 = maintenant, masquée)."""
    return Service("rendu_previsions_recues", (("minutes", il_y_a_min),))


# Incident du 07-08/10/2026 : dernières prévisions de la veille à 21:04, 10 h 41 avant
# l'heure figée (07:45) → « Prévisions d'hier 21 h 04 ».
PREVISIONS_DE_LA_VEILLE = (_previsions_recues(10 * 60 + 41),)
# Retour à des prévisions fraîches : les autres écrans restent sans la mention.
PREVISIONS_FRAICHES = (_previsions_recues(0),)


def ecrans_des_pieces(pieces: dict) -> tuple:
    """Le mode HA sur chaque pièce de la démo (ADR-0023) : « HA » depuis l'accueil (pièce
    0, page 2), puis les gestes du rouleau des pièces jusqu'à la bonne (vers_la_piece ; la
    pièce 0 doit avoir un appareil, sinon « HA » sauterait à la plus proche qui en a).
    Retour : « HA » (la météo de la même page), puis les gestes météo jusqu'à
    la page 2, qui passent par toutes les pages : on ne compte pas sur « Aller à
    l'écran → Accueil » pour quitter le mode HA. Nom : « accueil-ha-piece-n », n = R + 1
    comme les pièces du blueprint."""
    occupees = sorted(PAGE_DE_LA_PIECE[r] for r, p in pieces.items() if p.tuiles)
    assert PAGE_DE_LA_PIECE[0] in occupees, "la pièce de l'accueil (R = 0) doit avoir un appareil"
    ecrans = []
    for r in sorted(pieces):
        if PAGE_DE_LA_PIECE[r] not in occupees:
            continue
        aller, retour = vers_la_piece(pieces, r)
        ecrans.append(Ecran(f"accueil-ha-piece-{r + 1}", aller, retour))
    return tuple(ecrans)


def vers_la_piece(pieces: dict, r: int) -> tuple[tuple, tuple]:
    """(aller, retour) : « HA » puis les gestes du rouleau des pièces jusqu'à la pièce R
    (18/10/2026 : R + 1 vers la gauche, R − 1 vers la droite, en boucle, pièces vides
    comprises ; par le plus court) ; « HA » puis les gestes météo jusqu'à la page 2, dans
    l'ordre des prévisions (voir ecrans_des_pieces)."""
    assert pieces[r].tuiles, f"pièce {r} sans appareil : rien à capturer"
    assert pieces[0].tuiles, "la pièce de l'accueil (R = 0) doit avoir un appareil"
    n = len(PAGE_DE_LA_PIECE)
    aller = (HA_VERS_LA_GAUCHE,) * r if r <= n - r else (HA_VERS_LA_DROITE,) * (n - r)
    page = PAGE_DE_LA_PIECE[r]
    retour = (VERS_LA_DROITE,) * (page - 2) if page >= 2 else (VERS_LA_GAUCHE,) * (2 - page)
    return (Toucher(*BOUTON_HA),) + aller, (Toucher(*BOUTON_HA),) + retour


# Climat de la pièce (ADR-0040) : le Bureau de la démo (R = 3, page 1) a une température,
# une humidité et une clim. En mode HA sur lui, appui long sur sa température : son
# historique (clé p3) ; toucher la consigne de la tuile − / + : la fenêtre de sa clim.
# `fermer` referme la fenêtre (croix du chrome modal) avant de quitter le mode HA.
PIECE_CLIMAT = 3
assert PIECES[PIECE_CLIMAT].climat is not None and PIECES[PIECE_CLIMAT].climat.reglages
ALLER_PIECE_CLIMAT, RETOUR_PIECE_CLIMAT = vers_la_piece(PIECES, PIECE_CLIMAT)
# Roue de navigation (ADR-0042) : la famille Pièces déplie Maison puis chaque pièce qui a
# des appareils, dans l'ordre du blueprint ; toucher le Bureau y met le mode HA, d'un coup.
# Retour : celui de vers_la_piece (« HA », puis les gestes météo jusqu'à l'accueil).
PIECES_OCCUPEES = sorted(r for r, p in PIECES.items() if p.tuiles)
# Huit pièces occupées (ADR-0066) : la famille Pièces a deux pages ; la première montre
# Maison, six pièces et « Suite », au bout de l'éventail (huit choix).
NAV_PIECES_SUITE = Toucher(*roue_choix_centres(*CARTE_CENTRALE, ROUE_NAVIGATION, NAV_PIECES, 8)[7])
NAV_BUREAU = Toucher(*roue_choix_centres(*CARTE_CENTRALE, ROUE_NAVIGATION, NAV_PIECES, 1 + len(PIECES_OCCUPEES))
                     [1 + PIECES_OCCUPEES.index(PIECE_CLIMAT)])

# Popup Réveil (alarm_popup.yaml), cinq pages depuis le 09/10/2026 ; pages à y 88. « Tester » :
# 360 × 100 à (16, 482) de la carte de droite de la page Heure.
REVEIL_PAGES = {"heure": (366, ONGLETS_CENTRE_Y), "jours": (474, ONGLETS_CENTRE_Y),
                "ouverture": (604, ONGLETS_CENTRE_Y), "sonnerie": (757, ONGLETS_CENTRE_Y),
                "annonces": (909, ONGLETS_CENTRE_Y)}
REVEIL_TESTER = (848, 563)
# Geste vers la gauche sur la page Jours, parti du préréglage « Week-end » (286 × 60 à
# (899, 302) de la carte, Lundi-Vendredi par défaut) : la page suivante (Ouverture), et
# le préréglage ne se déclenche pas au relâché (« reveil-jours », capturé ensuite, montre
# toujours « Lundi-Vendredi »).
REVEIL_GLISSER_DEPUIS_UN_BOUTON = Glisser(1150, 388, 550, 388, dans_popup=True)
SONNERIE_ARRETER = (440, 540)
CAL_JOUR_18 = (642, 342)      # cellule du jeudi 18 (rangée 2, colonne 3)
# Page Système des Réglages : quatre boutons de 289 × 117 en bas de la page (y 507 à 624), les
# deux derniers ouvrent une question par-dessus la page.
CONSOLE_REDEMARRER_HA, CONSOLE_REBOOT = (793, 565), (1097, 565)
CONFIRMATION_ANNULER = (510, 416)   # jamais « Confirmer » (770, 416)
# Popup Énergie (ADR-0028, energie_popup.yaml) : la tuile du capteur solaire de la démo
# (pièce « Bureau », page 1 des heures, T1 : deuxième tuile, x 275-505), la croix de
# l'en-tête (ADR-0009, commune à tous les popups) et les boutons de vue (carte du
# graphique, y 313-685 à l'écran ; boutons de 150 × 48 à 18, 178 et 338 px de son bord
# droit).
TUILE_SOLAIRE = (390, 572)
FERMER_POPUP = (1215, 41)
# Popup d'un appareil (06/10/2026, appareil_popup.yaml), par l'appui long de trois tuiles
# de la démo : « Ordinateur » (int, option o, allumé ; pièce « Bureau », page 1, T0),
# « Soirée cinéma » (act, accueil, T4) et « Je pars » (act à confirmer, option k ; pièce
# « Entrée », page 3, T3). Le grand bouton de la carte COMMANDE (180 × 380, à x 840 et
# y 72 + 64 de la carte modale posée à 15 px des bords) : un appui y arme la
# confirmation de « Je pars », la capture la montre (3 s).
TUILE_ORDINATEUR = (140, 572)
TUILE_SCENE = (1140, 572)
TUILE_JE_PARS = (890, 572)
BOUTON_APPAREIL = (1048, 341)
ENERGIE_VUES = {"heures": (828, 323), "jours": (988, 323), "mois": (1148, 323)}
# Le popup Énergie a quatre pages depuis l'ADR-0058 : Flux, Aujourd'hui, Production (les
# cartes et les barres d'avant, avec les boutons de vue ci-dessus), Bilan. Il s'ouvre sur la
# première qui a des données (la démo les pousse toutes : Flux) ; un glisser vers la gauche
# passe à la suivante, en boucle (pages_brancher, ADR-0046). Les captures changent de page
# par le geste, pas par le nom de l'onglet (leur place dépend du firmware, non mesurée) :
# le geste part de la carte du graphique (y 600, hors des boutons de vue) et chaque écran
# ramène le popup sur Flux avant de le fermer, au cas où il garde sa page.
ENERGIE_PAGE_SUIVANTE = Glisser(1150, 600, 450, 600, dans_popup=True)
ENERGIE_PAGE_PRECEDENTE = Glisser(450, 600, 1150, 600, dans_popup=True)
ENERGIE_VERS_AUJOURDHUI = (ENERGIE_PAGE_SUIVANTE,)
ENERGIE_VERS_PRODUCTION = (ENERGIE_PAGE_SUIVANTE,) * 2
ENERGIE_VERS_BILAN = (ENERGIE_PAGE_PRECEDENTE,)   # Flux → Bilan : la page d'avant, en boucle
ENERGIE_RETOUR_AUJOURDHUI = (ENERGIE_PAGE_PRECEDENTE,)
ENERGIE_RETOUR_PRODUCTION = (ENERGIE_PAGE_PRECEDENTE,) * 2
ENERGIE_RETOUR_BILAN = (ENERGIE_PAGE_SUIVANTE,)
# Page Charges (ADR-0077) : elle s'insère entre Production et Bilan, seulement après une charge
# poussée ; de Flux, trois pages vers la droite (Aujourd'hui, Production, Charges).
ENERGIE_VERS_CHARGES = (ENERGIE_PAGE_SUIVANTE,) * 3
ENERGIE_RETOUR_CHARGES = (ENERGIE_PAGE_PRECEDENTE,) * 3
# Page Bilan (ADR-0062) : carte du graphique de 768 × 598 à x 458 de la carte modale (posée à
# 15 px des bords), y 87-685 à l'écran ; mêmes boutons de vue que la page Production (150 × 48
# à 18, 178 et 338 px de son bord droit, x 1241), 10 px sous son haut.
ENERGIE_BILAN_VUES = {"heures": (828, 121), "jours": (988, 121), "mois": (1148, 121)}
# Avec le bilan des voitures reçu (ADR-0080) les boutons sont quatre, de 110 px, 10 px entre eux, le dernier
# (« Voitures ») à 18 px du bord droit de la carte (x 1241) : centres à 808, 928, 1048 et 1168.
ENERGIE_BILAN_VUES_VOITURES = {"heures": (808, 121), "jours": (928, 121), "mois": (1048, 121),
                               "voitures": (1168, 121)}
# Réglages (reglages_popup.yaml), quatre pages depuis le 08/10/2026, un réglage par carte depuis
# le 31/12/2026 (reglage_carte.yaml : 593 × 168, x 39 et 648, y 88, 272 et 456 ; la commande en
# bas, son milieu 55 px au-dessus du bas de la carte). Langue : › montre la suivante, la toucher
# ouvre la confirmation ; « Annuler » (centre de la page − 130, + 60). Jamais « Confirmer » : la
# tablette redémarrerait.
REGLAGES_PAGES = {"ecran": (414, ONGLETS_CENTRE_Y), "apparence": (555, ONGLETS_CENTRE_Y),
                  "batterie": (707, ONGLETS_CENTRE_Y), "systeme": (849, ONGLETS_CENTRE_Y)}
REGLAGES_LANGUE_SUIVANTE, REGLAGES_LANGUE_NOM = (579, 569), (335, 569)
REGLAGES_ANNULER = (510, 416)
# Gestes dans le popup : vers la gauche = page suivante, en boucle. Le premier part de
# l'interrupteur « Allumer d'une tape » (à droite, y 364 à 440) : la page change et il ne se
# déclenche pas au relâché (« reglages », capturé ensuite, le montre toujours en service). Le
# second glisse le curseur de luminosité (x 73 à 508, y 202) : son réglage, pas une page ; le
# dernier le remet à 100 %.
REGLAGES_GLISSER_DEPUIS_UN_BOUTON = Glisser(1100, 402, 500, 402, dans_popup=True)
REGLAGES_GLISSER_CURSEUR = Glisser(300, 201, 130, 201, dans_popup=True)
REGLAGES_CURSEUR_A_100 = Glisser(130, 201, 600, 201, dans_popup=True)
# Page Caméra, la dernière (firmware avec la caméra interne) : la page avant « Écran », en boucle.
REGLAGES_PAGE_PRECEDENTE = Glisser(500, 402, 1100, 402, dans_popup=True)
REGLAGES_CAMERA, REGLAGES_CAMERA_MOUVEMENT = (335, 126), (944, 126)

# Popup Température (ADR-0032, historique_popup.yaml) : appui long sur la température de
# la pièce (btn_reglables_liste, aussi le carrousel des clims au toucher court ; x 859-1051
# et y 141-205 à l'écran) ou sur la seconde
# (SERRE). Boutons de vue : carte du graphique à y 253-685 à l'écran, boutons de 150 × 48
# à 18, 178 et 338 px de son bord droit (x 1241). Le rendu ne répond à aucun événement :
# il pousse lui-même la réponse de script.tab5_historique, datée de l'heure figée.
SALON_TEMP = (954, 158)
TEMPERATURE_VUES = {"jour": (828, 269), "semaine": (988, 269), "mois": (1148, 269)}
MOMENT_DES_CAPTURES = _dt.datetime(2026, 6, 16, 7, 45)
# Bilan du mois civil (ADR-0062) de la démo, avec compteurs et prix, puis tel que la scène
# le pousse (estimé, sans prix).
BILAN_AVEC_PRIX = Service("tab5_maj_energie_bilan", tuple(
    build_energie_bilan("mois_civil", MOMENT_DES_CAPTURES.date(), prix=True).items()))
BILAN_SANS_PRIX = Service("tab5_maj_energie_bilan", tuple(
    build_energie_bilan("mois_civil", MOMENT_DES_CAPTURES.date()).items()))
# Page Flux avec des voitures (ADR-0076) : l'instantané d'une journée où une voiture tire 7,2 kW
# (sans batterie, ou avec celle de la démo qui se vide de 500 W), puis une voiture ou les deux ;
# tout est remis comme la scène l'a poussé (instantané de la démo, voitures retirées) à la fin de
# l'écran. Sans voiture poussée, la page est celle d'avant (le firmware n'en garde aucune).
def _voiture(rang: int, voiture: dict | None) -> Service:
    return Service("tab5_maj_voiture", (("rang", str(rang)), ("payload", build_voiture_payload(voiture))), apres=0.3)


def _instantane(valeurs: dict | None = None) -> Service:
    return Service("tab5_maj_energie", (("payload", build_energie_payload(valeurs)),), apres=0.3)


FLUX_SANS_BATTERIE = _instantane(ENERGIE_INSTANTANE_VOITURES)
FLUX_AVEC_BATTERIE = _instantane(ENERGIE_INSTANTANE_VOITURES_BATTERIE)
FLUX_DE_LA_DEMO = _instantane()
VOITURE_1, VOITURE_2 = _voiture(1, VOITURES[0]), _voiture(2, VOITURES[1])
FLUX_SANS_VOITURE = (_voiture(1, None), _voiture(2, None), FLUX_DE_LA_DEMO)
# Page « État » du popup Voitures (ADR-0081) : les deux voitures de la démo avec leurs pneus, leurs
# températures, le verrou, la Sentinelle et le logiciel (la seconde a un pneu trop mou), et trois
# variantes : en psi et en °F (un pneu à 30 psi = 2,07 bar : pression basse), partielle (la première
# n'a que la température de la cabine et le verrou, la seconde rien : « -- » partout).
VOITURE_1_ETAT, VOITURE_2_ETAT = _voiture(1, VOITURES_COMPLETES[0]), _voiture(2, VOITURES_COMPLETES[1])
VOITURE_1_PSI = _voiture(1, {**VOITURES[0], "pneu_av_g": "42", "pneu_av_d": "42", "pneu_ar_g": "41",
                             "pneu_ar_d": "30", "unite_pression": "psi", "temp_int": "67", "temp_ext": "54",
                             "unite_temperature": "°F", "verrouillee": "1", "sentinelle": "1",
                             "logiciel_a_jour": "1"})
VOITURE_1_PARTIELLE = _voiture(1, {**VOITURES[0], "temp_int": "21", "unite_temperature": "°C",
                                   "verrouillee": "1"})
# La page « État » : un appui sur son nom quand elle est la seconde de deux ; sinon (trois ou quatre
# noms, une page de moins sur la 7B), un glissement vers la droite depuis l'Aperçu : la dernière page.
ONGLET_ETAT_VOITURES = (705, ONGLETS_CENTRE_Y)
VOITURES_DERNIERE_PAGE = Glisser(265, 520, 1015, 520, dans_popup=True)
# La fenêtre ouverte avec deux voitures sans état : une seule page, l'Aperçu, quelle que soit celle
# choisie avant (peindre(), tab5_voitures.cpp). Les données viennent ensuite, fenêtre ouverte.
VOITURES_A_L_APERCU = (VOITURE_1, VOITURE_2, Aller("Cars"))


# Les dernières charges des voitures (ADR-0077), datées du jour figé des captures : les six de la
# démo (les deux voitures), celles de la voiture 1 seule, aucune (payload vide : la page disparaît).
# La tablette garde ce qu'elle a reçu : chaque écran qui en pousse finit par CHARGES_AUCUNE.
def _charges(charges: tuple = CHARGES) -> Service:
    return Service("tab5_maj_voiture_charges",
                   (("payload", build_charges_payload(MOMENT_DES_CAPTURES.date(), charges)),), apres=0.3)


CHARGES_DEUX_VOITURES = _charges()
CHARGES_UNE_VOITURE = _charges(tuple(c for c in CHARGES if c[0] == 1))
CHARGES_AUCUNE = _charges(())


# La consommation du jour heure par heure (ADR-0078), datée du jour figé des captures : la maison hors
# voitures (rang 0) et les voitures de la démo (1 et 2), la voiture 1 seule avec la maison, aucune (séries
# vides : la page « Aujourd'hui » redevient celle d'avant). La tablette garde ce qu'elle a reçu : chaque
# écran qui en pousse finit par CONSO_AUCUNE.
def _conso(rang: str, valeurs: tuple | None = None) -> Service:
    return Service("tab5_maj_voiture_jour",
                   tuple(build_conso_jour(rang, MOMENT_DES_CAPTURES.date(), valeurs).items()), apres=0.3)


CONSO_DEUX_VOITURES = tuple(_conso(rang) for rang in CONSO_JOUR_RANGS)
CONSO_UNE_VOITURE = tuple(_conso(rang) for rang in CONSO_JOUR_RANGS[:2])
CONSO_AUCUNE = tuple(_conso(rang, ()) for rang in CONSO_JOUR_RANGS)


# Le bilan du mois des voitures (ADR-0080), daté du mois figé des captures : celui de la démo (deux voitures,
# la première avec un odomètre, la seconde sans : « -- »), la voiture 1 seule, deux voitures qui ont chacune un
# odomètre, une voiture dont seule l'énergie est connue (ni soleil, ni km, ni réseau), puis aucun (payload vide :
# le bouton « Voitures » disparaît). La tablette garde ce qu'elle a reçu : chaque écran qui en pousse finit par
# BILAN_VOITURES_AUCUN.
def _bilan_voitures(voitures: tuple = VOITURE_BILAN, part: str = "54") -> Service:
    return Service("tab5_maj_voiture_bilan",
                   tuple(build_voiture_bilan(MOMENT_DES_CAPTURES.date(), voitures, part).items()), apres=0.3)


BILAN_VOITURES_DEUX = _bilan_voitures()
BILAN_VOITURES_UNE = _bilan_voitures(VOITURE_BILAN[:1], "30")
BILAN_VOITURES_DEUX_KM = _bilan_voitures((VOITURE_BILAN[0], ("71.2", "52", "380", "18.7", "34.2")))
BILAN_VOITURES_ENERGIE_SEULE = _bilan_voitures((("86.4", "", "", "", ""),), "")
BILAN_VOITURES_AUCUN = _bilan_voitures(())

# La prévision du soleil de la démo (la scène la pousse déjà), puis sa disparition (payload vide) : la page
# Charge du popup Voitures (ADR-0082) dit alors qu'aucune prévision n'est arrivée. Chaque écran qui la
# retire la repousse à la fin.
SOLEIL_DE_LA_DEMO = Service("tab5_maj_energie_soleil", (("payload", build_energie_soleil()),), apres=0.3)
SOLEIL_AUCUN = Service("tab5_maj_energie_soleil", (("payload", ""),), apres=0.3)


# Les trajets des voitures (ADR-0083), datés du jour figé des captures : la fenêtre de sept jours finit au
# 16 juin. Les deux voitures de la démo, la voiture 1 seule, une voiture dont l'odomètre est choisi mais sans
# aucun relevé (tous les champs vides), aucune (payload vide : la page Trajets disparaît). La tablette garde
# ce qu'elle a reçu : chaque écran qui en pousse finit par TRAJETS_AUCUN.
def _trajets(rang: str, trajets: dict | None) -> Service:
    return Service("tab5_maj_voiture_trajets",
                   (("rang", rang), ("payload", build_trajets_payload(MOMENT_DES_CAPTURES.date(), trajets))),
                   apres=0.3)


TRAJETS_DEUX_VOITURES = tuple(_trajets(rang, t) for rang, t in TRAJETS.items())
TRAJETS_UNE_VOITURE = (_trajets("1", TRAJETS["1"]),)
TRAJETS_SANS_RELEVE = (_trajets("1", {}),)
TRAJETS_AUCUN = tuple(_trajets(rang, None) for rang in TRAJETS)
# Un glissement vers la gauche dans le popup Voitures : de l'Aperçu à la page suivante (Trajets quand c'est
# la seule autre page ; sans autre page, le geste ne fait rien).
VOITURES_PAGE_SUIVANTE = Glisser(1015, 520, 265, 520, dans_popup=True)
# Onglets du popup (ADR-0047) : une page par température connue — le salon, les pièces de
# la démo qui ont une température (Entrée p1, Bureau p3), la serre.
# Un glissement vers la gauche dans le graphique : la page suivante (salon → Entrée).
TEMPERATURE_ONGLETS = {"salon": (456, ONGLETS_CENTRE_Y), "p1": (576, ONGLETS_CENTRE_Y),
                       "p3": (703, ONGLETS_CENTRE_Y), "serre": (824, ONGLETS_CENTRE_Y)}
TEMPERATURE_SUIVANTE = Glisser(1100, 520, 450, 520, dans_popup=True)
assert PIECES[1].climat is not None and not PIECES[1].climat.humidite, "l'Entrée : sa température seule"


# Popup Maison (ADR-0037) avec deux pièces seulement : le Salon (cinq appareils) et la
# chambre au nom coupé (la clim, deux tuiles espacées). Les pièces 1, 3 et 4 retirées
# repartent grisées (tuiles_definir) : `fermer` repousse les définitions de la démo, puis
# les états de ces trois pièces (aucune clim parmi elles : rien d'autre n'est oublié).
DEUX_PIECES = {r: PIECES[r] for r in (0, 2)}
RETIREES = {r: p for r, p in PIECES.items() if r not in DEUX_PIECES}
assert not any(t.type == "cli" for p in RETIREES.values() for t in p.tuiles.values())
MAISON_DEUX_PIECES = Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(DEUX_PIECES, RANGEE, REGLABLES)),))
# Ligne de la lampe d'ambiance (Salon, 3e ligne) : colonne 0 de 235 px, lignes de 104 px tous
# les 112 px à partir de y = 120 dans la carte (disposer(), Tab5/ecran/tab5_maison.cpp). Le doigt
# entre la pastille et le nom, loin du « ⋯ ».
MAISON_LAMPE = (104, 412)
MAISON_DE_LA_DEMO = (Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(PIECES, RANGEE, REGLABLES)),)),
                     Service("tab5_maj_emplacements", (("payload", build_etats_tuiles(RETIREES)),)))

# Tuiles coupées (ADR-0066, lot B, 18/10/2026) : le Salon (pièce 0, l'accueil) avec 6, 8, 11
# et 20 éléments, tous les types ; au-delà de cinq, les dernières places de la bande du bas
# sont coupées en deux (haut / bas) puis en quatre (table de l'ADR, tab5_disposition.h). En
# mode HA (cartes et cases), à 8 aussi en mode météo (une place coupée n'a pas d'épaules),
# et dans le popup Maison (cinq lignes par colonne et par page : à 11, trois pages).
# `fermer` : le mode météo (« HA ») s'il y était, puis le Salon de la démo (définitions et
# états ; aucune clim du blueprint parmi ses tuiles).
ELEMENTS_COUPES = (
    Tuile("lum", "Plafonnier", "plafonnier", "d", etat="on", valeur="200"),
    Tuile("lum", "Lampe d'ambiance", "canape", "dc", etat="on", valeur="180", couleur="FF8C1A"),
    Tuile("vol", "Volet du salon", "volet", etat="open", valeur="45"),
    Tuile("med", "Télévision", "tv", "t"),
    Tuile("act", "Soirée cinéma", "scene", etat="2026-06-15T20:45:00+00:00"),
    Tuile("cap", "Température", "thermometre", complement="°C", etat="21.4", valeur="21.4"),
    Tuile("cap", "Humidité", "humidite", complement="%", etat="48", valeur="48"),
    Tuile("bin", "Fenêtre", "fenetre", complement="window", etat="on"),
    Tuile("int", "Prise du bureau", "prise", etat="on"),
    Tuile("lum", "Lampadaire", "lampadaire"),
    Tuile("cap", "Consommation", "energie", complement="W", etat="1250", valeur="1250"),
    Tuile("bin", "Mouvement", "mouvement", complement="motion"),
    Tuile("med", "Enceinte", "enceinte", etat="playing"),
    Tuile("int", "Ventilateur", "ventilateur"),
    Tuile("lum", "Guirlande", "guirlande", "dc", etat="on", valeur="255", couleur="4B0082"),
    Tuile("vol", "Store", "store", etat="closed", valeur="0"),
    Tuile("cap", "CO2", "co2", complement="ppm", etat="640", valeur="640"),
    Tuile("bin", "Porte d'entrée", "porte", complement="door"),
    Tuile("act", "Je pars", "script", "k"),
    Tuile("cli", "Clim du salon", "clim", etat="cool", valeur="23.5"),
)
assert len(ELEMENTS_COUPES) == 20 and not any("m" in t.options for t in ELEMENTS_COUPES)
NOMBRES_COUPES = (6, 8, 11, 20)


def salon_de(n: int) -> tuple:
    """Définitions et états d'une maison dont le Salon a les `n` premiers ELEMENTS_COUPES."""
    maison = {**PIECES, 0: Piece(PIECES[0].nom, dict(enumerate(ELEMENTS_COUPES[:n])))}
    return (Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(maison, RANGEE, REGLABLES)),)),
            Service("tab5_maj_emplacements", (("payload", build_etats_tuiles({0: maison[0]})),)))


SALON_DE_LA_DEMO = (Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(PIECES, RANGEE, REGLABLES)),)),
                    Service("tab5_maj_emplacements", (("payload", build_etats_tuiles({0: PIECES[0]})),)))
# Huit pièces (ADR-0066, lot A) : la maison de la démo et trois pièces de plus (Garage,
# Buanderie, Atelier ; PIECES_HUIT), poussées avec « pn|8 », puis leurs états. Captures
# « pieces-8-… » : le mode HA sur l'Atelier (pièce 8 : un geste vers la droite depuis la
# pièce 1, en rouleau), la page du Garage en mode météo (trois gestes vers la gauche depuis
# l'accueil : jours 5-9, jours 10-14, puis la pièce), les popups Lumières (six pièces),
# Volets (quatre), Maison (deux pages de quatre colonnes) et la famille Pièces de la roue
# de navigation (deux pages : « Suite »). `fermer` repousse la maison de la démo, sans
# « pn » : cinq pièces, les trois de plus disparaissent ; les cinq autres gardent leurs
# définitions, donc leurs états.
HUIT_PIECES = (
    Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(PIECES_HUIT, RANGEE, REGLABLES,
                                                                  nombre=PIECES_HUIT_NOMBRE)),)),
    Service("tab5_maj_emplacements", (("payload", build_etats_tuiles({r: PIECES_HUIT[r] for r in (5, 6, 7)})),)),
)
CINQ_PIECES = (Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(PIECES, RANGEE, REGLABLES)),)),)
assert len(PIECES_HUIT) == PIECES_HUIT_NOMBRE and all(p.tuiles for p in PIECES_HUIT.values())
# Neuf clims (relecture de l'ADR-0066, 18/10/2026) : les huit pièces, chacune avec sa clim
# propre (ADR-0040, « Clim <pièce> », consigne 18 + R degrés), et la clim du blueprint ; la
# clim de l'Atelier (R = 7, consigne 25) est la neuvième de la liste, au-delà des huit pages
# du carrousel. En mode HA sur l'Atelier : « pieces-8-clim-atelier », la tuile − / + règle sa
# clim (25.0 °) ; « …-roue », le toucher de la température ouvre sa roue (son nom au moyeu) ;
# « …-clims », « Clims ▸ » déplié : les six dernières de la liste, elle marquée. Avant le
# correctif, la clim d'ici était celle du blueprint. `fermer` quitte le mode HA, oublie les
# clims des pièces 6 à 8 (pendant que les huit pièces existent), remet le climat des cinq
# pièces de la démo, puis la maison de la démo.
NEUF_CLIMS = HUIT_PIECES + (Service("tab5_maj_emplacements", (("payload", "".join(
    f"crp{r}|16|30|0.5|°C|chdfq|Clim {p.nom};p{r}|{19 + r}.4||1;cep{r}|{18 + r}.0|{19 + r}.4|cool|none|auto|stop;"
    for r, p in sorted(PIECES_HUIT.items()))),)),)
OUBLIER_NEUF_CLIMS = (Toucher(*BOUTON_HA), VERS_LA_GAUCHE, Service("tab5_maj_emplacements", (
    ("payload", "".join(f"p{r}|||0;" for r in range(len(PAGE_DE_LA_PIECE), PIECES_HUIT_NOMBRE))
     + build_climat_pieces(PIECES)),))) + CINQ_PIECES
# Les deux lots ensemble (ADR-0066, A et B) : après HUIT_PIECES, le Garage (pièce 6) reçoit
# les onze premiers ELEMENTS_COUPES (places coupées en deux et en quatre). Captures
# « pieces-8-…-garage-11-elements » : en mode HA (trois gestes vers la droite depuis le
# Salon, en rouleau) et sur sa page de la météo, que dessinent les cartes du mode HA : ses
# cases y paraissent aussi. `fermer` comme les autres « pieces-8-… » (CINQ_PIECES).
GARAGE_ONZE = {**PIECES_HUIT, 5: Piece(PIECES_HUIT[5].nom, dict(enumerate(ELEMENTS_COUPES[:11])))}
GARAGE_COUPE = (
    Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(GARAGE_ONZE, RANGEE, REGLABLES,
                                                                  nombre=PIECES_HUIT_NOMBRE)),)),
    Service("tab5_maj_emplacements", (("payload", build_etats_tuiles({5: GARAGE_ONZE[5]})),)),
)
assert PIECES_HUIT[5].climat is None, "le Garage n'a pas de climat à garder"
# Popup Maison, page suivante : un geste dans le corps (sur les lignes), arrêté au popup.
MAISON_PAGE_SUIVANTE = Glisser(1150, 400, 450, 400, dans_popup=True)

# Carrousel des clims (ADR-0038) : la démo n'a que la clim du blueprint (une page, ni
# pastilles ni glisse). Trois pages : deux clims de tuile sans l'option m au Bureau (pièce
# 3, page 1), T2 « Clim du bureau » en chauffage (toutes les capacités) et T3, que HA
# pousse sans nom (le titre est alors celui de la pièce) et qui n'a que Froid,
# Ventilation et Silence. Réglages et états (clés cr et ce, ADR-0027) après les
# définitions, comme le blueprint. `fermer` repousse celles de la démo : les deux tuiles
# redéfinies, la tablette oublie leurs clims (clim_tuile_oublier).
BUREAU_AVEC_CLIMS = {**PIECES, 3: Piece(PIECES[3].nom, {
    **PIECES[3].tuiles,
    2: Tuile("cli", "Clim du bureau", "clim", etat="heat", valeur="19.5"),
    3: Tuile("cli", "Clim de l'atelier", "clim", etat="off", valeur="17"),
})}
CLIMS_DE_TUILES = (
    Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(BUREAU_AVEC_CLIMS, RANGEE, REGLABLES)),)),
    Service("tab5_maj_emplacements", (("payload", build_etats_tuiles({3: BUREAU_AVEC_CLIMS[3]})
                                       + "cr32|16|30|0.5|°C|chdfebqsw|Clim du bureau;"
                                       + "ce32|20.5|19.5|heat|none|quiet|swing;"
                                       + "cr33|18|30|1|°C|cfq|;ce33|22|17|off|none|auto|stop;"),)),
)
# La clim « d'ici » de la tuile − / + (14/10/2026, discussion #278, décision d'Axel ; ADR-0040,
# mise à jour) : chaque pièce de la démo en mode HA, la zone − / + puis sa liste ouverte
# (appui long sur la valeur), avec trois maisons ; tools/rendu/planche_reglables.py met
# les captures sur une planche. Attendu :
#   - « clims-n », plusieurs clims : celle du blueprint, une tuile cli SANS l'option m dans
#     la Chambre d'amis (pièce 2 : « Clim de la chambre », sa clim) et la clim propre du
#     Bureau (pièce 3) ; Salon, Entrée et Jardin montrent celle du blueprint ;
#   - « clims-1 », une seule clim (celle du Bureau, la clim du blueprint déclarée absente
#     comme le ferait HA) : la même sur toutes les pièces ;
#   - « clims-0 », aucune (le Bureau perd aussi la sienne) : pas de ligne « Clim », la
#     zone montre le premier appareil de la liste.
# `fermer` referme la liste (un toucher hors du panneau, sur son capteur plein écran),
# quitte le mode HA, puis remet la maison de la démo : définitions et états de la Chambre
# d'amis (la tuile redéfinie oublie sa clim, clim_tuile_oublier ; sa tuile de la clim du
# blueprint reprend l'état de la dernière scène, sur laquelle s'ouvrent les écrans, sinon
# « roue-clim » marquerait un autre mode), clim du blueprint présente, climat des cinq
# pièces (le Bureau retrouve sa clim).
PIECE_TUILE_CLIM = 2
assert PIECES[PIECE_TUILE_CLIM].tuiles[2].type == "cli" and "m" in PIECES[PIECE_TUILE_CLIM].tuiles[2].options
CHAMBRE_AVEC_SA_CLIM = {**PIECES, PIECE_TUILE_CLIM: Piece(PIECES[PIECE_TUILE_CLIM].nom, {
    **PIECES[PIECE_TUILE_CLIM].tuiles,
    2: Tuile("cli", "Clim de la chambre", "clim", etat="cool", valeur="23.5"),
})}
_BUREAU = PIECES[PIECE_CLIMAT].climat
REGLABLES_MAISONS = {
    "clims-n": (
        Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(CHAMBRE_AVEC_SA_CLIM, RANGEE, REGLABLES)),)),
        Service("tab5_maj_emplacements", (("payload", build_etats_tuiles({2: CHAMBRE_AVEC_SA_CLIM[2]})
                                           + "cr22|16|30|0.5|°C|chdfq|Clim de la chambre;"
                                           + "ce22|21.0|23.5|cool|none|auto|stop;"),)),
    ),
    "clims-1": (Service("tab5_maj_zones", (("absentes", build_zones_absentes(frozenset({"clim"}))),)),),
    "clims-0": (Service("tab5_maj_zones", (("absentes", build_zones_absentes(frozenset({"clim"}))),)),
                Service("tab5_maj_emplacements",
                        (("payload", f"p{PIECE_CLIMAT}|{_BUREAU.temperature}|{_BUREAU.humidite}|0;"),))),
}
REGLABLES_MAISON_DE_LA_DEMO = (
    Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(PIECES, RANGEE, REGLABLES)),)),
    Service("tab5_maj_emplacements", (("payload", build_etats_tuiles({2: PIECES[2]}, SCENES[-1].clim)),)),
    Service("tab5_maj_zones", (("absentes", build_zones_absentes(frozenset())),)),
    Service("tab5_maj_emplacements", (("payload", build_climat_pieces(PIECES)),)),
)
# Toucher hors du panneau de la liste (reglables_liste.yaml : panneau à x 740-1260) : la
# liste se referme (capteur plein écran) sans rien choisir.
REGLABLES_LISTE_FERMER = Toucher(200, 300)


def ecrans_reglables_clims(pieces: dict) -> tuple:
    """« reglables-<maison>-piece-n » (la zone − / +) et « …-liste » (la liste ouverte),
    n = R + 1, pour chaque maison de REGLABLES_MAISONS et chaque pièce occupée."""
    ecrans = []
    for maison, preparer in REGLABLES_MAISONS.items():
        for r in sorted(pieces):
            if not pieces[r].tuiles:
                continue
            aller, retour = vers_la_piece(pieces, r)
            nom = f"reglables-{maison}-piece-{r + 1}"
            ecrans.append(Ecran(nom, preparer + aller, retour + REGLABLES_MAISON_DE_LA_DEMO))
            ecrans.append(Ecran(f"{nom}-liste", preparer + aller + (Long(*CONSIGNE_CLIM),),
                                (REGLABLES_LISTE_FERMER,) + retour + REGLABLES_MAISON_DE_LA_DEMO))
    return tuple(ecrans)


# L'accueil « Appareils » (ADR-0089) reprend le mode HA tel quel. Chaque écran a son jumeau du
# mode HA, à comparer au pixel près (JUMEAUX_DU_MODE_HA) ; seule la zone des températures, en
# haut à droite, y reste celle de l'accueil dans une pièce qui a les siennes.
JUMEAUX_DU_MODE_HA: dict[str, str] = {"accueil-appareils-piece": "accueil-ha-piece-1"}
PIECE_REGLABLE_HA = 2           # la seule que la maison « clims-n » change (tuile − / + à 21°)
CARTE_LAMPE_HA = (640, 572)     # troisième carte de la bande, « Lampe d'ambiance »
QUART_DE_CARTE_HA = (80, 505)   # à 20 éléments : premier quart de la première carte


def ecrans_comme_le_mode_ha(pieces: dict) -> tuple:
    ecrans = []

    def paire(nom: str, jumeau: str, preparer: tuple, aller: tuple, retour: tuple, remettre: tuple,
              dessus: tuple = (), fermer: tuple = ()) -> None:
        # Sans geste, la carte centrale est amenée sur le nom de la pièce.
        titre = () if aller else (_panneau(8),)
        ecrans.append(Ecran(nom, preparer + (ACCUEIL_APPAREILS,) + aller + titre + dessus,
                            fermer + ACCUEIL_METEO + retour + remettre))
        JUMEAUX_DU_MODE_HA[nom] = jumeau

    for n in NOMBRES_COUPES:
        paire(f"accueil-appareils-{n}-elements", f"accueil-ha-{n}-elements", salon_de(n), (), (), SALON_DE_LA_DEMO)
    for r in sorted(pieces):
        if r < 2 or not pieces[r].tuiles:
            continue  # Salon et Entrée : accueil-appareils-piece et -piece-2
        aller, retour = vers_la_piece(pieces, r)
        paire(f"accueil-appareils-piece-{r + 1}", f"accueil-ha-piece-{r + 1}", (), aller[1:], retour[1:], ())
        if r == PIECE_REGLABLE_HA:
            paire(f"accueil-appareils-reglables-piece-{r + 1}", f"reglables-clims-n-piece-{r + 1}",
                  REGLABLES_MAISONS["clims-n"], aller[1:], retour[1:], REGLABLES_MAISON_DE_LA_DEMO)
    for suite, preparer, carte, remettre in (("", (), CARTE_LAMPE_HA, ()),
                                             ("-20-elements", salon_de(20), QUART_DE_CARTE_HA, SALON_DE_LA_DEMO)):
        jumeau = f"accueil-ha-appui-long{suite}"
        ecrans.append(Ecran(jumeau, preparer + (Toucher(*BOUTON_HA), Long(*carte)),
                            (ROUE_FERMER, Toucher(*BOUTON_HA)) + remettre))
        paire(f"accueil-appareils-appui-long{suite}", jumeau, preparer, (), (), remettre,
              (Long(*carte),), (ROUE_FERMER,))
    return tuple(ecrans)


# Geste dans le popup, vers la gauche : la clim suivante. Il part du bas de la carte
# OPTIONS (verre vide sous ses boutons, x 857-1243 et y 631-687 à l'écran) et finit sur la
# carte TEMPÉRATURE, sous l'arc et ses boutons.
CARROUSEL_SUIVANTE = Glisser(1150, 668, 450, 668, dans_popup=True)


# Panneau Ok Nabu (lot 3, ADR-0041) : les définitions de la démo avec d'autres lignes pour
# lui (clés n…), puis leurs états. Les pièces, la rangée et la tuile − / + ne changent pas :
# l'écran garde leurs états. `fermer` repousse celui de la démo (l'écoute seule, NABU).
def _nabu(nabu) -> tuple:
    return (Service("tab5_maj_tuiles", (("payload", build_tuiles_payload(PIECES, RANGEE, REGLABLES, nabu)),)),
            Service("tab5_maj_emplacements", (("payload", build_etats_tuiles({}, None, None, nabu)),)))


NABU_DE_LA_DEMO = _nabu(NABU)[:1]
# Thème à la police de date la plus large (valeurs de 45 px, comme la date ; « 612 ppm » :
# 191 px en IBM Plex Serif 700 contre 188 en Nunito 800, celle de Relief doux, le défaut).
THEME_POLICE_LARGE = "Printed almanac"  # Almanach imprimé ; options en anglais (ADR-0070)
# Thème au cadre le plus serré : une gélule (rayon 45, bordure de 4 px).
THEME_CADRE_GELULE = "Capsule"
THEME_PAR_DEFAUT = "Soft relief"  # Relief doux


# Popup Musique (ADR-0050, lecteur_popup.yaml) : trois lecteurs choisis, le premier en
# pause (une position qui n'avance pas : la capture ne dépend pas de l'instant), toutes
# les commandes offertes, aléatoire actif, répétition de tout. Pas de pochette : le rendu
# ne télécharge rien (ImageMuette), la note de musique s'affiche. Format de
# packages/tab5_lecteur.yaml (script tab5_lecteur_pousser).
LECTEUR_LISTE = "Salon|speaker;Apple TV|tv;Freebox|receiver"
LECTEUR_EN_PAUSE = Service("tab5_maj_lecteur", (
    ("lecteurs", LECTEUR_LISTE),
    ("etat", "0|Salon|speaker|paused|Le vent du large|Les Marées|Carnets de voyage|Spotify|83|254|45|0|1|all|lsvmpnaro|"),
))
# Un lecteur éteint, hors de la liste (une tuile med) : « Lecteur éteint » et « Allumer ».
LECTEUR_ETEINT = Service("tab5_maj_lecteur", (
    ("lecteurs", LECTEUR_LISTE),
    ("etat", "-1|TV Samsung|tv|off" + "|" * 11 + "o|"),
))
# Après chaque capture : plus aucun lecteur, la barre « en lecture » s'en va et le cadre
# Ok Nabu revient pour les captures suivantes.
LECTEUR_AUCUN = Service("tab5_maj_lecteur", (("lecteurs", ""), ("etat", "")))
# Le voile autour de la carte (940 × 536 centrée) ferme le popup.
LECTEUR_VOILE = Toucher(60, 360)
# Lecteur compact de la zone à gauche de l'horloge (ADR-0051, lot 2) : le blueprint le met
# au départ (clé « gauche » de tab5_maj_emplacements, il s'affiche tout de suite) ;
# ZONE_VOCAL remet le vocal au départ et le cycle par défaut d'un blueprint d'avant.
ZONE_LECTEUR = Service("tab5_maj_emplacements", (("payload", "gauche|lecteur|vocal|graphique|lecteur;"),))
ZONE_VOCAL = Service("tab5_maj_emplacements", (("payload", "gauche|vocal|graphique;"),))
# Le lecteur de la démo allumé, rien en lecture : « Rien en lecture » et ses commandes.
LECTEUR_INACTIF = Service("tab5_maj_lecteur", (
    ("lecteurs", LECTEUR_LISTE),
    ("etat", "0|Salon|speaker|idle" + "|" * 7 + "45|0|0|off|lsvmpnaro|"),
))


# Musique de toute la maison (ADR-0067, musique_calques.yaml) : au format de
# packages/tab5_musique.yaml. Avec Music Assistant, six lecteurs : le salon montré mène un
# groupe avec la cuisine (muette), la chambre en pause, le bureau allumé, la TV éteinte,
# l'Apple TV indisponible ; douze titres dans la file, le suivant connu.
MUSIQUE_PIECES_MA = Service("tab5_maj_musique_pieces", (
    ("pieces", "Salon|e|j|45|0|0|vmogst|Le vent du large — Les Marées;"
               "Cuisine|e|j|30|1|0|vmgt|Le vent du large — Les Marées;"
               "Chambre|e|p|20|0|-1|vmgst|Sous la pluie — Clara Lune;"
               "Bureau|a|r|60|0|-1|vmgst|;"
               "TV Samsung|t|e||0|-1|o|;"
               "Apple TV|t|i||0|-1|vmot|"),
    ("contexte", "1|0|12|Sous la pluie — Clara Lune"),
))
# La plus petite installation à plusieurs lecteurs, sans Music Assistant : trois lecteurs de
# « Tab5 · music players », aucun groupe, ni transfert ni bibliothèque.
MUSIQUE_PIECES_SANS_MA = Service("tab5_maj_musique_pieces", (
    ("pieces", "Salon|e|j|45|0|-1|vmos|Le vent du large — Les Marées;Apple TV|t|r|30|0|-1|vmo|;Freebox|x|e||0|-1|o|"),
    ("contexte", "0|0|0|"),
))
# Après chaque capture : plus aucune pièce, le popup retrouve sa page unique.
MUSIQUE_PIECES_AUCUNE = Service("tab5_maj_musique_pieces", (("pieces", ""), ("contexte", "0|-1|0|")))
# Une page de favoris, un élément de chaque genre (pochettes demandées : le rendu ne
# télécharge rien, l'icône du genre reste), une page suivante.
MUSIQUE_FAVORIS = Service("tab5_maj_musique_liste", (
    ("contexte", "fav|Favoris|0|1|0"),
    ("elements", "Carnets de voyage|Les Marées|a|library://album/12|http://192.0.2.10:8095/imageproxy/a1?size=160&fmt=png;"
                 "Les Marées|Artiste|r|library://artist/3|;"
                 "Chill du soir|12 titres|p|library://playlist/4|;"
                 "FIP|Radio France|d|library://radio/2|https://upload.wikimedia.org/fip.png;"
                 "Science ouverte|Podcast|o|library://podcast/3|;"
                 "Le vent du large|Les Marées|t|library://track/7|;"
                 "Épisode 12 : la mer|Science ouverte|o|library://podcast_episode/40|;"
                 "Le Petit Prince|Livre audio|l|library://audiobook/1|;"
                 "Jazz du dimanche|Playlist|p|ytmusic://playlist/PLx|;"
                 "Radio Nova|Radio|d|library://radio/5|"),
))
# Page Playlists avec Music Assistant (ADR-0068, 10/11/2026) : la réponse à « parcourir »
# pl|f|0, au format de packages/tab5_musique.yaml (vue plf, playlists favorites). Huit
# playlists, pochettes demandées (le rendu ne télécharge rien : l'icône playlist reste), une
# 2e ligne vide (Music Assistant n'en donne pas : « Playlist »), deux noms longs sur deux
# lignes, une page suivante.
MUSIQUE_PLAYLISTS_MA = Service("tab5_maj_musique_liste", (
    ("contexte", "plf|Playlists favorites|0|1|0"),
    ("elements", "Chill du soir||p|ytmusic://playlist/PLchill|https://lh3.googleusercontent.com/a=w160-h160;"
                 "Jazz du dimanche||p|ytmusic://playlist/PLjazz|https://lh3.googleusercontent.com/b=w160-h160;"
                 "Rock des années 80||p|ytmusic://playlist/PLrock|;"
                 "Les grands classiques de la chanson française||p|ytmusic://playlist/PLchanson|;"
                 "Réveil en douceur||p|ytmusic://playlist/PLreveil|;"
                 "Cuisine en musique|Axel|p|library://playlist/4|;"
                 "Mes titres préférés de l'été dernier||p|ytmusic://playlist/LM|;"
                 "Focus||p|ytmusic://playlist/PLfocus|"),
))
# Les sources d'une pièce (sa roue → Source), avec le bouton retour.
MUSIQUE_SOURCES = Service("tab5_maj_musique_liste", (
    ("contexte", "src|Salon · sources|0|0|1"),
    ("elements", "Music Assistant||s|0|;HDMI 1||s|1|;Bluetooth||s|2|;Optique||s|3|"),
))
# Page suivante : un glissement vers la gauche dans la rangée vide entre les deux rangées de
# cartes de la page Pièces (y 410..422 de l'écran du Tab5), sur la pochette de la page
# Lecture : rien de touchable, le geste remonte au popup (tab5_pages.cpp).
MUSIQUE_PAGE_SUIVANTE = Glisser(560, 416, 240, 416, dans_popup=True)
# Page précédente : le même glissement vers la droite.
MUSIQUE_PAGE_PRECEDENTE = Glisser(240, 416, 560, 416, dans_popup=True)
# Icône de la première carte de la page Pièces (le salon, le lecteur montré) : la carte en
# (24, 128) de la carte du lecteur (940 × 536, centrée en 170, 92), l'icône à (14, 14).
MUSIQUE_SALON_ICONE = (226, 252)
# Sa roue : Source, Muet, Séparer (le lecteur montré n'a pas « Musique ici »). Sur une
# autre carte, tools/rendu/vers_carte.py la recalcule autour de la même ancre de la carte.
MUSIQUE_ROUE_SALON = 3
MUSIQUE_SOURCE = Toucher(*roue_centres(*MUSIQUE_SALON_ICONE, MUSIQUE_ROUE_SALON)[0])
# Playlists favorites du popup Musique (ADR-0068) : la clé « playlists|nom|… » que le
# blueprint pousse avec tous les états (les noms seuls, aucun lien), et la liste vide. Six
# noms : deux colonnes ; le dernier, long, coupé avec « … ».
PLAYLISTS = Service("tab5_maj_emplacements", (
    ("payload", "playlists|Jazz du dimanche|Rock des années 80|Cuisine en musique|Chill du soir|"
                "Réveil en douceur|Les grands classiques de la chanson française;"),))
PLAYLISTS_AUCUNE = Service("tab5_maj_emplacements", (("payload", "playlists|;"),))
# Page « Playlists » (sans Music Assistant, la grille des noms du blueprint depuis le
# 10/11/2026) : un glissement vers la gauche parti du milieu de la pochette (rien
# n'y est touchable ; le geste remonte au popup, tab5_pages.cpp). Parti de x 540, ramené
# sur la 7B (vers_carte.py) il tombait à x 433, hors de la pochette (427) : la page ne
# changeait pas (capture « doublon » du rendu 1024×600, 18/10/2026).
PLAYLISTS_PAGE = Glisser(470, 346, 150, 346, dans_popup=True)


# Capteurs suivis (ADR-0054, suivi_popup.yaml et suivi_zone.yaml) : quatre capteurs au
# format de packages/tab5_suivi.yaml (script tab5_suivi_pousser) — un cours en hausse
# du jour (change_pct), une température en baisse sur 24 h (écart, deux heures sans
# mesure), une puissance et un indice en baisse du jour. 24 moyennes horaires puis la
# valeur actuelle, ramenées de 0 à 100. Noms d'exemple, aucune entité.
def _suivi_points(*valeurs) -> str:
    return ",".join("" if v is None else str(v) for v in valeurs)


SUIVI_DONNEES = Service("tab5_maj_suivi", (("payload", ";".join((
    "Cours ACME|182.4|USD|2.05|p|" + _suivi_points(12, 8, 0, 6, 15, 22, 18, 25, 31, 28, 40, 46, 43, 52, 60, 57,
                                                    66, 71, 68, 77, 83, 80, 90, 94, 100),
    "Serre|21.4|°C|-1.5|a|" + _suivi_points(95, 100, 92, 85, None, None, 70, 61, 55, 48, 40, 36, 30, 34, 41,
                                             47, 52, 44, 35, 27, 18, 12, 6, 2, 0),
    "Consommation de la maison|612|W|148|a|" + _suivi_points(10, 8, 5, 4, 0, 3, 12, 35, 60, 42, 30, 28, 33,
                                                              45, 38, 30, 41, 58, 80, 100, 74, 52, 31, 22, 37),
    "Indice|7803.33|pts|-0.95|p|" + _suivi_points(70, 74, 79, 85, 100, 96, 90, 83, 80, 76, 71, 68, 72, 66, 59,
                                                  55, 48, 52, 44, 38, 31, 25, 18, 9, 0),
))),))
# La zone à gauche de l'horloge au départ sur le capteur (clé « gauche »).
ZONE_CAPTEUR = Service("tab5_maj_emplacements", (("payload", "gauche|capteur|vocal|graphique|lecteur|capteur;"),))


# Réfrigérateurs et congélateurs (ADR-0055, froid_popup.yaml) : au format de
# packages/tab5_froid.yaml (script tab5_froid_calculer), date figée des captures (mardi
# 16 juin 2026, 07:45 à Paris). Un réfrigérateur au niveau grave, porte mal fermée depuis
# 07:12 (la courbe monte la dernière heure), dont le dernier incident date d'hier 18:40
# (coup de chaud de 42 min, 8.7 °C au plus), et un congélateur conforme. Noms d'exemple,
# aucune entité.
def _froid_points(*valeurs) -> str:
    return ",".join("" if v is None else f"{v:.1f}" for v in valeurs)


FROID_FRIGO = ("Frigo cuisine|f|9.1|2|porte|1781586720|2.8|9.4|0|5|"
               + _froid_points(3.4, 3.6, 3.9, 3.7, 3.5, 3.3, 3.2, 3.6, 4.1, 4.4, 3.9, 3.6, 3.4, 3.3, 3.5,
                               3.8, 3.6, 3.2, 3.0, 2.8, None, 3.1, 3.4, 6.2, 9.1)
               + "|chaud|1781541600|42|8.7")
FROID_CONGELATEUR = ("Congélateur garage|c|-19.4|0|ok|0|-21.0|-17.6||-18|"
                     + _froid_points(-19.8, -20.1, -20.4, -20.6, -20.2, -19.7, -19.2, -18.6, -17.9, -18.4,
                                     -19.1, -19.6, -20.0, -20.3, -20.5, -20.1, -19.8, -19.5, -19.2, -19.0,
                                     -19.3, -19.6, -19.5, -19.4, -19.4)
                     + "||0|0|")
FROID_DONNEES = Service("tab5_maj_froid", (("payload", FROID_FRIGO + ";" + FROID_CONGELATEUR),))
# Remise après la capture : plus rien au niveau grave, l'icône de l'horloge s'éteint et
# les écrans suivants restent identiques à leurs références.
FROID_CONFORME = Service("tab5_maj_froid", (("payload", FROID_CONGELATEUR),))

# Serveur IA (ADR-0059, serveur_ia_popup.yaml) : au format de packages/tab5_serveur_ia.yaml.
# La courbe des tokens/s est gardée par la tablette, un point par poussée : 24 poussées
# la remplissent toute (les points des scènes d'avant n'y sont plus), deux salves de
# génération séparées par des temps morts, la dernière valeur celle du serveur. Puis un
# serveur hors ligne (« — » partout, « Hors ligne ») et aucun capteur choisi. Remise :
# le serveur de la dernière scène, comme après les scènes (la roue de navigation propose
# le popup dans les écrans suivants comme dans ceux d'avant).
SERVEUR_IA = SERVEUR_IA_SCENES[SCENES[0].nom]
SERVEUR_IA_COURBE = tuple(
    Service("tab5_maj_serveur_ia", (("payload", build_serveur_ia_payload({**SERVEUR_IA, "tps": f"{v:.1f}"})),),
            apres=0.05)
    for v in (0, 0, 12.5, 38.2, 41.7, 43.1, 42.4, 40.9, 0, 0, 0, 35.6, 44.8, 45.3, 44.1, 43.7, 42.9, 18.2, 0, 0,
              27.4, 41.1, 42.6, 42.7))
SERVEUR_IA_HORS_LIGNE = Service("tab5_maj_serveur_ia", (("payload", build_serveur_ia_payload(
    {"nom": "PC bureau", "etat": "0", "vram_total": "16.0"})),))
SERVEUR_IA_AUCUN = Service("tab5_maj_serveur_ia", (("payload", build_serveur_ia_payload(None)),))
# Boutons d'action (ADR-0060) : le serveur de la courbe, décharger et redémarrer actifs,
# réveiller grisé (il est en ligne). Le bouton le plus à droite, « Redémarrer », est posé
# contre le bord droit du bandeau (x 39 à 1241, y 87 à 163 à l'écran ; 200 px et plus de
# large) : un toucher en (1150, 125) le prend dans toutes les langues et arme
# « Confirmer ? » (rien n'est envoyé au premier tap).
SERVEUR_IA_ACTIONS = Service("tab5_maj_serveur_ia", (("payload", build_serveur_ia_payload(
    {**SERVEUR_IA, "actions": "decharger,-reveiller,redemarrer"})),))
SERVEUR_IA_REDEMARRER = Toucher(1150, 125)
SERVEUR_IA_REMISE = Service("tab5_maj_serveur_ia", (("payload", build_serveur_ia_payload(
    SERVEUR_IA_SCENES[SCENES[-1].nom])),))

# Télécommandes du popup (ADR-0056) : la clé « telecommandes|écran|nom|… » que le blueprint
# pousse avec tous les états (celles de l'auteur, sans identifiant), et la liste vide.
TELECOMMANDES_TV_D_ABORD = Service("tab5_maj_emplacements", (
    ("payload", "telecommandes|tv|TV Samsung|boitier|Apple TV|boitier|Freebox Player;"),))
TELECOMMANDES_BOITIER_D_ABORD = Service("tab5_maj_emplacements", (
    ("payload", "telecommandes|boitier|Apple TV|tv|TV Samsung|boitier|Freebox Player;"),))
TELECOMMANDES_AUCUNE = Service("tab5_maj_emplacements", (("payload", "telecommandes|;"),))


# Popup Météo (ADR-0043, meteo_popup.yaml) : une journée qui change (soleil le matin,
# orage l'après-midi, éclaircies le soir), de 07:00 (l'heure figée, 07:45 : la colonne
# de l'heure en cours) à 21:00, dix jours contrastés, une pluie dans l'heure qui monte
# puis retombe. Le rendu pousse ces données lui-même ; `fermer` remet celles de la
# scène 3 (la dernière jouée avant les écrans) : l'accueil les montre aussi. Le retour
# à l'accueil (« Aller à l'écran » → Accueil) referme le popup.
_METEO_HEURES = (
    ("partlycloudy", 14.2, 0.0), ("sunny", 15.8, 0.0), ("sunny", 17.9, 0.0), ("sunny", 20.1, 0.0),
    ("partlycloudy", 22.4, 0.0), ("partlycloudy", 23.6, 0.0), ("cloudy", 24.1, 0.0), ("rainy", 22.0, 1.2),
    ("pouring", 19.4, 4.6), ("lightning-rainy", 18.2, 8.8), ("rainy", 17.5, 2.1), ("cloudy", 17.1, 0.3),
    ("partlycloudy", 16.4, 0.0), ("partlycloudy", 15.2, 0.0), ("clear-night", 14.0, 0.0),
)
_METEO_JOURS = (
    ("lightning-rainy", 12.1, 24.3), ("sunny", 14.0, 27.5), ("sunny", 16.2, 30.1), ("partlycloudy", 15.4, 26.0),
    ("rainy", 12.8, 19.6), ("pouring", 10.9, 16.2), ("cloudy", 9.5, 17.8), ("partlycloudy", 11.0, 21.4),
    ("sunny", 13.3, 24.9), ("windy", 12.0, 20.5), ("fog", 8.7, 15.1), ("snowy-rainy", 1.4, 6.2),
    ("partlycloudy", 7.9, 14.8), ("sunny", 10.1, 19.0), ("hail", 9.2, 13.5),
)


def _payloads_heures(sans: tuple[int, ...] = ()) -> tuple[str, ...]:
    """Les trois envois des quinze heures ; `sans` : heures à la température inconnue."""
    heures = [HeureForecast(i, f"{7 + i:02d}:00", c, "" if i in sans else t, p)
              for i, (c, t, p) in enumerate(_METEO_HEURES)]
    return tuple(build_heures_bulk_payload(heures[d:d + 5]) for d in (0, 5, 10))


def _payload_jours(sans_min: tuple[int, ...] = (), sans_max: tuple[int, ...] = ()) -> str:
    """L'envoi des quinze jours ; `sans_min`, `sans_max` : jours à la température inconnue."""
    jours = []
    for i, (c, tmin, tmax) in enumerate(_METEO_JOURS):
        semaine = (MOMENT_DES_CAPTURES + _dt.timedelta(days=i)).weekday()
        jours.append(JourForecast(i, "Auj" if i == 0 else JOURS_FR[(semaine + 1) % 7], c,
                                  "" if i in sans_min else tmin, "" if i in sans_max else tmax,
                                  semaine >= 5, semaine == 6))
    return build_jours_bulk_payload(jours)


_METEO_HEURES_PAYLOADS = _payloads_heures()
_METEO_JOURS_PAYLOAD = _payload_jours()
_METEO_PLUIE_1H = ("Temps sec", "Temps sec", "Pluie faible", "Pluie modérée", "Pluie forte", "Pluie très forte",
                   "Pluie modérée", "Pluie faible", "Temps sec")
# Styles météo (ADR-0088) : les mêmes heures, avec vent, rafale, direction, nuages (total,
# bas, moyens, hauts) et lumière, inventés ; puis la couverture totale seule (une source
# sans étages), et enfin rien de plus (le payload d'avant).
_METEO_CIEL = (
    (8, 14, 90, 45, 45, 20, 35, 180), (8, 15, 95, 15, 5, 5, 15, 360), (9, 16, 110, 10, 0, 0, 10, 520),
    (10, 18, 130, 10, 5, 0, 10, 660), (11, 21, 160, 35, 30, 20, 30, 700), (12, 24, 190, 50, 35, 40, 50, 690),
    (15, 30, 215, 85, 60, 70, 85, 480), (22, 41, 235, 95, 90, 85, 75, 260), (28, 55, 250, 100, 100, 95, 80, 150),
    (31, 68, 270, 100, 100, 100, 85, 110), (24, 46, 290, 95, 90, 80, 70, 190), (18, 33, 295, 80, 75, 60, 55, 230),
    (14, 26, 300, 50, 40, 25, 45, 200), (11, 20, 305, 40, 30, 15, 40, 90), (9, 16, 310, 10, 5, 0, 10, 0),
)


def _heures_avec_ciel(ciel, soleil=None) -> tuple:
    return tuple(Service("tab5_maj_previsions_heures_bulk", (("payload", build_heures_bulk_payload([
        HeureForecast(i, f"{7 + i:02d}:00", c, t, p, ciel(i)) for i, (c, t, p) in enumerate(_METEO_HEURES)][d:d + 5],
        soleil if d == 0 else None)),))
        for d in (0, 5, 10))


METEO_CIEL = _heures_avec_ciel(lambda i: _METEO_CIEL[i])
METEO_CIEL_TOTAL = _heures_avec_ciel(lambda i: _METEO_CIEL[i][:4] + (None,) * 4)
# Les cartes des jours en « Nuages » (30/12/2026), inventées : orage, soleil, neige, brouillard et
# pluie, puis deux jours sans nuages par étage (la bande unique), la fin du dernier jour connu et une
# semaine de plus ; ensuite les mêmes jours sans étages, et enfin rien de plus (le payload d'avant).
_JOURS_CIEL = (
    ("lightning-rainy", 12.1, 24.3, (28, 200, 14.0, "--789999", "--368998", "--135886", "--000342")),
    ("sunny", 14.0, 27.5, (8, 90, 0.0, "11000112", "00000000", "00000000", "00000000")),
    ("snowy", -3.0, 1.2, (14, 30, 9.0, "99999999", "99999999", "89999998", "11223210")),
    ("fog", 2.4, 8.1, (3, 120, 0.0, "0000----", "0000----", "9999----", "00000000")),
    ("pouring", 7.0, 11.8, (36, 270, 32.0, "88999999", "78999988", "68999987", "01344431")),
    ("partlycloudy", 5.2, 13.0, (12, 300, 0.0, *["-" * 8] * 3, "00000000")),
    ("lightning-rainy", 9.0, 21.0, (22, 210, 16.0, *["-" * 8] * 3, "22222222")),
    ("cloudy", 8.0, 14.0, (15, 240, 1.0, *["-" * 8] * 3, "01010101")),
    ("snowy-rainy", 0.4, 4.0, (None, None, 5.0, *["-" * 8] * 3, "11111111")),
    ("sunny", 1.0, 9.0, (9, 40, None, *["-" * 8] * 4)),
)


# Températures heure par heure (de, à) : le premier jour commence à 8 h, le cinquième s'arrête à
# 11 h ; après, rien : la courbe continue en pointillé.
_JOURS_HEURES = ((8, 24), (0, 24), (0, 24), (0, 24), (0, 11))


def _jours_avec_ciel(ciel) -> Service:
    jours = [MOMENT_DES_CAPTURES + _dt.timedelta(days=i) for i in range(len(_JOURS_CIEL))]
    return Service("tab5_maj_previsions_jours_bulk", (("payload", build_jours_bulk_payload([
        JourForecast(i, "Auj" if i == 0 else JOURS_FR[(j.weekday() + 1) % 7], c, tmin, tmax, j.weekday() >= 5,
                     j.weekday() == 6, ciel=ciel(i, plus))
        for i, (j, (c, tmin, tmax, plus)) in enumerate(zip(jours, _JOURS_CIEL))])),))


METEO_JOURS_CIEL = _jours_avec_ciel(
    lambda i, plus: (*plus, *([temperatures_jour(*_JOURS_CIEL[i][1:3], *_JOURS_HEURES[i])] if i < len(_JOURS_HEURES) else [])))
METEO_JOURS_SANS_ETAGES = _jours_avec_ciel(lambda i, plus: (*plus[:3], *["-" * 8] * 3, plus[6]))
METEO_JOURS_D_AVANT = _jours_avec_ciel(lambda i, plus: ())
# Style « Ciel dessiné » (ADR-0091) : avec le soleil ; sans rien de plus que le payload
# d'avant ; et une nuit de neige (heures décalées de 12 h, 16 degrés de moins).
METEO_SOLEIL = _heures_avec_ciel(lambda i: _METEO_CIEL[i], SOLEIL_DEMO)
METEO_SOLEIL_TOTAL = _heures_avec_ciel(lambda i: _METEO_CIEL[i][:4] + (None,) * 4, SOLEIL_DEMO)
METEO_SANS_SOLEIL = _heures_avec_ciel(lambda i: (), "")
_NEIGE = {"rainy": "snowy", "pouring": "snowy", "lightning-rainy": "snowy", "clear": "clear-night", "sunny": "clear-night"}
METEO_NEIGE = tuple(Service("tab5_maj_previsions_heures_bulk", (("payload", build_heures_bulk_payload([
    HeureForecast(i, f"{(19 + i) % 24:02d}:00", _NEIGE.get(c, c), round(t - 16, 1), p, _METEO_CIEL[i][:7] + (0,))
    for i, (c, t, p) in enumerate(_METEO_HEURES)][d:d + 5], "08:30|17:00|23" if d == 0 else None)),)) for d in (0, 5, 10))
METEO_DONNEES = (
    Service("tab5_maj_meteo_actuelle", (("condition", "partlycloudy"), ("temperature", "15.3"), ("humidite", "72"))),
    Service("tab5_maj_probabilites", (("uv", "6"), ("gel", "0"), ("neige", "0"))),
    *(Service("tab5_maj_previsions_heures_bulk", (("payload", p),)) for p in _METEO_HEURES_PAYLOADS),
    Service("tab5_maj_previsions_jours_bulk", (("payload", _METEO_JOURS_PAYLOAD),)),
    Service("tab5_maj_pluie_1h_bulk", (("payload", build_pluie_1h_bulk_payload(_METEO_PLUIE_1H)),)),
    Service("tab5_maj_alerte_meteo_france",
            (("payload", build_alerte_payload(phrase_pluie=code_pluie(1, 10), **SCENES[2].alerte)),)),
)
# Des températures que la source ne donne pas (champ vide, comme tab5_push.yaml) : la première
# heure, deux au milieu et la dernière, sans point sur la courbe ; un jour sans minimale, un
# sans maximale, un sans les deux, sans barre. Le reste vient de METEO_DONNEES.
METEO_INCONNUES = (
    *(Service("tab5_maj_previsions_heures_bulk", (("payload", p),)) for p in _payloads_heures(sans=(0, 5, 6, 14))),
    Service("tab5_maj_previsions_jours_bulk",
            (("payload", _payload_jours(sans_min=(1, 4), sans_max=(3, 4))),)),
)
_S3 = SCENES[2]
METEO_SCENE_3 = (
    Service("tab5_maj_meteo_actuelle", (("condition", _S3.meteo_condition), ("temperature", str(_S3.meteo_temperature)),
                                        ("humidite", str(_S3.meteo_humidite)))),
    Service("tab5_maj_probabilites", tuple((k, str(v)) for k, v in _S3.probabilites.items())),
    *(Service("tab5_maj_previsions_heures_bulk", (("payload", build_heures_bulk_payload(_S3.heures[d:d + 5])),))
      for d in (0, 5, 10)),
    Service("tab5_maj_previsions_jours_bulk", (("payload", build_jours_bulk_payload(_S3.jours)),)),
    Service("tab5_maj_pluie_1h_bulk", (("payload", build_pluie_1h_bulk_payload(_S3.pluie_1h)),)),
    Service("tab5_maj_alerte_meteo_france", (("payload", VIGILANCE_SCENE_3),)),
)
STYLE_NUAGES = Choisir("Tab5 Style météo", "Clouds")
STYLE_CIEL = Choisir("Tab5 Style météo", "Painted sky")
STYLE_CLASSIQUE = Choisir("Tab5 Style météo", "Classic")
# Retour de la météo après SANS_METEO (accueil-appareils-sans-meteo).
AVEC_METEO = (Service("tab5_maj_zones", (("absentes", build_zones_absentes(frozenset())),)),) + METEO_SCENE_3
# Noms des pages en bas (pages_onglet.yaml) et un geste dans le popup, vers la gauche (page
# suivante), parti de la carte des heures, sous ses barres de pluie (elle finit à y 610).
METEO_PAGES = {"jour": (433, ONGLETS_CENTRE_Y), "jours": (589, ONGLETS_CENTRE_Y),
               "details": (723, ONGLETS_CENTRE_Y), "normale": (859, ONGLETS_CENTRE_Y)}
# Page « Normale » (ADR-0087) : les vraies normales de Biarritz du 22/11/2026 (la démo les
# pousse à chaque scène) ; sans normales (payload vide), ni page ni onglet.
METEO_NORMALE = Service("tab5_maj_normale", (("payload", build_normale_payload(NORMALE_BIARRITZ)),))
METEO_SANS_NORMALE = Service("tab5_maj_normale", (("payload", build_normale_payload(None)),))
# L'heure de 16 h sur le ciel dessiné (dixième colonne sur quinze, zone x 57, large de 1166).
CIEL_HEURE_9 = Toucher(795, 500)
METEO_GLISSER = Glisser(1100, 590, 500, 590, dans_popup=True)
# En « Ciel dessiné », le doigt posé sur le ciel choisit une heure : glisser sur la carte du haut.
METEO_GLISSER_HAUT = Glisser(1100, 160, 500, 160, dans_popup=True)

# Popup Caméras (ADR-0049, ADR-0057, cameras_popup.yaml) : la liste que le blueprint
# renverrait à l'événement esphome.tab5_cameras (« nom|image|pièce|depuis »), poussée avant
# l'ouverture. Le rendu ne télécharge rien : le bouchon de tab5_cameras_charge.cpp (hors
# ESP_PLATFORM) rend une mire calculée, une teinte par caméra. Sept caméras, trois pièces
# et une sans pièce (« Autres ») ; l'abri est hors ligne depuis 06:58 (captures à 07:45).
CAMERAS_DONNEES = Service("tab5_maj_cameras", (
    ("adresse", "http://homeassistant.local:8123"),
    ("cameras", ";".join((
        "Portail|/api/camera_proxy/camera.portail?token=a|Entrée|",
        "Porte d'entrée|/api/camera_proxy/camera.porte?token=b|Entrée|",
        "Terrasse|/api/camera_proxy/camera.terrasse?token=c|Jardin|",
        "Potager|/api/camera_proxy/camera.potager?token=d|Jardin|",
        f"Abri de jardin|/api/camera_proxy/camera.abri?token=e|Jardin|{_epoch(2026, 6, 16, 6, 58)}",
        "Garage|/api/camera_proxy/camera.garage?token=f|Garage|",
        "Couloir|/api/camera_proxy/camera.couloir?token=g||",
    ))),
))
# Puces de la colonne des pièces (x 16 à 254 de la carte, 56 px de haut, 8 d'écart, à
# partir de y 72 ; carte à (15, 15) de l'écran) : 0 « Toutes », 1 Entrée, 2 Jardin…
def _camera_puce(n: int) -> Toucher:
    return Toucher(15 + 16 + 119, 15 + 72 + n * 64 + 28)


# Balayage vers la gauche sur le cadre : page suivante de la mosaïque, ou caméra suivante
# de la pièce en grand.
CAMERAS_SUIVANTE = Glisser(1100, 360, 500, 360, dans_popup=True)
CAMERAS_PRECEDENTE = Glisser(500, 360, 1100, 360, dans_popup=True)


# Cases de la mosaïque (lot 2, cameras_vignette.yaml) : le contenu du cadre (x 270 + 2 de
# bordure, y 72 + 2, dans la carte à (15, 15)) en cases de 476 × 266, 8 px d'écart. Centre
# de la case k pour `n` caméras sur la page (2 : au milieu ; 3 : la 3e centrée en bas).
def _camera_vignette(k: int, n: int = 4) -> Toucher:
    x0, y0 = 15 + 270 + 2, 15 + 72 + 2
    x, y = (k % 2) * 484, (k // 2) * 274
    if n == 2:
        y = 137
    elif n == 3 and k == 2:
        x = 242
    return Toucher(x0 + x + 238, y0 + y + 133)


# Tap sur l'image en grand : retour à la mosaïque.
CAMERAS_MOSAIQUE = Toucher(15 + 270 + 482, 15 + 72 + 272)


def _historique(cle: str, vue: str, exterieur: bool = False) -> Service:
    """Ce que pousserait script.tab5_historique (tools/demo/scenarios.py)."""
    return Service("tab5_maj_historique", tuple(build_historique(cle, vue, MOMENT_DES_CAPTURES, exterieur).items()))


# ---------------------------------------------------------------------------
# Arcade : sélecteur et consoles. Menus centrés en x = 640 (360 pour Neon Apron).
# ---------------------------------------------------------------------------

CARTES = {
    "fil-dor": (169, 258), "arcanoide": (483, 258), "neon-apron": (797, 258),
    "coureur-dor": (1111, 258), "go": (169, 528), "trial-poursuite": (483, 528),
    "dames": (797, 528), "roi-noir": (1111, 528),
}


def _menu(y: int, x: int = 640) -> Toucher:
    return Toucher(x, y, apres=0.8)


def _arcade(jeu: str, *etapes) -> tuple:
    """Accueil → sélecteur Arcade (tap du bouton manette, « auto ») → console `jeu` → étapes."""
    return (Toucher(*BOUTON_TV, apres=1.0), Toucher(*CARTES[jeu], apres=1.2)) + etapes


def _jeu(nom: str, jeu: str, etapes: tuple = (), fermer: tuple = (), portrait: bool = False,
         stable: bool = True) -> Ecran:
    return Ecran(f"jeu-{jeu}" + (f"-{nom}" if nom else ""), _arcade(jeu, *etapes), fermer,
                 portrait=portrait, stable=stable)


# Parties : chaque partie lancée est ABANDONNÉE avant le retour à l'accueil. Laissée
# en cours, elle serait sauvegardée (NVS) et ajouterait une ligne « Reprendre » aux
# menus de Go et du Roi Noir, décalant tous les appuis suivants.
FIL_DOR_PARTIE = (_menu(181),)
FIL_DOR_PAUSE = FIL_DOR_PARTIE + (_menu(24),)
FIL_DOR_ABANDON = (_menu(317),)
FIL_DOR_HUB = (_menu(589),)

ARCANOIDE_PARTIE = (_menu(181),)

NEON_PARTIE = (_menu(442, 360),)
NEON_PAUSE = NEON_PARTIE + (_menu(70, 360),)
NEON_ABANDON = (_menu(634, 360),)
NEON_HUB = (_menu(634, 360),)

COUREUR_PARTIE = (_menu(227),)
COUREUR_PAUSE = COUREUR_PARTIE + (_menu(24),)
COUREUR_QUITTER = (_menu(507),)
COUREUR_HUB = (_menu(367),)

GO_PARTIE = (_menu(180), _menu(550), Toucher(483, 390, apres=0.8))   # pierre fantôme au tengen
GO_MENU = (Toucher(1187, 665, apres=0.8),)
GO_ABANDON = (_menu(328),)
GO_APRES_SCORE = (Toucher(832, 535, apres=0.8),)

TRIAL_PLATEAU = (_menu(272), Toucher(944, 546, apres=1.2))
TRIAL_MENU = (Toucher(1205, 24, apres=0.8),)
TRIAL_ABANDON = (_menu(488),)
TRIAL_CONFIRMER = (Toucher(460, 418, apres=0.8),)

DAMES_PARTIE = (_menu(195), _menu(515), Toucher(266, 480, apres=0.8))  # pion choisi, coups montrés
DAMES_ABANDON = (Toucher(1125, 366, apres=0.8),)
DAMES_HUB = (_menu(275),)

ROI_PARTIE = (_menu(241), _menu(521), Toucher(401, 593, apres=0.8))   # pion e2 choisi
ROI_MENU = (Toucher(1164, 666, apres=0.8),)
ROI_ABANDON = (_menu(451),)
ROI_RETOUR = (_menu(311),)


ECRANS: tuple[Ecran, ...] = (
    # --- Écran principal : variantes -----------------------------------------------
    # Mode météo. Avec les pièces (ADR-0023), chaque page montre aussi, dans les épaules
    # de ses tuiles, les appareils de sa pièce (tools/demo/scenarios.py, PIECES).
    Ecran("accueil-previsions-jours-2", (VERS_LA_GAUCHE,), (VERS_LA_DROITE,)),
    Ecran("accueil-previsions-jours-3", (VERS_LA_GAUCHE, VERS_LA_GAUCHE), (VERS_LA_DROITE, VERS_LA_DROITE)),
    Ecran("accueil-previsions-heures-1", (VERS_LA_DROITE,), (VERS_LA_GAUCHE,)),
    Ecran("accueil-previsions-heures-2", (VERS_LA_DROITE, VERS_LA_DROITE), (VERS_LA_GAUCHE, VERS_LA_GAUCHE)),
    # Interrupteur « Tab5 Appareils sur la météo » éteint : l'accueil (pièce de la démo
    # avec ses appareils) montre les prévisions seules ; puis une page horaire.
    Ecran("accueil-sans-appareils", (_appareils_meteo(False),), AVEC_APPAREILS),
    Ecran("accueil-sans-appareils-heures-1", (_appareils_meteo(False), VERS_LA_DROITE),
          AVEC_APPAREILS + (VERS_LA_GAUCHE,)),
    # Prévisions périmées (08/10/2026) : HA muet depuis la veille à 21:04, mention
    # « Prévisions d'hier 21 h 04 » au-dessus des tuiles, à droite.
    Ecran("accueil-previsions-perimees", PREVISIONS_DE_LA_VEILLE, PREVISIONS_FRAICHES),
    # Mode HA : les cartes de chaque pièce (remplace « accueil-interrupteurs », les cinq
    # cartes fixes d'avant la 3.2, devenu « accueil-ha-piece-1 »).
    *ecrans_des_pieces(PIECES),
    # Accueil « Appareils » (ADR-0089) : le haut de l'accueil, les cartes de la pièce ; le nom de
    # la pièce (son tour, puis une autre pièce choisie) ; une vigilance ; les alertes de HA ;
    # « Home » demandé depuis la météo ; aucune météo reliée ; et le retour à « Météo »,
    # identique à l'accueil.
    Ecran("accueil-appareils", (ACCUEIL_APPAREILS, _panneau(3)), ACCUEIL_METEO),
    Ecran("accueil-appareils-piece", (ACCUEIL_APPAREILS, _panneau(8)), ACCUEIL_METEO),
    Ecran("accueil-appareils-piece-2", (ACCUEIL_APPAREILS, HA_VERS_LA_GAUCHE), (HA_VERS_LA_DROITE,) + ACCUEIL_METEO),
    Ecran("accueil-appareils-sans-meteo", (ACCUEIL_APPAREILS,) + SANS_METEO + (_panneau(0),),
          AVEC_METEO + ACCUEIL_METEO),
    Ecran("accueil-appareils-vigilance",
          (ACCUEIL_APPAREILS, Service("tab5_maj_alerte_meteo_france", (("payload", VIGILANCE_ORANGE),)), _panneau(2)),
          (Service("tab5_maj_alerte_meteo_france", (("payload", VIGILANCE_SCENE_3),)),) + ACCUEIL_METEO),
    Ecran("accueil-appareils-alertes-ha",
          (ACCUEIL_APPAREILS, Service("tab5_maj_alertes_ha_bulk", (("payload", ALERTES_HA),)), _panneau(4)),
          (Service("tab5_maj_alertes_ha_bulk", (("payload", ""),)),) + ACCUEIL_METEO),
    *ecrans_comme_le_mode_ha(PIECES),
    Ecran("accueil-appareils-home", (ACCUEIL_APPAREILS, Toucher(*BOUTON_HA), Aller("Home"), _panneau(3)), ACCUEIL_METEO),
    Ecran("accueil-appareils-retour-meteo", (ACCUEIL_APPAREILS,) + ACCUEIL_METEO),
    # Tuiles coupées (ADR-0066) : le Salon à 6, 8, 11 et 20 éléments, en mode HA ; à 8, la
    # météo (places coupées sans épaules).
    *(Ecran(f"accueil-ha-{n}-elements", salon_de(n) + (Toucher(*BOUTON_HA),), (Toucher(*BOUTON_HA),) + SALON_DE_LA_DEMO)
      for n in NOMBRES_COUPES),
    Ecran("accueil-8-elements-meteo", salon_de(8), SALON_DE_LA_DEMO),
    Ecran("accueil-mode-discussion", (Toucher(*DISCU),), (Toucher(*DOMO),)),
    Ecran("accueil-vigilance",
          (Service("tab5_maj_alerte_meteo_france", (("payload", VIGILANCE_ORANGE),)), _panneau(2)),
          (Service("tab5_maj_alerte_meteo_france", (("payload", VIGILANCE_SCENE_3),)), _panneau(3))),
    # Source des vigilances muette (25/12/2026) : date grise, nuage gris et sa phrase.
    Ecran("accueil-vigilance-inconnue",
          (Service("tab5_maj_alerte_meteo_france", (("payload", VIGILANCE_INCONNUE),)), _panneau(2)),
          (Service("tab5_maj_alerte_meteo_france", (("payload", VIGILANCE_SCENE_3),)), _panneau(3))),
    Ecran("accueil-alertes-ha",
          (Service("tab5_maj_alertes_ha_bulk", (("payload", ALERTES_HA),)), _panneau(4)),
          (Service("tab5_maj_alertes_ha_bulk", (("payload", ""),)), _panneau(3))),
    Ecran("accueil-alertes-ha-compteur",
          (Service("tab5_maj_alertes_ha_bulk", (("payload", ALERTES_HA_SIX),)), _panneau(5)),
          (Service("tab5_maj_alertes_ha_bulk", (("payload", ""),)), _panneau(3))),
    # Le planning du jour touché reste 6 s ; la réponse vocale 8 s, puis relance le
    # rotateur (tab5-assist.yaml) : on l'arrête de nouveau sur le panneau des scènes.
    Ecran("accueil-planning-du-jour", (Toucher(*TUILE_J1_TEMP),), (Attendre(6.5),)),
    Ecran("accueil-reponse-vocale",
          (Service("tab5_maj_reponse_vocale", (("texte", "Le volet de la serre est fermé."),)),),
          (Attendre(8.5), _panneau(3))),
    # Interface « Alertes » (ADR-0090) : sans alerte (la courbe des heures), une, deux, six
    # alertes, une vigilance orange, la réponse vocale, le nom de la pièce en mode HA, puis le
    # thème au cadre le plus arrondi. En clair : la série « clair » (rendu-host.yml) les refait tous.
    Ecran("accueil-interface-calme", (INTERFACE_ALERTES,), (INTERFACE_CLASSIQUE,)),
    Ecran("accueil-interface-une-alerte", (_alertes_ha("sensor.porte#1|Orange|Porte entrée : pile à 12 %"), _panneau(3),
                                           INTERFACE_ALERTES),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), _panneau(3))),
    Ecran("accueil-interface-deux-alertes", (_alertes_ha(ALERTES_HA), _panneau(3), INTERFACE_ALERTES),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), _panneau(3))),
    Ecran("accueil-interface-six-alertes", (_alertes_ha(ALERTES_HA_SIX), _panneau(3), INTERFACE_ALERTES),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), _panneau(3))),
    Ecran("accueil-interface-vigilance", _vigilance(VIGILANCE_ORANGE, 1) + (_panneau(3), INTERFACE_ALERTES),
          (INTERFACE_CLASSIQUE,) + _vigilance(VIGILANCE_SCENE_3, 2) + (_panneau(3),)),
    Ecran("accueil-interface-reponse-vocale",
          (INTERFACE_ALERTES, Service("tab5_maj_reponse_vocale", (("texte", "Le volet de la serre est fermé."),)),),
          (Attendre(8.5), INTERFACE_CLASSIQUE, _panneau(3))),
    Ecran("accueil-interface-piece", (INTERFACE_ALERTES, Toucher(*INTERFACE_BOUTON_HA)),
          (Toucher(*INTERFACE_BOUTON_HA), INTERFACE_CLASSIQUE)),
    Ecran("accueil-interface-gelule", (Choisir("Thème", THEME_CADRE_GELULE), _alertes_ha(ALERTES_HA), _panneau(3),
                                       INTERFACE_ALERTES),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), Choisir("Thème", THEME_PAR_DEFAUT), _panneau(3))),
    # Interface « Journée » (ADR-0090) : la grande carte et sa courbe, la bande avec une et deux
    # alertes, un texte long, la réponse vocale, un jour touché ; les heures et les jours 5 à 9 ;
    # les appareils d'une pièce, entiers puis coupés (ADR-0066) ; un cadre arrondi.
    Ecran("accueil-journee-calme", (INTERFACE_JOURNEE,), (INTERFACE_CLASSIQUE,)),
    Ecran("accueil-journee-une-alerte", (_alertes_ha("sensor.porte#1|Orange|Porte entrée : pile à 12 %"), _panneau(3),
                                         INTERFACE_JOURNEE),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), _panneau(3))),
    Ecran("accueil-journee-deux-alertes", (_alertes_ha(ALERTES_HA), _panneau(3), INTERFACE_JOURNEE),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), _panneau(3))),
    Ecran("accueil-journee-alerte-longue", (_alertes_ha(ALERTES_HA_LONGUES.split(";")[0]), _panneau(3), INTERFACE_JOURNEE),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), _panneau(3))),
    Ecran("accueil-journee-alertes-longues", (_alertes_ha(ALERTES_HA_LONGUES), _panneau(3), INTERFACE_JOURNEE),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), _panneau(3))),
    Ecran("accueil-journee-reponse-vocale",
          (INTERFACE_JOURNEE, Service("tab5_maj_reponse_vocale", (("texte", "Le volet de la serre est fermé."),)),),
          (Attendre(8.5), INTERFACE_CLASSIQUE, _panneau(3))),
    Ecran("accueil-journee-heures", (INTERFACE_JOURNEE, VERS_LA_DROITE), (VERS_LA_GAUCHE, INTERFACE_CLASSIQUE)),
    Ecran("accueil-journee-jours-5-9", (INTERFACE_JOURNEE, VERS_LA_GAUCHE), (VERS_LA_DROITE, INTERFACE_CLASSIQUE)),
    Ecran("accueil-journee-piece", (INTERFACE_JOURNEE, Toucher(*INTERFACE_JOURNEE_BOUTON_HA)),
          (Toucher(*INTERFACE_JOURNEE_BOUTON_HA), INTERFACE_CLASSIQUE)),
    *(Ecran(f"accueil-journee-{n}-elements", salon_de(n) + (INTERFACE_JOURNEE, Toucher(*INTERFACE_JOURNEE_BOUTON_HA)),
            (Toucher(*INTERFACE_JOURNEE_BOUTON_HA), INTERFACE_CLASSIQUE) + SALON_DE_LA_DEMO)
      for n in (6, 11, 20)),
    Ecran("accueil-journee-gelule", (Choisir("Thème", THEME_CADRE_GELULE), _alertes_ha(ALERTES_HA), _panneau(3),
                                     INTERFACE_JOURNEE),
          (INTERFACE_CLASSIQUE, _alertes_ha(""), Choisir("Thème", THEME_PAR_DEFAUT), _panneau(3))),
    # Batterie de la tablette montée : icône en fin de bandeau d'état, glyphe et couleur
    # selon le niveau (échelle du téléphone), éclair pendant la charge.
    Ecran("accueil-batterie-pleine", (_batterie(True, 95.0),), SANS_BATTERIE),
    Ecran("accueil-batterie-faible", (_batterie(True, 12.0),), SANS_BATTERIE),
    Ecran("accueil-batterie-en-charge", (_batterie(True, 60.0, True),), SANS_BATTERIE),
    # Sans batterie, sur l'USB (discussion #278, 05/10/2026) : une prise, niveau inconnu
    # (« Tab5 Batterie » ne vaut rien sans batterie), chargeur coupé (08/10/2026).
    Ecran("accueil-batterie-prise", (_batterie(True, tension=TENSION_SANS_BATTERIE),),
          SANS_BATTERIE),
    # Production solaire (clé solaire, % de la crête) : icône avant la batterie, couleur
    # du barème des batteries, panneau gris à 0 % (la nuit). Un écran par palier, puis
    # les deux icônes ensemble pour l'alignement.
    Ecran("accueil-solaire-nuit", (_solaire("0"),), SANS_SOLAIRE),
    Ecran("accueil-solaire-faible", (_solaire("12"),), SANS_SOLAIRE),
    Ecran("accueil-solaire-moyen", (_solaire("30"),), SANS_SOLAIRE),
    Ecran("accueil-solaire-bon", (_solaire("60"),), SANS_SOLAIRE),
    Ecran("accueil-solaire-fort", (_solaire("95"),), SANS_SOLAIRE),
    Ecran("accueil-solaire-et-batterie", (_batterie(True, 95.0), _solaire("60")), SANS_BATTERIE + SANS_SOLAIRE),
    # Appuis longs au choix (07/10/2026) : la mini icône de chaque bouton du haut montre
    # l'écran choisi (en-tête de sa fenêtre) : alertes, calendrier, Arcade.
    Ecran("accueil-appuis-choisis", (_appuis("alertes", "calendrier", "arcade"),), APPUIS_AUTO),
    # Gestes au choix (09/10/2026, lot A) : taps des trois boutons changés (calendrier,
    # écoute « Ok Nabu », ligne suivante : leur icône centrale le dit), appuis longs changés
    # (mode Domo, appareil suivant, réveil : la mini icône).
    Ecran("accueil-gestes-choisis",
          (_gestes("auto", "auto", "auto", "auto", "auto", "auto",
                   "calendrier", "mode_domo", "ecoute", "appareil_suivant", "rangee_suivante", "reveil"),),
          GESTES_AUTO),
    # « Éteindre l'écran » (28/12/2026) : le tap de l'engrenage (icône centrale) et l'appui
    # long du bouton maison (mini icône).
    Ecran("accueil-bouton-eteindre",
          (_gestes(*["auto"] * 7, "eteindre_ecran", "eteindre_ecran", "auto", "auto", "auto"),), GESTES_AUTO),
    # Tap sur la date (« auto ») : la ligne suivante de la rangée, comme un tap sur elle.
    Ecran("accueil-date-rangee-ligne-2", (Toucher(*DATE),), (Toucher(*SOUS_HORLOGE), Toucher(*SOUS_HORLOGE))),
    # Rangée sous l'horloge (ADR-0031) : trois lignes dans la démo (plantes, climat,
    # énergie et maison ; scenarios.RANGEE). Un appui passe à la suivante ; le retour à
    # l'accueil ne la remet pas, `fermer` finit le tour jusqu'à la première.
    Ecran("accueil-rangee-ligne-2", (Toucher(*SOUS_HORLOGE),), (Toucher(*SOUS_HORLOGE), Toucher(*SOUS_HORLOGE))),
    Ecran("accueil-rangee-ligne-3", (Toucher(*SOUS_HORLOGE), Toucher(*SOUS_HORLOGE)), (Toucher(*SOUS_HORLOGE),)),
    # Panneau Ok Nabu (lot 3, ADR-0041) : trois lignes (l'écoute, une ligne « air », une
    # ligne « ouvertures » ; scenarios.NABU_TROIS_LIGNES), trois pastilles dessous ; le tap
    # des heures (« auto ») passe à la suivante. Puis une ligne de capteurs seule, l'écoute
    # masquée (sans pastilles), et la ligne « air » dans le thème à la police la plus large
    # puis dans celui au cadre le plus serré.
    Ecran("accueil-nabu-ligne-1", _nabu(NABU_TROIS_LIGNES), NABU_DE_LA_DEMO),
    Ecran("accueil-nabu-ligne-2", _nabu(NABU_TROIS_LIGNES) + (Toucher(*HEURES),), NABU_DE_LA_DEMO),
    Ecran("accueil-nabu-ligne-3", _nabu(NABU_TROIS_LIGNES) + (Toucher(*HEURES), Toucher(*HEURES)),
          NABU_DE_LA_DEMO),
    Ecran("accueil-nabu-une-ligne", _nabu(NABU_UNE_LIGNE), NABU_DE_LA_DEMO),
    Ecran("accueil-nabu-police-large",
          (Choisir("Thème", THEME_POLICE_LARGE),) + _nabu(NABU_TROIS_LIGNES) + (Toucher(*HEURES),),
          NABU_DE_LA_DEMO + (Choisir("Thème", THEME_PAR_DEFAUT),)),
    Ecran("accueil-nabu-gelule",
          (Choisir("Thème", THEME_CADRE_GELULE),) + _nabu(NABU_TROIS_LIGNES) + (Toucher(*HEURES),),
          NABU_DE_LA_DEMO + (Choisir("Thème", THEME_PAR_DEFAUT),)),
    # Zone à gauche de l'horloge (ADR-0051) : le tap sur la seconde température passe du
    # vocal au graphique des 15 heures de la démo (cycle par défaut : vocal, graphique) ;
    # `fermer` revient au vocal (le choix est gardé en NVS). Puis le même graphique dans le
    # thème au cadre le plus arrondi (gélule).
    Ecran("accueil-zone-graphique", (Toucher(*SERRE),), (Toucher(*SERRE),)),
    Ecran("accueil-zone-graphique-gelule", (Choisir("Thème", THEME_CADRE_GELULE), Toucher(*SERRE)),
          (Toucher(*SERRE), Choisir("Thème", THEME_PAR_DEFAUT))),
    # Tuile − / + (ADR-0033) : la liste par l'appui long sur la valeur entre − et +
    # (ADR-0038 ; clim, les quatre appareils de la démo, scenarios.REGLABLES, la tablette ;
    # le retour à l'accueil la ferme), puis l'enceinte (ligne 4) choisie à la place de la
    # clim ; le choix reste en NVS : `fermer` remet la clim.
    Ecran("accueil-tuile-liste", (Long(*CONSIGNE_CLIM),)),
    Ecran("accueil-tuile-enceinte", (Long(*CONSIGNE_CLIM), Toucher(*LIGNES_REGLABLES[4])),
          (Long(*CONSIGNE_CLIM), Toucher(*LIGNES_REGLABLES[0]))),
    # Tap sur les minutes (« auto », lot A) : l'appareil suivant de la liste (le premier de
    # la démo après la clim) sans la dérouler ; `fermer` remet la clim (la liste par
    # l'appui long sur la valeur, ADR-0038).
    Ecran("accueil-minutes-appareil-suivant", (Toucher(*MINUTES),),
          (Long(*CONSIGNE_CLIM), Toucher(*LIGNES_REGLABLES[0]))),

    # --- Fenêtres ---------------------------------------------------------------------
    # Réveil : appui long sur les heures (lot A ; les minutes l'ouvrent aussi), toujours
    # sur la page Heure ; les autres pages par leur nom, Ouverture par un geste.
    Ecran("reveil", (Service("tab5_maj_rdv_prochains", (("payload", RDV),)), Long(*HEURES))),
    Ecran("reveil-ouverture", (Long(*HEURES), Toucher(*REVEIL_PAGES["jours"]), REVEIL_GLISSER_DEPUIS_UN_BOUTON)),
    Ecran("reveil-jours", (Long(*HEURES), Toucher(*REVEIL_PAGES["jours"]))),
    Ecran("reveil-reglages-sonnerie", (Long(*HEURES), Toucher(*REVEIL_PAGES["sonnerie"]))),
    Ecran("reveil-annonces", (Service("tab5_maj_rdv_prochains", (("payload", RDV),)), Long(*HEURES),
                              Toucher(*REVEIL_PAGES["annonces"]))),
    Ecran("reveil-sonnerie", (Long(*HEURES), Toucher(*REVEIL_TESTER, apres=1.5)),
          (Toucher(*SONNERIE_ARRETER),)),
    Ecran("assistant", (Long(*MICRO),)),
    Ecran("assistant-reponse",
          (Service("tab5_assist_reponse", (("texte", REPONSE_ASSISTANT), ("image_url", ""))),)),
    # Calendrier : appui long sur la date (lot A).
    Ecran("calendrier", (Service("tab5_maj_calendrier_mois", _calendrier_juin_2026()), Long(*DATE))),
    # Le mois est envoyé ici aussi : cet écran peut ouvrir une série (en_parallele.py), sans le précédent.
    Ecran("calendrier-jour", (Service("tab5_maj_calendrier_mois", _calendrier_juin_2026()), Long(*DATE),
                              Toucher(*CAL_JOUR_18))),
    Ecran("lumieres-chambre", (Long(*TUILES["chambre"]), roue_reglages(TUILES["chambre"], ROUE_BOUTONS["chambre"]))),
    Ecran("lumieres-salon", (Long(*TUILES["salon"]), roue_reglages(TUILES["salon"], ROUE_BOUTONS["salon"]))),
    Ecran("volet", (Long(*TUILE_VOLET), roue_reglages(TUILE_VOLET, ROUE_BOUTONS["volet"]))),
    Ecran("volet-sans-position", (VOLET_SANS_POSITION, Long(*TUILE_VOLET),
                                  roue_reglages(TUILE_VOLET, ROUE_BOUTONS["volet-sans-position"])),
          (VOLET_DE_LA_DEMO,)),
    Ecran("volet-glisse", (Long(*TUILE_VOLET), roue_reglages(TUILE_VOLET, ROUE_BOUTONS["volet"]), VOLET_TIRE)),
    # Popups Lumières et Volets en pages (ADR-0046) : par « Aller à l'écran » (la pièce de
    # l'accueil, ou la première qui en a ; Lumières : « aller-lumieres », plus bas), la page
    # suivante d'un glissement, une pièce par son nom, la roue d'une ligne ; une seule pièce
    # de volets (ni noms ni glissement).
    Ecran("lumieres-page-suivante", (Aller("Lights"), LUMIERES_SUIVANTE)),
    Ecran("lumieres-onglet", (Aller("Lights"), Toucher(*LUMIERES_ONGLET_3))),
    Ecran("lumieres-roue", (Aller("Lights"), Long(*LUMIERES_LIGNE_0)), (ROUE_FERMER,)),
    Ecran("aller-volet", (Aller("Shutter"),)),
    Ecran("volets-page-suivante", (Aller("Shutter"), VOLETS_SUIVANTE)),
    Ecran("volets-une-piece", (MAISON_DEUX_PIECES, Aller("Shutter")), MAISON_DE_LA_DEMO),
    # Roue d'actions rapides (ADR-0036) : la lampe, ses luminosités dépliées (50 % marqué)
    # puis ses couleurs ; le volet, ses positions dépliées (50 % marqué). Fermer : un
    # toucher replie le second anneau, le suivant ferme la roue. Celle de la clim est la
    # dernière capture (ses capacités restent reçues jusqu'au redémarrage).
    Ecran("roue-lampe", (LAMPE_A_50, Long(*TUILES["chambre"]),
                         roue_famille(TUILES["chambre"], ROUE_BOUTONS["chambre"], ROUE_LUMINOSITE)),
          (ROUE_FERMER, ROUE_FERMER, LAMPE_DE_LA_DEMO)),
    Ecran("roue-lampe-couleurs", (Long(*TUILES["chambre"]),
                                  roue_famille(TUILES["chambre"], ROUE_BOUTONS["chambre"], ROUE_COULEURS)),
          (ROUE_FERMER, ROUE_FERMER)),
    Ecran("roue-volet", (VOLET_A_50, Long(*TUILE_VOLET),
                         roue_famille(TUILE_VOLET, ROUE_BOUTONS["volet"], ROUE_POSITION)),
          (ROUE_FERMER, ROUE_FERMER, VOLET_DE_LA_DEMO)),
    # Popup d'un appareil : un interrupteur « allumer seulement », une scène, et une
    # scène à confirmer après un appui sur le grand bouton (« Confirmer ? »).
    Ecran("appareil", (VERS_LA_DROITE, Long(*TUILE_ORDINATEUR)), (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE)),
    Ecran("appareil-scene", (Long(*TUILE_SCENE),)),
    Ecran("appareil-confirmer", (VERS_LA_GAUCHE, Long(*TUILE_JE_PARS), Toucher(*BOUTON_APPAREIL)),
          (Attendre(3.5), Toucher(*FERMER_POPUP), VERS_LA_DROITE)),
    Ecran("climatisation", (Toucher(*CONSIGNE_CLIM),)),
    # La clim d'une pièce (ADR-0040), ouverte par la tuile − / + en mode HA sur elle.
    Ecran("climatisation-piece", ALLER_PIECE_CLIMAT + (Toucher(*CONSIGNE_CLIM),),
          (Toucher(*FERMER_POPUP),) + RETOUR_PIECE_CLIMAT),
    # Carrousel des clims (ADR-0038) par la température de la pièce : la démo a la clim du
    # blueprint et la clim propre du Bureau (ADR-0040) : deux pastilles, sur la première.
    Ecran("climatisation-par-la-piece", (Toucher(*SALON),)),
    # Puis quatre clims (CLIMS_DE_TUILES, et la clim propre du Bureau, ADR-0040, en
    # dernier) : la clim du blueprint (première page), un geste vers la gauche, la clim du
    # bureau, un second, la clim sans nom (titre « Bureau », trois boutons). En mode HA sur
    # le Bureau, le toucher de la température ouvre sur la clim propre de la pièce
    # (« Climatiseur du bureau », quatrième page). `fermer` repousse les définitions de la
    # démo : les deux clims de tuile sont oubliées, rien ne reste pour les écrans suivants.
    Ecran("climatisation-carrousel", CLIMS_DE_TUILES + (Toucher(*SALON),), MAISON_DE_LA_DEMO),
    Ecran("climatisation-carrousel-page-2", CLIMS_DE_TUILES + (Toucher(*SALON), CARROUSEL_SUIVANTE),
          MAISON_DE_LA_DEMO),
    Ecran("climatisation-carrousel-page-3",
          CLIMS_DE_TUILES + (Toucher(*SALON), CARROUSEL_SUIVANTE, CARROUSEL_SUIVANTE), MAISON_DE_LA_DEMO),
    # En mode HA, la clim propre du Bureau a ses réglages : le toucher ouvre sa roue
    # (ADR-0048), son « Détails » le carrousel sur elle.
    Ecran("climatisation-carrousel-mode-ha",
          CLIMS_DE_TUILES + ALLER_PIECE_CLIMAT + (Toucher(*SALON), ROUE_CLIM_DETAILS),
          (Toucher(*FERMER_POPUP),) + RETOUR_PIECE_CLIMAT + MAISON_DE_LA_DEMO),
    # Roue de la clim par la température de la pièce (ADR-0048), en mode HA sur le Bureau :
    # sa clim propre (« Climatiseur du bureau », en froid) ; puis « Clims ▸ » déplié (la
    # clim du blueprint et elle, marquée). Un toucher replie, le suivant ferme.
    Ecran("roue-clim-temperature", ALLER_PIECE_CLIMAT + (Toucher(*SALON),),
          (ROUE_FERMER,) + RETOUR_PIECE_CLIMAT),
    Ecran("roue-clim-temperature-clims", ALLER_PIECE_CLIMAT + (Toucher(*SALON), ROUE_CLIM_CLIMS),
          (ROUE_FERMER, ROUE_FERMER) + RETOUR_PIECE_CLIMAT),
    # Historique des alertes (lot 4 du plan des alertes) : la liste d'abord, comme HA la
    # pousserait, puis l'appui long sur la carte centrale et « Alertes », premier bouton de
    # la roue de navigation (ADR-0042).
    Ecran("alertes", (Service("tab5_maj_alertes_historique", (("payload", HISTORIQUE_ALERTES),)),
                      Long(*CARTE_CENTRALE), nav(NAV_ALERTES))),
    # Roue de navigation (ADR-0042) : repliée (un mot par bouton, « Aller à » au moyeu), puis
    # trois familles dépliées (le moyeu dit laquelle). Fermer : un toucher replie, le
    # suivant ferme.
    Ecran("roue-navigation", (Long(*CARTE_CENTRALE),), (ROUE_FERMER,)),
    Ecran("roue-navigation-pieces", (Long(*CARTE_CENTRALE), nav(NAV_PIECES)), (ROUE_FERMER, ROUE_FERMER)),
    # Appareils ▸ : Températures … Plantes, puis Musique et TV (10/10/2026) : sept choix
    # dans cette scène (pas d'Énergie), le second anneau le plus large de la démo.
    Ecran("roue-navigation-appareils", (Long(*CARTE_CENTRALE), nav(NAV_APPAREILS)), (ROUE_FERMER, ROUE_FERMER)),
    Ecran("roue-navigation-tablette", (Long(*CARTE_CENTRALE), nav(NAV_TABLETTE)), (ROUE_FERMER, ROUE_FERMER)),
    # Agenda ▸ : Météo (ADR-0043) en tête, puis Calendrier, Réveil et Caméras (ADR-0049).
    Ecran("roue-navigation-agenda", (Long(*CARTE_CENTRALE), nav(NAV_AGENDA)), (ROUE_FERMER, ROUE_FERMER)),
    # Aucune météo reliée à HA (ADR-0089) : la même famille sans « Météo ».
    Ecran("roue-navigation-agenda-sans-meteo",
          (Service("tab5_maj_zones", (("absentes", build_zones_absentes(frozenset({"meteo"}))),)),
           Long(*CARTE_CENTRALE), nav(NAV_AGENDA)),
          (ROUE_FERMER, ROUE_FERMER, Service("tab5_maj_zones", (("absentes", build_zones_absentes(frozenset())),)))),
    # Une pièce choisie dans la roue : le mode HA sur elle, sans swipe.
    Ecran("roue-navigation-bureau", (Long(*CARTE_CENTRALE), nav(NAV_PIECES), NAV_BUREAU), RETOUR_PIECE_CLIMAT),
    # Les popups d'une tuile ouverts sans tuile (ADR-0042) : les lumières de la pièce
    # affichée (l'accueil : la Chambre et le Salon), par « Aller à l'écran ».
    Ecran("aller-lumieres", (Aller("Lights"),)),
    # Popup Maison (ADR-0037) : les cinq pièces de la démo par « Aller à l'écran », puis par
    # un tap sur le titre de la pièce en mode HA, puis deux pièces (colonnes plus larges).
    Ecran("maison", (Aller("House"),)),
    Ecran("maison-par-le-titre", (Toucher(*BOUTON_HA), Toucher(*CARTE_CENTRALE)),
          (Toucher(*FERMER_POPUP), Toucher(*BOUTON_HA))),
    Ecran("maison-2-pieces", (MAISON_DEUX_PIECES, Aller("House")), MAISON_DE_LA_DEMO),
    # Roue d'actions rapides (ADR-0036) ouverte par l'appui long d'une ligne, devant le popup
    # Maison qui reste derrière : la lampe d'ambiance du Salon (variateur), ancrée sur la
    # pastille de sa ligne, sans le lien « Maison ». Toucher ailleurs ne ferme que la roue.
    Ecran("maison-roue", (Aller("House"), Long(*MAISON_LAMPE)), (ROUE_FERMER,)),
    # Un Salon de onze éléments (ADR-0066) : trois pages de cinq lignes, « 1–5 » puis « 6–10 ».
    Ecran("maison-11-elements", salon_de(11) + (Aller("House"),), SALON_DE_LA_DEMO),
    Ecran("maison-11-elements-page-2", salon_de(11) + (Aller("House"), MAISON_PAGE_SUIVANTE), SALON_DE_LA_DEMO),

    # Huit pièces (ADR-0066) : voir HUIT_PIECES.
    Ecran("pieces-8-ha-atelier", HUIT_PIECES + (Toucher(*BOUTON_HA), HA_VERS_LA_DROITE),
          (Toucher(*BOUTON_HA), VERS_LA_GAUCHE) + CINQ_PIECES),
    Ecran("pieces-8-meteo-garage", HUIT_PIECES + (VERS_LA_GAUCHE,) * 3, (VERS_LA_DROITE,) * 3 + CINQ_PIECES),
    # Les deux lots ensemble : voir GARAGE_COUPE.
    Ecran("pieces-8-ha-garage-11-elements",
          HUIT_PIECES + GARAGE_COUPE + (Toucher(*BOUTON_HA),) + (HA_VERS_LA_DROITE,) * 3,
          (Toucher(*BOUTON_HA),) + (VERS_LA_DROITE,) * 3 + CINQ_PIECES),
    Ecran("pieces-8-meteo-garage-11-elements", HUIT_PIECES + GARAGE_COUPE + (VERS_LA_GAUCHE,) * 3,
          (VERS_LA_DROITE,) * 3 + CINQ_PIECES),
    Ecran("pieces-8-lumieres", HUIT_PIECES + (Aller("Lights"),), (Toucher(*FERMER_POPUP),) + CINQ_PIECES),
    Ecran("pieces-8-volets", HUIT_PIECES + (Aller("Shutter"),), (Toucher(*FERMER_POPUP),) + CINQ_PIECES),
    Ecran("pieces-8-maison", HUIT_PIECES + (Aller("House"),), (Toucher(*FERMER_POPUP),) + CINQ_PIECES),
    Ecran("pieces-8-maison-page-2", HUIT_PIECES + (Aller("House"), MAISON_PAGE_SUIVANTE),
          (Toucher(*FERMER_POPUP),) + CINQ_PIECES),
    Ecran("pieces-8-roue", HUIT_PIECES + (Long(*CARTE_CENTRALE), nav(NAV_PIECES)),
          (ROUE_FERMER, ROUE_FERMER) + CINQ_PIECES),
    Ecran("pieces-8-roue-suite", HUIT_PIECES + (Long(*CARTE_CENTRALE), nav(NAV_PIECES), NAV_PIECES_SUITE),
          (ROUE_FERMER, ROUE_FERMER) + CINQ_PIECES),
    # Neuf clims, la neuvième celle de l'Atelier (voir NEUF_CLIMS).
    Ecran("pieces-8-clim-atelier", NEUF_CLIMS + (Toucher(*BOUTON_HA), HA_VERS_LA_DROITE), OUBLIER_NEUF_CLIMS),
    Ecran("pieces-8-clim-atelier-roue", NEUF_CLIMS + (Toucher(*BOUTON_HA), HA_VERS_LA_DROITE, Toucher(*SALON)),
          (ROUE_FERMER,) + OUBLIER_NEUF_CLIMS),
    Ecran("pieces-8-clim-atelier-clims",
          NEUF_CLIMS + (Toucher(*BOUTON_HA), HA_VERS_LA_DROITE, Toucher(*SALON), ROUE_CLIM_CLIMS),
          (ROUE_FERMER, ROUE_FERMER) + OUBLIER_NEUF_CLIMS),
    Ecran("plantes", (Long(*SOUS_HORLOGE),)),
    # Énergie (ADR-0028) : ouvert par la tuile solaire de la démo (vue des heures), puis
    # les vues Jours et Mois par « Aller à l'écran ». Données : la scène (demo_pusher,
    # _pousser_energie), datée du jour figé des captures.
    # Quatre pages (ADR-0058, 10/10/2026) : le flux d'abord (page d'ouverture), le soleil et la
    # prévision du jour, la production (les vues Heures, Jours et Mois d'avant, dans cet
    # ordre : elles partagent la vue choisie), puis le bilan sur la vue des heures.
    Ecran("energie-flux", (VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)), (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE)),
    # Voitures sur le Flux (ADR-0076) : la même journée sans voiture (le repère), une voiture en
    # charge, deux voitures (l'une en charge, l'autre branchée), puis avec la batterie de la démo :
    # une voiture, deux voitures (leur cercle commun).
    Ecran("energie-flux-sans-voiture", (FLUX_SANS_BATTERIE, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)),
          (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE),
    Ecran("energie-flux-1-voiture", (FLUX_SANS_BATTERIE, VOITURE_1, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)),
          (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE),
    Ecran("energie-flux-2-voitures", (FLUX_SANS_BATTERIE, VOITURE_1, VOITURE_2, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)),
          (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE),
    Ecran("energie-flux-1-voiture-batterie", (FLUX_AVEC_BATTERIE, VOITURE_1, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)),
          (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE),
    Ecran("energie-flux-2-voitures-batterie",
          (FLUX_AVEC_BATTERIE, VOITURE_1, VOITURE_2, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)),
          (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE),
    # Page Charges (ADR-0077, lot B3), la cinquième : une voiture (trois charges), deux voitures (six
    # charges, la plus récente en cours), puis une liste vidée en route (payload vide) : la page
    # disparaît, le popup reste à quatre onglets.
    Ecran("energie-charges-1-voiture",
          (FLUX_SANS_BATTERIE, VOITURE_1, CHARGES_UNE_VOITURE, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE))
          + ENERGIE_VERS_CHARGES,
          ENERGIE_RETOUR_CHARGES + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE + (CHARGES_AUCUNE,)),
    Ecran("energie-charges-2-voitures",
          (FLUX_SANS_BATTERIE, VOITURE_1, VOITURE_2, CHARGES_DEUX_VOITURES, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE))
          + ENERGIE_VERS_CHARGES,
          ENERGIE_RETOUR_CHARGES + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE + (CHARGES_AUCUNE,)),
    Ecran("energie-charges-absente",
          (FLUX_SANS_BATTERIE, VOITURE_1, VOITURE_2, CHARGES_DEUX_VOITURES, CHARGES_AUCUNE, VERS_LA_DROITE,
           Toucher(*TUILE_SOLAIRE)),
          (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE),
    Ecran("energie-aujourdhui", (VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)) + ENERGIE_VERS_AUJOURDHUI,
          ENERGIE_RETOUR_AUJOURDHUI + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE)),
    # Page Aujourd'hui avec la consommation (ADR-0078) : une voiture et la maison, puis deux voitures et la
    # maison ; le repère « sans voiture » est energie-aujourdhui, juste au-dessus, qui ne doit pas changer.
    # Chaque écran retire ensuite les séries (CONSO_AUCUNE) et les voitures.
    Ecran("energie-aujourdhui-1-voiture",
          (FLUX_SANS_BATTERIE, VOITURE_1) + CONSO_UNE_VOITURE + (VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE))
          + ENERGIE_VERS_AUJOURDHUI,
          ENERGIE_RETOUR_AUJOURDHUI + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE + CONSO_AUCUNE),
    Ecran("energie-aujourdhui-2-voitures",
          (FLUX_SANS_BATTERIE, VOITURE_1, VOITURE_2) + CONSO_DEUX_VOITURES + (VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE))
          + ENERGIE_VERS_AUJOURDHUI,
          ENERGIE_RETOUR_AUJOURDHUI + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE + CONSO_AUCUNE),
    Ecran("energie-bilan", (VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)) + ENERGIE_VERS_BILAN,
          ENERGIE_RETOUR_BILAN + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE)),
    # Bilan du mois des voitures (ADR-0080, lot 5) : le bouton « Voitures » à côté de Heures / Jours / Mois.
    # Le repère « sans voiture » est energie-bilan, juste au-dessus, qui ne doit pas changer. Le graphique
    # avec les quatre boutons (bilan reçu, bouton pas touché), une voiture, deux voitures, deux voitures qui
    # ont chacune un odomètre, une voiture dont seule l'énergie est connue ; puis un bilan vidé en route
    # (payload vide) : le bouton disparaît, la page est celle d'avant. Chaque écran referme le popup et retire
    # le bilan et les voitures.
    Ecran("energie-bilan-voitures-boutons",
          (FLUX_SANS_BATTERIE, VOITURE_1, VOITURE_2, BILAN_VOITURES_DEUX, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE))
          + ENERGIE_VERS_BILAN,
          ENERGIE_RETOUR_BILAN + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE
          + (BILAN_VOITURES_AUCUN,)),
    Ecran("energie-bilan-1-voiture",
          (FLUX_SANS_BATTERIE, VOITURE_1, BILAN_VOITURES_UNE, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE))
          + ENERGIE_VERS_BILAN + (Toucher(*ENERGIE_BILAN_VUES_VOITURES["voitures"]),),
          ENERGIE_RETOUR_BILAN + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE
          + (BILAN_VOITURES_AUCUN,)),
    Ecran("energie-bilan-2-voitures",
          (FLUX_SANS_BATTERIE, VOITURE_1, VOITURE_2, BILAN_VOITURES_DEUX, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE))
          + ENERGIE_VERS_BILAN + (Toucher(*ENERGIE_BILAN_VUES_VOITURES["voitures"]),),
          ENERGIE_RETOUR_BILAN + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE
          + (BILAN_VOITURES_AUCUN,)),
    Ecran("energie-bilan-2-voitures-km",
          (FLUX_SANS_BATTERIE, VOITURE_1, VOITURE_2, BILAN_VOITURES_DEUX_KM, VERS_LA_DROITE,
           Toucher(*TUILE_SOLAIRE)) + ENERGIE_VERS_BILAN + (Toucher(*ENERGIE_BILAN_VUES_VOITURES["voitures"]),),
          ENERGIE_RETOUR_BILAN + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE
          + (BILAN_VOITURES_AUCUN,)),
    Ecran("energie-bilan-voitures-energie-seule",
          (FLUX_SANS_BATTERIE, VOITURE_1, BILAN_VOITURES_ENERGIE_SEULE, VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE))
          + ENERGIE_VERS_BILAN + (Toucher(*ENERGIE_BILAN_VUES_VOITURES["voitures"]),),
          ENERGIE_RETOUR_BILAN + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE
          + (BILAN_VOITURES_AUCUN,)),
    Ecran("energie-bilan-voitures-absent",
          (FLUX_SANS_BATTERIE, VOITURE_1, VOITURE_2, BILAN_VOITURES_DEUX, BILAN_VOITURES_AUCUN, VERS_LA_DROITE,
           Toucher(*TUILE_SOLAIRE)) + ENERGIE_VERS_BILAN,
          ENERGIE_RETOUR_BILAN + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE) + FLUX_SANS_VOITURE),
    Ecran("energie-heures", (VERS_LA_DROITE, Toucher(*TUILE_SOLAIRE)) + ENERGIE_VERS_PRODUCTION,
          ENERGIE_RETOUR_PRODUCTION + (Toucher(*FERMER_POPUP), VERS_LA_GAUCHE)),
    Ecran("energie-jours", (Aller("Energy"),) + ENERGIE_VERS_PRODUCTION + (Toucher(*ENERGIE_VUES["jours"]),),
          ENERGIE_RETOUR_PRODUCTION),
    Ecran("energie-mois", (Aller("Energy"),) + ENERGIE_VERS_PRODUCTION + (Toucher(*ENERGIE_VUES["mois"]),),
          ENERGIE_RETOUR_PRODUCTION),
    # Bilan en kWh (ADR-0062) : la « Batterie réseau » de juin à gauche, le net par jour du
    # mois civil puis par mois de l'année à droite (une maison sans compteur d'achat ni de
    # vente : estimés, sans prix) ; puis la même maison avec ses compteurs et un prix
    # (« Économies » en euros), poussée par-dessus et rendue à la fin.
    Ecran("energie-bilan-jours", (Aller("Energy"),) + ENERGIE_VERS_BILAN + (Toucher(*ENERGIE_BILAN_VUES["jours"]),),
          (Toucher(*ENERGIE_BILAN_VUES["heures"]),) + ENERGIE_RETOUR_BILAN),
    Ecran("energie-bilan-mois", (Aller("Energy"),) + ENERGIE_VERS_BILAN + (Toucher(*ENERGIE_BILAN_VUES["mois"]),),
          (Toucher(*ENERGIE_BILAN_VUES["heures"]),) + ENERGIE_RETOUR_BILAN),
    Ecran("energie-bilan-prix", (Aller("Energy"),) + ENERGIE_VERS_BILAN + (Toucher(*ENERGIE_BILAN_VUES["jours"]),
                                                                            BILAN_AVEC_PRIX),
          (BILAN_SANS_PRIX, Toucher(*ENERGIE_BILAN_VUES["heures"])) + ENERGIE_RETOUR_BILAN),
    # Température (ADR-0032) : la pièce sur 24 h ; la seconde température, une serre avec
    # la prévision de dehors à part, sur les trois vues ; puis dehors (case du blueprint
    # cochée), la prévision qui prolonge la courbe.
    Ecran("temperature-salon", (Long(*SALON_TEMP), _historique("salon", "jour"))),
    Ecran("temperature-serre", (Long(*SERRE), _historique("serre", "jour"))),
    Ecran("temperature-serre-semaine",
          (Long(*SERRE), Toucher(*TEMPERATURE_VUES["semaine"]), _historique("serre", "semaine"))),
    Ecran("temperature-serre-mois", (Long(*SERRE), Toucher(*TEMPERATURE_VUES["mois"]), _historique("serre", "mois"))),
    Ecran("temperature-dehors", (Long(*SERRE), _historique("serre", "jour", exterieur=True))),
    # Température d'une pièce en mode HA (ADR-0040) : sans prévision ; le Bureau a aussi son
    # humidité (ADR-0047), tracée avec la température.
    Ecran("temperature-piece",
          ALLER_PIECE_CLIMAT + (Long(*SALON_TEMP), _historique(f"p{PIECE_CLIMAT}", "jour")),
          (Toucher(*FERMER_POPUP),) + RETOUR_PIECE_CLIMAT),
    # Pages du popup (ADR-0047) : du salon, un glissement montre l'Entrée (sa température
    # seule : le rendu d'avant l'humidité) ; l'onglet du Bureau, sa semaine.
    Ecran("temperature-glisser",
          (Long(*SALON_TEMP), _historique("salon", "jour"), TEMPERATURE_SUIVANTE, _historique("p1", "jour"))),
    Ecran("temperature-onglet",
          (Long(*SALON_TEMP), _historique("salon", "jour"), Toucher(*TEMPERATURE_VUES["semaine"]),
           _historique("salon", "semaine"), Toucher(*TEMPERATURE_ONGLETS["p3"]), _historique("p3", "semaine"))),
    # Popup Météo (ADR-0043) : ses trois pages, avec des données qui varient ; la page
    # « N jours » par un geste dans le popup, « Détails » par son nom.
    Ecran("meteo-aujourdhui", METEO_DONNEES + (Aller("Weather"),), METEO_SCENE_3),
    Ecran("meteo-jours", METEO_DONNEES + (Aller("Weather"), METEO_GLISSER), METEO_SCENE_3),
    Ecran("meteo-details", METEO_DONNEES + (Aller("Weather"), Toucher(*METEO_PAGES["details"])), METEO_SCENE_3),
    # Des températures inconnues : points masqués sur la courbe, jours sans barre, « --° ».
    Ecran("meteo-aujourdhui-inconnues", METEO_DONNEES + METEO_INCONNUES + (Aller("Weather"),), METEO_SCENE_3),
    Ecran("meteo-jours-inconnues", METEO_DONNEES + METEO_INCONNUES + (Aller("Weather"), METEO_GLISSER), METEO_SCENE_3),
    # Page « Normale » (ADR-0087) par son nom ; sans normales, le popup à trois pages.
    Ecran("meteo-normale", METEO_DONNEES + (METEO_NORMALE, Aller("Weather"), Toucher(*METEO_PAGES["normale"])),
          METEO_SCENE_3),
    Ecran("meteo-sans-normale", METEO_DONNEES + (METEO_SANS_NORMALE, Aller("Weather")),
          METEO_SCENE_3 + (METEO_NORMALE,)),
    # Style « Nuages » (ADR-0088) : l'accueil (les deux pages d'heures) et la page Météo, avec
    # tout, avec la couverture totale seule, puis avec le payload d'avant ; et le retour à
    # « Classique », identique à accueil-previsions-heures-1 aux heures près.
    Ecran("accueil-nuages-1", METEO_DONNEES + METEO_CIEL + (STYLE_NUAGES, VERS_LA_DROITE),
          (VERS_LA_GAUCHE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    Ecran("accueil-nuages-2", METEO_DONNEES + METEO_CIEL + (STYLE_NUAGES, VERS_LA_DROITE, VERS_LA_DROITE),
          (VERS_LA_GAUCHE, VERS_LA_GAUCHE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    Ecran("accueil-nuages-total", METEO_DONNEES + METEO_CIEL_TOTAL + (STYLE_NUAGES, VERS_LA_DROITE),
          (VERS_LA_GAUCHE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    Ecran("accueil-nuages-sans-donnees", METEO_DONNEES + (STYLE_NUAGES, VERS_LA_DROITE),
          (VERS_LA_GAUCHE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    Ecran("accueil-nuages-retour-classique", METEO_DONNEES + METEO_CIEL + (STYLE_NUAGES, VERS_LA_DROITE, STYLE_CLASSIQUE),
          (VERS_LA_GAUCHE,) + METEO_SCENE_3),
    # Avec les interfaces (ADR-0090) : « Alertes » garde ces tuiles, « Journée » montre les
    # siennes, et « Nuages » revient en la quittant.
    Ecran("accueil-nuages-interface-alertes", METEO_DONNEES + METEO_CIEL + (STYLE_NUAGES, INTERFACE_ALERTES, VERS_LA_DROITE),
          (VERS_LA_GAUCHE, INTERFACE_CLASSIQUE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    Ecran("accueil-nuages-interface-journee", METEO_DONNEES + METEO_CIEL + (STYLE_NUAGES, VERS_LA_DROITE, INTERFACE_JOURNEE),
          (VERS_LA_GAUCHE, INTERFACE_CLASSIQUE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    Ecran("accueil-nuages-retour-journee", METEO_DONNEES + METEO_CIEL_TOTAL
          + (STYLE_NUAGES, VERS_LA_DROITE, INTERFACE_JOURNEE, VERS_LA_DROITE, INTERFACE_CLASSIQUE),
          (VERS_LA_GAUCHE, VERS_LA_GAUCHE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    # Les cartes des jours : tout, la page suivante, sans nuages par étage, avec le payload d'avant,
    # puis le retour à « Classique » et l'interface « Journée », qui gardent les leurs.
    Ecran("accueil-nuages-jours-1", METEO_DONNEES + (METEO_JOURS_CIEL, STYLE_NUAGES), (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("accueil-nuages-jours-2", METEO_DONNEES + (METEO_JOURS_CIEL, STYLE_NUAGES, VERS_LA_GAUCHE),
          (VERS_LA_DROITE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    Ecran("accueil-nuages-jours-sans-etages", METEO_DONNEES + (METEO_JOURS_SANS_ETAGES, STYLE_NUAGES),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("accueil-nuages-jours-sans-donnees", METEO_DONNEES + (METEO_JOURS_D_AVANT, STYLE_NUAGES),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("accueil-nuages-jours-retour-classique", METEO_DONNEES + (METEO_JOURS_CIEL, STYLE_NUAGES, STYLE_CLASSIQUE),
          METEO_SCENE_3),
    Ecran("accueil-nuages-jours-journee", METEO_DONNEES + (METEO_JOURS_CIEL, STYLE_NUAGES, INTERFACE_JOURNEE),
          (INTERFACE_CLASSIQUE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    Ecran("nuages-meteo", METEO_DONNEES + METEO_CIEL + (STYLE_NUAGES, Aller("Weather")),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("nuages-meteo-total", METEO_DONNEES + METEO_CIEL_TOTAL + (STYLE_NUAGES, Aller("Weather")),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("nuages-meteo-sans-donnees", METEO_DONNEES + (STYLE_NUAGES, Aller("Weather")),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    # La page des jours dans les deux autres styles : la même zone, plus basse sur la 7B.
    Ecran("nuages-meteo-jours", METEO_DONNEES + (METEO_JOURS_CIEL, STYLE_NUAGES, Aller("Weather"), METEO_GLISSER),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("ciel-meteo-jours",
          METEO_DONNEES + METEO_SOLEIL + (METEO_JOURS_CIEL, STYLE_CIEL, Aller("Weather"), METEO_GLISSER_HAUT, Attendre(3.0)),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    # Style « Ciel dessiné » (ADR-0091) : la page Météo avec tout, une heure choisie au doigt,
    # la couverture totale seule, le payload d'avant, une nuit de neige ; l'accueil, qui
    # prend les tuiles de « Nuages » ; et le retour à « Classique » (la nuit de neige : avec
    # les heures d'avant, l'image serait celle de meteo-aujourdhui, prise pour un écran fermé).
    Ecran("ciel-meteo", METEO_DONNEES + METEO_SOLEIL + (STYLE_CIEL, Aller("Weather"), Attendre(2.0)),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("ciel-meteo-heure", METEO_DONNEES + METEO_SOLEIL + (STYLE_CIEL, Aller("Weather"), Attendre(2.0), CIEL_HEURE_9),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("ciel-meteo-total", METEO_DONNEES + METEO_SOLEIL_TOTAL + (STYLE_CIEL, Aller("Weather"), Attendre(2.0)),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("ciel-meteo-sans-donnees", METEO_DONNEES + METEO_SANS_SOLEIL + (STYLE_CIEL, Aller("Weather"), Attendre(2.0)),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("ciel-meteo-neige", METEO_DONNEES + METEO_NEIGE + (STYLE_CIEL, Aller("Weather"), Attendre(2.0)),
          (STYLE_CLASSIQUE,) + METEO_SCENE_3),
    Ecran("ciel-meteo-retour-classique", METEO_DONNEES + METEO_NEIGE + (STYLE_CIEL, Aller("Weather"), Attendre(2.0),
          STYLE_CLASSIQUE), METEO_SCENE_3),
    Ecran("accueil-ciel", METEO_DONNEES + METEO_SOLEIL + (STYLE_CIEL, VERS_LA_DROITE),
          (VERS_LA_GAUCHE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    # Les jours aussi prennent « Nuages ». Page et données qu'aucun écran « accueil-nuages-jours-* »
    # ne montre ensemble : la même image passerait pour un écran fermé.
    Ecran("accueil-ciel-jours", METEO_DONNEES + (METEO_JOURS_SANS_ETAGES, STYLE_CIEL, VERS_LA_GAUCHE),
          (VERS_LA_DROITE, STYLE_CLASSIQUE) + METEO_SCENE_3),
    # Popup Musique (ADR-0050) : vide (« En attente de Home Assistant »), en pause avec ses
    # trois lecteurs, éteint ; la barre « en lecture » de l'accueil, sur le cadre Ok Nabu.
    Ecran("musique-vide", (Aller("Music"),), (LECTEUR_VOILE,)),
    Ecran("musique", (LECTEUR_EN_PAUSE, Aller("Music")), (LECTEUR_VOILE, LECTEUR_AUCUN)),
    Ecran("musique-eteint", (LECTEUR_ETEINT, Aller("Music")), (LECTEUR_VOILE, LECTEUR_AUCUN)),
    # Musique de toute la maison (ADR-0067) : la page Lecture avec Music Assistant (noms des
    # pages, « + 1 », « À suivre »), Pièces avec un groupe, Bibliothèque en attente puis avec
    # ses favoris, les sources d'une pièce, la petite installation sans Music Assistant.
    Ecran("musique-ma", (LECTEUR_EN_PAUSE, MUSIQUE_PIECES_MA, Aller("Music")),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, LECTEUR_AUCUN)),
    # Avec Music Assistant, la page Playlists (ses favorites, ADR-0068) vient avant Pièces
    # (10/11/2026) : un glissement de plus pour Pièces et Bibliothèque.
    Ecran("musique-playlists-ma-chargement",
          (LECTEUR_EN_PAUSE, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, LECTEUR_AUCUN)),
    Ecran("musique-playlists-ma",
          (LECTEUR_EN_PAUSE, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE, MUSIQUE_PLAYLISTS_MA),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, LECTEUR_AUCUN)),
    Ecran("musique-pieces",
          (LECTEUR_EN_PAUSE, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE, MUSIQUE_PAGE_SUIVANTE),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, LECTEUR_AUCUN)),
    Ecran("musique-bibliotheque-chargement",
          (LECTEUR_EN_PAUSE, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE, MUSIQUE_PAGE_SUIVANTE,
           MUSIQUE_PAGE_SUIVANTE),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, LECTEUR_AUCUN)),
    Ecran("musique-bibliotheque",
          (LECTEUR_EN_PAUSE, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE, MUSIQUE_PAGE_SUIVANTE,
           MUSIQUE_PAGE_SUIVANTE, MUSIQUE_FAVORIS),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, LECTEUR_AUCUN)),
    Ecran("musique-sources",
          (LECTEUR_EN_PAUSE, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE, MUSIQUE_PAGE_SUIVANTE,
           Long(*MUSIQUE_SALON_ICONE), MUSIQUE_SOURCE, MUSIQUE_SOURCES),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, LECTEUR_AUCUN)),
    Ecran("musique-pieces-sans-ma", (LECTEUR_EN_PAUSE, MUSIQUE_PIECES_SANS_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, LECTEUR_AUCUN)),
    # Playlists favorites du blueprint, sans Music Assistant (ADR-0068) : les noms des pages
    # contre la croix sur la page Lecture, puis la page Playlists (la grille de pochettes,
    # l'icône playlist, depuis le 10/11/2026).
    Ecran("musique-avec-playlists", (LECTEUR_EN_PAUSE, PLAYLISTS, Aller("Music")),
          (LECTEUR_VOILE, PLAYLISTS_AUCUNE, LECTEUR_AUCUN)),
    Ecran("musique-playlists", (LECTEUR_EN_PAUSE, PLAYLISTS, Aller("Music"), PLAYLISTS_PAGE),
          (LECTEUR_VOILE, PLAYLISTS_AUCUNE, LECTEUR_AUCUN)),
    # Les quatre pages ensemble (ADR-0067 et ADR-0068, une seule brique de pages) : leurs
    # noms sur la ligne du titre de la page Lecture, puis Playlists et Pièces par glissements.
    Ecran("musique-quatre-pages", (LECTEUR_EN_PAUSE, PLAYLISTS, MUSIQUE_PIECES_MA, Aller("Music")),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, PLAYLISTS_AUCUNE, LECTEUR_AUCUN)),
    # Avec Music Assistant, la page Playlists montre ses favorites (la liste du blueprint
    # attend) : la réponse poussée juste après le glissement.
    Ecran("musique-quatre-pages-playlists",
          (LECTEUR_EN_PAUSE, PLAYLISTS, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE,
           MUSIQUE_PLAYLISTS_MA),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, PLAYLISTS_AUCUNE, LECTEUR_AUCUN)),
    Ecran("musique-quatre-pages-pieces",
          (LECTEUR_EN_PAUSE, PLAYLISTS, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE,
           MUSIQUE_PLAYLISTS_MA, MUSIQUE_PAGE_SUIVANTE),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, PLAYLISTS_AUCUNE, LECTEUR_AUCUN)),
    # Retour sur Playlists depuis Pièces : la grille gardée, sans nouvelle demande.
    Ecran("musique-quatre-pages-retour",
          (LECTEUR_EN_PAUSE, PLAYLISTS, MUSIQUE_PIECES_MA, Aller("Music"), MUSIQUE_PAGE_SUIVANTE,
           MUSIQUE_PLAYLISTS_MA, MUSIQUE_PAGE_SUIVANTE, MUSIQUE_PAGE_PRECEDENTE),
          (LECTEUR_VOILE, MUSIQUE_PIECES_AUCUNE, PLAYLISTS_AUCUNE, LECTEUR_AUCUN)),
    Ecran("accueil-musique", (LECTEUR_EN_PAUSE,), (LECTEUR_AUCUN,)),
    # Lecteur compact dans la zone à gauche de l'horloge (ADR-0051, lot 2) : en pause (la
    # barre « en lecture » se masque, le cadre Ok Nabu reste), allumé sans rien en lecture,
    # puis dans le thème au cadre le plus arrondi (gélule).
    Ecran("accueil-zone-lecteur", (LECTEUR_EN_PAUSE, ZONE_LECTEUR), (ZONE_VOCAL, LECTEUR_AUCUN)),
    Ecran("accueil-zone-lecteur-vide", (LECTEUR_INACTIF, ZONE_LECTEUR), (ZONE_VOCAL, LECTEUR_AUCUN)),
    Ecran("accueil-zone-lecteur-gelule", (Choisir("Thème", THEME_CADRE_GELULE), LECTEUR_EN_PAUSE, ZONE_LECTEUR),
          (ZONE_VOCAL, LECTEUR_AUCUN, Choisir("Thème", THEME_PAR_DEFAUT))),
    # Popup Caméras (ADR-0049, ADR-0057) : sept caméras dans trois pièces et « Autres ». La
    # mosaïque de « Toutes » (2 × 2, première page), sa seconde page (trois cases, l'abri
    # hors ligne), la première caméra en grand (tap sur sa case), puis la pièce Jardin
    # (trois caméras) et son abri hors ligne en grand. `fermer` revient à la mosaïque de
    # « Toutes », première page, sur le Portail, quel que soit l'ordre des écrans (pièce,
    # caméra et vue sont gardées en NVS, la page tant que la tablette tourne ; « Toutes »
    # garde la caméra montrée : Entrée d'abord, qui montre le Portail).
    Ecran("cameras", (CAMERAS_DONNEES, Aller("Cameras"), Attendre(1.5))),
    Ecran("cameras-mosaique-page-2",
          (CAMERAS_DONNEES, Aller("Cameras"), Attendre(0.6), CAMERAS_SUIVANTE, Attendre(1.5)),
          (CAMERAS_PRECEDENTE,)),
    Ecran("cameras-plein-ecran",
          (CAMERAS_DONNEES, Aller("Cameras"), Attendre(0.6), _camera_vignette(0), Attendre(1.0)),
          (CAMERAS_MOSAIQUE,)),
    Ecran("cameras-piece-hors-ligne",
          (CAMERAS_DONNEES, Aller("Cameras"), _camera_puce(2), Attendre(0.6), _camera_vignette(2, 3),
           Attendre(1.0)),
          (CAMERAS_MOSAIQUE, _camera_puce(1), _camera_puce(0))),
    # Capteurs suivis (ADR-0054) : le popup avant toute poussée (« En attente de Home
    # Assistant »), avec quatre capteurs (deux rangées : 3 colonnes au plus), puis la carte
    # du premier dans la zone à gauche de l'horloge, dans le thème par défaut et en gélule.
    Ecran("suivi-vide", (Aller("Tracking"),)),
    Ecran("suivi", (SUIVI_DONNEES, Aller("Tracking"))),
    Ecran("accueil-zone-capteur", (SUIVI_DONNEES, ZONE_CAPTEUR), (ZONE_VOCAL,)),
    Ecran("accueil-zone-capteur-gelule", (Choisir("Thème", THEME_CADRE_GELULE), SUIVI_DONNEES, ZONE_CAPTEUR),
          (ZONE_VOCAL, Choisir("Thème", THEME_PAR_DEFAUT))),
    # Réfrigérateurs et congélateurs (ADR-0055) : le popup avant toute poussée (« En
    # attente de Home Assistant »), avec un réfrigérateur au niveau grave (porte mal
    # fermée) et un congélateur conforme, puis l'accueil, où l'icône clignote dans le coin
    # de l'horloge (capturée à un instant quelconque du clignotement : pas comparée).
    Ecran("froid-vide", (Aller("Fridges"),)),
    Ecran("froid", (FROID_DONNEES, Aller("Fridges")), (FROID_CONFORME,)),
    Ecran("accueil-froid", (FROID_DONNEES,), (FROID_CONFORME,), stable=False),
    # Serveur IA (ADR-0059) : un serveur qui génère (courbe des 24 dernières poussées), le
    # même hors ligne, puis aucun capteur choisi (où les choisir).
    Ecran("serveur-ia", SERVEUR_IA_COURBE + (Aller("AI server"),), (SERVEUR_IA_REMISE,)),
    Ecran("serveur-ia-hors-ligne", SERVEUR_IA_COURBE + (SERVEUR_IA_HORS_LIGNE, Aller("AI server")),
          (SERVEUR_IA_REMISE,)),
    Ecran("serveur-ia-vide", (SERVEUR_IA_AUCUN, Aller("AI server")), (SERVEUR_IA_REMISE,)),
    # Actions (ADR-0060) : les trois boutons (un grisé), puis « Confirmer ? » sur
    # Redémarrer après un premier tap (capturé dans les 4 s de la confirmation).
    Ecran("serveur-ia-actions", SERVEUR_IA_COURBE + (SERVEUR_IA_ACTIONS, Aller("AI server")),
          (SERVEUR_IA_REMISE,)),
    Ecran("serveur-ia-confirmer", SERVEUR_IA_COURBE + (SERVEUR_IA_ACTIONS, Aller("AI server"),
                                                       SERVEUR_IA_REDEMARRER),
          (SERVEUR_IA_REMISE,)),
    # Popup Voitures (ADR-0079, page Aperçu) : deux voitures côte à côte (l'une en charge, l'autre
    # branchée), une seule en pleine largeur, puis aucune (le message et où les choisir). Les
    # voitures sont retirées à la fin de l'écran, comme pour le Flux : la scène suivante repart de
    # zéro (le firmware n'en garde aucune sans poussée).
    Ecran("voitures-2", (VOITURE_1, VOITURE_2, Aller("Cars")), FLUX_SANS_VOITURE),
    Ecran("voitures-1", (VOITURE_1, Aller("Cars")), FLUX_SANS_VOITURE),
    Ecran("voitures-aucune", (Aller("Cars"),)),
    # Page Charge (ADR-0082, 2e onglet) : un glissement vers la gauche depuis l'Aperçu. Les heures du jour
    # des voitures de la démo (CONSO_JOUR : la 2 a chargé de 1 h à 3 h, la 1 charge depuis 6 h) et la
    # prévision du soleil de la scène, à 7 h 45 : deux voitures, une seule, puis la prévision absente.
    # Chaque écran revient à l'Aperçu (glissement inverse) et retire séries et voitures.
    Ecran("voitures-charge-2",
          (VOITURE_1, VOITURE_2) + CONSO_DEUX_VOITURES + (Aller("Cars"), ENERGIE_PAGE_SUIVANTE),
          (ENERGIE_PAGE_PRECEDENTE,) + FLUX_SANS_VOITURE + CONSO_AUCUNE),
    Ecran("voitures-charge-1",
          (VOITURE_1,) + CONSO_UNE_VOITURE + (Aller("Cars"), ENERGIE_PAGE_SUIVANTE),
          (ENERGIE_PAGE_PRECEDENTE,) + FLUX_SANS_VOITURE + CONSO_AUCUNE),
    Ecran("voitures-charge-sans-soleil",
          (VOITURE_1, VOITURE_2) + CONSO_DEUX_VOITURES + (SOLEIL_AUCUN, Aller("Cars"), ENERGIE_PAGE_SUIVANTE),
          (ENERGIE_PAGE_PRECEDENTE,) + FLUX_SANS_VOITURE + CONSO_AUCUNE + (SOLEIL_DE_LA_DEMO,)),
    # Page Trajets du popup (ADR-0083) : deux voitures côte à côte, une seule en pleine largeur, une voiture
    # dont l'odomètre est choisi mais sans relevé (le message), puis des voitures sans trajets (aucune
    # page ni onglet : l'Aperçu seul, comme voitures-2). Les trajets et les voitures sont retirés à la fin.
    Ecran("voitures-trajets-2", (VOITURE_1, VOITURE_2) + TRAJETS_DEUX_VOITURES + (Aller("Cars"), VOITURES_PAGE_SUIVANTE),
          TRAJETS_AUCUN + FLUX_SANS_VOITURE),
    Ecran("voitures-trajets-1", (VOITURE_1,) + TRAJETS_UNE_VOITURE + (Aller("Cars"), VOITURES_PAGE_SUIVANTE),
          TRAJETS_AUCUN + FLUX_SANS_VOITURE),
    Ecran("voitures-trajets-sans-releve", (VOITURE_1,) + TRAJETS_SANS_RELEVE + (Aller("Cars"), VOITURES_PAGE_SUIVANTE),
          TRAJETS_AUCUN + FLUX_SANS_VOITURE),
    Ecran("voitures-trajets-aucun", (VOITURE_1, VOITURE_2, Aller("Cars"), VOITURES_PAGE_SUIVANTE), FLUX_SANS_VOITURE),
    # Les trois pages ensemble (Aperçu, Charge, Trajets) : la rangée d'onglets au plus large, deux glissements
    # vers la gauche. Sur la 7B la page Charge n'existe pas (kChargePage) : le second glissement ramène à l'Aperçu.
    Ecran("voitures-trajets-3-onglets",
          VOITURES_A_L_APERCU + CONSO_DEUX_VOITURES + TRAJETS_DEUX_VOITURES
          + (VOITURES_PAGE_SUIVANTE, VOITURES_PAGE_SUIVANTE),
          TRAJETS_AUCUN + FLUX_SANS_VOITURE + CONSO_AUCUNE),
    # Page État (ADR-0081, lot 7) : l'Aperçu avec le nom de ses deux pages dès qu'une voiture a un état
    # (celui-là d'abord : le popup garde sa page), puis la page État avec deux voitures, une seule, en psi
    # et en °F, et à moitié renseignée. Les voitures sont retirées à la fin de chaque écran (leur état avec).
    Ecran("voitures-apercu-onglets", (VOITURE_1_ETAT, VOITURE_2_ETAT, Aller("Cars")), FLUX_SANS_VOITURE),
    Ecran("voitures-etat-2", (VOITURE_1_ETAT, VOITURE_2_ETAT, Aller("Cars"), Toucher(*ONGLET_ETAT_VOITURES)),
          FLUX_SANS_VOITURE),
    Ecran("voitures-etat-1", (VOITURE_1_ETAT, Aller("Cars"), Toucher(*ONGLET_ETAT_VOITURES)), FLUX_SANS_VOITURE),
    Ecran("voitures-etat-1-psi", (VOITURE_1_PSI, Aller("Cars"), Toucher(*ONGLET_ETAT_VOITURES)), FLUX_SANS_VOITURE),
    Ecran("voitures-etat-incomplet",
          (VOITURE_1_PARTIELLE, VOITURE_2, Aller("Cars"), Toucher(*ONGLET_ETAT_VOITURES)), FLUX_SANS_VOITURE),
    # Les trois pages ensemble (Aperçu, Charge, État : la Charge dès que les heures du jour sont reçues) :
    # trois noms. La fenêtre garde la page choisie par l'écran d'avant : ouverte sans état ni séries, elle
    # revient à l'Aperçu, puis reçoit ses données ; le glissement mène alors toujours à la page État.
    Ecran("voitures-etat-3-onglets",
          VOITURES_A_L_APERCU + (VOITURE_1_ETAT, VOITURE_2_ETAT) + CONSO_DEUX_VOITURES + (VOITURES_DERNIERE_PAGE,),
          FLUX_SANS_VOITURE + CONSO_AUCUNE),
    # Les quatre pages ensemble (Aperçu, Charge, Trajets, État) : la rangée d'onglets au plus large, la
    # dernière ouverte (même départ de l'Aperçu). Sur la 7B la page Charge
    # n'existe pas (kChargePage) : trois noms seulement. Les séries, les trajets et les voitures sont retirés.
    Ecran("voitures-4-onglets",
          VOITURES_A_L_APERCU + (VOITURE_1_ETAT, VOITURE_2_ETAT) + CONSO_DEUX_VOITURES + TRAJETS_DEUX_VOITURES
          + (VOITURES_DERNIERE_PAGE,),
          TRAJETS_AUCUN + FLUX_SANS_VOITURE + CONSO_AUCUNE),
    Ecran("telecommande-tv", (Long(*BOUTON_TV),)),
    # Plusieurs télécommandes (ADR-0056) : la page de la TV avec les noms en bas, puis un
    # boîtier en première page (Stop, icône du volume, rangée de lecture). La liste vidée
    # ensuite : la page unique d'avant pour les écrans suivants.
    Ecran("telecommande-plusieurs", (TELECOMMANDES_TV_D_ABORD, Long(*BOUTON_TV)), (TELECOMMANDES_AUCUNE,)),
    Ecran("telecommande-boitier", (TELECOMMANDES_BOITIER_D_ABORD, Long(*BOUTON_TV)), (TELECOMMANDES_AUCUNE,)),
    # Réglages (quatre pages, 08/10/2026). L'engrenage ouvre la page Écran ; un glisser
    # vers la gauche parti d'un bouton montre la page Apparence sans appuyer le bouton.
    Ecran("reglages-apparence", (Toucher(*BOUTON_SYS), REGLAGES_GLISSER_DEPUIS_UN_BOUTON)),
    Ecran("reglages", (Toucher(*BOUTON_SYS),)),
    # Page Caméra d'un firmware avec la caméra interne : « Caméra » et « Détection de
    # mouvement » allumées, puis éteintes (rendu-host.yml, entrée « camera »). Coupée d'abord.
    Ecran("reglages-camera-coupee", (Toucher(*BOUTON_SYS), REGLAGES_PAGE_PRECEDENTE), a_la_demande=True),
    Ecran("reglages-camera", (Toucher(*BOUTON_SYS), REGLAGES_PAGE_PRECEDENTE, Toucher(*REGLAGES_CAMERA),
                              Toucher(*REGLAGES_CAMERA_MOUVEMENT)),
          (Toucher(*REGLAGES_CAMERA_MOUVEMENT), Toucher(*REGLAGES_CAMERA)), a_la_demande=True),
    Ecran("reglages-curseur", (Toucher(*BOUTON_SYS), REGLAGES_GLISSER_CURSEUR),
          (REGLAGES_CURSEUR_A_100,)),
    Ecran("reglages-langue", (Toucher(*BOUTON_SYS), Toucher(*REGLAGES_PAGES["apparence"]),
                              Toucher(*REGLAGES_LANGUE_SUIVANTE), Toucher(*REGLAGES_LANGUE_NOM)),
          (Toucher(*REGLAGES_ANNULER),)),
    # Page Batterie, par son nom : en charge, puis sans batterie (tension sous 3 V).
    Ecran("reglages-batterie-en-charge",
          (_batterie(True, 60.0, True), Toucher(*BOUTON_SYS), Toucher(*REGLAGES_PAGES["batterie"])),
          SANS_BATTERIE),
    Ecran("reglages-sans-batterie",
          (_batterie(True, tension=TENSION_SANS_BATTERIE), Toucher(*BOUTON_SYS),
           Toucher(*REGLAGES_PAGES["batterie"])),
          SANS_BATTERIE),
    # Page Système (l'ancienne console système) : appui long sur l'engrenage.
    Ecran("console-systeme", (Long(*BOUTON_SYS),)),
    # Ligne « Batterie » de la carte SYSTÈME (discussion #278, 06/10/2026) : batterie
    # détectée (niveau, tension, icône du bandeau), en charge, puis sans batterie (« Sur
    # USB », la prise). Sans l'interrupteur, « console-systeme » montre « Non montée ».
    Ecran("console-batterie", (_batterie(True, 78.0), Long(*BOUTON_SYS)), SANS_BATTERIE),
    Ecran("console-batterie-en-charge", (_batterie(True, 60.0, True), Long(*BOUTON_SYS)), SANS_BATTERIE),
    Ecran("console-sans-batterie",
          (_batterie(True, tension=TENSION_SANS_BATTERIE), Long(*BOUTON_SYS)), SANS_BATTERIE),
    Ecran("console-confirmer-redemarrage-ha", (Long(*BOUTON_SYS), Toucher(*CONSOLE_REDEMARRER_HA)),
          (Toucher(*CONFIRMATION_ANNULER),)),
    Ecran("console-confirmer-reboot", (Long(*BOUTON_SYS), Toucher(*CONSOLE_REBOOT)),
          (Toucher(*CONFIRMATION_ANNULER),)),

    # --- Arcade -----------------------------------------------------------------------
    Ecran("arcade", (Toucher(*BOUTON_TV, apres=1.0),)),

    _jeu("", "fil-dor"),
    _jeu("feu-de-camp", "fil-dor", (_menu(249),)),
    _jeu("marchand", "fil-dor", (_menu(317),)),
    _jeu("equipement", "fil-dor", (_menu(385),)),
    _jeu("reglages", "fil-dor", (_menu(453),)),
    _jeu("statistiques", "fil-dor", (_menu(521),)),
    # La salle de Fil d'Or est tirée d'une graine prise sur lv_tick_get() (marble_game.cpp).
    _jeu("partie", "fil-dor", FIL_DOR_PARTIE, (_menu(24),) + FIL_DOR_ABANDON + FIL_DOR_HUB, stable=False),
    _jeu("pause", "fil-dor", FIL_DOR_PAUSE, FIL_DOR_ABANDON + FIL_DOR_HUB, stable=False),
    _jeu("fin", "fil-dor", FIL_DOR_PAUSE + FIL_DOR_ABANDON, FIL_DOR_HUB, stable=False),

    _jeu("", "arcanoide"),
    _jeu("classement", "arcanoide", (_menu(249),)),
    _jeu("reglages", "arcanoide", (_menu(317),)),
    _jeu("partie", "arcanoide", ARCANOIDE_PARTIE),
    _jeu("pause", "arcanoide", ARCANOIDE_PARTIE + (_menu(24),)),

    _jeu("", "neon-apron", portrait=True),
    _jeu("classement", "neon-apron", (_menu(538, 360),), portrait=True),
    _jeu("reglages", "neon-apron", (_menu(634, 360),), portrait=True),
    _jeu("partie", "neon-apron", NEON_PARTIE, (_menu(70, 360),) + NEON_ABANDON + NEON_HUB, portrait=True),
    _jeu("pause", "neon-apron", NEON_PAUSE, NEON_ABANDON + NEON_HUB, portrait=True),
    _jeu("fin", "neon-apron", NEON_PAUSE + NEON_ABANDON, NEON_HUB, portrait=True),

    _jeu("", "coureur-dor"),
    _jeu("niveaux", "coureur-dor", (_menu(297),)),
    _jeu("classement", "coureur-dor", (_menu(367),)),
    _jeu("reglages", "coureur-dor", (_menu(437),)),
    # Les gardes avancent en temps réel : leur position dépend du moment de la capture.
    _jeu("partie", "coureur-dor", COUREUR_PARTIE, (_menu(24),) + COUREUR_QUITTER + COUREUR_HUB, stable=False),
    _jeu("pause", "coureur-dor", COUREUR_PAUSE, COUREUR_QUITTER + COUREUR_HUB, stable=False),
    _jeu("fin", "coureur-dor", COUREUR_PAUSE + COUREUR_QUITTER, COUREUR_HUB, stable=False),

    _jeu("", "go"),
    _jeu("nouvelle-partie", "go", (_menu(180),)),
    _jeu("statistiques", "go", (_menu(254),)),
    _jeu("reglages", "go", (_menu(328),)),
    _jeu("partie", "go", GO_PARTIE, GO_MENU + GO_ABANDON + GO_APRES_SCORE),
    _jeu("pause", "go", GO_PARTIE + GO_MENU, GO_ABANDON + GO_APRES_SCORE),
    _jeu("score", "go", GO_PARTIE + GO_MENU + GO_ABANDON, GO_APRES_SCORE),

    _jeu("", "trial-poursuite"),
    _jeu("nouvelle-partie", "trial-poursuite", (_menu(272),)),
    _jeu("statistiques", "trial-poursuite", (_menu(416),)),
    _jeu("regles", "trial-poursuite", (_menu(488),)),
    _jeu("reglages", "trial-poursuite", (_menu(560),)),
    _jeu("plateau", "trial-poursuite", TRIAL_PLATEAU, TRIAL_MENU + TRIAL_ABANDON + TRIAL_CONFIRMER),
    _jeu("pause", "trial-poursuite", TRIAL_PLATEAU + TRIAL_MENU, TRIAL_ABANDON + TRIAL_CONFIRMER),
    _jeu("abandon", "trial-poursuite", TRIAL_PLATEAU + TRIAL_MENU + TRIAL_ABANDON, TRIAL_CONFIRMER),

    _jeu("", "dames"),
    _jeu("nouvelle-partie", "dames", (_menu(195),)),
    _jeu("statistiques", "dames", (_menu(355),)),
    _jeu("reglages", "dames", (_menu(435),)),
    _jeu("partie", "dames", DAMES_PARTIE, DAMES_ABANDON + DAMES_HUB),
    _jeu("fin", "dames", DAMES_PARTIE + DAMES_ABANDON, DAMES_HUB),

    _jeu("", "roi-noir"),
    _jeu("nouvelle-partie", "roi-noir", (_menu(241),)),
    _jeu("statistiques", "roi-noir", (_menu(311),)),
    _jeu("reglages", "roi-noir", (_menu(381),)),
    _jeu("partie", "roi-noir", ROI_PARTIE, ROI_MENU + ROI_ABANDON + ROI_RETOUR),
    _jeu("pause", "roi-noir", ROI_PARTIE + ROI_MENU, ROI_ABANDON + ROI_RETOUR),
    _jeu("defaite", "roi-noir", ROI_PARTIE + ROI_MENU + ROI_ABANDON, ROI_RETOUR),

    # La clim « d'ici » de la tuile − / + (14/10/2026) : chaque pièce, trois maisons.
    *ecrans_reglables_clims(PIECES),
    # Le cas signalé par husyildiz (discussion #278) : sur le Bureau, qui a sa clim, choisir
    # l'Enceinte dans la liste ; la zone − / + la montre (avant le 14/10/2026 : la clim du
    # Bureau restait). `fermer` rechoisit la clim (première ligne) avant de quitter le mode HA.
    Ecran("reglables-choix-piece-climat",
          ALLER_PIECE_CLIMAT + (Long(*CONSIGNE_CLIM), Toucher(*LIGNES_REGLABLES[4])),
          (Long(*CONSIGNE_CLIM), Toucher(*LIGNES_REGLABLES[0])) + RETOUR_PIECE_CLIMAT),

    # Roue de la clim (ADR-0036) en dernier, ses modes dépliés : « climr » reçu ne
    # s'efface pas, aucune capture d'après ne doit en dépendre.
    Ecran("roue-clim", (VERS_LA_GAUCHE, VERS_LA_GAUCHE, CLIM_CAPACITES, Long(*TUILES["chambre"]),
                        roue_famille(TUILES["chambre"], ROUE_BOUTONS["clim"], ROUE_MODE)),
          (ROUE_FERMER, ROUE_FERMER, VERS_LA_DROITE, VERS_LA_DROITE)),
    # Roue de la clim par la température de la pièce en mode météo (ADR-0048) : la clim du
    # blueprint, qui n'en a une qu'après « climr » (avant : le carrousel, écrans
    # « climatisation-par-la-piece » et « climatisation-carrousel* »).
    Ecran("roue-clim-temperature-meteo", (CLIM_CAPACITES, Toucher(*SALON)), (ROUE_FERMER,)),
)

# Captures en portrait (pas de rotation en PNG).
PORTRAITS: frozenset = frozenset(e.nom for e in ECRANS if e.portrait)
# Captures qui varient d'un run à l'autre : tools/rendu/comparer.py ne les compare pas.
VARIABLES: frozenset = frozenset(e.nom for e in ECRANS if not e.stable)
