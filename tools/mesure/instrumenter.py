"""Branche essai/mesure-accueil (JAMAIS MERGÉE) : branche mesure_accueil.h dans une copie du dépôt.

    python tools/mesure/instrumenter.py <racine de la copie>
"""
import shutil
import sys
from pathlib import Path

ICI = Path(__file__).resolve().parent
racine = Path(sys.argv[1]).resolve()
shutil.copy(ICI / "mesure_accueil.h", racine / "Tab5" / "rendu" / "mesure_accueil.h")

hote = racine / "tab5-rendu-host.yaml"
t = hote.read_text(encoding="utf-8")
ancre = "    - Tab5/rendu/hote/esp_heap_caps.h\n"
assert t.count(ancre) == 1
hote.write_text(t.replace(ancre, "    - Tab5/rendu/mesure_accueil.h\n" + ancre), encoding="utf-8")

bascule = """            if (std::strncmp(quoi.c_str(), "bascule", 7) == 0)
              mesure::bascule(etiquette.c_str(), quoi.c_str()[7] - '0', quoi.c_str()[8] - '0', []() { id(tab5_interface_decors).execute(); });
""" if (racine / "Tab5/paquets/tab5-interface.yaml").exists() else ""
bouchons = racine / "Tab5" / "rendu" / "bouchons.yaml"
t = bouchons.read_text(encoding="utf-8")
ancre = "    - service: rendu_capture\n"
assert t.count(ancre) == 1
bouchons.write_text(t.replace(ancre, """    - service: mesure_accueil
      variables:
        quoi: string
        etiquette: string
      then:
        - if:
            condition:
              lambda: 'return quoi == "tours";'
            then:
              - script.execute: tab5_central_rotator_auto
        - lambda: |-
            if (quoi == "plein") mesure::plein(etiquette.c_str());
            if (quoi == "zero") mesure::zero();
            if (quoi == "memoire") mesure::memoire(etiquette.c_str());
            if (quoi == "fenetre") mesure::fenetre(etiquette.c_str());
            if (quoi == "points") mesure::points(etiquette.c_str());
            if (std::strncmp(quoi.c_str(), "cout", 4) == 0) mesure::cout(etiquette.c_str(), quoi.c_str()[4] - '0', std::atoi(quoi.c_str() + 5));
""" + bascule + ancre), encoding="utf-8")
print("instrumenté :", racine)
