# -*- coding: utf-8 -*-
"""Essai des fuites de mémoire (tools/sanitizers/fuites.py) : son jugement sur des mesures
réelles du 27/12/2026, son compteur, et la tâche GitHub qui le lance avec son témoin."""
import shutil
import struct
import subprocess
import sys

import demo_pusher
import fuites
import pytest
from tests.commun import lire

# (blocs, octets) après chaque tour, tablette saine : « donnees » bouge sans pente, « cameras » et
# « themes » font une marche isolée.
SAINES = {
    "donnees": [(18349, 6867592), (18349, 6867656), (18353, 6867592), (18350, 6867872), (18346, 6867712),
                (18352, 6867952), (18348, 6867792), (18354, 6868032)],
    "themes": [(25137, 7314824), (25137, 7314824), (25137, 7314840), (25137, 7314840), (25139, 7314920),
               (25139, 7314888)],
    "cameras": [(25149, 10433176), (25150, 11470000), (25150, 11466424), (25150, 11466440), (25150, 11466440),
                (25150, 11466440)],
}


@pytest.mark.parametrize("nom", SAINES)
def test_une_tablette_saine_ne_fuit_pas(nom):
    assert not fuites.fuit(SAINES[nom])


@pytest.mark.parametrize("nom", SAINES)
@pytest.mark.parametrize("blocs, octets", [(3, 72), (0, 400)])
def test_une_petite_fuite_a_chaque_tour_se_voit(nom, blocs, octets):
    """Trois petits blocs par tour, ou une liste qui grandit sans bloc de plus."""
    assert fuites.fuit([(b + k * blocs, o + k * octets) for k, (b, o) in enumerate(SAINES[nom])])


def test_un_seul_bloc_par_tour_se_voit_quand_rien_ne_bouge():
    assert fuites.fuit([(24732 + k, 7293136 + 24 * k) for k in range(fuites.TOURS)])


def _resultat(fuite=False, erreur=None):
    return {"parcours": "ecrans", "mesures": [(1, 1), (1, 1)], "erreur": erreur, "fuite": fuite}


def test_verdict():
    sain, perce, casse = _resultat(), _resultat(fuite=True), _resultat(erreur="la tablette s'est arrêtée")
    assert fuites.reussi([sain, sain], temoin=False)
    assert not fuites.reussi([sain, perce], temoin=False)
    # Le témoin : un seul parcours aveugle suffit à échouer.
    assert fuites.reussi([perce, perce], temoin=True)
    assert not fuites.reussi([perce, sain], temoin=True)
    for temoin in (False, True):   # rien de joué, ou mal joué, n'est jamais vert
        assert not fuites.reussi([], temoin)
        assert not fuites.reussi([casse], temoin)
    assert "ÉCHEC : la tablette" in fuites.resume([casse], False) and "FUITE" in fuites.resume([perce], False)


def test_le_calendrier_pousse_des_mois_du_contrat():
    contrat = demo_pusher.lire_contrat()
    for service in ("tab5_maj_calendrier_mois", "tab5_maj_zones", "tab5_maj_cameras"):
        assert service in contrat
    assert 2030 + fuites.CHAUFFE + 2 * fuites.TOURS <= 2100, "le firmware refuse les années après 2100"
    assert demo_pusher.ecart_de_contrat(contrat["tab5_maj_cameras"], dict(fuites.CAMERAS_DONNEES.donnees)) is None


PROGRAMME = r"""
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    void *garde[10];
    for (int i = 0; i < 10; i++) garde[i] = malloc(100);
    for (int i = 0; i < 1000; i++) {              /* tout ceci est rendu */
        char *p = calloc(3, 7);
        p = realloc(p, 5000);
        free(p);
        void *q = NULL;
        if (posix_memalign(&q, 64, 256) != 0) return 2;
        free(q);
        free(aligned_alloc(64, 128));
    }
    long lu[2];
    FILE *f = fopen(argv[1], "rb");
    if (f == NULL) return 3;
    setvbuf(f, NULL, _IONBF, 0);
    if (fread(lu, sizeof lu, 1, f) != 1) return 4;
    printf("%ld %ld\n", lu[0], lu[1]);
    return garde[argc] == NULL;
}
"""


@pytest.mark.skipif(not sys.platform.startswith("linux") or shutil.which("gcc") is None, reason="gcc et Linux")
def test_le_compteur_compte_juste(tmp_path):
    """Dix blocs gardés et 3000 rendus : dix de plus, pas un autre ; avec le témoin, un sur cent fuit."""
    source, programme, bib = tmp_path / "p.c", tmp_path / "p", tmp_path / "compteur.so"
    source.write_text(PROGRAMME, encoding="utf-8")
    subprocess.run(["gcc", "-O0", str(source), "-o", str(programme)], check=True)
    subprocess.run(["gcc", "-shared", "-fPIC", "-O2", "-Wall", "-Werror", str(fuites.COMPTEUR), "-o", str(bib)],
                   check=True)

    def compte(temoin="0"):
        partage = tmp_path / f"compteur-{temoin}"
        partage.write_bytes(struct.pack("ll", 0, 0))
        r = subprocess.run([str(programme), str(partage)], capture_output=True, text=True, check=True,
                           env={"LD_PRELOAD": str(bib), "TAB5_COMPTEUR": str(partage), "TAB5_FUITE_TEMOIN": temoin})
        return tuple(map(int, r.stdout.split()))

    blocs, octets = compte()
    assert 10 <= blocs <= 14, "dix blocs gardés, plus ceux de la libc (fopen)"
    assert 1000 <= octets < 4000
    assert compte("100")[0] >= blocs + 30


def test_la_tache_lance_le_temoin_puis_l_essai():
    wf = lire(".github", "workflows", "sanitizers.yml")
    job = wf.split("\n  fuites:\n", 1)[1].split("\n  fuzz-parseurs:\n", 1)[0]
    lancements = [ligne for ligne in job.splitlines() if "tools/sanitizers/fuites.py" in ligne]
    assert len(lancements) == 2 and lancements[0].endswith("--temoin") and "--temoin" not in lancements[1]
    assert "continue-on-error" not in job
    assert "esphome compile tab5-rendu-host.yaml" in job, "compté sans sanitizer : ASan remplace malloc"


def test_l_essai_se_presente_comme_home_assistant():
    """Le firmware ne traite une connexion que si le client porte ce nom : sous un autre, le parcours
    « connexions » ne rejouait rien de notre code et restait vert avec une fuite."""
    garde = 'client_info.find("Home Assistant")'
    assert garde in lire("Tab5", "paquets", "tab5-api-logic.yaml")
    assert "Home Assistant" in fuites.CLIENT_HA
