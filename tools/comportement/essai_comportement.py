# -*- coding: utf-8 -*-
"""tools/comportement/essai_comportement.py — L'écran fait-il ce qu'on lui demande ?

La suite pytest relit surtout le texte du firmware : sur 22 pannes de comportement posées exprès,
elle en voyait une (analyse du 27/12/2026). Ici, le vrai code tourne dans la tablette virtuelle ;
on la touche, on lui parle comme Home Assistant, et on regarde ce qu'elle montre et ce qu'elle
envoie : fenêtres, ordres, états reçus, volume, veille, économie d'énergie, connexion.

- Un bouton se trouve par ce qu'il montre (sonde.h dit chaque objet visible, son texte et sa
  place) ; seuls les gestes de l'accueil visent les points de tools/rendu/ecrans.py.
- Chaque scénario a sa tablette neuve et son réseau (`unshare`, l'API écoute toujours sur 6053) ;
  ils tournent tous côte à côte, presque toujours à attendre.
- Le rallumage au toucher et la veille viennent du vrai tab5-hardware.yaml (tablette.py). Le doigt,
  lui, est virtuel : il ne passe ni par la dalle ni par l'écouteur tactile d'ESPHome.

Ce qu'il ne voit pas : la dalle, le son, le Wi-Fi, les automatisations de Home Assistant, et
la beauté de l'écran (tools/rendu/). Le réveil a son essai, tools/reveil/ ; les fuites de
mémoire aussi, tools/sanitizers/fuites.py (PR 731).

Usage (Linux, voir .github/workflows/comportement.yml) :
    python tools/comportement/essai_comportement.py --preparer      # écrit test_comportement.yaml à la racine
    TZ=Europe/Paris esphome compile test_comportement.yaml
    python tools/comportement/essai_comportement.py --programme .esphome/build/tab5-rendu/.pioenvs/tab5-rendu/program
    python tools/comportement/essai_comportement.py --programme … --seulement volets   # mise au point
Code de sortie : 1 si un scénario échoue.
"""
from __future__ import annotations

import argparse
import asyncio
import dataclasses
import datetime
import logging
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

RACINE = Path(__file__).resolve().parents[2]
for _dossier in ("demo", "rendu", "comportement"):
    sys.path.insert(0, str(RACINE / "tools" / _dossier))

import ecrans  # noqa: E402
from scenarios import (PIECES, RANGEE, REGLABLES, SCENES, Piece, Reglable, Tuile, build_etats_tuiles,  # noqa: E402
                       build_jours_bulk_payload, build_tuiles_payload, build_zones_absentes, cle_tuile)
from tablette import CONFIGURATION, Echec, Tablette, configuration  # noqa: E402

CROIX, PLUS, MOINS = "\U000F0156", "\U000F0415", "\U000F0374"
PRECEDENT, SUIVANT = "\U000F0141", "\U000F0142"
HAUT, BAS, GAUCHE, DROITE = "\U000F005D", "\U000F0045", "\U000F004D", "\U000F0054"
HAUT_PARLEUR = "\U000F057E"
TROIS_POINTS = "\U000F01D8"
# Une page des Réglages, pas une fenêtre (tab5_modal_registry_init).
ALIAS = {"System console": "Settings"}
MOIS = ("janvier", "février", "mars", "avril", "mai", "juin", "juillet", "août", "septembre",
        "octobre", "novembre", "décembre")
JOURS = ("Lun", "Mar", "Mer", "Jeu", "Ven", "Sam", "Dim")
# L'extinction est vérifiée toutes les 10 s (tab5-ha-controls.yaml).
PAS_VEILLE_S = 10
# Les scénarios de la veille et de l'inactivité prennent 60 à 110 s, les autres 10 à 40 s.
DUREE_MAX_S = 180


async def maison(t: Tablette) -> None:
    """La maison de la démo : ses pièces, leurs appareils et leurs états."""
    await t.appeler("tab5_maj_zones", absentes=build_zones_absentes(frozenset()))
    await t.appeler("tab5_maj_tuiles", payload=build_tuiles_payload(PIECES, RANGEE, REGLABLES))
    await t.appeler("tab5_maj_emplacements", payload=build_etats_tuiles(PIECES))
    await asyncio.sleep(0.5)
    t.oublier()


async def etat(t: Tablette, payload: str) -> None:
    await t.appeler("tab5_maj_emplacements", payload=payload)
    await asyncio.sleep(0.2)


async def bouton(t: Tablette, texte: str, attendu: tuple[str, str, str]) -> None:
    """Toucher ce texte envoie cet ordre, et rien d'autre."""
    t.oublier()
    await t.toucher((await t.trouver(texte)).centre)
    await t.ordre(attendu, f"« {texte} »")


async def tuile(t: Tablette, point: tuple[int, int], attendu: tuple[str, str, str], quoi: str) -> None:
    t.oublier()
    await t.toucher(point)
    await t.ordre(attendu, quoi)


def sous(objets: list, titre: str) -> list[str]:
    """Les textes de la carte qui porte ce titre."""
    t = next(o for o in objets if o.texte == titre)
    # La plus petite boîte pleine qui contient le titre.
    cartes = [o for o in objets if o.opacite > 0 and o.x1 <= t.x1 and o.x2 >= t.x2 and o.y1 <= t.y1 and o.y2 >= t.y2]
    c = min(cartes, key=lambda o: (o.x2 - o.x1) * (o.y2 - o.y1))
    return [o.texte for o in objets if o.texte and c.x1 <= o.centre[0] <= c.x2 and c.y1 <= o.centre[1] <= c.y2]


def autour(objets: list, dedans):
    """Le bouton qui porte ce texte : la plus petite boîte qui le contient."""
    return min((o for o in objets if o is not dedans and not o.texte and o.x1 <= dedans.x1 and o.x2 >= dedans.x2
                and o.y1 <= dedans.y1 and o.y2 >= dedans.y2), key=lambda o: (o.x2 - o.x1) * (o.y2 - o.y1))


def reglette(objets: list):
    """La luminosité écrite au milieu de l'arc, dans la fenêtre Lumières : le plus grand des pourcentages."""
    return max((o for o in objets if o.texte.endswith(" %")), key=lambda o: o.y2 - o.y1)


# ─── Scénarios ──────────────────────────────────────────────────────────────

async def fenetres(t: Tablette) -> None:
    """Chaque écran du choix « Aller à l'écran » s'ouvre, et sa croix le ferme."""
    await maison(t)
    await t.ouvrir("Weather")
    await t.attendre(lambda: t.valeur("Écran courant") == "Weather", 7, "Home Assistant ne sait pas quelle fenêtre est ouverte")
    for ecran in t.entites["Aller à l'écran"].options[2:]:
        nom = ALIAS.get(ecran, ecran)
        t.choisir("Aller à l'écran", ecran)
        await t.attendre_fenetre(nom, f"« {ecran} » ne s'ouvre pas")
        await t.toucher((await t.trouver(CROIX)).centre)
        await t.attendre_fenetre("Home", f"« {ecran} » : la croix ne ferme pas")


async def gestes(t: Tablette) -> None:
    """Les appuis de l'accueil ouvrent la bonne fenêtre."""
    await maison(t)
    await etat(t, "solaire|60;")  # sans production solaire, le bouton HA n'ouvre pas Énergie
    for point, duree, nom in ((ecrans.HEURES, 1200, "Alarm"), (ecrans.DATE, 1200, "Calendar"),
                              (ecrans.MICRO, 1200, "Voice assistant"), (ecrans.BOUTON_HA, 1200, "Energy"),
                              (ecrans.BOUTON_SYS, 100, "Settings"), (ecrans.BOUTON_TV, 1200, "TV remote")):
        await t.toucher(point, duree)
        await t.attendre_fenetre(nom, f"l'appui en {point} n'ouvre pas {nom}")
        await t.toucher((await t.trouver(CROIX)).centre)
        await t.attendre_fenetre("Home", f"{nom} : la croix ne ferme pas")


async def glissements(t: Tablette) -> None:
    """Un bouton touché en glissant : la fenêtre l'écoute sans rien bouger derrière, aucun appareil n'est commandé."""
    async def bas() -> list[str]:
        return [o.texte for o in await t.voir() if o.texte and o.y1 > 500]

    avant = await bas()
    t.client.button_command(t.entites["Réveil : tester"].key)
    await t.attendre_fenetre("Alarm ringing", "le réveil ne sonne pas")
    x, y = (await t.trouver("Arrêter")).centre
    await t.glisser((x + 40, y), (x - 120, y))
    await t.attendre_fenetre("Home", "« Arrêter » touché en glissant n'arrête pas le réveil")
    if (apres := await bas()) != avant:
        raise Echec(f"la page a changé derrière le réveil : {avant} puis {apres}")
    t.choisir("Aller à l'écran", "System console")
    await t.attendre_fenetre("Settings", "la page Système ne s'ouvre pas")
    for ouvrir, question in (("Reboot tablette", "Redémarrer la tablette ?"),
                             ("Redémarrer HA", "Redémarrer Home Assistant ?")):
        await t.toucher((await t.trouver(ouvrir)).centre)
        t.oublier()
        x, y = (await t.trouver("Confirmer")).centre
        await t.glisser((x + 60, y), (x - 60, y))
        vus = await t.textes()
        if question not in vus or "esphome.tab5_redemarrage_ha_confirme" in [e for e, _ in t.evenements]:
            raise Echec(f"« {question} » confirmé par un glissement ({vus})")
        x, y = (await t.trouver("Annuler")).centre
        await t.glisser((x + 60, y), (x - 60, y))
        vus = await t.textes()
        if ouvrir not in vus or question in vus:
            raise Echec(f"« {question} », « Annuler » touché en glissant : la page change, ou la question reste")
    await t.toucher((await t.trouver("Redémarrer HA")).centre)
    await t.toucher((await t.trouver("Confirmer")).centre)
    await t.evenement("esphome.tab5_redemarrage_ha_confirme")
    # Changer de langue redémarre la tablette : ici, seulement glissé.
    await t.toucher((await t.trouver("Apparence")).centre)
    # ‹ › montre une autre langue sans rien changer ; toucher son nom ouvre la question.
    langue = await t.trouver("Français")
    suivante = min((o for o in t.objets if o.texte == SUIVANT and o.x1 > langue.x2),
                   key=lambda o: abs(o.centre[1] - langue.centre[1]))
    await t.toucher(suivante.centre)
    await asyncio.sleep(0.4)
    if "Changer de langue ?" in await t.textes():
        raise Echec("› change de langue avant qu'on ait touché son nom")
    await t.toucher(langue.centre)
    x, y = (await t.trouver("Confirmer")).centre
    await t.glisser((x + 60, y), (x - 60, y))
    if "Changer de langue ?" not in await t.textes():
        raise Echec("changement de langue confirmé par un glissement")
    await t.toucher((await t.trouver("Annuler")).centre)

    async def commande(quoi: str, point: tuple[int, int], attendu: tuple[str, str, str]) -> None:
        """Glisser depuis ce point n'envoie rien ; le toucher envoie cet ordre."""
        x, y = point
        t.oublier()
        await t.glisser(point, (x + (160 if x < 1000 else -160), y))
        await asyncio.sleep(0.4)
        t.lire()
        if t.ordres():
            raise Echec(f"glissement parti de {quoi} : {t.ordres()}")
        await tuile(t, point, attendu, quoi)

    async def pastille(nom: str) -> tuple[int, int]:
        """La pastille d'une ligne, à gauche de son nom (coupé faute de place : son début suffit)."""
        noms = [o for o in await t.voir() if o.texte.startswith(nom) and o.y1 > 80]  # sous le titre
        if not noms:
            raise Echec(f"aucune ligne « {nom} » dans la fenêtre {t.etat['fenetre']}")
        o = min(noms, key=lambda o: o.x1)
        return o.x1 - 44, o.centre[1] + 15

    # Une seule pièce : les fenêtres Lumières et Volets n'ont pas de page à tourner.
    salon = {0: PIECES[0]}
    await t.appeler("tab5_maj_tuiles", payload=build_tuiles_payload(salon, RANGEE, REGLABLES))
    await etat(t, build_etats_tuiles(salon))
    await etat(t, "t01|open|50|;")
    await t.ouvrir("Lights")
    await commande("« Tout éteindre »", (await t.trouver("Tout éteindre")).centre, ("p0", "eteindre", ""))
    await commande("« 35 % »", (await t.trouver("35 %")).centre, ("t02", "luminosite_pct", "35"))
    x, y = (await t.trouver("Chaud")).centre
    await commande("« Chaud »", (x, y), ("t02", "couleur", "warmwhite"))
    await commande("la première couleur", (x - 8, y + 105), ("t02", "couleur", "gold"))  # sous « Chaud »
    await commande("la pastille d'une lampe", await pastille("Lampe d'am"), ("t02", "basculer", ""))
    await t.ouvrir("Shutter")
    await commande("« Ouvrir » du volet", (await t.trouver("Ouvrir")).centre, ("t01", "ouvrir", ""))
    # Un second volet dans la pièce : « Tout… » et › répondent au toucher, jamais à un glissement.
    await deux_volets(t, "t01|open|50|;t05|open|50|;")
    for texte, action in (("Tout ouvrir", "ouvrir"), ("Tout fermer", "fermer")):
        x, y = (await t.trouver(texte)).centre
        t.oublier()
        await t.glisser((x, y), (x - 160, y))
        await asyncio.sleep(0.4)
        t.lire()
        if t.ordres():
            raise Echec(f"glissement parti de « {texte} » : {t.ordres()}")
        await tout_ordonner(t, texte, action)
    x, y = (await t.trouver(SUIVANT)).centre
    await t.glisser((x, y), (x - 160, y))
    if "Volet du salon" not in await t.textes():
        raise Echec("› touché en glissant change de volet")
    await t.appeler("tab5_maj_tuiles", payload=build_tuiles_payload(salon, RANGEE, REGLABLES))
    await etat(t, "t01|open|50|;")
    # Ni la fenêtre d'un appareil ni la roue n'ont de pages.
    t.choisir("Aller à l'écran", "Home")
    await t.attendre_fenetre("Home", "la fenêtre Volets ne se ferme pas")
    await t.toucher(ecrans.TUILE_SCENE, 1200)
    await t.attendre_fenetre("Device", "l'appui long sur la scène n'ouvre pas sa fenêtre")
    await commande("le bouton de la scène", ecrans.BOUTON_APPAREIL, ("t04", "lancer", ""))
    t.choisir("Aller à l'écran", "Home")
    await t.attendre_fenetre("Home", "la fenêtre de la scène ne se ferme pas")
    await t.toucher(ecrans.TUILE_VOLET, 1200)
    roue = ecrans.roue_centres(*ecrans.TUILE_VOLET, ecrans.ROUE_BOUTONS["volet"])
    await commande("« Fermer » de la roue", roue[3], ("t01", "fermer", ""))  # Maison, Ouvrir, Stop, Fermer…
    await t.toucher(ecrans.TUILE_VOLET, 1200)
    await t.toucher(roue[ecrans.ROUE_POSITION])  # le second anneau se déplie
    await commande("« 75 % » de la roue", (await t.trouver("75 %")).centre, ("t01", "position", "75"))


async def glissements_imprecis(t: Tablette, rates: list[str]) -> None:
    """Un glissement parti d'à côté d'un curseur change de page, d'à côté de − ne fait rien ; un
    toucher au même endroit règle."""

    def curseurs(largeur: int, hauteur: int) -> list:
        """Les curseurs visibles de cette taille, le plus à droite en dernier."""
        return sorted((o for o in t.objets if (o.x2 - o.x1 + 1, o.y2 - o.y1 + 1) == (largeur, hauteur)),
                      key=lambda o: o.x1)

    def reglages() -> list:
        return t.ordres() + [d for _, d in t.evenements if d.get("action") in ("volume", "position")]

    async def page(onglet: str) -> None:
        await t.ouvrir("Weather")
        await t.ouvrir("Music")
        await t.toucher((await t.trouver(onglet)).centre)
        await asyncio.sleep(0.5)
        await t.voir()

    async def glisse(quoi: str, x: int, y: int) -> None:
        """400 px vers la gauche depuis (x, y) : aucun réglage ne part."""
        t.oublier()
        await t.glisser((x, y), (x - 400, y))
        await asyncio.sleep(0.7)  # l'envoi d'une consigne attend que le doigt s'arrête
        await t.voir()
        if envois := reglages():
            rates.append(f"glissement parti {quoi} : {envois}")

    for service in (ecrans.LECTEUR_EN_PAUSE, ecrans.MUSIQUE_PIECES_MA):
        await t.appeler(service.nom, **dict(service.donnees))
    for onglet, quoi, taille, dy in (("Lecture", "au-dessus du volume", (340, 14), -30),
                                     ("Lecture", "sous le volume", (340, 14), 20),
                                     ("Lecture", "sous la barre de lecture", (508, 14), 38),
                                     ("Pièces", "au-dessus du volume d'une pièce", (140, 12), -18),
                                     ("Pièces", "sous le volume d'une pièce", (140, 12), 16)):
        await page(onglet)
        curseur = curseurs(*taille)[-1]
        x, y = curseur.x2 - 20, curseur.centre[1] + dy
        await glisse(quoi, x, y)
        if curseurs(*taille):
            rates.append(f"glissement parti {quoi} : la page n'a pas changé")
        await page(onglet)
        t.oublier()
        await t.toucher((x, y))
        await asyncio.sleep(0.5)
        t.lire()
        part = (x - curseur.x1) / (curseur.x2 - curseur.x1 + 1)
        attendu = round(part * (254 if taille[0] == 508 else 100))
        if [round(float(d["valeur"])) for d in reglages()] != [attendu]:
            rates.append(f"toucher {quoi} : {reglages()}, {attendu} attendu")
        # Un appui long ne règle rien. Dans Pièces, il ouvre la roue de la carte : le toucher
        # suivant la referme sans rien régler.
        await page(onglet)
        t.oublier()
        await t.toucher((x, y), 1200)
        if onglet == "Pièces":
            await asyncio.sleep(0.5)
            await t.toucher((x, y))
        await asyncio.sleep(0.5)
        t.lire()
        if reglages():
            rates.append(f"appui long {quoi} : {reglages()}")
    # Une pièce dont le volume est caché (la TV éteinte) : sa carte répond à la place du curseur.
    await page("Pièces")
    nom = await t.trouver("TV Samsung")
    t.oublier()
    await t.toucher((nom.x1 + 72, nom.y1 + 85))  # le milieu du curseur, vu du nom (musique_piece.yaml)
    await asyncio.sleep(0.5)
    t.lire()
    if [(d["action"], d["piece"]) for e, d in t.evenements if e == "esphome.tab5_musique"] != [("montrer", "4")]:
        rates.append(f"toucher à la place d'un volume caché : {t.evenements}")
    # Une barre de lecture qu'on ne peut pas déplacer (sans « s ») : rien ne bouge, rien ne part.
    fixe = dict(ecrans.LECTEUR_EN_PAUSE.donnees)
    fixe["etat"] = fixe["etat"].replace("|lsvmpnaro|", "|lvmpnaro|")
    await t.appeler("tab5_maj_lecteur", **fixe)
    await page("Lecture")
    barre, avant = curseurs(508, 14)[-1], await t.textes()
    t.oublier()
    await t.toucher((barre.x2 - 20, barre.centre[1] + 38))
    await asyncio.sleep(0.5)
    if reglages() or await t.textes() != avant:
        rates.append(f"toucher sous une barre de lecture fixe : {reglages()}, {await t.textes()}")
    await t.ouvrir("Home")
    moins = (await t.trouver(MOINS)).centre
    await glisse("de −", *moins)
    await glisse("de la droite de −", moins[0] + 26 + 14, moins[1])


async def doigt_imprecis(t: Tablette) -> None:
    """À côté du dessin d'un petit bouton, c'est lui qui répond, et rien de voisin."""
    rates: list[str] = []

    async def a_cote(quoi: str, objet, dx: int, dy: int, fenetre: str, ordres: list = (), page: str | None = None) -> None:
        """Un toucher à (dx, dy) du milieu de `objet` : la fenêtre, le texte et les ordres qui suivent."""
        t.oublier()
        x, y = objet.centre
        await t.toucher((x + dx, max(2, y + dy)))
        await asyncio.sleep(0.7)  # l'envoi d'une consigne attend que le doigt s'arrête
        vus = await t.textes()
        if t.etat["fenetre"] != fenetre or t.ordres() != list(ordres) or (page is not None and page not in vus):
            rates.append(f"{quoi} : fenêtre {t.etat['fenetre']}, ordres {t.ordres()}")

    await maison(t)
    await t.appeler("tab5_maj_clim", **{**SCENES[0].clim, "target": "21.0"})
    await t.attendre_vue(lambda vus: {PLUS, MOINS} <= {o.texte for o in vus}, 3, "− et + absents de l'accueil")
    # Un bouton de 52 px : 26 du milieu au bord.
    await a_cote("− de l'accueil, à sa droite", await t.trouver(MOINS), 26 + 14, 0, "Home", [("clim", "consigne", "20.5")])
    await a_cote("+ de l'accueil, dans le coin", await t.trouver(PLUS), 26 + 8, 26 + 6, "Home", [("clim", "consigne", "21")])
    # Dans chaque accueil, dont les − et + n'ont ni la même place ni la même largeur : la marge
    # de − et + s'arrête avant la valeur, qui ouvre toujours sa fenêtre.
    for nom, demi, marge, valeur in (("Alerts", 32, 4, 62), ("Today", 34, 0, 41), ("Classic", 26, 16, 68)):
        t.choisir("Tab5 Interface", nom)
        await t.attendre(lambda: t.valeur("Tab5 Interface") == nom, 3, f"interface « {nom} » refusée")
        await asyncio.sleep(0.5)
        await a_cote(f"{nom} : − au bord de la tuile", await t.trouver(MOINS), -(demi + 10), 0, "Home",
                     [("clim", "consigne", "20.5")])
        await a_cote(f"{nom} : + du côté de la valeur", await t.trouver(PLUS), -(demi + marge - 2), -(26 + 6), "Home",
                     [("clim", "consigne", "21")])
        await a_cote(f"{nom} : la valeur, près de −", await t.trouver(MOINS), valeur, 0, "Air conditioning")
        t.choisir("Aller à l'écran", "Home")
        await t.attendre_fenetre("Home", f"{nom} : la fenêtre de la clim ne se ferme pas")
    # Onglets, en bas de l'écran : 50 px de haut, 25 du milieu au bord.
    for dy in (-25 - 10, 25 + 5 + 8):
        await t.ouvrir("Settings")
        await a_cote(f"onglet « Apparence » à {dy} px", await t.trouver("Apparence"), 0, dy, "Settings", page="Thème")
    await t.ouvrir("Weather")  # les Réglages rouvrent sur leur première page
    await t.ouvrir("Settings")
    onglet = await t.trouver("Apparence")
    await a_cote("entre deux onglets", onglet, autour(t.objets, onglet).x2 + 2 - onglet.centre[0], 0, "Settings",
                 page="Luminosité")
    # Un glissement qui finit sous la croix n'est pas un toucher.
    await t.ouvrir("House")
    x, y = (await t.trouver(CROIX)).centre
    await t.glisser((x - 300, y + 24), (x, y + 28))
    await asyncio.sleep(0.5)
    t.lire()
    if t.etat["fenetre"] != "House":
        rates.append("un glissement fini sous la croix ferme la fenêtre")
    # Posé à gauche de la croix, le doigt roule de 3 mm vers elle : rien ne se ferme.
    await t.ouvrir("Settings")
    x, y = (await t.trouver(CROIX)).centre
    await t.glisser((x - 44, y), (x - 10, y))
    await asyncio.sleep(0.5)
    t.lire()
    if t.etat["fenetre"] != "Settings":
        rates.append("un doigt qui roule d'à côté de la croix jusqu'à elle ferme la fenêtre")
    await t.ouvrir("Weather")
    await a_cote("sous la croix", await t.trouver(CROIX), 0, 28 + 12, "Home")
    # Maison : « ⋯ » (36 px) ouvre, le reste de la ligne commande ; « Éteindre les lumières », voisin
    # de la croix, ne devient pas plus facile à toucher.
    await t.ouvrir("House")
    chevet = await t.trouver("Chevet")
    plus = min((o for o in t.objets if o.texte == "\U000F01D8" and o.x1 > chevet.x1 and o.y1 > chevet.y1),
               key=lambda o: (o.y1 - chevet.y1) + (o.x1 - chevet.x1))
    await a_cote("à gauche de « ⋯ »", plus, -(18 + 40), 0, "House", [("t20", "basculer", "")])
    await a_cote("juste à gauche de « ⋯ »", plus, -(18 + 20), 0, "House")
    # Sa roue est ouverte : le premier toucher ailleurs la referme, le second commande.
    prise = await t.trouver("Ordinateur")
    await a_cote("« ⋯ » n'a rien ouvert", prise, 0, 0, "House")
    await a_cote("roue refermée", prise, 0, 0, "House", [("t30", "allumer", "")])
    await t.ouvrir("House")
    eteindre = await t.trouver("Éteindre les lumières")
    await a_cote("sous « Éteindre les lumières »", eteindre, 100, 28 + 6, "House")
    await a_cote("à droite de « Éteindre les lumières »", eteindre, 130 + 25, 0, "House")
    await a_cote("au-dessus de « Éteindre les lumières »", eteindre, 100, -32, "House")
    # Le curseur du volume de Musique : 14 px de dessin.
    await t.appeler("tab5_maj_lecteur", lecteurs="Salon|tv;Cuisine|speaker",
                    etat="1|Cuisine|speaker|playing|Le vent du large|Les Marées|Carnets|Spotify|83|254|42|0|0|off|lspnvmar|")
    await t.ouvrir("Music")
    await t.trouver("42 %")
    curseur = next(o for o in t.objets if (o.x2 - o.x1, o.y2 - o.y1) == (339, 13))
    for dy in (-25, 18):
        t.oublier()
        await t.toucher((curseur.x1 + 170, curseur.centre[1] + dy))
        await asyncio.sleep(0.5)
        t.lire()
        if not any(e == "esphome.tab5_lecteur" and d["action"] == "volume" for e, d in t.evenements):
            rates.append(f"curseur du volume à {dy} px : {t.evenements}")
    # Ses onglets, sur la ligne du titre (44 px, 14 px sous le haut de la carte) : dans la carte, puis
    # au-dessus, sur le voile qui sinon fermerait la fenêtre.
    pieces = ecrans.MUSIQUE_PIECES_MA
    for dy in (-22 - 10, -22 - 14 - 12, 22 + 8):
        await t.appeler(pieces.nom, **dict(pieces.donnees))
        await t.ouvrir("Music")
        await a_cote(f"onglet « Pièces » de Musique à {dy} px", await t.trouver("Pièces"), 0, dy, "Music", page="Tout séparer")
        await t.ouvrir("Weather")  # Musique rouvre sur sa première page
    await glissements_imprecis(t, rates)
    if rates:
        raise Echec(" ; ".join(rates))


async def inactivite(t: Tablette) -> None:
    """Une fenêtre oubliée se ferme seule, au bout de son délai et pas avant."""
    jetons = (RACINE / "Tab5/socle/tab5_tokens.h").read_text(encoding="utf-8")
    delai = int(re.search(r"\bPOPUP_MS\s*=\s*(\d+)", jetons).group(1)) / 1000
    await t.ouvrir("Weather")
    await t.toucher((await t.trouver("Météo")).centre)  # le titre : rien à toucher là, mais un doigt
    debut = time.monotonic()
    while time.monotonic() < debut + delai - 3:
        t.lire()
        if t.etat["fenetre"] != "Weather":
            raise Echec(f"Météo fermée seule après {time.monotonic() - debut:.0f} s, pour {delai:.0f} s réglées")
        await asyncio.sleep(0.1)
    await t.attendre_fenetre("Home", f"Météo encore ouverte après {delai + 5:.0f} s", 8)


async def lampes(t: Tablette) -> None:
    """Une lampe : l'ordre part à la bonne, son état s'affiche partout."""
    await maison(t)
    await tuile(t, ecrans.TUILES["chambre"], ("t02", "basculer", ""), "tuile de la lampe d'ambiance")
    await tuile(t, ecrans.TUILES["salon"], ("t03", "basculer", ""), "tuile du plafonnier")
    await t.ouvrir("Lights")
    await bouton(t, "35 %", ("t02", "luminosite_pct", "35"))
    await t.toucher((await t.trouver("Plafonnier")).centre)
    await bouton(t, "65 %", ("t03", "luminosite_pct", "65"))
    await bouton(t, "Tout éteindre", ("p0", "eteindre", ""))
    for payload, texte in (("t03|on|128|;", "50 %"), ("t03|off|nan|;", "Éteint"), ("t03|on|255|;", "100 %")):
        await etat(t, payload)
        await t.attendre_vue(lambda vus: texte in sous(vus, "Plafonnier"), 3, f"{payload} : la liste ne dit pas {texte}")
        niveau = "0 %" if texte == "Éteint" else texte
        await t.attendre_vue(lambda vus: reglette(vus).texte == niveau, 3, f"{payload} : la réglette ne dit pas {niveau}")
    await t.ouvrir("House")
    await bouton(t, "Chevet", ("t20", "basculer", ""))
    t.oublier()
    await t.toucher((await t.trouver("Éteindre les lumières")).centre)
    await t.attendre(lambda: len(t.ordres()) >= 3, 3, "« Éteindre les lumières » : des pièces manquent")
    if sorted(t.ordres()) != [(p, "eteindre", "") for p in ("p0", "p2", "p4")]:
        raise Echec(f"« Éteindre les lumières » : {t.ordres()}")


async def tablier(t: Tablette) -> tuple[int, int]:
    """Le milieu du volet dessiné, dans la fenêtre Volets."""
    croix, ouvrir = await t.trouver(CROIX), await t.trouver("Ouvrir")
    dessin = max((o for o in t.objets if o.y1 > croix.y2 and o.x2 < ouvrir.x1),
                 key=lambda o: (o.x2 - o.x1) * (o.y2 - o.y1))
    return dessin.centre


async def deux_volets(t: Tablette, etats: str) -> None:
    """Le salon seul, avec un second volet, « Store » (t05) ; la fenêtre Volets ouverte sur le premier."""
    salon = {0: dataclasses.replace(PIECES[0], tuiles={**PIECES[0].tuiles, 5: Tuile("vol", "Store", "store")})}
    await t.appeler("tab5_maj_tuiles", payload=build_tuiles_payload(salon, RANGEE, REGLABLES))
    await etat(t, etats)
    await t.ouvrir("Shutter")
    await t.attendre_vue(lambda vus: {"Volet du salon", "Tout ouvrir"} <= {o.texte for o in vus}, 3,
                         "deux volets dans la pièce : « Tout ouvrir » ne s'affiche pas")


async def tout_ordonner(t: Tablette, texte: str, action: str) -> None:
    """« Tout ouvrir » ou « Tout fermer » : un ordre par volet de la pièce."""
    t.oublier()
    await t.toucher((await t.trouver(texte)).centre)
    await t.attendre(lambda: len(t.ordres()) >= 2, 3, f"« {texte} » : un volet manque")
    await asyncio.sleep(0.4)
    t.lire()
    if sorted(t.ordres()) != [("t01", action, ""), ("t05", action, "")]:
        raise Echec(f"« {texte} » : {t.ordres()}")


async def volets(t: Tablette) -> None:
    """Un volet : ouvrir, fermer, arrêter, selon ce qu'il fait ; sa position s'affiche ; ‹ › passent au suivant."""
    await maison(t)
    for payload, commande in (("t01|opening|45|;", "arreter"), ("t01|open|100|;", "fermer"), ("t01|closed|0|;", "ouvrir")):
        await etat(t, payload)
        await tuile(t, ecrans.TUILE_VOLET, ("t01", commande, ""), f"tuile du volet ({payload})")
    # Sans retour d'état (« unknown ») : l'ordre envoyé se lit 2 s, un second appui n'envoie pas l'inverse.
    await etat(t, "t01|unknown|nan|;")
    await tuile(t, ecrans.TUILE_VOLET, ("t01", "ouvrir", ""), "volet sans état")
    await t.toucher(ecrans.TUILE_VOLET)
    await asyncio.sleep(0.4)
    t.lire()
    if t.ordres():
        raise Echec(f"volet sans état, second appui rapide : {t.ordres()}")
    await t.ouvrir("House")
    await asyncio.sleep(2)
    await bouton(t, "Volet du salon", ("t01", "fermer", ""))  # le nom, sur toute la largeur de la ligne
    if "Fermer" not in await t.textes():
        raise Echec("volet sans état : l'ordre envoyé ne se lit pas")
    await t.attendre_vue(lambda vus: "Fermer" not in [o.texte for o in vus], 3, "l'ordre envoyé reste affiché")
    await t.ouvrir("Shutter")
    for texte, commande in (("Ouvrir", "ouvrir"), ("Stop", "arreter"), ("Fermer", "fermer")):
        await bouton(t, texte, ("t01", commande, ""))
    for payload, position, mot in (("t01|open|30|;", "30", "Partiel"), ("t01|closed|0|;", "0", "Fermé")):
        await etat(t, payload)
        await t.attendre_vue(lambda vus: {position, mot} <= {o.texte for o in vus}, 3, f"{payload} mal affiché")
    # Le tablier dessiné suit le doigt : vers le haut le volet s'ouvre, vers le bas il se ferme.
    x, milieu = await tablier(t)
    for sens, course, mini, maxi in (("haut", -120, 65, 85), ("bas", 120, 15, 35)):
        await etat(t, "t01|open|50|;")
        t.oublier()
        await t.glisser((x, milieu), (x, milieu + course))
        await t.attendre(t.ordres, 3, f"volet glissé vers le {sens} : aucun ordre envoyé")
        await asyncio.sleep(0.4)
        t.lire()
        [(cle, action, valeur), *reste] = t.ordres()
        if reste or (cle, action) != ("t01", "position") or not mini <= float(valeur) <= maxi:
            raise Echec(f"volet à 50 % glissé vers le {sens} : {t.ordres()}, entre {mini} et {maxi} % attendu")
    # Seul dans sa pièce : rien à faire défiler, rien à commander d'un coup.
    if de_trop := {"Tout ouvrir", "Tout fermer", PRECEDENT, SUIVANT} & set(await t.textes()):
        raise Echec(f"un seul volet dans la pièce, et pourtant {de_trop}")
    # Deux volets : › et ‹ montrent l'autre avec sa position, et les commandes vont à celui qu'on voit.
    await deux_volets(t, "t01|open|50|;t05|open|20|;")
    for fleche, nom, position, cle in ((SUIVANT, "Store", "20", "t05"), (SUIVANT, "Volet du salon", "50", "t01"),
                                       (PRECEDENT, "Store", "20", "t05")):
        await t.toucher((await t.trouver(fleche)).centre)
        await t.attendre_vue(lambda vus: {nom, position} <= {o.texte for o in vus}, 3, f"la flèche ne montre pas {nom}")
        await bouton(t, "Fermer", (cle, "fermer", ""))
    await tout_ordonner(t, "Tout ouvrir", "ouvrir")


async def appareils(t: Tablette) -> None:
    """Télévision, scène, script à confirmer, télécommande : chacun son ordre."""
    await maison(t)
    await tuile(t, ecrans.TUILE_SCENE, ("t04", "lancer", ""), "tuile de la scène")
    await t.ouvrir("House")
    je_pars = (await t.trouver("Je pars")).centre
    await t.toucher(je_pars)
    await asyncio.sleep(0.4)
    t.lire()
    if t.ordres():
        raise Echec(f"« Je pars » part sans confirmation : {t.ordres()}")
    await tuile(t, je_pars, ("t13", "lancer", ""), "« Je pars » confirmé")
    # Un volet à confirmer : l'ordre armé part, quel que soit le geste qui confirme.
    await volet_a_confirmer(t)
    nom = (await t.trouver("Store")).centre
    plus = min((o.centre for o in t.objets if o.texte == TROIS_POINTS and o.centre[1] > nom[1]),
               key=lambda p: (p[0] - nom[0]) ** 2 + (p[1] - nom[1]) ** 2)
    t.oublier()
    await t.toucher(plus)
    demande = (await t.trouver("Confirmer ?")).centre
    if t.ordres():
        raise Echec(f"« ⋯ » d'un volet à confirmer : parti sans confirmation, {t.ordres()}")
    await tuile(t, demande, ("t01", "ouvrir", ""), "volet ouvert, « ⋯ » puis « Confirmer ? »")
    await confirmer_volet(t, (nom, 100), (plus, 100), "fermer", "volet ouvert, son nom puis « ⋯ »")
    await t.toucher((await t.trouver(CROIX)).centre)
    await t.attendre_fenetre("Home", "la fenêtre Maison ne se ferme pas")
    await confirmer_volet(t, (ecrans.TUILE_VOLET, 1200), (ecrans.TUILE_VOLET, 100), "ouvrir", "accueil, long puis court")
    await maison(t)
    await t.ouvrir("House")
    await etat(t, "t42|paused|nan|;")
    await t.attendre_vue(lambda vus: "Pause" in [o.texte for o in vus], 3, "enceinte en pause mal affichée")
    if (vus := (await t.textes())).count(hors := "Hors ligne") != 1:  # la prise du portail, écrite en entier
        raise Echec(f"un seul appareil est hors ligne, « {hors} » est écrit {vus.count(hors)} fois")
    await t.ouvrir("TV remote")
    for texte, touche in (("OK", "ENTER"), (HAUT, "UP"), (BAS, "DOWN"), (GAUCHE, "LEFT"), (DROITE, "RIGHT"),
                          (PLUS, "VOLUP"), (MOINS, "VOLDOWN")):
        await bouton(t, texte, ("tv", "touche", f"KEY_{touche}"))


async def climatisation(t: Tablette) -> None:
    """La clim : son mode, sa consigne en un seul envoi, et ce que Home Assistant en dit."""
    await maison(t)
    clim = {**SCENES[0].clim, "target": "21.0"}

    async def confirmer(**change: str) -> None:
        """Home Assistant répond à chaque ordre par le nouvel état, comme en vrai."""
        clim.update(change)
        await t.appeler("tab5_maj_clim", **clim)

    async def consigne(texte: str, attendu: str) -> None:
        await bouton(t, texte, ("clim", "consigne", attendu))
        await confirmer(target=str(float(attendu)))

    await confirmer()
    # Les − et + de la carte de l'accueil, puis ceux de la fenêtre : deux codes différents.
    await t.attendre_vue(lambda vus: {PLUS, MOINS} <= {o.texte for o in vus}, 3, "− et + absents de l'accueil")
    await consigne(PLUS, "21.5")
    await consigne(MOINS, "21")
    await t.ouvrir("Air conditioning")
    await bouton(t, "Chaud", ("clim", "mode", "heat"))
    await confirmer(mode="heat")
    await bouton(t, "Éteint", ("clim", "eteindre", ""))
    await confirmer(mode="off")
    # Une télécommande a tout changé : personne n'a rien demandé à l'écran.
    await confirmer(mode="heat", target="24.5")
    await t.attendre_vue(lambda vus: "24.5" in [o.texte for o in vus], 3, "consigne de 24,5 ° pas affichée")
    t.oublier()
    plus = (await t.trouver(PLUS)).centre
    await t.toucher(plus, 60)
    await t.toucher(plus, 60)
    await t.ordre(("clim", "consigne", "25.5"), "deux appuis sur +")
    await confirmer(target="25.5")
    await consigne(MOINS, "25")

    # L'appareil n'exécute pas l'ordre : Home Assistant n'envoie rien, l'écran revient seul à l'état réel.
    accent = (await t.trouver("Chaud")).couleur

    def allumes(vus: list) -> set[str]:
        return {o.texte for o in vus if o.texte in ("Froid", "Chaud", "Éteint") and o.couleur == accent}

    def montre(vus: list) -> tuple[set[str], set[str]]:
        return allumes(vus), {"25.0", "25.5"} & {o.texte for o in vus}

    if (vu := montre(await t.voir())) != ({"Chaud"}, {"25.0"}):
        raise Echec(f"clim en chaud à 25 ° : {vu}")
    await bouton(t, PLUS, ("clim", "consigne", "25.5"))
    await bouton(t, "Froid", ("clim", "mode", "cool"))
    await t.attendre_vue(lambda vus: montre(vus) == ({"Froid"}, {"25.5"}), 2, "l'ordre ne s'affiche pas tout de suite")
    await t.attendre_vue(lambda vus: montre(vus) == ({"Chaud"}, {"25.0"}), 14, "ordre sans réponse : l'écran ne revient pas")
    # Hors ligne : aucun mode encadré, un appui n'y change rien.
    await confirmer(mode="unavailable", target="nan")
    await t.attendre_vue(lambda vus: not allumes(vus), 3, "clim hors ligne, un mode reste encadré")
    await t.toucher((await t.trouver("Froid")).centre)
    await asyncio.sleep(0.5)
    if vu := allumes(await t.voir()):
        raise Echec(f"clim hors ligne, l'appui encadre {vu}")
    await confirmer(mode="heat", target="25.0")
    await t.toucher((await t.trouver(CROIX)).centre)
    await t.attendre_fenetre("Home", "la fenêtre de la clim ne se ferme pas")

    # La même règle sur la tuile − / +, réglée sur l'enceinte (35 %).
    await t.toucher(ecrans.CONSIGNE_CLIM, 1200)
    await asyncio.sleep(0.5)
    await t.toucher(ecrans.LIGNES_REGLABLES[4])
    await etat(t, "r3|playing|35;")
    await t.attendre_vue(lambda vus: "35 %" in [o.texte for o in vus], 3, "l'enceinte n'est pas sur la tuile − / +")
    await bouton(t, PLUS, ("r3", "regler", "40"))
    await t.attendre_vue(lambda vus: "40 %" in [o.texte for o in vus], 2, "tuile − / + : l'ordre ne s'affiche pas")
    await t.attendre_vue(lambda vus: "35 %" in [o.texte for o in vus], 14, "tuile − / + : l'ordre sans réponse reste")
    await bouton(t, PLUS, ("r3", "regler", "40"))
    await etat(t, "r3|playing|40;")
    await asyncio.sleep(11)
    if "40 %" not in await t.textes():
        raise Echec("tuile − / + : l'ordre confirmé ne reste pas")
    # Un volet met plus de 10 s à arriver : l'écran garde l'ordre, et le + suivant part de lui.
    store = Reglable("vol", "Store", bornes=("0", "100", "10", "%"), etat="open", valeur="50")
    await t.appeler("tab5_maj_tuiles", payload=build_tuiles_payload(PIECES, RANGEE, (*REGLABLES, store)))
    await etat(t, "r4|open|50;")
    await t.toucher(ecrans.CONSIGNE_CLIM, 1200)
    await asyncio.sleep(0.5)
    await t.toucher(ecrans.LIGNES_REGLABLES[5])
    await t.attendre_vue(lambda vus: "50 %" in [o.texte for o in vus], 3, "le volet n'est pas sur la tuile − / +")
    await bouton(t, PLUS, ("r4", "regler", "60"))
    await etat(t, "r4|opening|53;")
    await asyncio.sleep(11)
    if "60 %" not in await t.textes():
        raise Echec("tuile − / + : un volet encore en route est revenu à son ancienne position")
    await bouton(t, PLUS, ("r4", "regler", "70"))


async def musique(t: Tablette) -> None:
    """La musique : le morceau s'affiche, chaque bouton envoie sa commande au lecteur montré."""
    await t.appeler("tab5_maj_lecteur", lecteurs="Salon|tv;Cuisine|speaker",
                    etat="1|Cuisine|speaker|playing|Le vent du large|Les Marées|Carnets|Spotify|83|254|42|0|0|off|lspnvmar|")
    await t.ouvrir("Music")
    if manque := {"Le vent du large", "Les Marées", "42 %"} - set(await t.textes()):
        raise Echec(f"pas affiché : {sorted(manque)}")
    for glyphe, action in (("\U000F04AE", "precedent"), ("\U000F04AD", "suivant"), ("\U000F03E4", "lecture")):
        t.oublier()
        await t.toucher((await t.trouver(glyphe)).centre)
        recu = await t.evenement("esphome.tab5_lecteur")
        if recu != {"action": action, "lecteur": "1", "valeur": ""}:
            raise Echec(f"bouton « {action} » : {recu}")


async def meteo(t: Tablette) -> None:
    """Les prévisions reçues s'affichent et se remplacent ; sans elles, le thème change aussi les heures ; « Météo » revient."""
    # Rien reçu encore : les heures, sans temps connu, prennent quand même les couleurs du thème.
    await t.glisser((265, 520), (1015, 520))
    await asyncio.sleep(0.8)

    def tirets() -> list[str]:
        """La couleur du « - » (pas de pluie) de chaque heure."""
        return [o.couleur for o in t.objets if o.texte == "-" and o.y1 > 500]

    await t.voir()
    sombre = tirets()
    if len(sombre) != 5:
        raise Echec(f"cinq heures sans pluie attendues : {[o.texte for o in t.objets if o.y1 > 500]}")
    t.choisir("Clair ou sombre", "Light")
    await t.attendre_vue(lambda _: len(tirets()) == 5 and not set(tirets()) & set(sombre), 6,
                         f"heures sans prévision : la couleur du thème sombre ({sombre[0]}) reste en clair")
    t.choisir("Clair ou sombre", "Dark")
    await t.attendre_vue(lambda _: tirets() == sombre, 6, "retour au thème sombre : les heures restent en clair")
    await t.glisser((1015, 520), (265, 520))
    await asyncio.sleep(0.8)
    for ecart in (0, 3):
        jours = [dataclasses.replace(j, tmax=j.tmax + ecart, tmin=j.tmin + ecart) for j in SCENES[0].jours]
        await t.appeler("tab5_maj_previsions_jours_bulk", payload=build_jours_bulk_payload(jours))
        attendu = [f"{round(j.tmax)}/{round(j.tmin)}" for j in jours[:5]]

        def tuiles(vus: list) -> list[str]:
            """« 27/15 » de chaque tuile : LVGL colore les nombres, « #f68968 27# / »."""
            bas = sorted((o for o in vus if o.y1 > 650), key=lambda o: o.x1)
            nombres = re.findall(r"#[0-9a-f]{6} (-?\d+)#", " ".join(o.texte for o in bas))
            return [f"{a}/{b}" for a, b in zip(nombres[::2], nombres[1::2])]

        await t.attendre_vue(lambda vus: tuiles(vus) == attendu, 3, f"tuiles des jours, {attendu} attendu")
    # Au démarrage de Home Assistant, sa météo peut manquer un instant : « Météo » quitte la roue, et
    # revient à la prévision suivante, même identique à celle d'avant.
    await t.appeler("tab5_maj_zones", absentes=build_zones_absentes(frozenset({"meteo"})))
    await t.attendre(lambda: "meteo" in str(t.valeur("Zones masquées")), 3, "« Météo » n'est pas masquée")
    await t.appeler("tab5_maj_previsions_jours_bulk", payload=build_jours_bulk_payload(jours))
    await t.attendre(lambda: "meteo" not in str(t.valeur("Zones masquées")), 3,
                     "une prévision identique ne remet pas « Météo » dans la roue")


async def calendrier(t: Tablette) -> None:
    """Le bon jour dans la bonne colonne, le mois d'avant et d'après, le détail d'un jour."""
    await t.ouvrir("Calendar")

    async def mois_affiche() -> tuple[int, int]:
        vus = await t.voir()
        titre = next((o.texte for o in vus if re.fullmatch(r"\w+ 20\d\d", o.texte)), None)
        if titre is None:
            raise Echec("le calendrier n'a pas de titre")
        nom, annee = titre.split()
        annee, mois = int(annee), MOIS.index(nom.lower()) + 1
        premier = datetime.date(annee, mois, 1)
        jours = [o for o in vus if re.fullmatch(r"\d+", o.texte) and o.y1 < 620]
        colonne = {o.texte: o.centre[0] for o in vus if o.texte in JOURS}
        for jour in (1, 15, 28):
            attendu = JOURS[(premier + datetime.timedelta(days=jour - 1)).weekday()]
            case = next(o for o in jours if o.texte == str(jour))
            vu = min(colonne, key=lambda j: abs(colonne[j] - case.centre[0]))
            if vu != attendu:
                raise Echec(f"{jour} {titre} : un {vu} à l'écran, c'est un {attendu}")
        return annee * 12 + mois - 1, premier

    depart, premier = await mois_affiche()
    details = ["rdv|Dentiste 14:30" if j == 10 else "" for j in range(1, 32)]
    await t.appeler("tab5_maj_calendrier_mois", annee=str(premier.year), mois=str(premier.month),
                    codes="".join("08" if d else "00" for d in details), heures="|" * 30, details="~".join(details))
    await asyncio.sleep(0.3)
    await t.toucher((await t.trouver("10")).centre)
    await t.attendre_vue(lambda vus: any("Dentiste" in o.texte for o in vus), 3, "le rendez-vous du 10 ne s'affiche pas")
    t.choisir("Aller à l'écran", "Home")
    await t.attendre_fenetre("Home", "le calendrier ne se ferme pas")
    await t.ouvrir("Calendar")
    for fleche, ecart in ((SUIVANT, 1), (PRECEDENT, 0), (PRECEDENT, -1)):
        await t.toucher((await t.trouver(fleche)).centre)
        await asyncio.sleep(0.3)
        vu, _ = await mois_affiche()
        if vu != depart + ecart:
            raise Echec(f"flèche {'suivant' if fleche == SUIVANT else 'précédent'} : {vu - depart:+d} mois, {ecart:+d} attendu")


async def alertes(t: Tablette) -> None:
    """Une alerte : montrée, lue d'un doigt, elle ne revient pas ; les autres restent."""
    deux = "a.fuite|Rouge|Fuite cuisine;b.porte|Orange|Porte ouverte"
    await t.appeler("tab5_maj_alertes_ha_bulk", payload=deux)

    async def bandeaux() -> set[str]:
        """Ce que montrent les quatre bandeaux (panneaux 4 à 7 de la carte centrale), l'un après l'autre."""
        vus = set()
        for panneau in range(4, 8):
            await t.appeler("rendu_panneau", panneau=panneau)
            await asyncio.sleep(4.5)
            vus |= {x for x in await t.textes() if x in ("Fuite cuisine", "Porte ouverte", "Fenêtre ouverte")}
        return vus

    t.oublier()
    await t.attendre_vue(lambda vus: any(o.texte == "Fuite cuisine" for o in vus), 12, "l'alerte rouge ne s'affiche pas")
    await t.toucher((await t.trouver("Fuite cuisine")).centre)
    lue = await t.evenement("esphome.tab5_alerte_lue")
    if lue != {"alert_id": "a.fuite"}:
        raise Echec(f"mauvaise alerte lue : {lue}")
    await t.appeler("tab5_maj_alertes_ha_bulk", payload=deux + ";c.fenetre|Orange|Fenêtre ouverte")
    vus = await bandeaux()
    if vus != {"Porte ouverte", "Fenêtre ouverte"}:
        raise Echec(f"après lecture de « Fuite cuisine », les bandeaux montrent {sorted(vus)}")


async def accueil_alerte(t: Tablette) -> None:
    """Accueil « Appareils » : une alerte rouge arrivée écran éteint se lit au réveil, avant le nom de la pièce."""
    await maison(t)
    t.choisir("Tab5 Accueil au démarrage", "Devices")
    await t.attendre(lambda: t.valeur("Tab5 Accueil au démarrage") == "Devices", 3, "accueil « Appareils » refusé")
    await asyncio.sleep(0.5)

    async def bas() -> list[str]:
        return [o.texte for o in await t.voir() if o.texte and o.y1 > 500]

    accueil = await bas()
    for alerte in (False, True):
        # Une autre pièce que celle de l'accueil, puis l'écran s'éteint.
        await t.glisser((1000, 480), (300, 480))
        await asyncio.sleep(0.8)
        if await bas() == accueil:
            raise Echec("le glissement ne change pas de pièce")
        t.lumiere(False)
        await t.attendre(lambda: t.etat["ecran"] == "0", 3, "l'écran ne s'éteint pas")
        if alerte:
            await t.appeler("tab5_maj_alertes_ha_bulk", payload="a.fuite|Rouge|Fuite cuisine")
            await asyncio.sleep(1)
        t.lumiere(True)
        await t.attendre(lambda: t.etat["ecran"] == "1", 3, "l'écran ne se rallume pas")
        await asyncio.sleep(1)
        if (vus := await bas()) != accueil:
            raise Echec(f"au réveil, pas la pièce de l'accueil : {vus}")
        if ("Fuite cuisine" in await t.textes()) != alerte:
            raise Echec("au réveil, le nom de la pièce passe avant l'alerte rouge" if alerte else "alerte inattendue")


# Interfaces de l'accueil (ADR-0090) : où chacune met ce que `gestes` touche dans la classique
# (kPlacesAlertes et kPlacesJournee, tab5_interface.cpp), et un glissement parti d'un endroit vide.
INTERFACES = {
    "Alerts": {"maison": ecrans.INTERFACE_BOUTON_HA, "Settings": (1197, 174), "TV remote": (1197, 283),
               "Alarm": (122, 68), "Calendar": (222, 160), "Voice assistant": (180, 377),
               "glisser": ((1265, 520), (15, 520))},
    "Today": {"maison": ecrans.INTERFACE_JOURNEE_BOUTON_HA, "Settings": (66, 173), "TV remote": (66, 286),
              "Alarm": (256, 97), "Calendar": (357, 188), "Voice assistant": (66, 534),
              "glisser": ((1250, 511), (600, 511))},
}
COCHE = "\U000F012C"


def sans_l_heure(vus: list) -> list:
    return sorted((o for o in vus if not re.fullmatch(r"[\d: ]*\d", o.texte)), key=dataclasses.astuple)


async def pastille(t: Tablette, nom: str) -> tuple[int, int]:
    """Le rond de la carte d'un appareil : son fond est à 20 %, le plus proche du nom (coupé faute de place)."""
    vus = await t.voir()
    if (titre := next((o for o in vus if o.texte.startswith(nom)), None)) is None:
        raise Echec(f"« {nom}… » n'est pas à l'écran : {[o.texte for o in vus if o.texte]}")
    x, y = titre.centre
    ronds = [o for o in t.objets if o.opacite == 51 and o.x2 - o.x1 == o.y2 - o.y1 and o.x2 - o.x1 > 80]
    return min(ronds, key=lambda o: (o.centre[0] - x) ** 2 + (o.centre[1] - y) ** 2).centre


async def volet_a_confirmer(t: Tablette) -> None:  # le volet du salon, ouvert, avec l'option « confirmer »
    store = Tuile("vol", "Store", "volet", "k", etat="open", valeur="100")
    pieces = {**PIECES, 0: Piece("Salon", {**PIECES[0].tuiles, 1: store})}
    await t.appeler("tab5_maj_tuiles", payload=build_tuiles_payload(pieces, RANGEE, REGLABLES))
    await etat(t, build_etats_tuiles(pieces))


async def confirmer_volet(t: Tablette, armer: tuple[tuple[int, int], int], confirmer: tuple[tuple[int, int], int],
                          commande: str, quoi: str) -> None:
    """Le premier appui (point, durée) arme sans rien envoyer, le second envoie l'ordre armé."""
    t.oublier()
    await t.toucher(*armer)
    await asyncio.sleep(0.3)
    t.lire()
    if t.ordres():
        raise Echec(f"{quoi} : parti sans confirmation, {t.ordres()}")
    await t.toucher(*confirmer)
    await t.ordre(("t01", commande, ""), quoi)


async def volets_sans_etat(t: Tablette, quoi: str) -> None:
    """Sept puis vingt volets sans retour d'état : la première carte et la dernière, entières, en moitié, en quart."""
    for n, entiere in ((7, True), (20, False)):
        salon = Piece("Salon", {i: Tuile("vol", f"V{i}", "volet") for i in range(n)})
        await t.appeler("tab5_maj_tuiles", payload=build_tuiles_payload({**PIECES, 0: salon}, RANGEE, REGLABLES))
        await etat(t, "".join(f"{cle_tuile(0, i)}|unknown|nan|;" for i in range(n)))
        await t.attendre_vue(lambda vus: [o.texte for o in vus].count("Prêt") == n, 3, f"{quoi} : {n} volets mal affichés")
        prets = sorted((o.centre for o in t.objets if o.texte == "Prêt"))
        # Une carte entière commande par son rond, une case par toute sa surface.
        for point in (await pastille(t, "V0") if entiere else prets[0], prets[-1]):
            t.oublier()
            await t.toucher(point)
            await t.attendre(t.ordres, 3, f"{quoi} : volet sur {n} en {point}, aucun ordre envoyé")
            await t.toucher(point)
            await asyncio.sleep(0.4)
            t.lire()
            # Le premier volet, déjà ouvert parmi les sept, se ferme parmi les vingt.
            [(_, action, _), *reste] = t.ordres()
            mot = {"ouvrir": "Ouvrir", "fermer": "Fermer"}.get(action)
            if reste or mot is None:
                raise Echec(f"{quoi} : volet sur {n} touché deux fois en {point}, {t.ordres()}")
            if (vus := await t.textes()).count(mot) != 1:
                raise Echec(f"{quoi} : volet sur {n} en {point}, « {mot} » envoyé ne se lit pas : {vus}")
            await t.attendre_vue(lambda vus: [o.texte for o in vus].count("Prêt") == n, 3, f"{quoi} : l'ordre reste affiché")
    await maison(t)
    await t.attendre_vue(lambda vus: "Plafonnier" in [o.texte for o in vus], 3, f"{quoi} : les appareils ne reviennent pas")


async def interfaces(t: Tablette) -> None:
    """« Alertes » et « Journée » commandent comme l'accueil classique, qui revient ensuite tel qu'il était."""
    await maison(t)
    await t.appeler("tab5_maj_previsions_jours_bulk", payload=build_jours_bulk_payload(SCENES[0].jours))

    async def choisir(nom: str) -> None:
        t.choisir("Tab5 Interface", nom)
        await t.attendre(lambda: t.valeur("Tab5 Interface") == nom, 3, f"interface « {nom} » refusée")
        await asyncio.sleep(0.5)

    async def au_repos() -> list:
        """L'écran, la carte centrale arrêtée sur le planning et la rangée sur sa première ligne."""
        await t.appeler("rendu_panneau", panneau=0)
        await asyncio.sleep(4.5)
        return sans_l_heure(await t.voir())

    async def essayer(nom: str) -> None:
        places = INTERFACES[nom]
        for fenetre, duree in (("Settings", 100), ("TV remote", 1200), ("Alarm", 1200), ("Calendar", 1200),
                               ("Voice assistant", 1200)):
            await t.toucher(places[fenetre], duree)
            await t.attendre_fenetre(fenetre, f"{nom} : l'appui en {places[fenetre]} n'ouvre pas {fenetre}")
            await t.toucher((await t.trouver(CROIX)).centre)
            await t.attendre_fenetre("Home", f"{nom} : la croix de {fenetre} ne ferme pas")
        # Deux alertes ensemble à l'écran ; toucher l'une ouvre la liste.
        await t.appeler("tab5_maj_alertes_ha_bulk", payload=f"{nom}.a|Rouge|Fuite cuisine;{nom}.b|Orange|Porte ouverte")
        await t.attendre_vue(lambda vus: {"Fuite cuisine", "Porte ouverte"} <= {o.texte for o in vus}, 3,
                             f"{nom} : les deux alertes ne sont pas ensemble à l'écran")
        await t.toucher((await t.trouver("Porte ouverte")).centre)
        await t.attendre_fenetre("Alerts", f"{nom} : toucher une alerte n'ouvre pas la liste")
        await t.toucher((await t.trouver(CROIX)).centre)
        await t.attendre_fenetre("Home", f"{nom} : la liste des alertes ne se ferme pas")
        # Une seule : son rond la marque lue, et elle s'en va.
        await t.appeler("tab5_maj_alertes_ha_bulk", payload=f"{nom}.c|Orange|Fenêtre ouverte")
        await t.attendre_vue(lambda vus: "Fuite cuisine" not in (x := [o.texte for o in vus]) and COCHE in x, 3,
                             f"{nom} : pas de rond pour marquer l'alerte lue")
        t.oublier()
        await t.toucher((await t.trouver(COCHE)).centre)
        if (lue := await t.evenement("esphome.tab5_alerte_lue")) != {"alert_id": f"{nom}.c"}:
            raise Echec(f"{nom} : mauvaise alerte lue, {lue}")
        await t.attendre_vue(lambda vus: "Fenêtre ouverte" not in [o.texte for o in vus], 3, f"{nom} : l'alerte lue reste")
        # Les appareils de la pièce, puis la pièce d'à côté, sans rien commander.
        await t.toucher(places["maison"])
        await t.attendre_vue(lambda vus: "Plafonnier" in [o.texte for o in vus], 3, f"{nom} : les appareils ne viennent pas")
        await asyncio.sleep(0.5)
        for appareil, cle in (("Lampe d'am", "t02"), ("Plafonnier", "t03")):
            await tuile(t, await pastille(t, appareil), (cle, "basculer", ""), f"{nom} : {appareil}")
        depart, arrivee = places["glisser"]
        await t.glisser(depart, arrivee)
        await t.attendre_vue(lambda vus: "Applique" in [o.texte for o in vus], 3, f"{nom} : glisser ne change pas de pièce")
        await asyncio.sleep(0.5)
        await t.glisser(arrivee, depart)
        await t.attendre_vue(lambda vus: "Plafonnier" in [o.texte for o in vus], 3, f"{nom} : glisser ne ramène pas la pièce")
        if t.ordres():
            raise Echec(f"{nom} : glisser commande aussi, {t.ordres()}")
        await asyncio.sleep(0.5)
        await volet_a_confirmer(t)
        rond = await pastille(t, "Store")
        await confirmer_volet(t, (rond, 1200), (rond, 100), "ouvrir", f"{nom} : volet à confirmer, long puis court")
        await volets_sans_etat(t, nom)
        await t.toucher(places["maison"])
        # Un thème changé pendant qu'elle est montrée, puis remis.
        avant, autre = t.valeur("Thème"), t.entites["Thème"].options[-1]
        for theme in (autre, avant):
            t.choisir("Thème", theme)
            await t.attendre(lambda: t.valeur("Thème") == theme, 3, f"thème « {theme} » refusé")
            await asyncio.sleep(0.8)

    classique = await au_repos()
    for suite in (("Alerts",), ("Today",), ("Alerts", "Today"), ("Today", "Alerts")):
        for nom in suite:
            await choisir(nom)
            if len(suite) == 1:
                await essayer(nom)
        await choisir("Classic")
        revenu = await au_repos()
        if revenu != classique:
            perdus, nouveaux = [o for o in classique if o not in revenu], [o for o in revenu if o not in classique]
            raise Echec(f"après {' puis '.join(suite)}, l'accueil classique a changé : {perdus[:4]} devenu {nouveaux[:4]}")


async def historique(t: Tablette) -> None:
    """La liste des alertes : la gravité se voit à la couleur, « tout lu » prévient Home Assistant."""
    await t.ouvrir("Alerts")
    n = int(time.time())
    await t.appeler("tab5_maj_alertes_historique",
                    payload=f"{n - 60}|0|0|Rouge|Fuite;{n - 90}|0|0|Jaune|Vent;{n - 120}|0|0|Orange|Porte")
    await t.attendre_vue(lambda vus: "Porte" in [o.texte for o in vus], 3, "la liste reste vide")
    couleurs = {}
    for nom in ("Fuite", "Vent", "Porte"):
        ligne = await t.trouver(nom)
        pastille = max((o for o in t.objets if o.opacite == 255 and o.x2 < ligne.x1 and o.x2 - o.x1 < 40
                        and ligne.y1 <= o.centre[1] <= ligne.y2), key=lambda o: o.x2)
        couleurs[nom] = tuple(int(pastille.fond[i:i + 2], 16) for i in (0, 2, 4))
    rouge, jaune, orange = (couleurs[n][1] for n in ("Fuite", "Vent", "Porte"))  # la part de vert
    if not rouge < orange < jaune:
        raise Echec(f"couleurs des gravités (rouge, vert, bleu) : {couleurs}")
    t.oublier()
    await t.toucher((await t.trouver("Tout marquer comme lu")).centre)
    if (lue := await t.evenement("esphome.tab5_alerte_lue")) != {"alert_id": "*"}:
        raise Echec(f"« Tout marquer comme lu » : {lue}")


async def froid(t: Tablette) -> None:
    """Un réfrigérateur trop chaud s'annonce sur l'horloge, et l'annonce part avec le problème."""
    frigo = "Frigo cuisine|f|{}|{}|{}|0|2.8|9.4|0|5|3.1,3.0,9.1||||"
    for valeur, niveau, cause in (("9.1", 2, "chaud"), ("3.1", 0, "ok"), ("9.1", 2, "chaud")):
        await t.appeler("tab5_maj_froid", payload=frigo.format(valeur, niveau, cause))
        attendu = str(int(niveau == 2))
        await t.attendre(lambda: t.etat["froid"] == attendu, 3, f"réfrigérateur à {valeur} °, annonce attendue : {attendu}")
    await t.ouvrir("Fridges")
    if not any("9.1" in x or "9,1" in x for x in await t.textes()):
        raise Echec("la température du réfrigérateur n'est pas dans sa fenêtre")


async def volume(t: Tablette) -> None:
    """Le volume : réglé à l'écran il va au haut-parleur, réglé par Home Assistant il revient à l'écran."""
    def pres(attendu: float) -> bool:
        return abs(float(t.etat["volume"]) - attendu) < 0.015 and abs((t.valeur("Volume") or 0) - 100 * attendu) < 1.5

    t.choisir("Aller à l'écran", "System console")
    await t.attendre_fenetre("Settings", "la page Système ne s'ouvre pas")
    icone = await t.trouver(HAUT_PARLEUR)
    await t.toucher((icone.x2 + 500, icone.centre[1]))  # vers le milieu de la réglette, à droite de l'icône
    await asyncio.sleep(0.5)
    vu = next((x for x in await t.textes() if re.fullmatch(r"\d+ ?%", x)), None)
    regle = int(re.match(r"\d+", vu).group()) / 100 if vu else 1.0
    if not 0.1 < regle < 0.95:
        raise Echec(f"la réglette du volume ne suit pas le doigt ({vu})")
    await t.attendre(lambda: pres(regle), 3, f"volume de {vu} réglé à l'écran, pas au haut-parleur")
    await t.appeler("essai_haut_parleur", volume=0.3)
    await t.attendre(lambda: pres(0.3), 9, "volume de 30 % réglé par Home Assistant, pas repris")
    if "30%" not in [x.replace(" ", "") for x in await t.textes()]:
        raise Echec("la page Système ne montre pas 30 %")
    t.client.number_command(t.entites["Volume"].key, 60)
    await t.attendre(lambda: pres(0.6), 3, "volume de 60 % demandé par Home Assistant, pas appliqué")


async def veille(t: Tablette) -> None:
    """Réglé sur 1 min : l'écran s'éteint au bout d'une minute, un doigt le rallume sans rien commander."""
    await maison(t)
    t.choisir("Tab5 Extinction auto de l'écran", "1 min")
    lampe = ecrans.TUILES["chambre"]
    await tuile(t, lampe, ("t02", "basculer", ""), "écran allumé")
    debut = time.monotonic()
    await t.attendre(lambda: t.etat["ecran"] == "0", 60 + PAS_VEILLE_S + 3, "l'écran ne s'éteint pas")
    if (duree := time.monotonic() - debut) < 58:
        raise Echec(f"écran éteint après {duree:.0f} s, pour une minute réglée")
    await t.attendre(lambda: t.etat["fige"] == "1" and float(t.etat["retro"]) == 0, 2, "écran éteint, encore éclairé")
    await reveiller(t, lampe)


async def reveiller(t: Tablette, lampe: tuple[int, int]) -> None:
    """Le premier appui rallume et ne commande rien ; le suivant commande ; l'écran reste allumé."""
    t.oublier()
    await t.toucher(lampe)
    await t.attendre(lambda: t.etat["ecran"] == "1" and t.etat["fige"] == "0" and float(t.etat["retro"]) > 0.1, 3,
                     "un doigt ne rallume pas l'écran")
    await asyncio.sleep(0.5)
    if t.ordres():
        raise Echec(f"le doigt qui rallume l'écran commande aussi : {t.ordres()}")
    await tuile(t, lampe, ("t02", "basculer", ""), "écran rallumé")
    await reste_allume(t, PAS_VEILLE_S + 2, "l'écran rallumé se rendort aussitôt")


async def reste_allume(t: Tablette, duree: float, sinon: str) -> None:
    fin = time.monotonic() + duree
    while time.monotonic() < fin:
        t.lire()
        if t.etat["ecran"] == "0":
            raise Echec(sinon)
        await asyncio.sleep(0.1)


async def secteur(t: Tablette) -> None:
    """« Sur batterie seulement » : sur secteur l'écran reste, sur batterie il s'éteint ; Home Assistant qui le rallume est écouté."""
    t.choisir("Tab5 Extinction auto de l'écran", "1 min")
    t.client.switch_command(t.entites["Tab5 Extinction auto sur batterie seulement"].key, True)
    await t.toucher(ecrans.SOUS_HORLOGE)
    await reste_allume(t, 60 + PAS_VEILLE_S + 2, "sur secteur, l'écran s'éteint malgré « sur batterie seulement »")
    await t.appeler("essai_courant", amperes=0.6)
    await t.attendre(lambda: t.etat["ecran"] == "0", PAS_VEILLE_S + 3, "sur batterie, l'écran ne s'éteint pas")
    # Personne ne l'a touché depuis plus d'une minute : la minute repart de l'allumage.
    t.lumiere(True)
    await t.attendre(lambda: t.etat["ecran"] == "1", 3, "Home Assistant ne rallume pas l'écran")
    await reste_allume(t, PAS_VEILLE_S + 2, "l'écran rallumé par Home Assistant se rendort aussitôt")


async def nuit(t: Tablette) -> None:
    """La nuit, l'écran s'éteint même réglé sur « Jamais » ; il se rallume seul quand elle finit."""
    cle = t.entites["Tab5 Nuit (écran éteint)"].key
    await t.toucher(ecrans.SOUS_HORLOGE)
    debut = time.monotonic()
    t.client.switch_command(cle, True)
    await t.attendre(lambda: t.etat["ecran"] == "0", 60 + PAS_VEILLE_S + 3, "la nuit n'éteint pas l'écran")
    if (duree := time.monotonic() - debut) < 58:
        raise Echec(f"la nuit éteint l'écran {duree:.0f} s après un toucher, au lieu d'une minute")
    t.client.switch_command(cle, False)
    await t.attendre(lambda: t.etat["ecran"] == "1" and t.etat["fige"] == "0", 3, "la fin de la nuit ne rallume pas l'écran")
    # Éteint par quelqu'un et non par la nuit : la fin de la nuit le laisse éteint.
    t.lumiere(False)
    await t.attendre(lambda: t.etat["ecran"] == "0", 3, "Home Assistant n'éteint pas l'écran")
    t.client.switch_command(cle, True)
    await asyncio.sleep(0.5)
    t.client.switch_command(cle, False)
    await asyncio.sleep(1)
    t.lire()
    if t.etat["ecran"] != "0":
        raise Echec("la fin de la nuit rallume un écran éteint exprès")


async def sonner(t: Tablette) -> None:
    """Home Assistant éteint l'écran, puis une sonnette ouvre les caméras : l'écran s'allume."""
    t.lumiere(False)
    await t.attendre(lambda: t.etat["ecran"] == "0" and t.etat["fige"] == "1", 3, "Home Assistant n'éteint pas l'écran")
    await t.ouvrir("Cameras")
    await t.attendre(lambda: t.etat["ecran"] == "1" and t.etat["fige"] == "0", 3, "la sonnette laisse l'écran éteint")


async def sonnette(t: Tablette) -> None:
    """Écran éteint, une sonnette l'allume sur les caméras ; il se rendort seul, sauf si on ferme au doigt."""
    await sonner(t)
    await t.attendre(lambda: t.etat["ecran"] == "0", 50, "personne n'a touché, l'écran reste allumé")
    if t.etat["fenetre"] != "Home":
        raise Echec("l'écran s'éteint avant que les caméras se ferment")
    await sonner(t)
    await t.toucher((await t.trouver(CROIX)).centre)
    await t.attendre_fenetre("Home", "la croix ne ferme pas les caméras")
    await reste_allume(t, 50, "fermé au doigt, l'écran s'éteint quand même")


async def sonnette_deux(t: Tablette) -> None:
    """Écran éteint par-dessus les caméras encore ouvertes : une seconde sonnette le rallume, puis il se rendort."""
    await sonner(t)
    t.lumiere(False)
    await t.attendre(lambda: t.etat["ecran"] == "0" and t.etat["fige"] == "1", 3, "Home Assistant n'éteint pas l'écran")
    if t.etat["fenetre"] != "Cameras":
        raise Echec(f"les caméras devaient rester ouvertes, pas {t.etat['fenetre']}")
    t.choisir("Aller à l'écran", "Cameras")
    await t.attendre(lambda: t.etat["ecran"] == "1" and t.etat["fige"] == "0", 3, "la seconde sonnette laisse l'écran éteint")
    await t.attendre(lambda: t.etat["ecran"] == "0", 50, "personne n'a touché, l'écran reste allumé")


async def sonnette_rappel(t: Tablette) -> None:
    """Un rappel de rendez-vous juste après une sonnette garde l'écran allumé jusqu'à sa fin, puis l'écran se rendort."""
    await sonner(t)
    # Annoncé 15 min avant (rdv_lead_min), donc 41 s après la sonnette ; les caméras le cachent
    # jusqu'à leur fermeture, à 45 s. Sans la voix de Home Assistant, qui ne répond pas ici.
    await t.appeler("tab5_maj_rdv_prochains", payload=f"{int(time.time()) + 15 * 60 + 41}|Dentiste")
    await t.attendre_vue(lambda vus: any("Dentiste" in o.texte for o in vus), 50, "le rappel ne s'affiche pas")
    debut = time.monotonic()
    while any("Dentiste" in x for x in await t.textes()):
        t.lire()
        if t.etat["ecran"] == "0":
            raise Echec(f"écran éteint {time.monotonic() - debut:.0f} s après l'arrivée du rappel à l'écran, encore affiché")
        await asyncio.sleep(0.1)
    await t.attendre(lambda: t.etat["ecran"] == "0", 5, "le rappel fini, l'écran reste allumé")


async def sonnette_reveil(t: Tablette) -> None:
    """Un réveil arrêté pendant une sonnette laisse l'écran allumé, comme un réveil seul."""
    await sonner(t)
    for bouton_ha, fenetre, duree in (("Réveil : tester", "Alarm ringing", 3), ("Réveil : arrêter", "Cameras", 0)):
        t.client.button_command(t.entites[bouton_ha].key)
        await t.attendre_fenetre(fenetre, f"« {bouton_ha} » : pas de fenêtre {fenetre}")
        await asyncio.sleep(duree)
    await reste_allume(t, 52, "le réveil arrêté, l'écran s'éteint")


async def eteindre(t: Tablette) -> None:
    """Home Assistant éteint et rallume l'écran ; éteint, un doigt le rallume ; allumé et réglé sur « Jamais », il reste."""
    await maison(t)
    await reste_allume(t, PAS_VEILLE_S + 2, "réglé sur « Jamais », l'écran s'éteint")
    for _ in range(2):
        t.lumiere(False)
        await t.attendre(lambda: t.etat["ecran"] == "0" and t.etat["fige"] == "1", 3, "Home Assistant n'éteint pas l'écran")
        t.lumiere(True)
        await t.attendre(lambda: t.etat["ecran"] == "1" and t.etat["fige"] == "0", 3, "Home Assistant ne rallume pas l'écran")
    t.lumiere(False)
    await t.attendre(lambda: t.etat["fige"] == "1", 3, "Home Assistant n'éteint pas l'écran")
    await reveiller(t, ecrans.TUILES["chambre"])


async def eteindre_bouton(t: Tablette) -> None:
    """« Éteindre l'écran » sur un bouton : un tap ou un appui long l'éteint et il le reste ; un doigt, la sonnette, le réveil et la fin de la nuit le rallument."""
    async def eteint(point: tuple[int, int], duree: int, sinon: str) -> None:
        await t.toucher(point, duree)
        await t.attendre(lambda: t.etat["ecran"] == "0" and t.etat["fige"] == "1", 1, sinon)

    async def rallume(sinon: str) -> None:
        await t.attendre(lambda: t.etat["ecran"] == "1" and t.etat["fige"] == "0", 3, sinon)

    await maison(t)
    # L'engrenage d'un tap, la manette d'un appui long : les 12 gestes, dans l'ordre de l'enum Geste.
    codes = ["auto"] * 12
    codes[8] = codes[11] = "eteindre_ecran"
    await etat(t, f"gestes|{'|'.join(codes)};")
    for point, duree, quoi in ((ecrans.BOUTON_SYS, 100, "le tap"), (ecrans.BOUTON_TV, 1500, "l'appui long")):
        await eteint(point, duree, f"{quoi} n'éteint pas l'écran")
        fin = time.monotonic() + 2
        while time.monotonic() < fin:
            t.lire()
            if t.etat["ecran"] != "0":
                raise Echec(f"{quoi} éteint l'écran, puis le doigt qui se lève le rallume")
            await asyncio.sleep(0.05)
        await reveiller(t, ecrans.TUILES["chambre"])
    # Un second doigt posé sur une lampe pendant le fondu (250 ms), levé écran éteint : il rallume, sans rien commander.
    t.oublier()
    await t.appeler("essai_toucher", x=ecrans.BOUTON_SYS[0], y=ecrans.BOUTON_SYS[1], duree=100)
    await t.attendre(lambda: t.etat["ecran"] == "0", 1, "le tap n'éteint pas l'écran")
    await t.toucher(ecrans.TUILES["chambre"], 600)
    await rallume("un second doigt levé écran éteint ne le rallume pas")
    await asyncio.sleep(0.5)
    if t.ordres():
        raise Echec(f"un doigt posé pendant que l'écran s'éteint commande en le rallumant : {t.ordres()}")
    # Posé ET levé pendant le fondu : pareil, y compris sur le bouton lui-même (double appui).
    for point, quoi in ((ecrans.TUILES["chambre"], "une lampe"), (ecrans.BOUTON_SYS, "le bouton")):
        await asyncio.sleep(0.5)
        t.oublier()
        await t.appeler("essai_toucher", x=ecrans.BOUTON_SYS[0], y=ecrans.BOUTON_SYS[1], duree=100)
        await t.attendre(lambda: t.etat["ecran"] == "0", 1, "le tap n'éteint pas l'écran")
        await t.toucher(point, 60)
        await rallume(f"un second appui bref ({quoi}) pendant que l'écran s'éteint ne le rallume pas")
        await reste_allume(t, 1.5, f"un second appui bref ({quoi}) rallume l'écran, qui s'éteint encore")
        if t.ordres():
            raise Echec(f"un appui bref pendant que l'écran s'éteint commande en le rallumant : {t.ordres()}")
    # Le même bouton, écran éteint : il rallume, il n'éteint pas à nouveau ; l'appui suivant éteint.
    await eteint(ecrans.BOUTON_SYS, 100, "le tap n'éteint pas l'écran")
    await t.toucher(ecrans.BOUTON_SYS)
    await rallume("le bouton touché écran éteint ne le rallume pas")
    await reste_allume(t, 1.5, "le bouton touché écran éteint le rallume, puis l'éteint")
    await eteint(ecrans.BOUTON_SYS, 100, "rallumé, le bouton n'éteint plus l'écran")
    t.choisir("Aller à l'écran", "Cameras")
    await rallume("la sonnette laisse éteint un écran éteint par le bouton")
    await t.toucher((await t.trouver(CROIX)).centre)
    await t.attendre_fenetre("Home", "la croix ne ferme pas les caméras")
    await eteint(ecrans.BOUTON_SYS, 100, "le tap n'éteint pas l'écran")
    t.client.button_command(t.entites["Réveil : tester"].key)
    await rallume("le réveil laisse éteint un écran éteint par le bouton")
    await t.attendre_fenetre("Alarm ringing", "le réveil ne sonne pas")
    await t.toucher((await t.trouver("Arrêter")).centre)
    await t.attendre_fenetre("Home", "« Arrêter » n'arrête pas le réveil")
    # Pendant la nuit, le bouton ne fait que devancer la minute : sa fin rallume l'écran.
    cle = t.entites["Tab5 Nuit (écran éteint)"].key
    t.client.switch_command(cle, True)
    await asyncio.sleep(0.5)
    await eteint(ecrans.BOUTON_SYS, 100, "la nuit, le tap n'éteint pas l'écran")
    t.client.switch_command(cle, False)
    await rallume("la fin de la nuit laisse éteint un écran éteint par le bouton pendant la nuit")


async def economie(t: Tablette) -> None:
    """Sur batterie, l'écran baisse, puis baisse encore sans toucher ; sur secteur, jamais."""
    def retro() -> float:
        return float(t.etat["retro"])

    await asyncio.sleep(2.5)
    t.lire()
    plein = retro()
    await t.appeler("essai_courant", amperes=0.6)
    await t.toucher(ecrans.SOUS_HORLOGE)
    await t.attendre(lambda: 0 < retro() < 0.8 * plein, 3, "sur batterie, l'écran ne baisse pas")
    batterie = retro()
    await t.attendre(lambda: 0 < retro() < 0.8 * batterie, 45, "sur batterie sans toucher, l'écran ne baisse pas encore")
    await t.toucher(ecrans.SOUS_HORLOGE)
    await t.attendre(lambda: retro() == batterie, 3, "un doigt ne rend pas la luminosité")
    await t.appeler("essai_courant", amperes=-0.6)
    await t.attendre(lambda: retro() == plein, 3, "de retour sur secteur, l'écran reste baissé")


async def connexion(t: Tablette) -> None:
    """Home Assistant qui revient est annoncé : c'est ce qui lui fait renvoyer toutes les données."""
    for fois in ("deuxième", "troisième"):
        await t.deconnecter()
        await asyncio.sleep(1)
        t.oublier()
        await t.connecter()
        try:
            await t.evenement("esphome.tab5_connected", 13)
        except Echec as e:
            raise Echec(f"{fois} connexion : {e}") from e


async def sans_ha(t: Tablette) -> None:
    """Home Assistant coupé : ni « OK », ni « Confirmer ? », ni valeur demandée ; à son retour, rien n'est rejoué."""
    async def jamais(texte: str, quoi: str, ou=lambda vus: vus, duree: float = 1.5) -> None:
        fin = time.monotonic() + duree
        while time.monotonic() < fin:
            vus = await t.voir()
            if texte in [o.texte for o in ou(vus)]:
                raise Echec(f"sans Home Assistant, {quoi} montre « {texte} »")
            await asyncio.sleep(0.1)

    # Démarrée sans lui : la consigne est inconnue, pas les 20 ° par défaut.
    await t.relayer("Doigt (essai)")
    await t.toucher((await t.trouver(PLUS)).centre)
    await jamais("20.5 °", "la clim jamais reçue")
    await jamais("20.0 °", "la clim jamais reçue", duree=0.3)
    await t.relayer("Home Assistant (essai)")
    await t.evenement("esphome.tab5_connected", 13)
    # Revenu, mais il n'a encore rien dit de la clim : pareil, et aucun ordre ne part.
    t.oublier()
    await t.toucher((await t.trouver(PLUS)).centre)
    await jamais("20.5 °", "la clim pas encore reçue")
    if t.ordres():
        raise Echec(f"− / + commande une clim dont la consigne est inconnue : {t.ordres()}")

    await maison(t)
    clim = {**SCENES[0].clim, "target": "21.0"}
    await t.appeler("tab5_maj_clim", **clim)
    await etat(t, "t01|open|50|;t02|on|102|;r3|playing|35;")
    # Home Assistant là : la consigne monte, la scène dit « OK ».
    await bouton(t, PLUS, ("clim", "consigne", "21.5"))
    await t.appeler("tab5_maj_clim", **clim)
    await t.attendre_vue(lambda vus: "21.0 °" in [o.texte for o in vus], 12, "la consigne de HA ne revient pas")
    await t.ouvrir("House")
    scene = (await t.trouver("Soirée cinéma")).centre
    await tuile(t, scene, ("t04", "lancer", ""), "la scène")
    await t.attendre_vue(lambda vus: "OK" in [o.texte for o in vus], 1, "la scène ne dit pas « OK »")
    await t.attendre_vue(lambda vus: "OK" not in [o.texte for o in vus], 3, "« OK » reste affiché")

    await t.relayer("Doigt (essai)")
    await t.toucher(scene)
    await jamais("OK", "la scène")
    await t.toucher((await t.trouver("Je pars")).centre)
    await jamais("Confirmer ?", "le script")
    await t.toucher((await t.trouver(CROIX)).centre)
    await t.attendre_fenetre("Home", "la fenêtre Maison ne se ferme pas")
    await t.toucher((await t.trouver(PLUS)).centre)
    await jamais("21.5 °", "la clim de l'accueil")
    await t.toucher(ecrans.CONSIGNE_CLIM, 1200)
    await asyncio.sleep(0.5)
    await t.toucher(ecrans.LIGNES_REGLABLES[4])
    await t.attendre_vue(lambda vus: "35 %" in [o.texte for o in vus], 3, "l'enceinte n'est pas sur la tuile − / +")
    await t.toucher((await t.trouver(PLUS)).centre)
    await jamais("40 %", "la tuile − / +")

    await t.ouvrir("Air conditioning")
    await t.toucher((await t.trouver(PLUS)).centre)
    await jamais("21.5", "la fenêtre de la clim")

    await t.ouvrir("Lights")
    await t.attendre_vue(lambda vus: reglette(vus).texte == "40 %", 3, "la réglette ne dit pas 40 %")
    await t.toucher((await t.trouver("100 %")).centre)
    await jamais("100 %", "la réglette (bouton 100 %)", lambda vus: [reglette(vus)])
    centre = reglette(await t.voir()).centre
    await t.toucher((centre[0], centre[1] - 178), 400)  # le haut de l'arc (lum_arc / 2 − 11) : 50 %
    await t.attendre_vue(lambda vus: reglette(vus).texte == "40 %", 1, "la réglette garde la luminosité demandée")

    await t.ouvrir("Shutter")
    await t.attendre_vue(lambda vus: "50" in [o.texte for o in vus], 3, "le volet n'est pas à 50 %")
    x, milieu = await tablier(t)
    await t.glisser((x, milieu), (x, milieu - 120))
    await t.attendre_vue(lambda vus: "50" in [o.texte for o in vus], 1, "le volet garde la position demandée")
    await t.toucher((await t.trouver(CROIX)).centre)
    await t.attendre_fenetre("Home", "la fenêtre des volets ne se ferme pas")

    t.oublier()
    await t.relayer("Home Assistant (essai)")
    await t.evenement("esphome.tab5_connected", 13)
    t.lire()
    if t.ordres():
        raise Echec(f"Home Assistant revenu, un ordre perdu est rejoué : {t.ordres()}")
    await tuile(t, ecrans.TUILE_SCENE, ("t04", "lancer", ""), "la scène, Home Assistant revenu")


SCENARIOS = {f.__name__: f for f in (
    fenetres, gestes, glissements, doigt_imprecis, inactivite, lampes, volets, appareils, climatisation, musique, meteo, calendrier, alertes,
    accueil_alerte, interfaces, historique, froid,
    volume, veille, secteur, nuit, sonnette, sonnette_deux, sonnette_rappel, sonnette_reveil, eteindre,
    eteindre_bouton, economie, connexion, sans_ha)}


# ─── Lancement ──────────────────────────────────────────────────────────────

async def jouer(nom: str, programme: Path, dossier: Path) -> int:
    logging.getLogger("aioesphomeapi").setLevel(logging.CRITICAL)  # la tablette tuée à la fin
    t = Tablette(programme, dossier)
    debut = time.monotonic()
    try:
        async with asyncio.timeout(DUREE_MAX_S):
            await t.demarrer()
            await SCENARIOS[nom](t)
    except Echec as e:
        print(f"ÉCHEC  {nom} : {e}")
        return 1
    except TimeoutError:
        print(f"ÉCHEC  {nom} : pas fini en {DUREE_MAX_S} s")
        return 1
    except Exception as e:  # noqa: BLE001 — l'essai lui-même : connexion refusée, entité renommée…
        print(f"ÉCHEC  {nom} : l'essai n'a pas pu continuer, {type(e).__name__} : {e}")
        return 1
    finally:
        t.tuer()
    print(f"OK     {nom} ({time.monotonic() - debut:.0f} s) : {SCENARIOS[nom].__doc__}")
    return 0


def isoler(nom: str, programme: Path, dossier: Path) -> tuple[int, str]:
    """Rejoue ce script pour un seul scénario, dans un réseau à lui, sous l'utilisateur actuel.
    De l'environnement, que sudo efface, seulement ce qui sert à lancer Python."""
    root = os.getuid() == 0
    droits = [] if root else ["setpriv", f"--reuid={os.getuid()}", f"--regid={os.getgid()}", "--init-groups"]
    env = [f"{k}={os.environ[k]}" for k in ("PATH", "HOME", "LANG", "LD_LIBRARY_PATH") if k in os.environ]
    r = subprocess.run([*([] if root else ["sudo"]), "unshare", "--net", "sh", "-c",
                        'ip link set lo up && exec "$@"', "sh", *droits, "env", "-i", *env, sys.executable,
                        str(Path(__file__).resolve()), "--programme", str(programme), "--resultats", str(dossier),
                        "--ici", nom], capture_output=True, text=True)
    return r.returncode, r.stdout + (r.stderr[-1500:] if r.returncode else "")


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--preparer", action="store_true", help=f"écrit {CONFIGURATION.name} à la racine, à compiler")
    p.add_argument("--programme", type=Path)
    p.add_argument("--resultats", type=Path, help="journaux des tablettes (dossier jetable par défaut)")
    p.add_argument("--seulement", nargs="+", choices=SCENARIOS, default=list(SCENARIOS))
    p.add_argument("--ici", choices=SCENARIOS, help=argparse.SUPPRESS)  # l'appel de isoler()
    args = p.parse_args()
    if args.preparer:
        CONFIGURATION.write_text(configuration(), encoding="utf-8")
        return 0
    if args.programme is None:
        p.error("--programme ou --preparer")
    programme = args.programme.resolve()
    if args.ici:
        return asyncio.run(jouer(args.ici, programme, args.resultats))
    resultats = (args.resultats or Path(tempfile.mkdtemp(prefix="comportement-"))).resolve()
    for nom in args.seulement:
        shutil.rmtree(resultats / nom, ignore_errors=True)
        (resultats / nom).mkdir(parents=True)
    echecs = 0
    with ThreadPoolExecutor(len(args.seulement)) as pool:
        for code, sortie in pool.map(lambda n: isoler(n, programme, resultats / n), args.seulement):
            print(sortie.strip(), flush=True)
            echecs += code != 0
    print(f"{len(args.seulement) - echecs} scénarios réussis sur {len(args.seulement)}. Journaux : {resultats}")
    return 1 if echecs else 0


if __name__ == "__main__":
    sys.exit(main())
