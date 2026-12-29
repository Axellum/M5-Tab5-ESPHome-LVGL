# -*- coding: utf-8 -*-
"""Fuites de mémoire de la tablette virtuelle : les mêmes gestes en boucle, la mémoire comptée après chaque tour.

    TZ=Europe/Paris esphome compile tab5-rendu-host.yaml
    python tools/sanitizers/fuites.py --programme <program> --resultats <dossier>
    python tools/sanitizers/fuites.py --programme <program> --resultats <dossier> --temoin
    python tools/sanitizers/fuites.py --programme <program> --resultats <dossier> --seulement ecrans

ASan ne voit pas une fuite ici : la tablette ne se termine jamais, et ce qu'elle entasse dans
une liste reste atteignable. On compte donc les blocs non rendus (compteur_memoire.c, chargé dans
le programme normal, sans sanitizer). Un tour rejoué à l'identique doit revenir au même compte.

- Chaque parcours (PARCOURS) a sa tablette neuve et son réseau (l'API écoute toujours sur 6053) ;
  ils tournent côte à côte.
- CHAUFFE tours ne comptent pas : un écran ouvert la première fois crée ses objets et les garde.
- Une fuite est une PENTE (médiane des pentes entre tours : une marche isolée ne compte pas).
  Au-dessus du seuil, l'essai se prolonge et juge sur l'ensemble : le bruit s'efface, une fuite reste.
- Les images des caméras sont en plus attendues rendues une fois la fenêtre fermée : gardées, elles
  ne feraient pas de pente (elles sont remplacées à l'ouverture suivante).
- `--temoin` fait fuir la tablette exprès (un petit bloc de temps en temps) : TOUS les
  parcours doivent le voir, sinon l'essai échoue.

Ce qu'il ne voit pas : la mémoire de la puce et son émiettement, le code propre à la tablette
(Wi-Fi, son, téléchargement et décodage des images, micro), les jeux, les gestes à l'intérieur des
fenêtres, une fuite plus lente qu'un bloc par tour.

Linux avec gcc et glibc, Python 3.12 ou plus ; sudo pour les réseaux séparés si l'on n'est pas root.
Code de sortie : 1 si un parcours fuit ou ne se joue pas (avec --temoin : si un parcours ne voit rien).
"""

from __future__ import annotations

import argparse
import asyncio
import json
import logging
import mmap
import os
import statistics
import struct
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from itertools import combinations
from pathlib import Path

RACINE = Path(__file__).resolve().parents[2]
for _outil in ("demo", "rendu", "sanitizers"):
    sys.path.insert(0, str(RACINE / "tools" / _outil))

import demo_pusher  # noqa: E402
from ecrans import ALERTES_HA, CAMERAS_DONNEES, _camera_vignette  # noqa: E402
from fuzz_services import GRAINES, connecter  # noqa: E402
from scenarios import HISTORIQUE_CLES, HISTORIQUE_VUES, SCENES, build_zones_absentes  # noqa: E402

# Le firmware ne traite une connexion (zones, journal, adresses) que si le client porte ce nom.
CLIENT_HA = "Home Assistant (essai des fuites)"
COMPTEUR = Path(__file__).resolve().parent / "compteur_memoire.c"

CHAUFFE = 2
TOURS = 6
# Par tour. Mesuré le 27/12/2026 sans fuite : 0 bloc de pente partout, sauf « donnees »
# (± 6 blocs et ± 280 octets d'un tour à l'autre, sans pente).
SEUIL_BLOCS = 1.0
SEUIL_OCTETS = 256.0
# Une image de caméra en fait 259 200 au moins ; les objets de la fenêtre, quelques milliers.
IMAGES_RENDUES = 100_000
TEMOIN = 200             # une allocation sur 200 fuit : quatre blocs par tour dans le parcours le plus sobre
ALIAS_ECRAN = {"System console": "Settings"}   # une page des Réglages (tab5_modal_registry_init)
DUREE_MAX_S = 240


class Echec(Exception):
    """Le parcours ne s'est pas joué, ou la mémoire n'est pas rendue."""


def pente(valeurs: list[int]) -> float:
    """Pente par tour : médiane des pentes entre toutes les paires de tours (Theil-Sen)."""
    return statistics.median((b - a) / (j - i) for (i, a), (j, b) in combinations(enumerate(valeurs), 2))


def fuit(mesures: list[tuple[int, int]]) -> bool:
    """`mesures` : (blocs, octets) non rendus à la fin de chaque tour."""
    blocs, octets = zip(*mesures)
    return pente(blocs) >= SEUIL_BLOCS or pente(octets) >= SEUIL_OCTETS


def ecouter_evenements(client, recu=lambda _appel: None) -> None:
    """Sans cet abonnement, la tablette jette ses événements au lieu de les envoyer."""
    client.subscribe_home_assistant_states_and_services(
        on_state=lambda _etat: None, on_service_call=recu, on_state_sub=lambda _entite, _attribut: None)


class Tablette:
    """La tablette virtuelle, son compteur de mémoire et sa connexion à l'API."""

    def __init__(self, programme: Path, dossier: Path, temoin: bool):
        bibliotheque, partage = dossier / "compteur.so", dossier / "compteur"
        subprocess.run(["gcc", "-shared", "-fPIC", "-O2", str(COMPTEUR), "-o", str(bibliotheque)], check=True)
        partage.write_bytes(bytes(16))
        for d in ("prefs", "captures"):
            (dossier / d).mkdir()
        env = {**os.environ, "TZ": "Europe/Paris", "LD_PRELOAD": str(bibliotheque), "TAB5_COMPTEUR": str(partage),
               "ESPHOME_PREFDIR": str(dossier / "prefs"), "ESPHOME_SNAPSHOT_DIR": str(dossier / "captures")}
        if temoin:
            env["TAB5_FUITE_TEMOIN"] = str(TEMOIN)
        self.dossier = dossier
        self.journal = dossier / "tablette.log"
        self.etats: dict[int, str] = {}
        with open(self.journal, "wb") as sortie:
            self.processus = subprocess.Popen([str(programme)], env=env, stdout=sortie, stderr=subprocess.STDOUT)
        with open(partage, "rb") as f:
            self.compteur = mmap.mmap(f.fileno(), 16, access=mmap.ACCESS_READ)

    async def ouvrir(self) -> None:
        demo_pusher.FICHIER_CLE_DEMO = self.dossier / "cle.txt"
        self.client, self.cle = await connecter("127.0.0.1", None, CLIENT_HA)
        entites, services = await self.client.list_entities_services()
        self.services = {s.name: s for s in services}
        self.entites = {e.name: e for e in entites}
        self.client.subscribe_states(lambda e: self.etats.__setitem__(e.key, getattr(e, "state", None)))
        evenements: list[str] = []
        ecouter_evenements(self.client, lambda appel: evenements.append(appel.service))
        # Prise pour Home Assistant, et ses événements partent : sinon ce code ne serait pas essayé.
        await self.attendre(lambda: "esphome.tab5_connected" in evenements, 15,
                            "la tablette n'a pas annoncé sa connexion à Home Assistant")
        await self.appeler("tab5_maj_zones", absentes=build_zones_absentes(frozenset()))

    def compte(self) -> tuple[int, int]:
        return struct.unpack("ll", self.compteur[:16])

    async def au_repos(self) -> tuple[int, int]:
        """Le plus bas sur une seconde : un envoi ou une animation en cours ne compte pas."""
        await self.choisir("Aller à l'écran", "Home", 0.4)
        bas = self.compte()
        for _ in range(100):
            await asyncio.sleep(0.01)
            bas = min(bas, self.compte())
        if self.processus.poll() is not None:
            raise Echec(f"la tablette s'est arrêtée (code {self.processus.returncode})")
        return bas

    async def attendre(self, condition, delai: float, sinon: str) -> None:
        fin = time.monotonic() + delai
        while not condition():
            if time.monotonic() > fin:
                raise Echec(sinon)
            await asyncio.sleep(0.02)

    async def appeler(self, nom: str, **donnees) -> None:
        await demo_pusher._appeler(self.client, self.services, nom, **donnees)
        await asyncio.sleep(0.01)

    async def choisir(self, nom: str, option: str, apres: float = 0.12) -> None:
        self.client.select_command(self.entites[nom].key, option)
        await asyncio.sleep(apres)

    def options(self, nom: str) -> list[str]:
        return list(self.entites[nom].options)

    def etat(self, nom: str) -> str:
        return self.etats.get(self.entites[nom].key) or ""


async def _pousser_tout(t: Tablette) -> None:
    async def court(_secondes: float) -> None:
        await asyncio.sleep(0.01)

    for i, scene in enumerate(SCENES):
        await demo_pusher._pousser_scene(t.client, t.services, scene, frozenset(), attendre=court, voitures=bool(i % 2))
        for service, graine in GRAINES.items():
            await t.appeler(service, **graine)
        # Les scènes n'ont pas d'alertes ; une poussée identique à la précédente est ignorée.
        await t.appeler("tab5_maj_alertes_ha_bulk", payload=ALERTES_HA)
        # La graine retire des zones (la climatisation) : leurs écrans ne s'ouvriraient plus.
        await t.appeler("tab5_maj_zones", absentes=build_zones_absentes(frozenset()))
    vues = list(HISTORIQUE_VUES)
    for i, cle in enumerate(HISTORIQUE_CLES):
        await demo_pusher._pousser_historique(t.client, t.services, cle, vues[i % len(vues)])


# ─── Parcours : un tour chacun, `k` = son numéro ────────────────────────────

async def donnees(t: Tablette, k: int) -> None:
    """Tout ce que Home Assistant envoie, trois fois."""
    await _pousser_tout(t)


async def calendrier(t: Tablette, k: int) -> None:
    """Douze mois jamais vus, puis le calendrier ouvert : il n'en garde que trois."""
    mois = GRAINES["tab5_maj_calendrier_mois"]
    for m in range(1, 13):
        await t.appeler("tab5_maj_calendrier_mois", **{**mois, "annee": str(2030 + k), "mois": str(m)})
    await t.choisir("Aller à l'écran", "Calendar", 0.3)


async def ecrans(t: Tablette, k: int) -> None:
    """Chaque écran du choix « Aller à l'écran », ouvert l'un après l'autre."""
    if k == 0:
        await _pousser_tout(t)
    for option in t.options("Aller à l'écran")[2:]:
        await t.choisir("Aller à l'écran", option)
        if k == 0:   # s'ouvre-t-il vraiment ? Le rendu dit ce qu'il montre à chaque capture.
            await t.appeler("rendu_capture", fichier=option)
            await t.attendre(lambda: t.etat("Rendu mesure").startswith(f"{option}|"), 5, f"« {option} » : pas de capture")
            vu = t.etat("Rendu mesure").split("|")[1]
            if vu != ALIAS_ECRAN.get(option, option):
                raise Echec(f"« {option} » ne s'ouvre pas (à l'écran : {vu})")


async def themes(t: Tablette, k: int) -> None:
    """Tous les thèmes, puis clair et sombre."""
    if k == 0:
        await _pousser_tout(t)
    for nom in ("Thème", "Clair ou sombre"):
        for option in t.options(nom):
            await t.choisir(nom, option)
            await t.attendre(lambda: t.etat(nom) == option, 5, f"{nom} « {option} » n'est pas pris")


async def interfaces(t: Tablette, k: int) -> None:
    """Les interfaces d'accueil (ADR-0090) l'une après l'autre, trois fois : quittée, chacune rend ses objets."""
    if k == 0:
        await _pousser_tout(t)
    nom = "Tab5 Interface"
    classique, *autres = t.options(nom)
    repos = (await t.au_repos())[0]
    for _ in range(3):
        for option in autres:
            await t.choisir(nom, option)
            await t.attendre(lambda: t.etat(nom) == option and t.compte()[0] > repos + 20, 5, f"« {option} » ne se montre pas")
        await t.choisir(nom, classique)
        await t.attendre(lambda: t.etat(nom) == classique, 5, "l'accueil classique ne revient pas")


async def cameras(t: Tablette, k: int) -> None:
    """La mosaïque puis une caméra en grand ; les images sont rendues à la fermeture."""
    if k == 0:   # la fenêtre crée ses objets, sans image
        await t.choisir("Aller à l'écran", "Cameras", 0.5)
    avant = (await t.au_repos())[1]
    await t.appeler("tab5_maj_cameras", **dict(CAMERAS_DONNEES.donnees))
    await t.choisir("Aller à l'écran", "Cameras")
    await t.attendre(lambda: t.compte()[1] > avant + 4 * IMAGES_RENDUES, 5, "aucune image de caméra à l'écran")
    case = _camera_vignette(0)
    await t.appeler("rendu_toucher", x=case.x, y=case.y, duree=60)
    await asyncio.sleep(0.5)
    await t.choisir("Aller à l'écran", "Home")
    await t.attendre(lambda: t.compte()[1] < avant + IMAGES_RENDUES, 15,
                     "les images des caméras restent en mémoire, fenêtre fermée")


async def connexions(t: Tablette, k: int) -> None:
    """Home Assistant se connecte, lit tout et s'en va."""
    for _ in range(3):
        client, _cle = await connecter("127.0.0.1", t.cle, CLIENT_HA)
        await client.list_entities_services()
        client.subscribe_states(lambda _etat: None)
        ecouter_evenements(client)
        await asyncio.sleep(0.05)
        await client.disconnect()


PARCOURS = {f.__name__: f for f in (donnees, calendrier, ecrans, themes, interfaces, cameras, connexions)}


async def jouer(nom: str, programme: Path, dossier: Path, temoin: bool) -> dict:
    """Un parcours sur sa tablette : ses mesures, et ce qui ne va pas (None : rien)."""
    ecarts = demo_pusher._Ecarts()   # un appel que la tablette ne connaît pas n'est qu'un avertissement
    demo_pusher.logger.addHandler(ecarts)
    mesures: list[tuple[int, int]] = []
    erreur = None
    t = Tablette(programme, dossier, temoin)
    try:
        async with asyncio.timeout(DUREE_MAX_S):
            await t.ouvrir()
            for k in range(CHAUFFE + 2 * TOURS):
                if len(mesures) == TOURS and not fuit(mesures):
                    break
                await PARCOURS[nom](t, k)
                compte = await t.au_repos()
                if k >= CHAUFFE:
                    mesures.append(compte)
    except TimeoutError:
        erreur = f"pas fini en {DUREE_MAX_S} s"
    except Echec as e:
        erreur = str(e)
    except Exception as e:   # connexion perdue : la tablette s'est peut-être arrêtée
        erreur = f"{type(e).__name__} : {e} (tablette : {t.processus.poll()})"
    finally:
        t.processus.kill()
        t.processus.wait()
    if ecarts.messages and erreur is None:
        erreur = ecarts.messages[0]
    return {"parcours": nom, "mesures": mesures, "erreur": erreur, "fuite": erreur is None and fuit(mesures)}


# Lancé en root. L'horloge s'écrit avant le premier processus fils, qui la fige ; `unshare` (la
# commande) n'accepte pas de décalage négatif, d'où os.unshare (Python 3.12).
ISOLER = """
import os, subprocess, sys, time
os.unshare(os.CLONE_NEWNET | 0x80)   # 0x80 : CLONE_NEWTIME, absent du module os
with open("/proc/self/timens_offsets", "w") as f:
    f.write(f"monotonic -{int(time.monotonic())} 0")
subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
sys.exit(subprocess.run(sys.argv[1:]).returncode)
"""


def isoler(nom: str, args) -> dict:
    """Rejoue ce script pour un seul parcours, dans un réseau à lui, sous l'utilisateur actuel.
    Son horloge monotone repart de zéro : c'est millis() pour la tablette virtuelle, qui refuse
    sa première clé 30 min après l'allumage, celui de la machine sinon."""
    root = os.getuid() == 0
    droits = [] if root else ["setpriv", f"--reuid={os.getuid()}", f"--regid={os.getgid()}", "--init-groups"]
    # sudo efface l'environnement : seulement ce qui sert à lancer Python.
    env = [f"{k}={os.environ[k]}" for k in ("PATH", "HOME", "LANG", "LD_LIBRARY_PATH") if k in os.environ]
    commande = [*([] if root else ["sudo"]), sys.executable, "-c", ISOLER,
                *droits, "env", "-i", *env, sys.executable, str(Path(__file__).resolve()), "--programme",
                str(args.programme), "--resultats", str(args.resultats), "--ici", nom, *(["--temoin"] if args.temoin else [])]
    r = subprocess.run(commande, capture_output=True, text=True)
    try:
        return json.loads(r.stdout.splitlines()[-1])
    except (IndexError, ValueError):
        return {"parcours": nom, "mesures": [], "fuite": False, "erreur": f"code {r.returncode} : {r.stderr[-1500:]}"}


def resume(resultats: list[dict], temoin: bool) -> str:
    lignes = [f"## Fuites de mémoire (tablette virtuelle){' : témoin, une fuite est posée exprès' if temoin else ''}", "",
              "| Parcours | Tours | Blocs non rendus | Par tour | Octets par tour | Verdict |", "|---|---|---|---|---|---|"]
    for r in resultats:
        m = r["mesures"]
        chiffres = "— | — | —"
        if len(m) >= 2:
            blocs, octets = zip(*m)
            chiffres = f"{blocs[0]} → {blocs[-1]} | {pente(blocs):+.1f} | {pente(octets):+.0f}"
        verdict = f"ÉCHEC : {r['erreur']}" if r["erreur"] else "FUITE" if r["fuite"] else "stable"
        lignes.append(f"| {r['parcours']} | {len(m)} | {chiffres} | {verdict} |")
    return "\n".join(lignes) + "\n"


def reussi(resultats: list[dict], temoin: bool) -> bool:
    """Sans témoin : tous joués, aucune fuite. Avec : tous joués, tous l'ont vue."""
    return bool(resultats) and all(r["erreur"] is None and r["fuite"] == temoin for r in resultats)


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--programme", type=Path, required=True)
    p.add_argument("--resultats", type=Path, required=True)
    p.add_argument("--seulement", nargs="+", choices=PARCOURS, default=list(PARCOURS))
    p.add_argument("--temoin", action="store_true", help="fait fuir la tablette exprès : l'essai doit le voir")
    p.add_argument("--ici", choices=PARCOURS, help=argparse.SUPPRESS)   # l'appel de isoler()
    args = p.parse_args()
    args.programme, args.resultats = args.programme.resolve(), args.resultats.resolve()
    args.resultats.mkdir(parents=True, exist_ok=True)
    if args.ici:
        logging.basicConfig(level=logging.WARNING)   # sur stderr : stdout porte le résultat
        with tempfile.TemporaryDirectory() as dossier:
            resultat = asyncio.run(jouer(args.ici, args.programme, Path(dossier), args.temoin))
            (args.resultats / f"{args.ici}.log").write_bytes((Path(dossier) / "tablette.log").read_bytes())
        print(json.dumps(resultat, ensure_ascii=False))
        return 0
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        resultats = list(pool.map(lambda nom: isoler(nom, args), args.seulement))
    (args.resultats / "fuites.json").write_text(json.dumps(resultats, ensure_ascii=False, indent=1), encoding="utf-8")
    texte = resume(resultats, args.temoin)
    (args.resultats / "fuites.md").write_text(texte, encoding="utf-8")
    print(texte)
    return 0 if reussi(resultats, args.temoin) else 1


if __name__ == "__main__":
    sys.exit(main())
