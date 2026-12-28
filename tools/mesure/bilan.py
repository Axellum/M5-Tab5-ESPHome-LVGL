"""Branche essai/mesure-accueil (JAMAIS MERGÉE) : tableau des mesures (journaux en arguments).

Règle fixée avant de mesurer : pour chaque contenu, l'écart d'une interface est la moyenne, sur
tous les tours, de (médiane de l'interface - médiane de « Classic » au même tour, même programme).
L'intervalle est à 95 %. La limite de 10 % est tenue quand le HAUT de l'intervalle est sous 10 %.
"""
import re
import statistics as st
import sys
from collections import defaultdict
from pathlib import Path

LIMITE = 10.0
plein, couts = defaultdict(dict), []
for f in sys.argv[1:]:
    for l in Path(f).read_text(encoding="utf-8", errors="replace").splitlines():
        if m := re.search(r"\[mesure\] plein (\S+) min (\d+) mediane (\d+)", l):
            variante, option, contenu, tour = m[1].split("/")
            plein[variante, contenu, option][Path(f).stem, int(tour)] = int(m[3])
        if m := re.search(r"\[mesure\] cout (\S+) avec (\d+) gain (-?\d+) de (-?\d+) a (-?\d+)", l):
            couts.append((m[1], *map(int, m.groups()[1:])))
print("| Programme | Contenu | Interface | tours | temps (ms) | écart (ms) | écart (%) | intervalle à 95 % | sous 10 % ? |\n|---|---|---|---|---|---|---|---|---|")
for (variante, contenu, option), v in plein.items():
    base = plein[variante, contenu, "Classic"]
    temps = st.mean(v.values()) / 1000
    if option == "Classic":
        print(f"| {variante} | {contenu} | {option} | {len(v)} | {temps:.3f} | | | | |")
        continue
    e = [(v[k] - base[k]) / 1000 for k in v if k in base]
    ref = st.mean(base[k] for k in v if k in base) / 1000
    m, marge = st.mean(e), 2.1 * st.stdev(e) / len(e) ** 0.5
    haut = 100 * (m + marge) / ref
    print(f"| {variante} | {contenu} | {option} | {len(e)} | {temps:.3f} | {m:+.3f} | {100 * m / ref:+.1f} | {100 * (m - marge) / ref:+.1f} à {haut:+.1f} | {'oui' if haut <= LIMITE else 'NON'} |")
if couts:
    print("\n| Sans cet objet (ou avec moins de points) | écran entier (µs) | gain (µs) | gain, du plus petit au plus grand |\n|---|---|---|---|")
    for nom, avec, gain, bas, haut in sorted(couts, key=lambda c: (c[0].split("/")[0], -c[2])):
        print(f"| {nom} | {avec} | {gain} | {bas} à {haut} |")
print("\n| Changement ou mémoire | relevé |\n|---|---|")
for f in sys.argv[1:]:
    for l in Path(f).read_text(encoding="utf-8", errors="replace").splitlines():
        if m := re.search(r"\[mesure\] (bascule|memoire) (.*)", l):
            print(f"| {Path(f).stem} {m[1]} | {m[2]} |")
sys.exit(0 if plein else "aucune mesure dans les journaux")
