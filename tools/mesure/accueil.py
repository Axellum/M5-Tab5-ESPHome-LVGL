"""Branche essai/mesure-accueil (JAMAIS MERGÉE) : mesure l'accueil dans chaque interface.

    python tools/mesure/accueil.py --racine <copie du dépôt> --variante main

Pour chacun des quatre contenus, dix tours : à chaque tour, toutes les interfaces du programme
l'une après l'autre (l'ordre change à chaque tour), l'écran entier redessiné 80 fois. L'écart se
calcule tour par tour contre « Classic » du même programme (bilan.py). Avec --decompose, ensuite :
ce que coûte chaque objet de la grande carte et de la courbe, sans alerte.
"""
import argparse
import asyncio
import sys
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument("--racine", type=Path, required=True)
p.add_argument("--variante", required=True)
p.add_argument("--decompose", action="store_true")
p.add_argument("--tours", type=int, default=10)
a = p.parse_args()
sys.path[:0] = [str(a.racine / "tools" / "rendu"), str(a.racine / "tools" / "demo"), str(a.racine / "tools")]

import ecrans as E  # noqa: E402
from capturer import ATTENTE_PANNEAU, ATTENTE_RENDU, Rendu  # noqa: E402
from demo_pusher import _donner_une_cle, _lire_cle_demo, _pousser_scene  # noqa: E402
from scenarios import SCENES, build_zones_absentes  # noqa: E402

ALERTES = E.Service("tab5_maj_alertes_ha_bulk", (("payload", E.ALERTES_HA),))


async def main() -> None:
    from aioesphomeapi import APIClient

    cle = _lire_cle_demo() or await _donner_une_cle("127.0.0.1")
    client = APIClient("127.0.0.1", 6053, "", noise_psk=cle, client_info="Tab5 mesure")
    await client.connect(login=True)
    try:
        entites, services = await client.list_entities_services()
        r = Rendu(client, entites, services, Path("."), "")
        await r.appeler("tab5_maj_zones", absentes=build_zones_absentes(frozenset()))
        await _pousser_scene(client, r.services, SCENES[2], frozenset())
        await asyncio.sleep(ATTENTE_RENDU)
        await r.appeler("rendu_panneau", panneau=3)
        await asyncio.sleep(ATTENTE_PANNEAU)
        options = list(r.selects["Tab5 Interface"].options) if "Tab5 Interface" in r.selects else ["Classic"]

        async def montrer(option: str) -> None:
            if len(options) > 1:
                r.choisir("Tab5 Interface", option)
                await asyncio.sleep(1.6)

        async def mesurer(contenu: str) -> None:
            for tour in range(a.tours):
                k = tour % len(options)
                for option in options[k:] + options[:k]:
                    await montrer(option)
                    await r.appeler("mesure_accueil", quoi="plein", etiquette=f"{a.variante}/{option}/{contenu}/{tour}")
                    await asyncio.sleep(0.6)
            await montrer("Classic")

        async def decomposer(contenu: str) -> None:
            for option in options[1:]:
                await montrer(option)
                nom = f"{option}/{contenu}"
                for quel, debuts in ((0, (-1, 0, 6, 12, 18, 24)), (1, (-1, 0, 6, 12, 18, 24, 30, 36, 42))):
                    for debut in debuts:
                        await r.appeler("mesure_accueil", quoi=f"cout{quel}{debut}", etiquette=nom)
                        await asyncio.sleep(3 if debut < 0 else 11)
                await r.appeler("mesure_accueil", quoi="points", etiquette=nom)
                await asyncio.sleep(5)
            await montrer("Classic")

        await montrer("Classic")
        await mesurer("meteo-sans-alerte")
        if a.decompose:
            await decomposer("meteo-sans-alerte")
        await r.jouer(ALERTES)
        await r.appeler("rendu_panneau", panneau=4)
        await asyncio.sleep(ATTENTE_PANNEAU)
        await mesurer("meteo-deux-alertes")
        await r.jouer(E.Toucher(*E.BOUTON_HA))
        await mesurer("appareils-5")
        for etape in E.salon_de(20):
            await r.jouer(etape)
        await mesurer("appareils-20")
        for etape in E.SALON_DE_LA_DEMO:
            await r.jouer(etape)
        await r.jouer(E.Toucher(*E.BOUTON_HA))
        await r.appeler("rendu_panneau", panneau=4)
        await asyncio.sleep(ATTENTE_PANNEAU)
        if len(options) > 1:
            for de, vers in ((0, 1), (0, 2), (1, 2), (2, 1)):
                await montrer(options[de])
                await r.appeler("mesure_accueil", quoi=f"bascule{de}{vers}", etiquette=f"{a.variante}/{options[de]}-{options[vers]}")
                await asyncio.sleep(4)
        # Quarante allers et retours comme par Home Assistant : ce qui reste après chaque dizaine.
        for tour in range(5):
            for option in options:
                await montrer(option)
                if tour in (0, 4):
                    await r.appeler("mesure_accueil", quoi="memoire", etiquette=f"{a.variante}/{option}/{tour}")
                    await asyncio.sleep(0.5)
            for _ in range(10 if len(options) > 1 and tour < 4 else 0):
                for option in options[1:] + options[:1]:
                    r.choisir("Tab5 Interface", option)
                    await asyncio.sleep(0.15)
    finally:
        await client.disconnect()


asyncio.run(main())
