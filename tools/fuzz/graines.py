"""Graines du harnais libFuzzer des parseurs (tools/fuzz/fuzz_parse.cpp, lot F de l'audit
du 30/09/2026).

Chaque graine = le chiffre qui choisit le parseur, puis le payload que le fuzz de la
tablette virtuelle envoie au même service (tools/sanitizers/fuzz_services.py, tenu égal au
contrat par tests/test_sanitizers.py) : une seule source de payloads valides.

    python tools/fuzz/graines.py <dossier>      # écrit une graine par parseur
"""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "sanitizers"))

import fuzz_services  # noqa: E402

# (premier octet, service, variable) : dans l'ordre de kParseurs (fuzz_parse.cpp) ;
# tests/test_fuzz_parse.py tient les deux listes égales.
FAMILLES = [
    ("0", "tab5_maj_previsions_heures_bulk", "payload"),
    ("1", "tab5_maj_previsions_jours_bulk", "payload"),
    ("2", "tab5_maj_alerte_meteo_france", "payload"),
    ("3", "tab5_maj_alertes_ha_bulk", "payload"),
    ("4", "tab5_maj_alertes_historique", "payload"),
    ("5", "tab5_maj_info_texte", "texte"),
    ("6", "tab5_maj_pluie_1h_bulk", "payload"),
    ("7", "tab5_maj_calendrier_mois", "heures"),
    ("8", "tab5_maj_calendrier_jour", "payload"),
    ("9", "tab5_maj_emplacements", "payload"),
    # Après « 9 », le caractère suivant : « : ». Plusieurs variables : jointes par un saut
    # de ligne, que le harnais redécoupe (temperature(), fuzz_parse.cpp).
    (":", "tab5_maj_historique", ("entete", "mesures", "previsions")),
    (";", "tab5_maj_lecteur", ("lecteurs", "etat")),
    ("<", "tab5_maj_cameras", ("adresse", "cameras")),
    ("=", "tab5_maj_suivi", "payload"),
    (">", "tab5_maj_froid", "payload"),
    ("?", "tab5_maj_serveur_ia", "payload"),
    ("@", "tab5_maj_energie_soleil", "payload"),
    ("A", "tab5_maj_energie_bilan", ("vue", "debut", "payload")),
    ("B", "tab5_maj_musique_pieces", ("pieces", "contexte")),
    ("C", "tab5_maj_musique_liste", ("contexte", "elements")),
    ("D", "tab5_maj_voiture", ("rang", "payload")),
    ("E", "tab5_maj_voiture_charges", "payload"),
    ("F", "tab5_maj_voiture_jour", ("rang", "debut", "valeurs")),
    ("G", "tab5_maj_voiture_trajets", ("rang", "payload")),
    ("H", "tab5_maj_voiture_bilan", ("vue", "debut", "payload")),
    ("I", "tab5_maj_normale", "payload"),
]


def selecteur(rang: int) -> str:
    """Premier octet du parseur de rang `rang` : « 0 », « 1 »… puis « : » après « 9 »."""
    return chr(ord("0") + rang)


def contenu(service: str, variable) -> str:
    """Le payload d'une famille : une variable, ou plusieurs jointes par « \\n »."""
    noms = (variable,) if isinstance(variable, str) else variable
    return "\n".join(fuzz_services.GRAINES[service][v] for v in noms)


def nom_de_fichier(sel: str, service: str) -> str:
    """« : » n'est pas permis dans un nom de fichier Windows : son rang à sa place."""
    return f"{sel if sel.isdigit() else ord(sel) - ord('0')}_{service}"


def graines() -> dict[str, bytes]:
    """Nom de fichier → contenu de chaque graine."""
    return {nom_de_fichier(sel, service): sel.encode() + contenu(service, variable).encode("utf-8")
            for sel, service, variable in FAMILLES}


# Cas limites des cinq défauts corrigés après le lot F (tools/test_parse.cpp, « [corrigé] ») :
# le fuzz part aussi de ces chemins-là, pas seulement des payloads valides.
LIMITES = [
    # Page « Normale » du popup Météo (ADR-0087) : dates impossibles ou d'une année seule, nombres hors bornes
    # ou illisibles, station hors des polices, un payload court, des champs en trop.
    ("I", "normale_bornes", "heat_record|13|1e99|-61|nan|inf|60|-60|61|2022|-5.7|2026-02-30|-1|2001|1799-01-01|"
                            "Saint-Étienne łódź|1001"),
    ("I", "normale_courte", "near_normal|6"),
    ("I", "normale_trop", "above_normal|11|||||15.4|7.9||||||||x|2.4|9|9|9|9|9"),
    ("0", "heures_illisibles", "abc|10:00|sunny|nan|inf;|11:00|rainy|1e99|-1e99;2|12:00|sunny|-100.5|1000.5;"),
    ("1", "jours_illisibles", "x|Auj|rainy|inf|nan|0|0|0|;0|Auj|a|1|1e99|0|0|0|08:00-16:00;"),
    # Style « Nuages » des jours (ADR-0088) : champs trop courts, trop longs, hors bornes, en trop.
    ("1", "jours_ciel_bornes", "0|Auj|rainy|1|2|0|0|0|h|-1|400|1e99|0123|0123456789|:/*-+ab9|99999999|0Fkz:/@[`{~------------0Az|0;"
                               "1|Mar|sunny|1|2|0|0|0||22|250|3.4|01239999|--------|0000000-|--012349|x|y|z;"),
    ("2", "vigilance_champs_vides", "@-1,0|Jaune||Orange||||Rouge|||||"),
    ("9", "solaire_long", "solaire|000000000000000099;solaire|" + "9" * 40 + ";"),
    # Humidité (ADR-0047) hors de 0 à 100, déclarée inconnue, champs de trop.
    (":", "humidite_bornes", "x|2026-06-15T07:00|60|1485|18.2|0|150|x\n21,20,22,-5,101,nan,7;,,,48\n"),
    # Lecteur (ADR-0050) : nombres hors bornes, image absolue avec une espace, liste trouée.
    (";", "lecteur_bornes", "a|tv;;b\n9|x||playing|||||-1|1e99|inf|2|-|ONE|zz|https://i.example/a b"),
    # Caméras (ADR-0049) : adresse IPv6, image vide, espace, taille déjà donnée, URL complète.
    ("<", "cameras_bornes", "fd00::1\n|;A|/a b;B|/api/camera_proxy/c?width=1;C|https://x/y.jpg;D|" + "a" * 400),
    # Vidéo (ADR-0073) : « 1 » en 5e champ, autre valeur, champ de trop, image déjà de flux,
    # image avec width= (le flux l'ignore), jeton sans fin, chemin à la limite du tampon.
    ("<", "cameras_video", "http://h:8123\nA|/api/camera_proxy/a?token=t||0|1;B|/api/camera_proxy_stream/b?token=t|X||1;"
                           "C|/api/camera_proxy/c?token=t&width=960&height=540|||1|2;D|/api/camera_proxy/" + "d" * 200 + "||||1"),
    # Pièces et hors ligne (ADR-0057) : pièce vide en tête, même pièce en casse différente,
    # hors ligne sans image, horodatages illisible, négatif et trop grand, plus de 16 caméras.
    ("<", "cameras_pieces", "\nA|/a||;B|/b|Jardin|x;C||jardin|1760000000;D|/d|Jardin|-1;E|/e|É|99999999999;"
     + ";".join(f"C{i}|/c{i}|P{i % 5}" for i in range(20))),
    # Musique (ADR-0067) : rangs vides, meneur et lecteur montré absents ou négatifs, volume
    # non fini, titre avec « | », plus de huit pièces ; refs refusées (espace, schéma en
    # majuscules, trop longue), source hors bornes, page négative, plus de dix éléments.
    ("B", "musique_pieces_bornes", "A|e|j|nan|2|9|vmogstx|t|x;;B|g|p|1e99|1|-1||;"
     + ";".join(f"P{i}|e|r|{i}" for i in range(12)) + "\n1|-1|-4|suivant|avec|barres"),
    ("C", "musique_liste_bornes", "det|T|-3|1|1\nA||t|library://a b|;B||a|Library://x|;C||s|1234|;"
     + "D||o|library://podcast_episode/1|http://x/a|b;E||r|library://" + "a" * 200 + "|;"
     + ";".join(f"E{i}||t|library://track/{i}|" for i in range(12))),
    # Voitures (ADR-0076) : pourcentages, autonomie, état, puissances et durée hors bornes,
    # non finis ou illisibles ; champs de trop ; payload vide ; rang absurde.
    ("D", "voiture_bornes", "9\nX|150|-5|mi|9|-1|-2|101|1e99|7|trop"),
    ("D", "voiture_illisible", "1\nX|abc|nan|km|x|inf||unknown|"),
    ("D", "voiture_vide", "2\n||||||||"),
    # Page « Trajets » du popup Voitures (ADR-0083) : une date impossible, des nombres hors bornes ou
    # illisibles, un odomètre sans relevé, plus de sept valeurs, un payload court et un blanc.
    ("G", "trajets_date_impossible", "1\n2026-02-30|1|2|3|1;2;3;4;5;6;7|1;2;3;4;5;6;7"),
    ("G", "trajets_bornes", "2\n2028-02-27|3000001|-5|1e99|3001;-1;abc;inf;nan;1e99;4;9;9|1000000;x;;;;;5|trop"),
    ("G", "trajets_sans_releve", "1\n2026-12-29||||;;;;;;|;;;;;;"),
    ("G", "trajets_court", "2\n2026-06-10|500"),
    ("G", "trajets_blanc", "1\n  | \t||||"),
    ("D", "voiture_sans_rang", "|||"),
    # Page « État » du popup Voitures (ADR-0081), onze champs ajoutés à la fin : un payload d'avant (dix
    # champs), pressions et températures hors bornes ou illisibles, une unité inconnue, des états autres que
    # « 0 » et « 1 », puis des unités tolérées (casse, °F) et un champ de trop.
    ("D", "voiture_etat_ancien", "1\nModel Y|78|412|km|3|7200|12.4|90|95|1"),
    ("D", "voiture_etat_bornes", "2\nX|50|||2|||||1|0|-2.8|10.01|abc|torr|-101|201|°C|2|oui|-1"),
    ("D", "voiture_etat_unites", "1\nX|50|||2|||||1|290|290|290|290|KPA|-12.5|104|°F|1|0|1|trop"),
    ("D", "voiture_etat_seul", "2\n||||||||||2.9|nan|1e99||bar|1e9|"),
    # Serveur IA (ADR-0059) : nombres négatifs, non finis, hors bornes, champs de trop, un
    # second serveur ignoré.
    ("?", "serveur_ia_bornes", ";A|x||-1|-1|1e99|-2|inf|101|nan|9|-5|1e9|en trop;B|1|m|1|1|1|1|1|1|1|1|1|1"),
    # Actions (ADR-0060) : codes actifs, grisés, inconnus, vides, en double, « - » seul.
    ("?", "serveur_ia_actions", "A|1|||||||||||" + "|-decharger,reveiller,,-,redemarrer,-redemarrer,x" + ",decharger" * 40),
]


def graines_limites() -> dict[str, bytes]:
    """Nom de fichier → contenu de chaque graine de cas limite."""
    return {nom_de_fichier(sel, "limite_" + nom): (sel + payload).encode("utf-8") for sel, nom, payload in LIMITES}


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    dossier = Path(sys.argv[1])
    dossier.mkdir(parents=True, exist_ok=True)
    toutes = {**graines(), **graines_limites()}
    for nom, contenu in toutes.items():
        (dossier / nom).write_bytes(contenu)
    print(f"{len(toutes)} graine(s) dans {dossier}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
