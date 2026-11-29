# -*- coding: utf-8 -*-
"""tools/installation_ha/verifier_marketplace.py — Première installation de Tab5 par le Marketplace
de Home Assistant 2026.11 (HACS intégré à HA), dans un HA neuf, avec la release PUBLIÉE.

[AI-CONTEXT]
@role Job « marketplace » de .github/workflows/marketplace-ha.yml (lot 3 de l'audit des mises à
      jour du 09/11/2026). verifier_integration.py imite HACS (zip construit sur la branche,
      décompressé à la main) ; ici c'est le vrai Marketplace de HA qui télécharge la vraie
      release publiée (tab5_hacs.zip de la dernière release stable), par les commandes websocket
      qu'utilise son panneau (homeassistant/components/marketplace/websocket/, lu sur 2026.11.3) :
        1. HA neuf (config/ d'une installation neuve + la ligne `packages:` du guide), compte
           (onboarding) → l'entrée « marketplace » est créée et chargée seule (étape « system »
           de son config_flow : parcourir le catalogue ne demande pas de compte GitHub) ;
        2. connexion GitHub : dans l'interface, un code à saisir sur github.com (device flow),
           impossible en CI. Le jeton du job est posé dans l'entrée (data.token, ce que le
           device flow y écrit), HA arrêté puis relancé AVANT toute installation ;
        3. l'avertissement de première utilisation accepté (marketplace/warning/accept), le
           dépôt ajouté par son lien (marketplace/repositories/add, catégorie integration),
           installé (marketplace/repository/install, version proposée par le Marketplace) ;
        4. SANS REDÉMARRAGE (conteneur pas relancé, aucune réparation « restart_required ») :
           l'intégration s'ajoute par son formulaire, ses fichiers sont posés et actifs
           (capteur « Tab5 · HA files version » = version du manifeste installé, notification
           d'installation, packages présents dans config/packages/).
      Le code éprouvé est celui de la RELEASE, pas celui de la branche : ce job dit si un
      utilisateur de HA 2026.11 peut installer Tab5 aujourd'hui.
@contraintes Le jeton GitHub du job n'est jamais affiché ni écrit ailleurs que dans le config/ du
      conteneur jetable (variable JETON_GITHUB). Les fichiers de config/ appartiennent à root :
      l'entrée est modifiée par un conteneur de la même image, HA arrêté.
      API websocket du Marketplace : interne au panneau, peut changer à une version mensuelle ;
      un échec dit la commande et la réponse.
@ai_instruction Un échec doit dire QUOI et OÙ regarder (journal de HA : artefact du job).

Usage (voir le workflow) :
    JETON_GITHUB=... python tools/installation_ha/verifier_marketplace.py --dossier "$RUNNER_TEMP/ha" \\
        --image ghcr.io/home-assistant/home-assistant:2026.11.3 --journal captures/home-assistant.log
"""
from __future__ import annotations

import argparse
import asyncio
import json
import logging
import os
import secrets
import subprocess
import sys
import time
from pathlib import Path

ICI = Path(__file__).resolve().parent
sys.path.insert(0, str(ICI))

from verifier_installation import HA, URL_HA, Echec, Rapport  # noqa: E402
from verifier_integration import (  # noqa: E402
    CAPTEUR, CONFIGURATION, LIGNE_PACKAGES, NOTIFICATION, VIDES,
)

logger = logging.getLogger("marketplace")

CONTENEUR = "ha-marketplace-tab5"
DEPOT = "Axellum/M5-Tab5-ESPHome-LVGL"
LIEN = f"https://github.com/{DEPOT}"
# Clé de l'entrée où le device flow du Marketplace range le jeton (CONF_TOKEN de HA).
CLE_JETON = "token"
# Ce que la modification de l'entrée exécute, HA arrêté, dans un conteneur de la même image.
POSER_JETON = """\
import json, os
chemin = '/config/.storage/core.config_entries'
with open(chemin, encoding='utf-8') as f:
    donnees = json.load(f)
entrees = [e for e in donnees['data']['entries'] if e['domain'] == 'marketplace']
assert len(entrees) == 1, f'{len(entrees)} entrée(s) marketplace'
entrees[0]['data']['token'] = os.environ['JETON_GITHUB']
with open(chemin, 'w', encoding='utf-8') as f:
    json.dump(donnees, f, indent=2)
"""


def docker(*args: str, verifier: bool = True) -> str:
    r = subprocess.run(["docker", *args], capture_output=True, text=True)
    if verifier and r.returncode != 0:
        raise Echec(f"docker {args[0]} : {r.stderr.strip()[:300]}")
    return r.stdout


def demarre_le() -> str:
    """Heure de démarrage du conteneur : inchangée = HA n'a pas été relancé."""
    return docker("inspect", "-f", "{{.State.StartedAt}}", CONTENEUR).strip()


def preparer(dossier: Path) -> None:
    if dossier.exists() and any(dossier.iterdir()):
        raise Echec(f"{dossier} n'est pas vide : un Home Assistant NEUF part d'un dossier vide")
    dossier.mkdir(parents=True, exist_ok=True)
    (dossier / "configuration.yaml").write_text(CONFIGURATION + LIGNE_PACKAGES, encoding="utf-8", newline="\n")
    for nom, contenu in VIDES.items():
        (dossier / nom).write_text(contenu, encoding="utf-8", newline="\n")
    (dossier / "themes").mkdir()


async def attendre_running(ha: HA, delai: float = 300.0) -> None:
    """Après un redémarrage : /api/onboarding répond 404, on attend /api/config RUNNING."""
    fin = time.monotonic() + delai
    while time.monotonic() < fin:
        try:
            if (await ha.get("/api/config")).get("state") == "RUNNING":
                await ha.websocket()
                return
        except Exception:  # noqa: BLE001 — HA démarre : connexion refusée, 502…
            pass
        await asyncio.sleep(2)
    raise Echec(f"Home Assistant n'est pas revenu (état RUNNING) dans les {delai:.0f} s")


async def entree_marketplace(ha: HA, delai: float = 120.0) -> dict:
    fin = time.monotonic() + delai
    entrees: list = []
    while time.monotonic() < fin:
        entrees = await ha.ws.commande("config_entries/get", domain="marketplace")
        if entrees and entrees[0].get("state") == "loaded":
            return entrees[0]
        await asyncio.sleep(2)
    raise Echec(f"entrée « marketplace » pas chargée en {delai:.0f} s : {entrees}")


async def depot(ha: HA) -> dict | None:
    for r in await ha.ws.commande("marketplace/repositories/list", categories=["integration"]):
        if (r.get("full_name") or "").lower() == DEPOT.lower():
            return r
    return None


async def attendre_depot(ha: HA, condition, delai: float = 180.0) -> dict | None:
    fin = time.monotonic() + delai
    actuel = None
    while time.monotonic() < fin:
        actuel = await depot(ha)
        if actuel and condition(actuel):
            return actuel
        await asyncio.sleep(3)
    return actuel


async def reparations_marketplace(ha: HA) -> list[str]:
    resultat = await ha.ws.commande("repairs/list_issues")
    return [f"{i.get('issue_id')} ({i.get('translation_key')})" for i in resultat.get("issues", [])
            if i.get("domain") == "marketplace"]


async def attendre_etat(ha: HA, entite: str, valeur: str, delai: float = 120.0) -> str | None:
    fin = time.monotonic() + delai
    actuel = None
    while time.monotonic() < fin:
        e = (await ha.etats()).get(entite)
        actuel = e["state"] if e else None
        if actuel == valeur:
            return actuel
        await asyncio.sleep(2)
    return actuel


async def notification(ha: HA, version: str, delai: float = 120.0) -> str | None:
    fin = time.monotonic() + delai
    while time.monotonic() < fin:
        for n in await ha.ws.commande("persistent_notification/get"):
            if n.get("notification_id") == NOTIFICATION and version in (n.get("title") or ""):
                return n.get("message") or ""
        await asyncio.sleep(2)
    return None


async def scenario(args, rapport: Rapport) -> None:
    import aiohttp

    jeton = os.environ.get("JETON_GITHUB", "")
    if not jeton:
        raise Echec("JETON_GITHUB absent : le Marketplace n'ajoute un dépôt par son lien qu'avec un compte GitHub")
    dossier: Path = args.dossier.resolve()
    preparer(dossier)
    docker("rm", "-f", CONTENEUR, verifier=False)
    docker("run", "-d", "--name", CONTENEUR, "--network", "host", "-e", "TZ=Europe/Paris",
           "-v", f"{dossier}:/config", args.image)

    async with aiohttp.ClientSession() as session:
        ha = HA(session, URL_HA, CONTENEUR)
        await ha.attendre_http()
        await ha.onboarding(secrets.token_urlsafe(18))
        await ha.terminer_onboarding()
        config = await ha.attendre_demarrage()
        await ha.websocket()
        rapport.info(f"Home Assistant {config.get('version')} neuf")

        # ── 1. Le Marketplace est là, chargé seul ──
        entree = await entree_marketplace(ha)
        rapport.ok(f"1. Marketplace chargé sans compte GitHub (entrée « {entree.get('source')} »)")
        rapport.verifier(not (dossier / "custom_components" / "tab5").exists(),
                         "1. aucune intégration Tab5 avant l'installation")

        # ── 2. Connexion GitHub (jeton du job à la place du code saisi sur github.com) ──
        if ha.ws is not None:
            await ha.ws.ws.close()
        docker("stop", "-t", "60", CONTENEUR)
        docker("run", "--rm", "--entrypoint", "python3", "-e", "JETON_GITHUB",
               "-v", f"{dossier}:/config", args.image, "-c", POSER_JETON)
        docker("start", CONTENEUR)
        await attendre_running(ha)
        await entree_marketplace(ha)
        rapport.ok("2. compte GitHub relié (jeton du job dans l'entrée), HA relancé AVANT toute installation")

        # ── 3. Ajout par le lien, installation ──
        await ha.ws.commande("marketplace/warning/accept")
        rapport.ok("3. avertissement de première utilisation accepté")
        await ha.ws.commande("marketplace/repositories/add", repository=LIEN, category="integration")
        trouve = await attendre_depot(ha, lambda r: bool(r.get("available_version")))
        if not trouve:
            raise Echec(f"{DEPOT} absent de marketplace/repositories/list après l'ajout par son lien")
        version = str(trouve.get("available_version"))
        rapport.ok(f"3. dépôt ajouté par son lien : « {trouve.get('name')} », version proposée {version}, "
                   f"config_flow={trouve.get('config_flow')}, domaine {trouve.get('domain')}")
        rapport.verifier(trouve.get("domain") == "tab5" and not trouve.get("installed"),
                         "3. domaine tab5, pas encore installé", json.dumps(trouve, ensure_ascii=False)[:300])
        avant = demarre_le()
        await ha.ws.commande("marketplace/repository/install", repository=str(trouve["id"]))
        installe = await attendre_depot(ha, lambda r: bool(r.get("installed")))
        rapport.verifier(bool(installe and installe.get("installed")),
                         f"3. installé par le Marketplace (version installée {installe and installe.get('installed_version')})",
                         json.dumps(installe, ensure_ascii=False)[:300])
        manifeste_chemin = dossier / "custom_components" / "tab5" / "manifest.json"
        rapport.verifier(manifeste_chemin.is_file(), "3. custom_components/tab5/ posé par le Marketplace")
        attendu = json.loads(manifeste_chemin.read_text(encoding="utf-8"))["version"] if manifeste_chemin.is_file() else ""
        rapport.verifier(bool(attendu) and attendu.lstrip("v") == version.lstrip("v"),
                         f"3. manifeste installé = version proposée ({attendu})", f"proposée {version}")

        # ── 4. Sans redémarrage ──
        restart = [r for r in await reparations_marketplace(ha) if "restart" in r]
        rapport.verifier(not restart, "4. aucune réparation « redémarrage requis » après l'installation",
                         str(restart))
        flux = await ha.flux("/api/config/config_entries/flow", "tab5")
        if flux.get("type") != "create_entry":
            raise Echec(f"4. formulaire de l'intégration sans redémarrage : {json.dumps(flux, ensure_ascii=False)[:300]}")
        rapport.ok("4. intégration ajoutée par son formulaire, sans redémarrage")
        texte = await notification(ha, attendu)
        rapport.verifier(texte is not None, f"4. notification d'installation des fichiers {attendu}",
                         "aucune (journal : custom_components.tab5)")
        lu = await attendre_etat(ha, CAPTEUR, attendu)
        rapport.verifier(lu == attendu, f"4. fichiers actifs : capteur « Tab5 · HA files version » = {attendu}",
                         f"lu : {lu}")
        packages = sorted(p.name for p in (dossier / "packages").glob("tab5_*.yaml"))
        rapport.verifier(len(packages) > 0, f"4. {len(packages)} packages Tab5 posés dans config/packages/")
        rapport.verifier(demarre_le() == avant, "4. Home Assistant pas relancé entre l'installation et ces constats",
                         f"démarré le {avant}, puis le {demarre_le()}")
        rapport.info("firmware : pas de tablette dans ce HA, la mise à jour enchaînée n'est pas exercée")


def journal(rapport: Rapport, chemin: Path | None) -> None:
    r = subprocess.run(["docker", "logs", CONTENEUR], capture_output=True, text=True)
    texte = r.stdout + r.stderr
    if chemin:
        chemin.parent.mkdir(parents=True, exist_ok=True)
        chemin.write_text(texte, encoding="utf-8")
    erreurs = [ligne for ligne in texte.splitlines()
               if ("custom_components.tab5" in ligne or "components.marketplace" in ligne)
               and ("ERROR" in ligne or "Traceback" in ligne)]
    erreurs += [ligne for ligne in texte.splitlines()
                if "Error setting up entry" in ligne and ("tab5" in ligne.lower() or "marketplace" in ligne.lower())]
    rapport.verifier(not erreurs, "journal de HA : aucune erreur du Marketplace ni de l'intégration",
                     " | ".join(erreurs[:3]))


def main() -> int:
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--dossier", type=Path, required=True, help="config/ du HA (vide ou absent)")
    parser.add_argument("--image", required=True, help="image de Home Assistant (2026.11 ou plus récente)")
    parser.add_argument("--journal", type=Path, help="où écrire le journal de HA")
    args = parser.parse_args()
    rapport = Rapport()
    try:
        asyncio.run(scenario(args, rapport))
    except Echec as e:
        rapport.echec(str(e))
    finally:
        journal(rapport, args.journal)
        docker("rm", "-f", CONTENEUR, verifier=False)
    resume = rapport.resume().replace("Installation dans un Home Assistant neuf",
                                      "Première installation par le Marketplace de Home Assistant")
    print(resume)
    if sommaire := os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(sommaire, "a", encoding="utf-8") as f:
            f.write(resume)
    return 0 if rapport.reussi else 1


if __name__ == "__main__":
    sys.exit(main())
