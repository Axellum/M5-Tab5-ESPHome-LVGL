# -*- coding: utf-8 -*-
"""tools/rendu/en_parallele.py — Les captures du rendu, en plusieurs parts côte à côte (CI).

Capturer 310 écrans l'un après l'autre prenait 46 min par langue, presque tout en attentes
(laisser LVGL finir une animation) : le processeur du runner ne faisait rien. Ici, N tablettes
virtuelles tournent en même temps, chacune sur sa part des écrans (`capturer.py --part i/N`),
puis les captures et les bilans sont réunis comme ceux d'une seule passe.

Chaque tablette a son espace de noms réseau (`ip netns`), parce que le port de son API (6053)
est fixé à la compilation ; ses préférences, copiées de celles de départ (même langue, même clé
API) et gardées d'une passe à l'autre ; et sa copie du programme, pour n'arrêter qu'elle.
Linux seulement, avec sudo : le runner de GitHub. Sur un PC, `capturer.py` seul suffit.

    python tools/rendu/en_parallele.py --programme program --dossier captures -- --suffixe en
    python tools/rendu/en_parallele.py --programme program --dossier captures --galerie-a-froid

Environnement : ESPHOME_PREFDIR (préférences de départ), DEPART (« 2026-06-16 07:45:00 » :
date figée par faketime, pour la tablette et pour le script ; absente : l'heure réelle).
Avec `--doublons-stricts`, un écran resté fermé est rejoué seul, plus lentement.
Code de sortie 1 si un script échoue, si un écran reste fermé au rejeu ou si une tablette s'arrête avant la fin.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from ecrans import ECRANS

CAPTURER = Path(__file__).resolve().parent / "capturer.py"
# Captures identiques à une autre alors que l'écran s'est bien ouvert : même écran par un autre
# chemin, ou élément absent attendu. `--doublons-stricts` refuse toute autre capture identique.
DOUBLONS_ATTENDUS = frozenset((
    "accueil-rangee-ligne-2", "aller-volet", "aller-lumieres", "roue-navigation-bureau",
    "maison-par-le-titre", "energie-charges-absente", "energie-bilan-voitures-absent",
    "musique-quatre-pages", "musique-quatre-pages-playlists", "musique-quatre-pages-pieces",
    "musique-quatre-pages-retour", "voitures-trajets-aucun",
    "reglables-clims-n-piece-1", "reglables-clims-n-piece-2", "reglables-clims-n-piece-4",
    "reglables-clims-n-piece-5", "reglables-clims-1-piece-4", "reglables-clims-1-piece-4-liste",
))
# Sans date figée (DEPART absent : sanitizers), les séries du jour des voitures, datées du
# 16/06/2026, ne sont pas celles du jour : la page Charge et la deuxième voiture n'existent pas.
DOUBLONS_SANS_DATE_FIGEE = frozenset((
    "voitures-charge-1", "voitures-charge-2", "voitures-charge-sans-soleil", "voitures-etat-3-onglets",
    "energie-aujourdhui-2-voitures",
))
# Un écran resté fermé est rejoué par une tablette seule, sans se presser : sous ASan et à
# plusieurs, l'Arcade met parfois plus de temps à s'ouvrir que l'attente prévue (22/12/2026).
LENTEUR_REJEU = 3
# Le démarrage de la tablette virtuelle, avant la première connexion.
ATTENTE_DEMARRAGE = 8.0


def bilan_reuni(bilans: list[dict[str, dict]], empreintes: dict[str, str]) -> tuple[dict[str, dict], list[str]]:
    """Un seul bilan (capturer.py, ecrire_bilan) à partir de ceux des parts, dans l'ordre, et
    les doublons qu'une part seule ne pouvait pas voir : deux captures identiques prises par
    deux parts. `empreintes` : {capture: empreinte de son PNG}. Les scènes, rejouées par
    chaque part, n'y sont qu'une fois."""
    reuni: dict[str, dict] = {}
    for bilan in bilans:
        for nom, mesure in bilan.items():
            reuni.setdefault(nom, dict(mesure))
    vues: dict[str, str] = {}
    alertes = []
    for nom, mesure in reuni.items():
        empreinte = empreintes.get(nom)
        if empreinte is None:
            continue
        premiere = vues.setdefault(empreinte, nom)
        if premiere != nom and mesure.get("doublon_de") is None:
            mesure["doublon_de"] = premiere
            alertes.append(f"{nom} : identique à {premiere} (l'appui n'a rien ouvert ?)")
    return reuni, alertes


def reunir(dossiers: list[Path], cible: Path) -> list[str]:
    """Déplace les captures et les bilans des parts dans `cible`. Alertes : doublons d'une
    part à l'autre, et capture commune (une scène) qui diffère entre deux parts."""
    alertes, empreintes, bilans = [], {}, {}
    for dossier in dossiers:
        for png in sorted(dossier.glob("*.png")):
            empreinte = hashlib.sha256(png.read_bytes()).hexdigest()
            if empreintes.setdefault(png.stem, empreinte) != empreinte:
                alertes.append(f"{png.stem} : capture différente dans {dossier.name}")
            else:
                shutil.move(png, cible / png.name)
        for bilan in dossier.glob("ecrans-*.json"):
            bilans.setdefault(bilan.name, []).append(json.loads(bilan.read_text(encoding="utf-8")))
    for nom, liste in bilans.items():
        reuni, doublons = bilan_reuni(liste, empreintes)
        alertes += doublons
        (cible / nom).write_text(json.dumps(reuni, ensure_ascii=False, indent=1), encoding="utf-8")
    return alertes


def doublons_attendus() -> frozenset[str]:
    return DOUBLONS_ATTENDUS | (frozenset() if os.environ.get("DEPART") else DOUBLONS_SANS_DATE_FIGEE)


def encore_fermes(noms: list[str], rejeu: Path, cible: Path) -> dict[str, str]:
    """{écran: capture identique} après le rejeu de `noms` : comparés entre eux, et aux autres
    écrans de la première passe. Un écran sans capture au rejeu compte comme fermé."""
    vues = {hashlib.sha256(png.read_bytes()).hexdigest(): png.stem for png in sorted(cible.glob("*.png"))
            if png.stem not in doublons_attendus() and png.stem not in noms}
    fermes = {}
    for nom in noms:
        png = rejeu / f"{nom}.png"
        if not png.is_file():
            fermes[nom] = "aucune : pas de capture au rejeu"
        elif (premier := vues.setdefault(hashlib.sha256(png.read_bytes()).hexdigest(), nom)) != nom:
            fermes[nom] = premier
    return fermes


def doublons_inattendus(cible: Path) -> dict[str, str]:
    """{capture: capture identique} des bilans réunis, sans les doublons attendus : l'écran ne
    s'est pas ouvert, il n'est donc pas vérifié."""
    attendus = doublons_attendus()
    return {nom: mesure["doublon_de"] for bilan in sorted(cible.glob("ecrans-*.json"))
            for nom, mesure in json.loads(bilan.read_text(encoding="utf-8")).items()
            if mesure.get("doublon_de") and nom not in attendus}


class Tablette:
    """Une tablette virtuelle dans son espace de noms réseau, et le script qui la pilote."""

    def __init__(self, numero: int, programme: Path, prefs: Path, captures: Path, journal: Path):
        self.numero, self.captures, self.journal = numero, captures, journal
        self.espace = f"rendu{numero}"
        self.prefs = prefs.with_name(f"{prefs.name}-{numero}")
        if not self.prefs.exists():
            shutil.copytree(prefs, self.prefs)
        captures.mkdir(parents=True, exist_ok=True)
        self.programme = self.prefs.with_name(f"program-{numero}")
        shutil.copy2(programme, self.programme)
        self.programme.chmod(0o755)
        self.processus: subprocess.Popen | None = None
        if self.espace not in subprocess.run(["ip", "netns", "list"], capture_output=True, text=True,
                                             check=True).stdout.split():
            subprocess.run(["sudo", "ip", "netns", "add", self.espace], check=True)
            subprocess.run(["sudo", "ip", "-n", self.espace, "link", "set", "lo", "up"], check=True)

    def commande(self, *args: str) -> list[str]:
        """`args` dans l'espace de noms, sous l'utilisateur et l'environnement actuels (que
        sudo efface), à la date figée s'il y en a une."""
        env = {**os.environ, "ESPHOME_PREFDIR": str(self.prefs), "ESPHOME_SNAPSHOT_DIR": str(self.captures)}
        depart = os.environ.get("DEPART")
        fige = ["faketime", "-f", depart] if depart else []
        return ["sudo", "ip", "netns", "exec", self.espace,
                "setpriv", f"--reuid={os.getuid()}", f"--regid={os.getgid()}", "--init-groups",
                "env", "-i", *(f"{k}={v}" for k, v in env.items()), *fige, *args]

    def demarrer(self) -> None:
        with open(self.journal, "ab") as sortie:
            self.processus = subprocess.Popen(self.commande(str(self.programme)), stdout=sortie,
                                              stderr=subprocess.STDOUT)
        time.sleep(ATTENTE_DEMARRAGE)

    def arreter(self) -> bool:
        """Arrête la tablette ; False si elle s'était déjà arrêtée (plantage)."""
        vivante = self.processus.poll() is None
        # faketime et sudo lancent le programme dans un processus fils : c'est lui qu'on vise.
        for signal in ("-TERM", "-KILL"):
            subprocess.run(["pkill", signal, "-f", f"^{self.programme}"], check=False)
            try:
                self.processus.wait(timeout=20)
                break
            except subprocess.TimeoutExpired:
                continue
        return vivante

    def capturer(self, *args: str) -> int:
        with open(self.captures / "capturer.log", "ab") as sortie:
            return subprocess.run(self.commande(sys.executable, str(CAPTURER), "--dossier", str(self.captures), *args),
                                  stdout=sortie, stderr=subprocess.STDOUT, check=False).returncode

    def passe(self, *args: str) -> bool:
        """Un démarrage, un script, un arrêt."""
        self.demarrer()
        code = self.capturer(*args)
        vivante = self.arreter()
        if code or not vivante:
            print(f"::error title=Rendu::part {self.numero} : script {code}, "
                  f"tablette {'vivante' if vivante else 'arrêtée avant la fin'} ({' '.join(args)})", flush=True)
        return code == 0 and vivante

    def galerie_a_froid(self, part: str) -> bool:
        """Chaque thème et chaque mode après un démarrage à froid : chaque démarrage capture
        le thème enregistré par le précédent."""
        liste = subprocess.run([sys.executable, str(CAPTURER), "--dossier", str(self.captures), "--liste-galerie",
                                "--part", part], capture_output=True, text=True, encoding="utf-8", check=True).stdout
        combis = [ligne.split("|") for ligne in liste.splitlines()]
        if not combis:
            return True

        def suite(i: int) -> list[str]:
            return ["--puis-theme", combis[i][0], "--puis-mode-theme", combis[i][2]] if i < len(combis) else []

        ok = self.passe("--preparer", *suite(0))
        for i, (_, fichier, mode) in enumerate(combis):
            ok = self.passe("--galerie-un", f"theme-{fichier}-{mode.lower()}", *suite(i + 1)) and ok
        return ok


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--programme", type=Path, required=True, help="la tablette virtuelle compilée")
    parser.add_argument("--dossier", type=Path, required=True, help="dossier des captures réunies et des journaux")
    parser.add_argument("--parts", type=int, default=4, help="tablettes côte à côte (défaut 4, les cœurs du runner)")
    parser.add_argument("--journal", default="rendu", help="nom des journaux : <nom>-<part>.log (défaut « rendu »)")
    parser.add_argument("--galerie-a-froid", action="store_true", help="la galerie des thèmes, un démarrage par thème")
    parser.add_argument("--doublons-stricts", action="store_true",
                        help="échoue si un écran donne la même image qu'un autre, sauf DOUBLONS_ATTENDUS "
                             "(captures en français, sans suffixe)")
    parser.add_argument("arguments", nargs="*", help="après « -- » : arguments passés à capturer.py")
    args = parser.parse_args()

    dossier = args.dossier.resolve()
    dossier.mkdir(parents=True, exist_ok=True)
    prefs = Path(os.environ["ESPHOME_PREFDIR"]).resolve()
    prefs.mkdir(parents=True, exist_ok=True)
    programme = args.programme.resolve()

    # La clé API d'abord, une seule pour toutes les parts (capturer.py la relit).
    from demo_pusher import FICHIER_CLE_DEMO
    if not FICHIER_CLE_DEMO.exists():
        seule = Tablette(0, programme, prefs, dossier / "part-0", dossier / f"{args.journal}-0.log")
        if not seule.passe("--donner-une-cle"):
            print((seule.captures / "capturer.log").read_text(encoding="utf-8", errors="replace"))
            return 1
        shutil.copytree(seule.prefs, prefs, dirs_exist_ok=True)
        shutil.rmtree(seule.captures)

    numeros = range(1, args.parts + 1)
    tablettes = [Tablette(i, programme, prefs, dossier / f"part-{i}", dossier / f"{args.journal}-{i}.log")
                 for i in numeros]

    def jouer(t: Tablette) -> bool:
        part = f"{t.numero}/{args.parts}"
        return t.galerie_a_froid(part) if args.galerie_a_froid else t.passe("--part", part, *args.arguments)

    with ThreadPoolExecutor(args.parts) as groupe:
        reussites = list(groupe.map(jouer, tablettes))

    for t in tablettes:
        print(f"::group::Part {t.numero}")
        print((t.captures / "capturer.log").read_text(encoding="utf-8", errors="replace"))
        print("::endgroup::")
    for texte in reunir([t.captures for t in tablettes], dossier):
        print(f"::warning title=Captures::{texte}")
    for t in tablettes:
        shutil.rmtree(t.captures)
    captures = len(list(dossier.glob("*.png")))
    print(f"{captures} captures réunies dans {dossier}")
    fermes = doublons_inattendus(dossier) if args.doublons_stricts else {}
    if fermes:
        print(f"Rejoués seuls, attentes × {LENTEUR_REJEU} : {', '.join(fermes)}", flush=True)
        seule = Tablette(args.parts + 1, programme, prefs, dossier / "rejeu", dossier / f"{args.journal}-rejeu.log")
        # Avec leur jumeau : la comparaison se fait entre captures de cette seule passe.
        noms = sorted({*fermes, *fermes.values()} & {e.nom for e in ECRANS})
        ok = seule.passe(*args.arguments, "--lenteur", str(LENTEUR_REJEU), "--seulement", *noms)
        print((seule.captures / "capturer.log").read_text(encoding="utf-8", errors="replace"))
        reussites.append(ok)
        fermes = encore_fermes(noms, seule.captures, dossier)
        shutil.rmtree(seule.captures)
    for nom, autre in fermes.items():
        print(f"::error title=Captures::{nom} : écran non ouvert (même image que {autre})")
    return 0 if captures and all(reussites) and not fermes else 1


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "demo"))
    sys.exit(main())
