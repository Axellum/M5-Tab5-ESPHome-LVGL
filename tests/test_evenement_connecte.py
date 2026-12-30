# -*- coding: utf-8 -*-
"""esphome.tab5_connected envoyé à Home Assistant lui-même (17/10/2026).

Nuit du 16/10/2026 sur la Waveshare 7B : aux 10 redémarrages, un outil aioesphomeapi
s'abonnait aux états avant HA ; la garde `api.connected: state_subscription_only` du
démarrage se levait alors, et l'événement partait sans client abonné aux actions
(« dropped; client has not subscribed to actions (yet) ») : pas de poussée complète,
écran sans météo ni agenda jusqu'aux poussées périodiques.

Rien ne compile ces règles hors tablette : ce fichier relit le YAML et le C++.
- le démarrage et la reconnexion de HA envoient l'événement par `ha_evenement_envoyer()`
  dans un `wait_until`, plus par `homeassistant.event` derrière `api.connected` ;
- la fonction ne vise que les clients « Home Assistant » et ne dit vrai que si l'un d'eux
  a pris l'événement (abonné aux actions).
"""
import re

from tests.commun import lire, source


def test_le_demarrage_attend_que_ha_ecoute():
    racine = lire("tab5-ha-hmi.yaml")
    debut = racine.index("ha_evenement_envoyer(\"esphome.tab5_connected\")")
    bloc = racine[racine.rindex("- wait_until:", 0, debut):racine.index("boot_complete", debut)]
    assert "timeout: 30s" in bloc
    assert "id(boot_evt_connecte) = ha_evenement_envoyer(\"esphome.tab5_connected\")" in bloc
    assert "return !id(boot_evt_connecte);" in bloc and "HA injoignable au boot" in bloc
    assert "event: esphome.tab5_connected" not in racine, "plus de homeassistant.event pour lui"
    assert "- id: boot_evt_connecte" in lire("Tab5", "paquets", "tab5-globals.yaml")


def test_ha_connecte_mais_pas_pret_a_la_fin_de_l_attente():
    # 27/12/2026 : HA connecté à la 29e seconde et prêt à la 31e n'était prévenu par
    # personne (on_client_connected se tait tant que boot_complete est faux).
    racine = lire("tab5-ha-hmi.yaml")
    fin = racine.index("timeout: 30s", racine.index('ha_evenement_envoyer("esphome.tab5_connected")'))
    bloc = racine[fin:racine.index("id: boot_complete", fin)]
    assert "return !id(boot_evt_connecte) && ha_client_present();" in bloc
    assert 'id(boot_evt_connecte) = ha_evenement_envoyer("esphome.tab5_connected");' in bloc
    assert "return id(boot_evt_connecte) || !ha_client_present();" in bloc
    assert "timeout: 10s" in bloc and "delay:" not in bloc


def test_la_reconnexion_aussi():
    api = lire("Tab5", "paquets", "tab5-api-logic.yaml")
    bloc = api[api.index("on_client_connected:"):api.index("Journal des démarrages")]
    assert "client_info.find(\"Home Assistant\")" in bloc and "delay: 2s" in bloc
    assert "lambda: 'return ha_evenement_envoyer(\"esphome.tab5_connected\");'" in bloc
    assert "homeassistant.event" not in bloc and "state_subscription_only" not in bloc


def test_la_fonction_ne_vise_que_home_assistant_abonne():
    cpp = source("tab5_journal.cpp").read_text(encoding="utf-8")
    corps = cpp[cpp.index("bool ha_evenement_envoyer(const char* evenement) {"):]
    corps = corps[:corps.index("\n}\n") if "\n}\n" in corps else corps.index("\r\n}\r\n")]
    assert "if (!s_ha_synchro) return false;" in corps
    assert "if (!ha_client_present()) return false;" in corps
    present = cpp[cpp.index("bool ha_client_present() {"):cpp.index("bool ha_evenement_envoyer(const char* evenement) {")]
    assert "active_clients()" in present
    assert re.search(r'strstr\(nom, "Home Assistant"\) != nullptr', present)
    assert "api->send_homeassistant_action(evt)" in corps
    assert "client->send_homeassistant_action" not in corps
    assert "evt.is_event = true;" in corps
    h = source("tab5_journal.h").read_text(encoding="utf-8")
    assert "bool ha_evenement_envoyer(const char* evenement);" in h
    assert "void ha_client_synchro(bool synchro);" in h
    api = lire("Tab5", "paquets", "tab5-api-logic.yaml")
    bloc_conn = api[api.index("on_client_connected:"):api.index("on_client_synced:")]
    assert "ha_client_synchro(false);" in bloc_conn
    bloc_sync = api[api.index("on_client_synced:"):api.index("\n  services:")]
    assert "client_info.find(\"Home Assistant\")" in bloc_sync
    assert "ha_client_synchro(true);" in bloc_sync
