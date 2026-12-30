# -*- coding: utf-8 -*-
"""L'essai du réveil (tools/reveil/essai_reveil.py) reste branché et vise les bons boutons.

L'essai lui-même demande une compilation de la tablette virtuelle : il tourne dans la tâche
`reveil` d'esphome-tab5.yml, pas ici."""
import re

import yaml
from tests.commun import REPO, lire

import essai_reveil as essai


def _tache():
    wf = yaml.safe_load(lire(".github", "workflows", "esphome-tab5.yml"))
    return wf["jobs"]


def test_la_ci_compile_et_lance_l_essai():
    taches = _tache()
    commandes = "\n".join(e.get("run", "") for e in taches["reveil"]["steps"])
    assert "essai_reveil.py --preparer" in commandes and "esphome compile tab5-reveil.yaml" in commandes
    # Tous les scénarios, et le code de l'essai malgré le `tee`.
    assert re.search(r'essai_reveil\.py --programme "\$prog" --resultats \S+ \| tee', commandes)
    assert "--seulement" not in commandes and 'exit "$code"' in commandes
    assert not any(e.get("continue-on-error") for e in [taches["reveil"], *taches["reveil"]["steps"]])
    filtre = next(e for e in taches["changes"]["steps"] if e.get("id") == "filter")["with"]["filters"]
    assert {"Tab5/**", "tab5-rendu-host.yaml", "tools/reveil/**"} <= set(yaml.safe_load(filtre)["reveil"])


def test_les_scenarios_demandes_sont_la():
    assert {"a-l-heure", "arreter", "repeter", "minuit", "repeter-a-minuit", "redemarrer-avant", "redemarrer-pendant",
            "redemarrer-repetition", "redemarrer-arrete", "coupure-a-l-heure", "sourdine-de-ha",
            "arreter-une-repetition", "tester-pendant-une-repetition", "arreter-un-apercu",
            "repeter-un-essai", "ecoute-juste-avant", "ecoute-coupee-pendant", "toucher-juste-avant",
            "erreur-juste-avant"} <= set(essai.SCENARIOS)
    assert set(essai.DEFAUTS_CONNUS) <= set(essai.SCENARIOS)


def test_les_rendez_vous_sont_essayes_a_l_ecart_du_firmware():
    assert {"rendez-vous-ensemble", "rendez-vous-redemarrage"} <= set(essai.SCENARIOS)
    assert f"constexpr int RDV_ECART_S = {essai.ECART_RDV_S};" in lire("Tab5", "socle", "alarm_clock.h")


def test_les_boutons_touches_sont_ceux_de_la_fenetre():
    fenetre = lire("Tab5", "ui_components", "alarm_ring_overlay.yaml")
    for bouton, point in (("btn_alarm_ring_stop", essai.ARRETER), ("btn_alarm_ring_snooze", essai.REPETER)):
        x, y = re.search(rf"id: {bouton}\n\s+align: CENTER\n\s+x: (-?\d+)\n\s+y: (-?\d+)", fenetre).groups()
        assert point == (1280 // 2 + int(x), 720 // 2 + int(y)), bouton


def test_la_melodie_de_l_essai_ne_part_jamais_dans_le_firmware():
    assert "tools/reveil" not in lire("tab5-ha-hmi.yaml") and "tools/reveil" not in lire("tab5-rendu-host.yaml")
    assert (REPO / "tools" / "reveil" / "composants" / "rtttl" / "rtttl_essai.h").is_file()
