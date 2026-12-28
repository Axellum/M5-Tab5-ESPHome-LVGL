# -*- coding: utf-8 -*-
"""L'essai du comportement (tools/comportement/) reste branché, et essaie le vrai firmware.

L'essai lui-même demande une compilation de la tablette virtuelle : il tourne dans
.github/workflows/comportement.yml, pas ici. Il est lancé comme un programme : ses modules ont
des noms trop communs (tablette) pour le sys.path de tous les tests."""
import re
import subprocess
import sys

import yaml
from tests.commun import REPO, ChargeurBalisesBrutes, charger, lire

ESSAI = REPO / "tools" / "comportement"


def _python(code: str) -> str:
    return subprocess.run([sys.executable, "-c", code], cwd=ESSAI, capture_output=True, text=True, encoding="utf-8",
                          check=True, env={"PYTHONIOENCODING": "utf-8", "PYTHONPATH": str(ESSAI)}).stdout


def test_la_ci_compile_et_joue_tous_les_scenarios():
    texte = lire(".github", "workflows", "comportement.yml")
    wf = yaml.safe_load(texte)
    etapes = wf["jobs"]["comportement"]["steps"]
    commandes = "\n".join(e.get("run", "") for e in etapes)
    assert "essai_comportement.py --preparer" in commandes and "esphome compile test_comportement.yaml" in commandes
    assert 'essai_comportement.py --programme "$PROG"' in commandes and 'exit "$code"' in commandes
    assert "--seulement" not in commandes and "continue-on-error" not in texte
    chemins = (wf.get("on") or wf[True])["pull_request"]["paths"]
    # Un scénario écrit mais pas inscrit ne serait jamais joué, sans que le total le dise.
    ecrits = set(re.findall(r"^async def (\w+)\(t: Tablette\) -> None:\n    \"\"\"", lire("tools", "comportement", "essai_comportement.py"), re.M))
    inscrits = _python("import essai_comportement as e; print(*e.SCENARIOS)").split()
    assert ecrits - {"maison", "sonner"} == set(inscrits)
    assert {"Tab5/**", "tab5-rendu-host.yaml", "tools/comportement/**"} <= set(chemins)


def test_la_veille_essayee_est_celle_du_firmware():
    """La lumière et le toucher de la tablette virtuelle sortent de tab5-hardware.yaml, sans copie."""
    essai = yaml.load(_python("import tablette; print(tablette.configuration())"), ChargeurBalisesBrutes)
    materiel = charger("Tab5", "paquets", "tab5-hardware.yaml", chargeur=ChargeurBalisesBrutes)
    lumiere = next(e for e in materiel["light"] if e["id"] == "backlight")
    tactile = next(e for e in materiel["touchscreen"] if e["id"] == "touch")
    for evenement in ("on_turn_on", "on_turn_off"):
        assert lumiere[evenement] and essai["light"][0][evenement] == lumiere[evenement]
    scripts = {s["id"]: s["then"] for s in essai["script"]}
    assert scripts["essai_doigt_pose"] == tactile["on_touch"]
    assert scripts["essai_doigt_leve"] == tactile["on_release"]["then"]


def test_la_sonde_ne_part_jamais_dans_le_firmware():
    for entree in ("tab5-ha-hmi.yaml", "tab5-rendu-host.yaml"):
        assert "tools/comportement" not in lire(entree)
    assert "test_*.yaml" in lire(".gitignore").splitlines()  # la configuration écrite à la racine
