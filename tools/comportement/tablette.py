# -*- coding: utf-8 -*-
"""tools/comportement/tablette.py — La tablette virtuelle de l'essai du comportement : ce qu'il faut
pour la compiler (preparer), la lancer, la toucher et lire ce qu'elle montre (Tablette)."""
from __future__ import annotations

import asyncio
import os
import re
import subprocess
import sys
import time
from dataclasses import dataclass
from pathlib import Path

import yaml

RACINE = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RACINE / "tools" / "demo"))
# À la racine (ESPHome lit les chemins depuis le dossier du fichier compilé) ; .gitignore : test_*.yaml.
CONFIGURATION = RACINE / "test_comportement.yaml"

LIGNE = re.compile(r"\[essai:\d+\]: (ETAT|OBJET|FIN) ([^\x1b\r\n]*)")


class Echec(Exception):
    """La tablette n'a pas fait ce qu'elle devait."""


# ─── Configuration à compiler ───────────────────────────────────────────────

class _Balise(yaml.YAMLObject):
    """Une balise d'ESPHome (!lambda, !extend…) gardée telle quelle, de la lecture à l'écriture."""

    def __init__(self, nom: str, valeur: str):
        self.nom, self.valeur = nom, valeur


class _Chargeur(yaml.SafeLoader):
    pass


class _Ecrivain(yaml.SafeDumper):
    def ignore_aliases(self, data):
        return True


_Chargeur.add_multi_constructor("!", lambda c, nom, noeud: _Balise("!" + nom, c.construct_scalar(noeud)))
_Ecrivain.add_representer(_Balise, lambda e, b: e.represent_scalar(b.nom, b.valeur))


def _par_id(liste: list, identifiant: str) -> dict:
    return next(e for e in liste if e.get("id") == identifiant)


def configuration() -> str:
    """La tablette du rendu, la sonde, et du vrai fichier du matériel (tab5-hardware.yaml) : la
    lumière, son plafond, le rallumage de la dalle, et ce que lance un doigt posé ou levé."""
    materiel = yaml.load((RACINE / "Tab5/paquets/tab5-hardware.yaml").read_text(encoding="utf-8"), _Chargeur)
    lumiere = {k: v for k, v in _par_id(materiel["light"], "backlight").items() if k != "platform"}
    dalle = _par_id(materiel["touchscreen"], "touch")
    leve = dalle["on_release"]
    config = {
        "packages": {"rendu": _Balise("!include", "tab5-rendu-host.yaml"),
                     "essai": _Balise("!include", "tools/comportement/tablette.yaml")},
        "output": [_par_id(materiel["output"], "backlight_plafonne")],
        "light": [{**lumiere, "id": _Balise("!extend", "backlight")}],
        "script": [_par_id(materiel["script"], "tab5_dalle_rallumer"),
                   {"id": "essai_doigt_pose", "then": dalle["on_touch"]},
                   {"id": "essai_doigt_leve", "then": leve["then"] if isinstance(leve, dict) else leve}],
    }
    return "# Écrit par tools/comportement/essai_comportement.py --preparer\n" + yaml.dump(
        config, Dumper=_Ecrivain, allow_unicode=True, sort_keys=False)


# ─── La tablette ────────────────────────────────────────────────────────────

@dataclass(frozen=True)
class Objet:
    """Un objet visible : sa boîte, ses couleurs (RRGGBB), l'opacité de son fond, son texte."""
    x1: int
    y1: int
    x2: int
    y2: int
    couleur: str
    fond: str
    opacite: int
    texte: str

    @property
    def centre(self) -> tuple[int, int]:
        return (self.x1 + self.x2) // 2, (self.y1 + self.y2) // 2


class Tablette:
    """La tablette virtuelle, son journal, et l'API qu'elle offre à Home Assistant."""

    def __init__(self, programme: Path, dossier: Path):
        self.programme, self.dossier = programme, dossier
        self.journal = dossier / "tablette.log"
        self.etat: dict[str, str] = {}
        self.evenements: list[tuple[str, dict]] = []
        self.valeurs: dict[int, object] = {}
        self._objets: list[Objet] = []
        self._lu = self._demandes = self._reponses = 0
        self.client = None

    async def demarrer(self) -> None:
        for d in ("prefs", "captures"):
            (self.dossier / d).mkdir(parents=True, exist_ok=True)
        env = {**os.environ, "TZ": "Europe/Paris", "ESPHOME_PREFDIR": str(self.dossier / "prefs"),
               "ESPHOME_SNAPSHOT_DIR": str(self.dossier / "captures")}
        with open(self.journal, "wb") as sortie:
            self.processus = subprocess.Popen([str(self.programme)], env=env, stdout=sortie, stderr=subprocess.STDOUT)
        await self.attendre(lambda: self.etat, 30, "la tablette ne démarre pas")
        await self.connecter()
        # Les pièces et les zones de la démo, comme Home Assistant à la connexion.
        await self.evenement("esphome.tab5_connected", 15)

    async def connecter(self, nom: str = "Home Assistant (essai)") -> None:
        """Comme Home Assistant : le firmware ne traite que ce nom, et n'envoie d'événement qu'à un abonné."""
        import demo_pusher
        from aioesphomeapi import APIClient

        demo_pusher.FICHIER_CLE_DEMO = self.dossier / "cle.txt"
        cle = demo_pusher._lire_cle_demo() or await demo_pusher._donner_une_cle("127.0.0.1")
        self.client = APIClient("127.0.0.1", 6053, "", noise_psk=cle, client_info=nom)
        await self.client.connect(login=True)
        entites, services = await self.client.list_entities_services()
        self.entites = {e.name: e for e in entites}
        self.services = {s.name: s for s in services}
        self.client.subscribe_states(lambda e: self.valeurs.__setitem__(e.key, getattr(e, "state", None)))
        self.client.subscribe_home_assistant_states_and_services(
            on_state=lambda _e: None, on_state_sub=lambda _e, _a: None,
            on_service_call=lambda a: self.evenements.append((a.service, dict(a.data))))

    async def deconnecter(self) -> None:
        await self.client.disconnect()

    async def relayer(self, nom: str) -> None:
        """Un autre client prend le doigt, l'ancien s'en va : « Doigt », et Home Assistant n'est plus là."""
        ancien = self.client
        await self.connecter(nom)
        await ancien.disconnect()
        await asyncio.sleep(0.5)

    def tuer(self) -> None:
        if getattr(self, "processus", None) is not None and self.processus.poll() is None:
            self.processus.kill()
            self.processus.wait()

    # ─── Ce que ferait Home Assistant ───────────────────────────────────────
    async def appeler(self, action: str, **donnees) -> None:
        import demo_pusher

        if ecart := demo_pusher.ecart_de_contrat((a.name for a in self.services[action].args), donnees):
            raise RuntimeError(f"{action} : {ecart}")
        await self.client.execute_service(self.services[action], donnees)

    def choisir(self, nom: str, option: str) -> None:
        self.client.select_command(self.entites[nom].key, option)

    def valeur(self, nom: str):
        return self.valeurs.get(self.entites[nom].key)

    def lumiere(self, allumee: bool) -> None:
        self.client.light_command(self.entites["Display Backlight"].key, state=allumee)

    # ─── Ce que ferait quelqu'un ────────────────────────────────────────────
    async def toucher(self, point: tuple[int, int], duree: int = 100) -> None:
        await self.appeler("essai_toucher", x=point[0], y=point[1], duree=duree)
        # Deux doigts ne se chevauchent pas : LVGL lit le levé 33 ms après.
        await asyncio.sleep(duree / 1000 + 0.15)

    async def glisser(self, de: tuple[int, int], a: tuple[int, int]) -> None:
        await self.appeler("rendu_glisser", x1=de[0], y1=de[1], x2=a[0], y2=a[1])
        await asyncio.sleep(0.33 + 0.15)

    async def ouvrir(self, ecran: str) -> None:
        self.choisir("Aller à l'écran", ecran)
        await self.attendre_fenetre(ecran, f"« {ecran} » ne s'ouvre pas")

    # ─── Ce qu'il verrait ───────────────────────────────────────────────────
    def lire(self) -> None:
        with open(self.journal, "rb") as f:
            f.seek(self._lu)
            brut = f.read()
        brut = brut[: brut.rfind(b"\n") + 1]  # une ligne en cours d'écriture attend la suite
        self._lu += len(brut)
        for sorte, reste in LIGNE.findall(brut.decode("utf-8", "replace")):
            if sorte == "ETAT":
                self.etat = dict(c.split("=", 1) for c in re.split(r" (?=[a-z]+=)", reste))
            elif sorte == "OBJET":
                x1, y1, x2, y2, couleur, fond, opacite, texte = reste.split(" ", 7)
                self._objets.append(Objet(int(x1), int(y1), int(x2), int(y2), couleur, fond, int(opacite), texte))
            else:
                numero, nombre = (int(x) for x in reste.split())
                if nombre != len(self._objets):
                    raise RuntimeError(f"lecture de l'écran incomplète : {len(self._objets)} objets sur {nombre}")
                self._reponses, self.objets, self._objets = numero, self._objets, []

    async def voir(self) -> list[Objet]:
        self._demandes += 1
        await self.appeler("essai_lire", numero=self._demandes)
        await self.attendre(lambda: self._reponses == self._demandes, 5, "l'écran ne répond pas")
        return self.objets

    async def textes(self) -> list[str]:
        return [o.texte for o in await self.voir() if o.texte]

    async def trouver(self, texte: str) -> Objet:
        """L'objet qui montre exactement ce texte."""
        vus = await self.voir()
        for o in vus:
            if o.texte == texte:
                return o
        raise Echec(f"« {texte} » n'est pas à l'écran ({self.etat['fenetre']} : {[o.texte for o in vus if o.texte]})")

    async def attendre(self, condition, delai: float, sinon: str) -> None:
        fin = time.monotonic() + delai
        while True:
            if self.processus.poll() is not None:
                raise Echec(f"la tablette s'est arrêtée (code {self.processus.returncode})")
            self.lire()
            if condition():
                return
            if time.monotonic() > fin:
                raise Echec(f"{sinon} [{self.etat}]")
            await asyncio.sleep(0.02)

    async def attendre_vue(self, condition, delai: float, sinon: str) -> None:
        """Comme attendre, sur les objets à l'écran."""
        fin = time.monotonic() + delai
        while not condition(await self.voir()):
            if time.monotonic() > fin:
                raise Echec(f"{sinon} ({[o.texte for o in self.objets if o.texte]})")
            await asyncio.sleep(0.1)

    async def attendre_fenetre(self, nom: str, sinon: str, delai: float = 3) -> None:
        await self.attendre(lambda: self.etat["fenetre"] == nom, delai, sinon)

    async def evenement(self, nom: str, delai: float = 3) -> dict:
        """Home Assistant l'a reçu ; chaque événement ne sert qu'une fois. Rend ses données."""
        await self.attendre(lambda: any(e == nom for e, _ in self.evenements), delai,
                            f"Home Assistant n'a pas reçu {nom}")
        i = next(i for i, (e, _) in enumerate(self.evenements) if e == nom)
        return self.evenements.pop(i)[1]

    def oublier(self) -> None:
        self.evenements.clear()

    def ordres(self) -> list[tuple[str, str, str]]:
        """Les ordres reçus par Home Assistant : (appareil, commande, valeur)."""
        return [(d["emplacement"], d["action"], d["valeur"]) for e, d in self.evenements if e == "esphome.tab5_action"]

    async def ordre(self, attendu: tuple[str, str, str], quoi: str) -> None:
        """Un seul ordre part, celui-là."""
        await self.attendre(self.ordres, 3, f"{quoi} : aucun ordre envoyé, {attendu} attendu")
        await asyncio.sleep(0.4)
        if self.ordres() != [attendu]:
            raise Echec(f"{quoi} : {self.ordres()} envoyé, {attendu} attendu")
        self.oublier()
