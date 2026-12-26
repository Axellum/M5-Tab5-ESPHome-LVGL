# -*- coding: utf-8 -*-
"""tools/web/construire.py — Démo web : compile la tablette virtuelle
(tab5-rendu-host.yaml) en WebAssembly avec emscripten, puis écrit demo.json (la maison
de la démo, exporter_demo.py) pour le Home Assistant simulé de la page (web/demo/,
publiée sur le site par tools/publication/pages.py ; la CI : .github/workflows/demo-web.yml).

1. Les sources C++ sont celles qu'ESPHome génère pour la plateforme host :
       python tools/web/preparer_build.py -s rendu_nom tab5-web tab5-rendu-host.yaml
   (marche aussi sous Windows : seule la compilation host n'y marche pas). Il écrit aussi
   demo_web.json : les options de compilation et les dossiers des bibliothèques. Avant
   ESPHome 2026.12 (un ancien tag) : `compile --only-generate`, et le platformio.ini généré.
2. Ce script les compile avec emcc, avec LVGL, noise-c et libsodium (les bibliothèques
   que ce build demande), plus Tab5/web/web_main.cpp (boucle du navigateur, image,
   toucher), puis lie tab5.js + tab5.wasm et copie la page.

Usage :
    python tools/web/construire.py --build H:/.esphome_data/build/tab5-web \\
        --sortie <dossier> [--emcc <emcc>] [--jobs 4] [--debug]
        [--lvgl <dossier>] [--noise <dossier>] [--sodium <dossier>]

Les objets sont gardés dans <sortie>/obj : une source plus ancienne que son objet et
compilée avec les mêmes options n'est pas recompilée.
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import configparser
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

RACINE = Path(__file__).resolve().parents[2]
PAGE = RACINE / "web" / "demo" / "index.html"

# Fonctions de web_main.cpp appelées par la page.
EXPORTS = ["_main", "_web_image", "_web_largeur", "_web_hauteur", "_web_version", "_web_toucher",
           "_web_duree_max_ms", "_web_actions", "_web_action", "_web_horloge", "_web_maintenant",
           "_malloc", "_free"]
# Envoi d'un événement ou d'une action à HA (web_main.cpp le passe à la page).
ENVOI_HA = "_ZN7esphome3api9APIServer25send_homeassistant_actionERKNS0_26HomeassistantActionRequestE"


def description(build: Path) -> dict:
    """demo_web.json (preparer_build.py, ESPHome 2026.12 et suivantes) ; vide sans lui."""
    f = build / "demo_web.json"
    return json.loads(f.read_text(encoding="utf-8")) if f.is_file() else {}


def drapeaux_esphome(build: Path) -> list[str]:
    """Options C++ du build : demo_web.json, sinon build_flags du platformio.ini généré (ESPHome
    d'avant la 2026.12), avec les chemins rendus absolus.
    LV_CONF_PATH (chemin entre guillemets, mal transmis sous Windows) est remplacé par
    LV_CONF_INCLUDE_SIMPLE + -I src, qui inclut le même lv_conf.h."""
    lignes = description(build).get("drapeaux")
    if lignes is None:
        ini = configparser.ConfigParser(interpolation=None, strict=False)
        ini.read(build / "platformio.ini", encoding="utf-8")
        env = next(s for s in ini.sections() if s.startswith("env:"))
        lignes = ini[env]["build_flags"].split("\n")
    drapeaux = [f"-I{build / 'src'}"]
    for ligne in lignes:
        d = ligne.strip()
        if not d or d.startswith("-DLV_CONF_PATH"):
            continue
        if d != "-Isrc":
            drapeaux.append(d)
    drapeaux.append("-DLV_CONF_INCLUDE_SIMPLE")
    return drapeaux


def bibliotheques(build: Path) -> dict[str, Path]:
    """Dossiers de lvgl, noise-c et libsodium : demo_web.json, sinon ceux que pose
    `pio pkg install -d <build>` (<build>/.pio/libdeps/<env>/<nom>) ; absents : vide."""
    trouvees = {cle: Path(d) for cle, d in description(build).get("bibliotheques", {}).items()}
    for env in sorted((build / ".pio" / "libdeps").glob("*")):
        for cle, nom in (("lvgl", "lvgl"), ("noise", "noise-c"), ("sodium", "libsodium")):
            if (env / nom).is_dir():
                trouvees.setdefault(cle, env / nom)
    return trouvees


def sources_sodium(sodium: Path) -> list[Path]:
    """Fichiers que la bibliothèque esphome/libsodium compile : le srcFilter de son
    library.json, relatif à son srcDir (un dossier = tout ce qu'il contient). Lu et non
    recopié : celle de PlatformIO (1.10021.11, la CI) et celle du registre d'Espressif
    (1.10021.12) n'ont pas les mêmes fichiers (port/ed25519_ref10_hinit.c, sha512…)."""
    regles = json.loads((sodium / "library.json").read_text(encoding="utf-8"))["build"]
    base = sodium / regles.get("srcDir", ".")
    fichiers: list[Path] = []
    for regle in regles["srcFilter"]:
        m = re.fullmatch(r"([+-])<(.+)>", regle.strip())
        if not m or (m[1] == "-" and m[2] != "*"):
            raise SystemExit(f"srcFilter de libsodium non pris en charge : {regle}")
        if m[1] == "-":
            fichiers = []
            continue
        p = Path(os.path.normpath(base / m[2]))
        if not p.exists():
            raise SystemExit(f"libsodium : {p} (srcFilter {regle}) introuvable")
        fichiers += sorted(p.rglob("*.c")) if p.is_dir() else [p]
    return fichiers


def unites(args) -> list[tuple[Path, list[str]]]:
    """(source, options propres) de chaque unité de compilation."""
    src = args.build / "src"
    lvgl_inc = [f"-I{args.lvgl}", f"-I{args.lvgl / 'src'}"]
    noise_inc = [f"-I{args.noise / 'include'}", f"-I{args.noise / 'src'}"]
    sodium_base = args.sodium / "libsodium" / "src" / "libsodium"
    sodium_inc = [f"-I{sodium_base / 'include'}", f"-I{sodium_base / 'include' / 'sodium'}",
                  f"-I{args.sodium / 'port_include'}", f"-I{sodium_base}"]
    # En-têtes publics de libsodium : sodium.h, et sodium/version.h que le portage
    # d'ESPHome range dans port_include.
    sodium_pub = [f"-I{sodium_base / 'include'}", f"-I{args.sodium / 'port_include'}"]
    commun = noise_inc + sodium_pub + lvgl_inc

    liste: list[tuple[Path, list[str]]] = []
    for f in sorted(src.rglob("*")):
        if f.suffix not in (".c", ".cpp"):
            continue
        propres = list(commun)
        if f.as_posix().endswith("components/host/core.cpp"):
            # Le main() d'ESPHome reste compilé, sous un autre nom : web_main.cpp a le sien.
            propres.append("-Dmain=esphome_hote_main_inutilise")
        liste.append((f, propres))
    liste.append((RACINE / "Tab5" / "web" / "web_main.cpp", list(commun) + [f"-I{RACINE / 'Tab5' / 'rendu'}"]))
    for f in sorted((args.lvgl / "src").rglob("*")):
        if f.suffix in (".c", ".cpp"):
            liste.append((f, [f"-I{src}"] + lvgl_inc))
    for f in sorted((args.noise / "src").rglob("*.c")):
        liste.append((f, noise_inc + sodium_pub + ["-DNOISE_USE_PROTOCOL_NAME_TABLE=0",
                                      "-DNOISE_USE_FALLBACK=0", "-DNOISE_USE_HFS=0"]))
    for f in sources_sodium(args.sodium):
        liste.append((f, sodium_inc + ["-DCONFIGURED=1", "-Wno-unused-function", "-Wno-unknown-pragmas",
                                       "-Wno-unused-variable", "-Wno-type-limits"]))
    return liste


def compiler(emcc: str, source: Path, objet: Path, options: list[str]) -> tuple[Path, float, str]:
    """Compile une unité, sauf si l'objet est à jour (même empreinte d'options)."""
    empreinte = hashlib.sha1(" ".join(options).encode()).hexdigest()[:12]
    marque = objet.with_suffix(".opt")
    if (objet.exists() and marque.exists() and marque.read_text() == empreinte
            and objet.stat().st_mtime >= source.stat().st_mtime):
        return source, 0.0, ""
    objet.parent.mkdir(parents=True, exist_ok=True)
    debut = time.monotonic()
    proc = subprocess.run([emcc, *options, "-c", str(source), "-o", str(objet)],
                          capture_output=True, text=True, encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        return source, -1.0, proc.stderr[-4000:]
    marque.write_text(empreinte)
    return source, time.monotonic() - debut, ""


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", type=Path, required=True)
    ap.add_argument("--lvgl", type=Path)
    ap.add_argument("--noise", type=Path)
    ap.add_argument("--sodium", type=Path)
    ap.add_argument("--sortie", type=Path, required=True)
    ap.add_argument("--emcc", default="emcc")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--debug", action="store_true", help="-O1 et assertions d'emscripten")
    ap.add_argument("--sans-page", action="store_true",
                    help="tab5.js, tab5.wasm et demo.json seulement (l'archive de la release)")
    args = ap.parse_args()
    trouvees = bibliotheques(args.build)
    for cle in ("lvgl", "noise", "sodium"):
        if getattr(args, cle) is None:
            if cle not in trouvees:
                ap.error(f"--{cle} manquant et absent de {args.build} (demo_web.json, .pio/libdeps)")
            setattr(args, cle, trouvees[cle])

    emcc = args.emcc
    empp = str(Path(emcc).with_name(Path(emcc).name.replace("emcc", "em++"))) if "emcc" in Path(emcc).name else "em++"
    opt = ["-O1", "-g1"] if args.debug else ["-O2"]
    base = opt + drapeaux_esphome(args.build) + ["-Wno-everything"]
    obj = args.sortie / "obj"
    taches = []
    for source, propres in unites(args):
        try:
            rel = source.relative_to(args.build / "src")
            cle = Path("esphome") / rel
        except ValueError:
            cle = Path("ext") / hashlib.sha1(str(source.parent).encode()).hexdigest()[:8] / source.name
        objet = obj / cle.with_suffix(cle.suffix + ".o")
        options = base + propres
        if source.suffix == ".c":
            options = [o for o in options if not o.startswith("-std=gnu++")] + ["-std=gnu11"]
            outil = emcc
        else:
            # esphome/core/string_ref.h appelle std::strtod et std::equal sans inclure
            # <cstdlib> ni <algorithm> : la libstdc++ de gcc les apporte en passant, pas la
            # libc++ d'emscripten.
            options = options + ["-include", "cstdlib", "-include", "algorithm"]
            outil = empp
        taches.append((outil, source, objet, options))

    print(f"{len(taches)} unités, {args.jobs} à la fois", flush=True)
    debut = time.monotonic()
    erreurs = 0
    lentes = []
    with cf.ThreadPoolExecutor(args.jobs) as pool:
        futurs = [pool.submit(compiler, *t) for t in taches]
        for i, fut in enumerate(cf.as_completed(futurs), 1):
            source, duree, err = fut.result()
            if duree < 0:
                erreurs += 1
                print(f"ÉCHEC {source}\n{err}", flush=True)
            elif duree > 20:
                lentes.append((duree, source.name))
            if i % 100 == 0:
                print(f"  {i}/{len(taches)} ({time.monotonic() - debut:.0f} s)", flush=True)
    print(f"compilation : {time.monotonic() - debut:.0f} s, {erreurs} échec(s)", flush=True)
    for d, n in sorted(lentes, reverse=True)[:5]:
        print(f"  lent : {n} {d:.0f} s")
    if erreurs:
        return 1

    args.sortie.mkdir(parents=True, exist_ok=True)
    liens = opt + [
        "-sALLOW_MEMORY_GROWTH=1", "-sINITIAL_MEMORY=134217728", "-sSTACK_SIZE=4194304",
        "-sENVIRONMENT=web", f"-sEXPORTED_FUNCTIONS={','.join(EXPORTS)}",
        # La page lance main() elle-même (callMain), une fois l'horloge de la démo réglée et
        # les réglages d'avant un redémarrage remis dans le système de fichiers (FS).
        "-sINVOKE_RUN=0", "-sEXPORTED_RUNTIME_METHODS=HEAPU8,ccall,cwrap,UTF8ToString,callMain,FS",
        "-Wl,--wrap=socket", "-Wl,--wrap=nanosleep", "-Wl,--wrap=time", "-Wl,--wrap=exit",
        f"-Wl,--wrap={ENVOI_HA}",
    ]
    if args.debug:
        liens += ["-sASSERTIONS=1"]
    rsp = args.sortie / "objets.rsp"
    rsp.write_text("\n".join(f'"{t[2].as_posix()}"' for t in taches), encoding="utf-8")
    debut = time.monotonic()
    proc = subprocess.run([empp, f"@{rsp}", *liens, "-o", str(args.sortie / "tab5.js")],
                          capture_output=True, text=True, encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        print("ÉCHEC du lien\n" + proc.stderr[-6000:])
        return 1
    if not args.sans_page:
        shutil.copy2(PAGE, args.sortie / "index.html")
    taille = (args.sortie / "tab5.wasm").stat().st_size
    print(f"lien : {time.monotonic() - debut:.0f} s ; tab5.wasm = {taille / 1e6:.1f} Mo")
    # La maison de la démo, que le Home Assistant simulé de la page pousse (étape 1).
    return subprocess.run([sys.executable, str(Path(__file__).with_name("exporter_demo.py")),
                           "--sortie", str(args.sortie / "demo.json")]).returncode


if __name__ == "__main__":
    sys.exit(main())
