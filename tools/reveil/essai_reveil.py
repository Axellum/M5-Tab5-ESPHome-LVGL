# -*- coding: utf-8 -*-
"""tools/reveil/essai_reveil.py — Le réveil sonne-t-il ? Essai de bout en bout sur la tablette virtuelle.

Le moteur du réveil est testé seul (tools/test_alarm_clock.cpp) et les scripts YAML sont relus
par tests/test_reveil_fiable.py ; rien ne vérifiait qu'ils sont branchés : l'appel de la
sonnerie supprimé, tout restait vert (analyse du 27/12/2026). Ici, les vrais scripts
et le vrai moteur tournent (tools/reveil/tablette.yaml, plateforme `host`), on avance l'horloge,
on touche l'écran, on coupe le courant, et on regarde si ça sonne : mélodie lancée puis
recommencée, fenêtre affichée, écran allumé.

- L'horloge est celle de libfaketime (paquet `faketime`), relue dans un fichier : elle saute à
  quelques secondes du moment voulu, puis avance normalement. Jamais en arrière : un réveil
  sauté parce que l'horloge recule est un autre sujet.
- La tablette parle par son journal (lignes ETAT, MELODIE, PISTE, VOIX et BANDEAU) : elle est donc aussi observée
  sans Home Assistant. Un silence compte quand son heure à elle a dépassé l'heure visée.
- Un redémarrage est un SIGKILL. Les RÉGLAGES sont enregistrés avant, par l'essai (le firmware
  le fait chaque minute) ; la sonnerie, la répétition et l'arrêt, par le firmware seul.
- Chaque scénario a sa tablette neuve et son réseau (`unshare`, l'API écoute toujours sur 6053).

- Le micro et le haut-parleur se partagent un bus simulé, comme sur la tablette : une mélodie
  n'est écrite dans le journal que si le micro l'a laissée passer.

Ce qu'il ne voit pas : le vrai haut-parleur et sa puce (leur sourdine est simulée), les vrais délais du bus
I2S, une adresse de sonnerie qui joue vraiment, le démarrage propre à tab5-ha-hmi.yaml.

DEFAUTS_CONNUS : un défaut du firmware que l'essai montre et qui attend sa correction. Il est
affiché sans faire échouer ; corrigé, il fait échouer jusqu'à ce qu'on le retire de la liste.

Usage (Linux, voir la tâche `reveil` de .github/workflows/esphome-tab5.yml) :
    python tools/reveil/essai_reveil.py --preparer            # écrit tab5-reveil.yaml à la racine
    TZ=Europe/Paris esphome compile tab5-reveil.yaml
    python tools/reveil/essai_reveil.py --programme .esphome/build/tab5-rendu/.pioenvs/tab5-rendu/program
    python tools/reveil/essai_reveil.py --programme … --seulement minuit   # mise au point
Code de sortie : 1 si un scénario échoue.
"""
from __future__ import annotations

import argparse
import asyncio
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timedelta
from pathlib import Path
from zoneinfo import ZoneInfo

RACINE = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RACINE / "tools" / "demo"))

PARIS = ZoneInfo("Europe/Paris")  # le fuseau de la compilation (TZ=Europe/Paris)
MARDI = "2026-06-16"
DIMANCHE = "2026-06-14"

# Boutons de la fenêtre de sonnerie, écran de 1280×720 (alarm_ring_overlay.yaml).
ARRETER = (440, 540)
REPETER = (840, 540)

# Une sonnerie part à la seconde près : un passage de l'interval de 1 s, un de la sonde.
TOLERANCE_S = 3
# Un scénario prend 20 à 90 s.
DUREE_MAX_S = 240
# Entre deux annonces de rendez-vous (RDV_ECART_S, Tab5/socle/alarm_clock.h).
ECART_RDV_S = 20

LIGNE = re.compile(r"\[essai:\d+\]: (ETAT|MELODIE|PISTE|VOIX|BANDEAU) ([^\x1b\r\n]*)")


class Echec(Exception):
    """Le réveil n'a pas fait ce qu'il devait."""


class ASonne(Echec):
    """Elle a sonné pendant un silence attendu."""

    def __init__(self, quoi: str, quand: datetime):
        super().__init__(f"{quoi} : elle a sonné à {quand:%H:%M:%S}")
        self.quand = quand


class Muette(Echec):
    """Elle sonne, haut-parleur coupé."""


class DefautConnu(Exception):
    """Un défaut de DEFAUTS_CONNUS, constaté là où il est attendu."""


class Tablette:
    """La tablette virtuelle, son horloge, son journal et sa connexion à l'API."""

    def __init__(self, programme: Path, dossier: Path, depart: str):
        self.programme, self.dossier = programme, dossier
        self.prefs = dossier / "prefs"
        self.captures = dossier / "captures"
        self.horloge = dossier / "horloge"
        for d in (self.prefs, self.captures):
            d.mkdir(parents=True, exist_ok=True)
        self.decalage = 0.0
        self.processus: subprocess.Popen | None = None
        self.client = None
        self.evenements: list[str] = []
        self.binaires: dict[int, bool] = {}
        self.etat: dict[str, str] = {}
        self.melodies: list[float] = []
        # Volume du codec pendant une voix ou une piste de sonnerie, à chaque changement.
        self.voix: list[float] = []
        self.pistes: list[float] = []
        self.annonces: list[str] = []  # phrases confiées à Home Assistant
        self.bandeaux: list[tuple[float, str]] = []  # (instant, texte), vide = refermé
        self._lu = 0
        self._demarrages = 0
        self._poser(datetime.fromisoformat(depart).replace(tzinfo=PARIS))

    # ─── Horloge ────────────────────────────────────────────────────────────
    def _poser(self, quand: datetime) -> None:
        self.decalage = quand.timestamp() - time.time()
        neuf = self.horloge.with_suffix(".neuf")
        neuf.write_text(f"{self.decalage:+.3f}\n", encoding="ascii")
        neuf.replace(self.horloge)  # jamais lu à moitié écrit

    def maintenant(self) -> datetime:
        return datetime.fromtimestamp(time.time() + self.decalage, PARIS)

    def prochain(self, heure: str) -> datetime:
        """La prochaine fois qu'il sera `heure` (HH:MM ou HH:MM:SS) sur la tablette."""
        maintenant = self.maintenant()
        h, m, s = (int(x) for x in (heure + ":00").split(":")[:3])
        quand = maintenant.replace(hour=h, minute=m, second=s, microsecond=0)
        return quand if quand > maintenant else quand + timedelta(days=1)

    async def avancer(self, quand: datetime) -> None:
        if quand < self.maintenant():
            raise RuntimeError(f"l'essai ferait reculer l'horloge à {quand:%d/%m %H:%M:%S}")
        self._poser(quand)
        # libfaketime relit le fichier une fois par seconde.
        if self.processus.poll() is None:
            await self.attendre(lambda: self.heure >= quand - timedelta(seconds=1), 10, "l'horloge ne suit pas")

    # ─── Marche, arrêt ──────────────────────────────────────────────────────
    async def demarrer(self) -> None:
        self._demarrages += 1
        self._lu, self.etat, self.melodies, self.voix, self.pistes, self.bandeaux = 0, {}, [], [], [], []
        self.journal = self.dossier / f"tablette-{self._demarrages}.log"
        env = {**os.environ, "TZ": "Europe/Paris", "LD_PRELOAD": str(libfaketime()),
               "FAKETIME_TIMESTAMP_FILE": str(self.horloge), "FAKETIME_CACHE_DURATION": "1",
               # millis() reste vrai : sinon la tablette se croirait allumée depuis des heures.
               "FAKETIME_DONT_FAKE_MONOTONIC": "1",
               "ESPHOME_PREFDIR": str(self.prefs), "ESPHOME_SNAPSHOT_DIR": str(self.captures)}
        with open(self.journal, "wb") as sortie:
            self.processus = subprocess.Popen([str(self.programme)], env=env, stdout=sortie,
                                              stderr=subprocess.STDOUT)
        await self.attendre(lambda: self.etat, 30, "la tablette ne démarre pas")
        ecart = abs(int(self.etat["heure"]) - self.maintenant().timestamp())
        if ecart > 5:
            raise RuntimeError(f"l'horloge simulée ne prend pas (écart de {ecart:.0f} s)")

    async def couper(self) -> None:
        """Coupure de courant : rien n'a le temps de s'enregistrer."""
        self.processus.kill()
        self.processus.wait(10)
        await self.deconnecter(vivante=False)

    async def connecter(self) -> None:
        import demo_pusher
        from aioesphomeapi import APIClient

        demo_pusher.FICHIER_CLE_DEMO = self.dossier / "cle.txt"
        cle = demo_pusher._lire_cle_demo() or await demo_pusher._donner_une_cle("127.0.0.1")
        self.client = APIClient("127.0.0.1", 6053, "", noise_psk=cle, client_info="Home Assistant essai")
        await self.client.connect(login=True)
        entites, services = await self.client.list_entities_services()
        self.entites = {(type(e).__name__.removesuffix("Info"), e.name): e for e in entites}
        self.services = {s.name: s for s in services}
        self.client.subscribe_states(lambda e: self.binaires.__setitem__(e.key, getattr(e, "state", None)))
        self.client.subscribe_service_calls(self._recu)
        await asyncio.sleep(0.3)

    def _recu(self, appel) -> None:
        self.evenements.append(appel.service)
        if appel.service == "esphome.tab5_annonce":
            self.annonces.append(appel.data["message"])

    async def deconnecter(self, vivante: bool = True) -> None:
        if self.client is not None:
            client, self.client = self.client, None
            await client.disconnect(force=not vivante)

    async def fermer(self) -> None:
        if self.processus is not None and self.processus.poll() is None:
            await self.couper()

    # ─── Ce que ferait quelqu'un ────────────────────────────────────────────
    async def appeler(self, service: str, **donnees) -> None:
        await self.client.execute_service(self.services[service], donnees)

    async def toucher(self, point: tuple[int, int]) -> None:
        await self.appeler("rendu_toucher", x=point[0], y=point[1], duree=80)

    def _cle(self, sorte: str, nom: str) -> int:
        return self.entites[(sorte, nom)].key

    async def couper_le_son(self, oui: bool) -> None:
        """Le haut-parleur barré de `tab5_media_player`, dans Home Assistant."""
        from aioesphomeapi import MediaPlayerCommand

        self.client.media_player_command(self._cle("MediaPlayer", "Tab5 Media Player"),
                                         command=MediaPlayerCommand.MUTE if oui else MediaPlayerCommand.UNMUTE)
        await self.sourdine(oui, "la commande de Home Assistant n'a pas d'effet")

    def interrupteur(self, nom: str, etat: bool) -> None:
        self.client.switch_command(self._cle("Switch", nom), etat)

    def bouton(self, nom: str) -> None:
        self.client.button_command(self._cle("Button", nom))

    def nombre(self, nom: str, valeur: float) -> None:
        self.client.number_command(self._cle("Number", nom), valeur)

    def choisir(self, nom: str, option: str) -> None:
        self.client.select_command(self._cle("Select", nom), option)

    def heure_du_reveil(self, heure: str) -> None:
        h, m = (int(x) for x in heure.split(":"))
        self.client.time_command(self._cle("Time", "Réveil : heure"), h, m, 0)

    async def armer(self, heure: str = "07:00", jours: str = "Every day") -> None:
        """Le réveil réglé et allumé, comme depuis Home Assistant."""
        self.heure_du_reveil(heure)
        self.choisir("Réveil : jours", jours)
        self.interrupteur("Réveil", True)
        await asyncio.sleep(0.8)

    # ─── Ce qu'il verrait et entendrait ─────────────────────────────────────
    def lire(self) -> None:
        with open(self.journal, "rb") as f:
            f.seek(self._lu)
            brut = f.read()
        brut = brut[: brut.rfind(b"\n") + 1]  # une ligne en cours d'écriture attend la suite
        self._lu += len(brut)
        for sorte, reste in LIGNE.findall(brut.decode("utf-8", "replace")):
            if sorte == "BANDEAU":
                self.bandeaux.append((time.monotonic(), reste.strip()))
                continue
            champs = dict(c.split("=", 1) for c in reste.split() if "=" in c)
            if sorte == "ETAT":
                self.etat = champs
            elif sorte in ("VOIX", "PISTE"):
                (self.voix if sorte == "VOIX" else self.pistes).append(float(champs["volume"]))
            elif "gain" in champs:
                self.melodies.append(float(champs["gain"]))

    @property
    def heure(self) -> datetime:
        """L'heure de la tablette, à sa dernière ligne de journal."""
        return datetime.fromtimestamp(int(self.etat["heure"]), PARIS)

    @property
    def sonne(self) -> bool:
        return self.etat.get("fenetre") == "1"

    async def attendre(self, condition, delai: float, sinon: str) -> None:
        fin = time.monotonic() + delai
        while True:
            if self.processus.poll() is not None:
                raise Echec(f"la tablette s'est arrêtée (code {self.processus.returncode})")
            self.lire()
            if condition():
                return
            if time.monotonic() > fin:
                raise Echec(f"{sinon} [{self.maintenant():%d/%m %H:%M:%S}, {self.etat}, mélodies {self.melodies}]")
            await asyncio.sleep(0.05)

    async def reste_muette(self, jusqu_a: datetime, quoi: str) -> None:
        """Ni mélodie ni fenêtre de sonnerie jusqu'à cette heure, lue sur la tablette."""
        avant = len(self.melodies)

        def passee() -> bool:
            if self.sonne or len(self.melodies) > avant:
                raise ASonne(quoi, self.heure)
            return self.heure >= jusqu_a

        delai = (jusqu_a - self.maintenant()).total_seconds() + 10
        await self.attendre(passee, delai, f"{quoi} : la tablette est figée")

    async def sonne_a(self, cible: datetime, quoi: str) -> None:
        """Muette jusqu'à `cible`, puis tout ce qui fait un réveil, à l'heure."""
        self.lire()
        avant = len(self.melodies)
        await self.avancer(max(self.maintenant(), cible - timedelta(seconds=6)))
        await self.reste_muette(cible - timedelta(seconds=1), f"{quoi}, en avance")
        await self.sonne_maintenant(quoi, avant, cible)

    async def sonne_maintenant(self, quoi: str, avant: int, cible: datetime | None = None) -> None:
        """`avant` : le nombre de mélodies déjà entendues avant cette sonnerie."""
        attente = 10.0 if cible is None else (cible - self.maintenant()).total_seconds() + TOLERANCE_S
        await self.attendre(lambda: self.sonne, attente, f"{quoi} : pas de fenêtre de sonnerie")
        if cible is not None and self.heure < cible:
            raise ASonne(f"{quoi}, en avance", self.heure)
        await self.attendre(lambda: len(self.melodies) > avant, 3, f"{quoi} : la fenêtre s'affiche sans mélodie")
        if self.etat["ecran"] != "1":
            raise Echec(f"{quoi} : l'écran reste éteint")
        if self.melodies[-1] <= 0.05:
            raise Echec(f"{quoi} : mélodie inaudible (volume {self.melodies[-1]})")
        if self.etat["sourdine"] != "0":
            raise Muette(f"{quoi} : la mélodie joue, haut-parleur coupé")
        # La mélodie dure 3 s, le silence 3 s : une seule ne réveille personne.
        await self.attendre(lambda: len(self.melodies) >= avant + 2, 9, f"{quoi} : la mélodie ne recommence pas")
        if not self.sonne:
            raise Echec(f"{quoi} : la fenêtre se ferme toute seule")

    async def sourdine(self, oui: bool, sinon: str) -> None:
        await self.attendre(lambda: self.etat["sourdine"] == ("1" if oui else "0"), 2, sinon)

    async def se_tait(self, quoi: str) -> datetime:
        """La sonnerie s'arrête, tout de suite et pour de bon. Rend l'heure de l'arrêt, à 1 s près."""
        # 2 s : moins que la mélodie simulée, qui doit être coupée et non finir seule.
        await self.attendre(lambda: not self.sonne and self.etat["melodie"] == "0", 2, f"{quoi} : elle sonne encore")
        # La ligne d'état suit l'appui de 0,1 s au plus : la seconde a pu changer entre les deux,
        # et la répétition, comptée depuis l'appui, passerait pour « en avance ».
        arret = self.heure - timedelta(seconds=1)
        await self.reste_muette(self.maintenant() + timedelta(seconds=6), quoi)
        return arret

    async def evenement(self, nom: str) -> None:
        """Home Assistant l'a reçu ; chaque événement ne sert qu'une fois."""
        await self.attendre(lambda: nom in self.evenements, 3, f"Home Assistant n'a pas reçu {nom}")
        self.evenements.remove(nom)


# ─── Scénarios ──────────────────────────────────────────────────────────────

async def a_l_heure(t: Tablette) -> None:
    """Sonne à 07:00 sans Home Assistant, écran éteint, de plus en plus fort."""
    await t.connecter()
    await t.armer()
    await t.appeler("essai_ecran_eteint")
    await t.attendre(lambda: t.etat["ecran"] == "0", 3, "l'écran ne s'éteint pas")
    await t.deconnecter()
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    if not t.melodies[0] < t.melodies[1] <= 0.8:
        raise Echec(f"volume progressif perdu : {t.melodies}")


def _voix_forte(t: Tablette, volume: float) -> None:
    """Aussi forte que la mélodie à `volume`. ES8388 : 96 dB de course, voix 16 dB plus faible."""
    ecarts = [96 * (v - volume) - 16 for v in t.voix]
    if any(abs(e) > 1 for e in ecarts):
        raise Echec(f"voix à {', '.join(f'{e:+.0f} dB' for e in ecarts)} de la mélodie à plein volume (codec {t.voix})")


async def voix_du_reveil(t: Tablette) -> None:
    """L'annonce parlée, au premier passage du crescendo : aussi forte que la mélodie à son plein volume."""
    await t.connecter()
    await t.armer()
    t.nombre("Réveil : volume", 70)
    await asyncio.sleep(0.5)
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    await t.attendre(lambda: "esphome.tab5_reveil_annonce" in t.evenements, 25, "l'annonce n'est pas demandée")
    await t.appeler("essai_voix")
    await t.attendre(lambda: t.voix, 5, "la voix ne s'entend pas")
    chantes = len(t.melodies)
    if t.melodies[-1] >= 0.7:
        raise Echec(f"l'essai ne prouve rien : crescendo déjà fini, {t.melodies}")
    await t.attendre(lambda: len(t.melodies) > chantes, 15, "la mélodie ne reprend pas après la voix")
    _voix_forte(t, 0.7)
    if not t.melodies[-2] <= t.melodies[-1] <= 0.7:
        raise Echec(f"la voix change le volume de la mélodie : {t.melodies}")
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")
    if t.etat["codec"] != t.etat["volume"]:
        raise Echec(f"le volume de la tablette n'est pas remis : {t.etat}")


async def voix_sur_une_piste(t: Tablette) -> None:
    """Une chanson de plus de 90 s comme sonnerie : la voix s'entend, la chanson ne monte pas avec elle."""
    await t.connecter()
    await t.armer()
    t.nombre("Réveil : volume", 70)
    t.client.text_command(t._cle("Text", "Réveil : URL de sonnerie (option)"), "http://127.0.0.1:9/piste-longue.mp3")
    await asyncio.sleep(0.5)
    await t.avancer(t.prochain("06:59:57"))
    await t.attendre(lambda: t.pistes, 20, "la chanson ne joue pas")
    await t.attendre(lambda: "esphome.tab5_reveil_annonce" in t.evenements, 110, "l'annonce n'est pas demandée")
    await t.appeler("essai_voix")
    await t.attendre(lambda: t.voix, 5, "la voix ne s'entend pas")
    chansons = len(t.pistes)
    await t.attendre(lambda: len(t.pistes) > chansons, 15, "la chanson ne reprend pas après la voix")
    _voix_forte(t, 0.7)
    if max(t.pistes) > 0.7:
        raise Echec(f"la chanson joue plus fort que le réveil : {t.pistes}")
    await t.toucher(ARRETER)
    await t.attendre(lambda: not t.sonne and t.etat["codec"] == t.etat["volume"], 3, "le volume n'est pas remis")


async def arreter(t: Tablette) -> None:
    """« Arrêter » fait taire, rien ne repart le jour même, le réveil sonne le lendemain."""
    await t.connecter()
    await t.armer()
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    cle = t._cle("BinarySensor", "Réveil en cours")
    await t.attendre(lambda: t.binaires.get(cle), 3, "« Réveil en cours » reste à non")
    await t.evenement("esphome.tab5_alarm_start")
    await t.toucher(ARRETER)
    arret = await t.se_tait("« Arrêter »")
    await t.attendre(lambda: not t.binaires.get(cle), 3, "« Réveil en cours » reste à oui")
    await t.evenement("esphome.tab5_alarm_stop")
    await t.avancer(arret + timedelta(minutes=9, seconds=-3))
    await t.reste_muette(arret + timedelta(minutes=9, seconds=5), "arrêté, 9 min plus tard")
    await t.sonne_a(t.prochain("07:00"), "réveil du lendemain")


async def repeter(t: Tablette) -> None:
    """« Répéter » deux fois de suite, puis « Arrêter »."""
    await t.connecter()
    await t.armer()
    t.nombre("Réveil : répétition", 5)
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    for n in (1, 2):
        await t.toucher(REPETER)
        arret = await t.se_tait(f"« Répéter » n° {n}")
        await t.evenement("esphome.tab5_alarm_snooze")
        await t.sonne_a(arret + timedelta(minutes=5), f"répétition n° {n}")
    await t.toucher(ARRETER)
    arret = await t.se_tait("« Arrêter » pendant une répétition")
    await t.avancer(arret + timedelta(minutes=5, seconds=-3))
    await t.reste_muette(arret + timedelta(minutes=5, seconds=5), "répétition arrêtée")


async def minuit(t: Tablette) -> None:
    """Un réveil à minuit pile, le lundi d'un réveil « lundi-vendredi »."""
    await t.connecter()
    await t.armer("00:00", "Monday-Friday")
    await t.sonne_a(t.prochain("00:00"), "réveil de minuit")
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")
    await t.sonne_a(t.prochain("00:00"), "réveil de minuit, le mardi")


async def repeter_a_minuit(t: Tablette) -> None:
    """Une répétition demandée à 23:57 sonne après minuit, une fois."""
    await t.connecter()
    await t.armer("23:57")
    await t.sonne_a(t.prochain("23:57"), "réveil de 23:57")
    await t.toucher(REPETER)
    arret = await t.se_tait("« Répéter »")
    await t.sonne_a(arret + timedelta(minutes=9), "répétition d'après minuit")
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")
    await t.sonne_a(t.prochain("23:57"), "réveil du soir suivant")


async def redemarrer_avant(t: Tablette) -> None:
    """Réglé, redémarré avant l'heure : sonne quand même, sans Home Assistant."""
    await t.connecter()
    await t.armer("06:45")
    await asyncio.sleep(1.5)
    await t.appeler("rendu_enregistrer")  # la tablette le fait seule, chaque minute
    await asyncio.sleep(0.5)
    await t.couper()
    await t.avancer(t.prochain("06:44:30"))
    await t.demarrer()
    await t.sonne_a(t.prochain("06:45"), "réveil après un redémarrage")


async def redemarrer_pendant(t: Tablette) -> None:
    """Coupée pendant la sonnerie : elle reprend au retour ; arrêtée, elle ne reprend pas."""
    await t.connecter()
    await t.armer()
    await t.appeler("rendu_enregistrer")
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    await t.couper()
    await t.avancer(t.prochain("07:05"))
    await t.demarrer()
    await t.sonne_maintenant("sonnerie coupée par un redémarrage", 0)
    await t.connecter()
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")
    await t.couper()
    await t.demarrer()
    await t.reste_muette(t.maintenant() + timedelta(seconds=8), "arrêtée, puis redémarrée")


async def redemarrer_arrete(t: Tablette) -> None:
    """Arrêtée à 07:00, coupée, rallumée à 07:01 : elle ne resonne pas, et sonne le lendemain."""
    await t.connecter()
    await t.armer()
    await t.appeler("rendu_enregistrer")
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")
    await t.couper()
    await t.avancer(t.prochain("07:01"))
    await t.demarrer()
    await t.reste_muette(t.maintenant() + timedelta(seconds=8), "arrêtée, puis rallumée dans les 2 min")
    await t.sonne_a(t.prochain("07:00"), "réveil du lendemain")


async def coupure_a_l_heure(t: Tablette) -> None:
    """Sans courant de 06:59 à 07:01 : elle sonne en revenant."""
    await t.connecter()
    await t.armer()
    await t.appeler("rendu_enregistrer")
    await asyncio.sleep(0.5)
    await t.avancer(t.prochain("06:59"))
    await t.couper()
    await t.avancer(t.prochain("07:01"))
    await t.demarrer()
    await t.sonne_maintenant("réveil manqué d'une minute", 0)


async def redemarrer_repetition(t: Tablette) -> None:
    """Coupée en attendant la répétition : elle sonne à l'heure prévue."""
    await t.connecter()
    await t.armer()
    await t.appeler("rendu_enregistrer")
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    await t.toucher(REPETER)
    arret = await t.se_tait("« Répéter »")
    await t.couper()
    await t.avancer(t.prochain("07:04"))
    await t.demarrer()
    await t.sonne_a(arret + timedelta(minutes=9), "répétition après un redémarrage")


async def eteint(t: Tablette) -> None:
    """Ne sonne ni éteint, ni un jour décoché, ni après avoir été éteint pendant une répétition."""
    await t.connecter()
    await t.armer("07:00")
    t.interrupteur("Réveil", False)
    await t.avancer(t.prochain("06:59:57"))
    await t.reste_muette(t.prochain("07:00:05"), "réveil éteint")
    await t.armer("07:10", "Weekend")
    await t.avancer(t.prochain("07:09:57"))
    await t.reste_muette(t.prochain("07:10:05"), "mardi, réveil du week-end")
    await t.armer("07:20")
    await t.sonne_a(t.prochain("07:20"), "réveil de 07:20")
    await t.toucher(REPETER)
    arret = await t.se_tait("« Répéter »")
    t.interrupteur("Réveil", False)
    await asyncio.sleep(0.5)
    t.interrupteur("Réveil", True)
    await t.avancer(arret + timedelta(minutes=9, seconds=-3))
    await t.reste_muette(arret + timedelta(minutes=9, seconds=5), "éteint puis rallumé pendant une répétition")


async def tester(t: Tablette) -> None:
    """« Tester » sonne tout de suite, et l'arrêter ne supprime pas le réveil qui suit."""
    await t.connecter()
    await t.armer()
    t.bouton("Réveil : tester")
    await t.sonne_maintenant("« Tester »", 0)
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter » un test")
    await t.sonne_a(t.prochain("07:00"), "réveil après un test")


async def repeter_un_essai(t: Tablette) -> None:
    """« Répéter » pendant un « Tester » arrête l'essai : le réveil sonne à son heure, et rien d'autre."""
    await t.connecter()
    await t.armer()
    t.bouton("Réveil : tester")
    await t.sonne_maintenant("« Tester »", 0)
    await t.toucher(REPETER)
    await t.se_tait("« Répéter » un essai")
    await t.evenement("esphome.tab5_alarm_stop")
    if "esphome.tab5_alarm_snooze" in t.evenements:
        raise Echec("« Répéter » un essai annonce une répétition à Home Assistant")
    # La répétition d'un essai serait tombée après 07:00 et l'aurait caché.
    await t.sonne_a(t.prochain("07:00"), "réveil après « Répéter » un essai")
    await t.toucher(REPETER)
    vraie = await t.se_tait("« Répéter » le réveil")
    # Une répétition attend : un second essai, « Répéter » compris, ne la déplace pas.
    avant = len(t.melodies)
    t.bouton("Réveil : tester")
    await t.sonne_maintenant("second « Tester »", avant)
    await t.toucher(REPETER)
    await t.se_tait("« Répéter » le second essai")
    await t.sonne_a(vraie + timedelta(minutes=9), "répétition du réveil, après un essai")


async def duree_max(t: Tablette) -> None:
    """Personne ne touche rien : elle dure le temps réglé, s'arrête, et un redémarrage ne la reprend pas."""
    await t.connecter()
    await t.armer()
    await t.appeler("rendu_enregistrer")
    t.nombre("Réveil : durée max de sonnerie", 1)
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    debut = t.prochain("07:00") - timedelta(days=1)
    while t.maintenant() < debut + timedelta(seconds=55):
        t.lire()
        if not t.sonne:
            raise Echec(f"sonnerie arrêtée seule à {t.maintenant():%H:%M:%S}, pour une minute réglée")
        await asyncio.sleep(0.1)
    await t.attendre(lambda: not t.sonne, 20, "une minute réglée : elle sonne encore")
    await t.evenement("esphome.tab5_alarm_timeout")
    await t.se_tait("durée maximale")
    await t.couper()
    await t.demarrer()
    await t.reste_muette(t.maintenant() + timedelta(seconds=8), "finie seule, puis redémarrée")


async def adresse_muette(t: Tablette) -> None:
    """Une adresse de sonnerie qui ne joue rien : la mélodie prend le relais, le volume revient."""
    await t.connecter()
    await t.armer()
    t.nombre("Volume", 40)
    t.client.text_command(t._cle("Text", "Réveil : URL de sonnerie (option)"), "http://127.0.0.1:9/rien.mp3")
    await t.attendre(lambda: t.etat["volume"] == "0.40", 3, "le volume ne se règle pas")
    await t.avancer(t.prochain("06:59:57"))
    await t.attendre(lambda: t.sonne, 8, "pas de fenêtre de sonnerie")
    await t.attendre(lambda: t.melodies, 20, "l'adresse ne joue pas et la mélodie non plus")
    if t.etat["volume"] == "0.40":
        raise Echec("l'adresse n'a pas été essayée au volume du réveil")
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")
    await t.attendre(lambda: t.etat["volume"] == "0.40", 3, "le volume d'avant la sonnerie ne revient pas")


async def sourdine_de_ha(t: Tablette) -> None:
    """Son coupé depuis Home Assistant : elle sonne quand même, et la sourdine revient après."""
    await t.connecter()
    await t.armer()
    await t.couper_le_son(True)
    await t.appeler("rendu_enregistrer")
    try:
        await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    except Muette as e:
        raise DefautConnu(str(e)) from e
    await t.toucher(REPETER)
    arret = await t.se_tait("« Répéter »")
    await t.sourdine(True, "« Répéter » : la sourdine d'avant ne revient pas")
    await t.sonne_a(arret + timedelta(minutes=9), "répétition")
    # Coupé pendant qu'elle sonne : le passage suivant s'entend.
    await t.couper_le_son(True)
    await t.attendre(lambda: t.etat["melodie"] == "1" and t.etat["sourdine"] == "0", 8,
                     "coupée pendant qu'elle sonne : muette jusqu'au bout")
    # Redémarrée en pleine sonnerie, elle reprend, et la sourdine n'est pas perdue.
    await t.couper()
    await t.demarrer()
    await t.sonne_maintenant("sonnerie reprise après un redémarrage", 0)
    await t.connecter()
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")
    await t.sourdine(True, "« Arrêter » : la sourdine d'avant ne revient pas")
    # Écouter une mélodie : pareil.
    await t.appeler("essai_apercu")
    await t.attendre(lambda: t.etat["melodie"] == "1" and t.etat["sourdine"] == "0", 3, "écoute muette")
    await t.attendre(lambda: t.etat["melodie"] == "0", 5, "l'écoute ne finit pas")
    await t.sourdine(True, "écoute : la sourdine d'avant ne revient pas")
    # Jamais de sourdine inventée.
    await t.couper_le_son(False)
    t.bouton("Réveil : tester")
    await t.sonne_maintenant("« Tester »", len(t.melodies))
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter » un test")
    await t.sourdine(False, "son coupé par la fin d'une sonnerie")


async def tester_pendant_une_repetition(t: Tablette) -> None:
    """Arrêter un « Tester » n'annule pas la répétition qui attend."""
    await t.connecter()
    await t.armer()
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    await t.toucher(REPETER)
    arret = await t.se_tait("« Répéter »")
    avant = len(t.melodies)
    t.bouton("Réveil : tester")
    await t.sonne_maintenant("« Tester »", avant)
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter » un test")
    await t.sonne_a(arret + timedelta(minutes=9), "répétition, après un test")


async def _bandeau(t: Tablette, mot: str, delai: float) -> float:
    """Attend le bandeau qui contient `mot`, et qu'il se referme. Rend l'instant où il s'est ouvert."""
    def vu() -> int | None:
        return next((i for i, (_, texte) in enumerate(t.bandeaux) if mot in texte), None)

    await t.attendre(lambda: vu() is not None, delai, f"« {mot} » : pas de bandeau")
    i = vu()
    await t.attendre(lambda: len(t.bandeaux) > i + 1, 12, f"« {mot} » : le bandeau ne se referme pas")
    (debut, _), (fin, suite) = t.bandeaux[i:i + 2]
    if suite or fin - debut < 7:  # il reste 8 s
        raise Echec(f"« {mot} » : bandeau remplacé par « {suite} » au bout de {fin - debut:.1f} s")
    return debut


async def rendez_vous_ensemble(t: Tablette) -> None:
    """Deux rendez-vous à la même heure : chacun a son bandeau et sa phrase, une fois."""
    await t.connecter()
    rdv = t.prochain("14:30")
    debut = int(rdv.timestamp())
    liste = f"{debut}|Dentiste~{debut}|Kiné"
    await t.appeler("tab5_maj_rdv_prochains", payload=liste)
    await t.avancer(rdv - timedelta(minutes=15, seconds=4))
    un = await _bandeau(t, "Dentiste", 10)
    await t.appeler("tab5_maj_rdv_prochains", payload=liste)  # Home Assistant repousse sa liste
    ecart = await _bandeau(t, "Kiné", ECART_RDV_S + 5) - un
    if not ECART_RDV_S - 1.5 <= ecart <= ECART_RDV_S + 3:
        raise Echec(f"second rendez-vous {ecart:.1f} s après le premier, pas {ECART_RDV_S}")
    await t.reste_muette(t.maintenant() + timedelta(seconds=ECART_RDV_S + 2), "rendez-vous annoncés")
    if len(t.annonces) != 2 or "Dentiste" not in t.annonces[0] or "Kiné" not in t.annonces[1]:
        raise Echec(f"phrases : {t.annonces}")


async def rendez_vous_redemarrage(t: Tablette) -> None:
    """Annoncé, puis coupure de courant : il n'est pas redit, le suivant l'est."""
    await t.connecter()
    rdv = t.prochain("14:30")
    suivant = rdv + timedelta(minutes=5)
    liste = f"{int(rdv.timestamp())}|Dentiste~{int(suivant.timestamp())}|Kiné"
    await t.appeler("tab5_maj_rdv_prochains", payload=liste)
    await t.avancer(rdv - timedelta(minutes=15, seconds=4))
    await _bandeau(t, "Dentiste", 10)
    await t.couper()
    await t.avancer(rdv - timedelta(minutes=12))
    await t.demarrer()
    await t.connecter()
    await t.appeler("tab5_maj_rdv_prochains", payload=liste)
    await t.reste_muette(t.maintenant() + timedelta(seconds=6), "rallumée")
    if t.bandeaux or len(t.annonces) != 1:
        raise Echec(f"redit après un redémarrage : {t.bandeaux} {t.annonces}")
    # La même tablette annonce bien le suivant : son silence n'était pas une panne.
    await t.avancer(suivant - timedelta(minutes=15, seconds=4))
    await _bandeau(t, "Kiné", 10)
    if len(t.annonces) != 2 or "Kiné" not in t.annonces[1]:
        raise Echec(f"phrases : {t.annonces}")


async def arreter_un_apercu(t: Tablette) -> None:
    """Arrêter l'écoute d'une mélodie n'annule pas la répétition qui attend."""
    await t.connecter()
    await t.armer()
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    await t.toucher(REPETER)
    arret = await t.se_tait("« Répéter »")
    await t.appeler("essai_apercu")
    await t.attendre(lambda: t.etat["melodie"] == "1", 3, "la mélodie choisie ne s'écoute pas")
    t.bouton("Réveil : arrêter")
    await t.se_tait("« Arrêter » une écoute")
    await t.sonne_a(arret + timedelta(minutes=9), "répétition, après une écoute")


async def arreter_une_repetition(t: Tablette) -> None:
    """« Réveil : arrêter » pendant l'attente d'une répétition l'annule."""
    await t.connecter()
    await t.armer()
    await t.sonne_a(t.prochain("07:00"), "réveil de 07:00")
    await t.toucher(REPETER)
    arret = await t.se_tait("« Répéter »")
    t.bouton("Réveil : arrêter")
    await asyncio.sleep(0.5)
    await t.avancer(arret + timedelta(minutes=9, seconds=-3))
    try:
        await t.reste_muette(arret + timedelta(minutes=9, seconds=5), "répétition annulée")
    except ASonne as e:
        # Le défaut connu, c'est la répétition à son heure ; toute autre sonnerie est une panne.
        if abs(e.quand - arret - timedelta(minutes=9)) > timedelta(seconds=TOLERANCE_S):
            raise
        raise DefautConnu(str(e)) from e
    await t.sonne_a(t.prochain("07:00"), "réveil du lendemain, répétition annulée")


async def _sonne_malgre_la_voix(t: Tablette, quoi: str) -> None:
    """Entendue dans les 10 s : un passage muet en dure 40, le micro garde le bus."""
    await t.attendre(lambda: t.sonne, 5, f"{quoi} : pas de fenêtre de sonnerie")
    await t.attendre(lambda: t.melodies, 10, f"{quoi} : la fenêtre s'affiche sans un son")
    await t.attendre(lambda: t.etat["ecoute"] == "0", 2, f"{quoi} : le micro écoute pendant la mélodie")
    await t.attendre(lambda: t.etat["ecoute"] == "1", 6, f"{quoi} : « Stop » ne s'entendrait pas entre deux passages")
    await t.attendre(lambda: len(t.melodies) >= 2, 9, f"{quoi} : la mélodie ne recommence pas")


async def ecoute_juste_avant(t: Tablette) -> None:
    """Une écoute s'ouvre à l'instant où elle sonne : elle s'entend, et « Stop » aussi."""
    await t.connecter()
    # « Ok Nabu » éteint, comme la nuit : allumé, le micro est déjà ouvert.
    t.interrupteur("Tab5 Wake Word Active", False)
    await t.attendre(lambda: t.etat["ecoute"] == "0", 3, "« Ok Nabu » ne s'éteint pas")
    await asyncio.sleep(0.5)
    await t.appeler("essai_ecoute_puis_sonnerie")
    await _sonne_malgre_la_voix(t, "écoute juste avant")
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")


async def ecoute_coupee_pendant(t: Tablette) -> None:
    """Une écoute coupée pendant qu'elle sonne : le passage suivant s'entend."""
    await t.connecter()
    t.bouton("Réveil : tester")
    await t.sonne_maintenant("« Tester »", 0)
    await t.appeler("essai_ecoute_coupee")
    avant = len(t.melodies)
    await t.attendre(lambda: len(t.melodies) >= avant + 2, 20, "écoute coupée : la mélodie ne recommence pas")


async def toucher_juste_avant(t: Tablette) -> None:
    """Le micro touché une demi-seconde avant : l'écoute ne s'ouvre pas sur la sonnerie."""
    await t.connecter()
    await t.appeler("essai_toucher_puis_sonnerie")
    await _sonne_malgre_la_voix(t, "micro touché juste avant")


async def apercu_juste_avant(t: Tablette) -> None:
    """Une mélodie s'écoute dans les réglages quand elle sonne : ni volume ni micro ne changent après."""
    await t.connecter()
    await t.appeler("essai_apercu_puis_sonnerie")
    await t.attendre(lambda: t.sonne, 5, "pas de fenêtre de sonnerie")
    await t.attendre(lambda: len(t.melodies) >= 2, 4, "le premier passage ne s'entend pas")
    # L'écoute joue au volume réglé, le premier passage au départ du volume progressif.
    ecoute, gain = t.melodies[:2]
    if ecoute <= gain:
        raise Echec(f"l'essai ne prouve rien : pas d'écoute avant la sonnerie, {t.melodies}")
    await t.attendre(lambda: abs(float(t.etat["codec"]) - gain) < 0.01, 1, "le volume n'est pas celui du réveil")

    def passage_fini() -> bool:
        if t.etat["melodie"] == "0":
            return True
        if t.etat["ecoute"] == "1" or abs(float(t.etat["codec"]) - gain) >= 0.01:
            raise Echec(f"la fin de l'écoute dérange la sonnerie : {t.etat}")
        return False

    await t.attendre(passage_fini, 5, "le passage ne finit pas")
    await t.attendre(lambda: len(t.melodies) >= 3, 9, "la mélodie ne recommence pas")
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")


async def erreur_juste_avant(t: Tablette) -> None:
    """Une erreur de l'assistant deux secondes avant : le mot de réveil ne prend pas le bus."""
    await t.connecter()
    await t.appeler("essai_erreur_puis_sonnerie")
    await _sonne_malgre_la_voix(t, "erreur juste avant")
    await t.toucher(ARRETER)
    await t.se_tait("« Arrêter »")
    await t.attendre(lambda: t.etat["ecoute"] == "1", 12, "« Ok Nabu » n'écoute plus après la sonnerie")


SCENARIOS = {
    "a-l-heure": (a_l_heure, f"{MARDI} 06:55:00"),
    "voix-du-reveil": (voix_du_reveil, f"{MARDI} 06:55:00"),
    "voix-sur-une-piste": (voix_sur_une_piste, f"{MARDI} 06:55:00"),
    "arreter": (arreter, f"{MARDI} 06:55:00"),
    "repeter": (repeter, f"{MARDI} 06:55:00"),
    "minuit": (minuit, f"{DIMANCHE} 23:50:00"),
    "repeter-a-minuit": (repeter_a_minuit, f"{MARDI} 23:50:00"),
    "redemarrer-avant": (redemarrer_avant, f"{MARDI} 06:30:00"),
    "redemarrer-pendant": (redemarrer_pendant, f"{MARDI} 06:55:00"),
    "redemarrer-arrete": (redemarrer_arrete, f"{MARDI} 06:55:00"),
    "coupure-a-l-heure": (coupure_a_l_heure, f"{MARDI} 06:55:00"),
    "redemarrer-repetition": (redemarrer_repetition, f"{MARDI} 06:55:00"),
    "eteint": (eteint, f"{MARDI} 06:55:00"),
    "rendez-vous-ensemble": (rendez_vous_ensemble, f"{MARDI} 14:05:00"),
    "rendez-vous-redemarrage": (rendez_vous_redemarrage, f"{MARDI} 14:05:00"),
    "tester": (tester, f"{MARDI} 06:55:00"),
    "repeter-un-essai": (repeter_un_essai, f"{MARDI} 06:55:00"),
    "duree-max": (duree_max, f"{MARDI} 06:55:00"),
    "adresse-muette": (adresse_muette, f"{MARDI} 06:55:00"),
    "sourdine-de-ha": (sourdine_de_ha, f"{MARDI} 06:55:00"),
    "tester-pendant-une-repetition": (tester_pendant_une_repetition, f"{MARDI} 06:55:00"),
    "arreter-un-apercu": (arreter_un_apercu, f"{MARDI} 06:55:00"),
    "arreter-une-repetition": (arreter_une_repetition, f"{MARDI} 06:55:00"),
    "ecoute-juste-avant": (ecoute_juste_avant, f"{MARDI} 06:55:00"),
    "ecoute-coupee-pendant": (ecoute_coupee_pendant, f"{MARDI} 06:55:00"),
    "toucher-juste-avant": (toucher_juste_avant, f"{MARDI} 06:55:00"),
    "apercu-juste-avant": (apercu_juste_avant, f"{MARDI} 06:55:00"),
    "erreur-juste-avant": (erreur_juste_avant, f"{MARDI} 06:55:00"),
}

# Scénario → ce qui ne va pas dans le firmware. Corrigé ? Retirer la ligne.
DEFAUTS_CONNUS: dict[str, str] = {}


# ─── Lancement ──────────────────────────────────────────────────────────────

def libfaketime() -> Path:
    for motif in ("/usr/lib/*/faketime/libfaketimeMT.so.1", "/usr/lib/faketime/libfaketimeMT.so.1"):
        for chemin in Path("/").glob(motif.lstrip("/")):
            return chemin
    raise SystemExit("libfaketime absente : sudo apt-get install faketime")


async def jouer(nom: str, programme: Path, dossier: Path) -> int:
    scenario, depart = SCENARIOS[nom]
    t = Tablette(programme, dossier, depart)
    connu = DEFAUTS_CONNUS.get(nom)
    try:
        async with asyncio.timeout(DUREE_MAX_S):
            await t.demarrer()
            await scenario(t)
    except DefautConnu as e:
        if connu:
            print(f"CONNU  {nom} : {connu}. {e}")
            return 0
        print(f"ÉCHEC  {nom} : {e}")
        return 1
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
        await t.fermer()
    if connu:
        print(f"ÉCHEC  {nom} : défaut corrigé, retirer sa ligne de DEFAUTS_CONNUS ({connu})")
        return 1
    print(f"OK     {nom} : {scenario.__doc__.splitlines()[0]}")
    return 0


def isoler(nom: str, programme: Path, dossier: Path) -> tuple[int, str]:
    """Rejoue ce script pour un seul scénario, dans un réseau à lui, sous l'utilisateur actuel.
    De l'environnement, que sudo efface, seulement ce qui sert à lancer Python : le reste (des
    clés, sur un poste personnel) se lirait dans la liste des processus."""
    moi = [f"{k}={os.environ[k]}" for k in ("PATH", "HOME", "LANG", "LD_LIBRARY_PATH") if k in os.environ]
    prefixe = [] if os.getuid() == 0 else ["sudo"]
    droits = [] if os.getuid() == 0 else ["setpriv", f"--reuid={os.getuid()}", f"--regid={os.getgid()}", "--init-groups"]
    r = subprocess.run([*prefixe, "unshare", "--net", "sh", "-c", 'ip link set lo up && exec "$@"', "sh", *droits,
                        "env", "-i", *moi, sys.executable, str(Path(__file__).resolve()), "--programme", str(programme),
                        "--resultats", str(dossier), "--ici", nom],
                       capture_output=True, text=True)
    return r.returncode, r.stdout + (r.stderr if r.returncode else "")


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--preparer", action="store_true", help="écrit tab5-reveil.yaml à la racine, à compiler")
    p.add_argument("--programme", type=Path)
    p.add_argument("--resultats", type=Path, help="journaux des tablettes (dossier jetable par défaut)")
    p.add_argument("--seulement", nargs="*", choices=SCENARIOS, default=None)
    p.add_argument("--ensemble", type=int, default=5, help="tablettes côte à côte")
    p.add_argument("--ici", choices=SCENARIOS, help=argparse.SUPPRESS)
    args = p.parse_args()
    if args.preparer:
        shutil.copyfile(RACINE / "tools" / "reveil" / "tablette.yaml", RACINE / "tab5-reveil.yaml")
        return 0
    if args.programme is None:
        p.error("--programme ou --preparer")
    programme = args.programme.resolve()
    if args.ici:
        return asyncio.run(jouer(args.ici, programme, args.resultats))
    libfaketime()
    resultats = (args.resultats or Path(tempfile.mkdtemp(prefix="reveil-"))).resolve()
    noms = args.seulement or list(SCENARIOS)
    for nom in noms:
        shutil.rmtree(resultats / nom, ignore_errors=True)
        (resultats / nom).mkdir(parents=True)
    echecs = connus = 0
    with ThreadPoolExecutor(args.ensemble) as pool:
        for code, sortie in pool.map(lambda n: isoler(n, programme, resultats / n), noms):
            print(sortie.strip(), flush=True)
            echecs += code != 0
            connus += sortie.startswith("CONNU")
    print(f"{len(noms) - echecs - connus} scénario(s) réussi(s) sur {len(noms)}, {connus} défaut(s) connu(s), "
          f"{echecs} échec(s). Journaux : {resultats}")
    return 1 if echecs else 0


if __name__ == "__main__":
    sys.exit(main())
