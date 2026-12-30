# -*- coding: utf-8 -*-
"""Le réveil sonne, et une seule fois (25/12/2026, constats 2, 3 et 7 de l'audit du 24/12) :
ce que le moteur pur (tools/test_alarm_clock.cpp) ne voit pas, dans les scripts du firmware.

- Une URL de sonnerie qui ne joue rien laisse la place à la mélodie interne.
- La répétition et la sonnerie en cours survivent à un redémarrage : restaurées avant
  d'être recopiées, écrites en flash sans attendre.
- Le volume du réveil ne devient pas celui de la tablette.
- La sourdine de Home Assistant ne rend pas le réveil muet, et revient après lui.
- « Arrêter » annule une répétition en attente.
- L'annonce parlée ne coupe pas la mélodie (29/12/2026).
- La voix, juste avant ou pendant, ne lui prend pas le bus du haut-parleur (30/12/2026).
"""
import re

import pytest
import yaml
from tests.commun import REPO, BaseChargeur, lire


class _Chargeur(BaseChargeur):
    pass


_Chargeur.add_multi_constructor(
    "!", lambda chargeur, _suffixe, noeud: chargeur.construct_scalar(noeud) if isinstance(noeud, yaml.ScalarNode) else None)


@pytest.fixture(scope="module")
def alarme():
    return yaml.load(lire("Tab5", "paquets", "tab5-alarm.yaml"), Loader=_Chargeur)


def _script(alarme, nom):
    return next(s for s in alarme["script"] if s["id"] == nom)["then"]


def _cycle(alarme):
    """Les actions d'un passage de la sonnerie."""
    return _script(alarme, "tab5_alarm_ring_loop")[0]["while"]["then"]


def _si(actions):
    return [a["if"] for a in actions if "if" in a]


def _rang(actions, texte):
    rangs = [i for i, a in enumerate(actions) if texte in str(a)]
    assert rangs, f"{texte} introuvable"
    return rangs[0]


def test_une_url_muette_passe_a_la_melodie_dans_le_meme_passage(alarme):
    url, melodie = _si(_cycle(alarme))[:2]
    assert "play_media" in str(url["then"]) and "else" not in url
    assert "alarm_rtttl" in str(melodie["then"])
    # L'URL n'est plus tentée une fois muette ; la mélodie, elle, joue alors.
    assert "!id(alarm_url_muette)" in str(url["condition"])
    assert "return id(alarm_url_muette)" in str(melodie["condition"]) and "or" in melodie["condition"]


def test_l_arret_de_la_voix_ne_revient_pas_couper_la_sonnerie(alarme):
    """`tab5_voix_stop` fait renvoyer un arrêt du lecteur par HA : reçu pendant la connexion à
    l'URL, il la couperait, et une bonne adresse passerait pour muette. Le réveil coupe donc
    la voix sur la tablette seulement."""
    voix = yaml.load(lire("Tab5", "paquets", "tab5-assist.yaml"), Loader=_Chargeur)
    lances = [a["script.execute"] for a in _script(alarme, "tab5_alarm_ring_start") if "script.execute" in a]
    assert "tab5_vocal_couper" in lances and "tab5_vocal_interrupt" not in lances
    local = str(_script(voix, "tab5_vocal_couper"))
    assert "voice_assistant.stop" in local and "media_player.stop" in local and "homeassistant.event" not in local
    # Les autres interruptions préviennent toujours HA.
    interrompre = str(_script(voix, "tab5_vocal_interrupt"))
    assert "tab5_vocal_couper" in interrompre and "esphome.tab5_voix_stop" in interrompre


def test_la_melodie_ne_coupe_pas_une_annonce(alarme):
    """rtttl.stop arrête aussi le haut-parleur : jamais pendant le briefing de HA."""
    melodie = _si(_cycle(alarme))[1]["then"]
    assert not any("rtttl.stop" in a for a in melodie), "rtttl.stop sans condition"
    arret = next(s for s in _si(melodie) if "rtttl.stop" in str(s["then"]))
    assert arret["condition"] == {"and": [{"rtttl.is_playing": {"id": "alarm_rtttl"}},
                                          {"not": {"speaker.is_playing": "tab5_speaker"}}]}


def test_c_est_le_haut_parleur_qui_dit_si_l_url_joue(alarme):
    """« En annonce » est vrai aussi pour une adresse morte."""
    actions = _si(_cycle(alarme))[0]["then"]
    jouer = _rang(actions, "play_media")
    assert actions[jouer - 1]["wait_until"]["condition"] == {"speaker.is_stopped": "tab5_speaker"}
    attente = actions[jouer + 1]["wait_until"]
    assert attente["condition"] == {"speaker.is_playing": "tab5_speaker"}
    assert int(attente["timeout"].rstrip("s")) > 5, "plus que les 5 s de connexion d'audio_reader"
    verdict = actions[jouer + 2]["if"]
    assert verdict["condition"] == {"speaker.is_playing": "tab5_speaker"}
    assert "alarm_url_muette) = true" in str(verdict["else"]) and "media_player.stop" in str(verdict["else"])


def test_chaque_sonnerie_redonne_sa_chance_a_l_url(alarme):
    assert "id(alarm_url_muette) = false" in str(_script(alarme, "tab5_alarm_ring_start"))


def test_la_memoire_est_rendue_au_moteur_avant_d_etre_recopiee(alarme):
    code = _script(alarme, "tab5_alarm_memoire")[0]["lambda"]
    assert code.index("alarm_restaurer_reprise(id(alarm_reprise_nvs))") < code.index("id(alarm_reprise_nvs) = ")
    assert code.index("alarm_set_skip_floor(") < code.index("id(alarm_skip_before) = ")
    # Seul ce script écrit les deux globales : ailleurs, la copie pourrait passer la première.
    source = lire("Tab5", "paquets", "tab5-alarm.yaml")
    assert source.count("id(alarm_skip_before) =") - source.count("id(alarm_skip_before) ==") == 1
    assert source.count("id(alarm_reprise_nvs) = ") == 1


def test_la_memoire_suit_chaque_changement(alarme):
    memoire = {"script.execute": "tab5_alarm_memoire"}
    refresh = _script(alarme, "tab5_alarm_refresh")
    assert refresh[0] == memoire, "avant tout calcul"
    assert refresh.count(memoire) == 2
    # Arrêt, répétition et durée maximale finissent par le nettoyage, donc par refresh.
    nettoyage = _script(alarme, "tab5_alarm_ring_cleanup")
    assert _rang(nettoyage, "alarm_sonnerie_finie()") < _rang(nettoyage, "tab5_alarm_refresh")
    tick = next(i for i in alarme["interval"] if i["interval"] == "1s")["then"][0]["if"]
    assert "alarm_due(" in str(tick["condition"]) and memoire in tick["then"]


def test_une_sonnerie_reprise_attend_la_fin_du_demarrage(alarme):
    """on_boot pose le volume, allume l'ampli, puis relance le micro sur le même bus."""
    tick = next(i for i in alarme["interval"] if i["interval"] == "1s")["then"][0]["if"]["condition"]["lambda"]
    assert tick.index("!id(boot_complete) && millis() < 60000") < tick.index("alarm_due(")


def test_l_ecriture_en_flash_n_attend_pas(alarme):
    attente, ecrire = _script(alarme, "tab5_alarm_memoire_ecrire")
    assert attente == {"delay": "1500ms"}, "le composant globals n'enregistre qu'une fois par seconde"
    assert "global_preferences->sync()" in ecrire["lambda"]


def test_la_duree_maximale_n_attend_pas_la_fin_d_une_piste(alarme):
    """27/12/2026 : la limite n'était regardée qu'entre deux passages ; une piste de 80 s
    dépassait une limite d'une minute."""
    assert "max_ring_min" not in str(_script(alarme, "tab5_alarm_ring_loop"))
    script = next(s for s in alarme["script"] if s["id"] == "tab5_alarm_limite")
    assert script["mode"] == "restart", "chaque sonnerie repart d'une durée entière"
    attente, fin = script["then"]
    assert "g_alarm_cfg.max_ring_min * 60000UL" in attente["delay"]
    # Le chrono d'une sonnerie arrêtée ou répétée finit dans le vide.
    assert fin["if"]["condition"] == {"lambda": "return id(alarm_ringing);"}
    actions = fin["if"]["then"]
    assert {"script.stop": "tab5_alarm_ring_loop"} in actions and "rtttl.stop" in str(actions)
    assert "esphome.tab5_alarm_timeout" in str(actions)
    assert actions[-1] == {"script.execute": "tab5_alarm_ring_cleanup"}, "il coupe aussi le lecteur"
    demarrage = _script(alarme, "tab5_alarm_ring_start")
    assert _rang(demarrage, "tab5_alarm_limite") < _rang(demarrage, "tab5_alarm_ring_loop'")


def test_la_fin_d_une_reponse_vocale_n_attend_pas_sans_fin():
    """Un lecteur resté « en annonce » gardait « Stop » armé et l'écran éveillé."""
    voix = yaml.load(lire("Tab5", "paquets", "tab5-assist.yaml"), Loader=_Chargeur)
    attentes = [a["wait_until"] for a in voix["voice_assistant"]["on_end"] if "wait_until" in a]
    assert len(attentes) == 2 and all(isinstance(a, dict) and a.get("timeout") for a in attentes)
    assert int(attentes[1]["timeout"].rstrip("s")) >= 120, "une longue réponse n'est pas coupée"


def test_le_micro_ne_reprend_pas_le_bus_a_un_son_en_cours():
    """Passé les 180 s, une longue réponse ou une musique lancée à la voix joue encore : micro
    et haut-parleur partagent le bus I2S. Le micro repart quand le haut-parleur se tait."""
    voix = yaml.load(lire("Tab5", "paquets", "tab5-assist.yaml"), Loader=_Chargeur)
    joue = {"speaker.is_playing": "tab5_speaker"}
    fin = next(i for i in _si(voix["voice_assistant"]["on_end"]) if "micro_wake_word.start" in str(i["then"]))
    assert {"not": joue} in fin["condition"]["and"], "le micro repart pendant que le haut-parleur joue"
    # Un réveil parti pendant la réponse : le micro lui laisse le bus, sa fin le relancera.
    assert {"lambda": "return !id(alarm_ringing);"} in fin["condition"]["and"]
    # Muet, mais encore « en annonce » : c'est peut-être une coupure, le script tranche.
    assert {"not": {"media_player.is_announcing": None}} in fin["condition"]["and"]
    assert "tab5_micro_apres_le_son" in str(fin["else"])
    script = next(s for s in voix["script"] if s["id"] == "tab5_micro_apres_le_son")
    assert script["mode"] == "restart", "le script se relance lui-même quand le son reprend"
    relance = script["then"][-1]["if"]["else"][0]["if"]
    assert "micro_wake_word.start" in str(relance["then"])
    for garde in ("tab5_wake_word_active", "!id(alarm_ringing)", "voice_assistant.is_running"):
        assert garde in str(relance["condition"]), garde


def _micro_reprend_a(son, annonce, fin=600):
    """Déroule tab5_micro_apres_le_son seconde par seconde : à quelle seconde le micro repart,
    None s'il ne repart pas. `son` et `annonce` : ce que rendent le haut-parleur et le lecteur."""
    voix = yaml.load(lire("Tab5", "paquets", "tab5-assist.yaml"), Loader=_Chargeur)
    actions = _script(voix, "tab5_micro_apres_le_son")

    def vrai(c, t):
        [(nom, valeur)] = c.items() if isinstance(c, dict) else [(c, None)]
        if nom in ("and", "or"):
            return (all if nom == "and" else any)(vrai(x, t) for x in valeur)
        if nom == "not":
            return not vrai(valeur, t)
        # Ni réveil, ni conversation, ni mélodie écoutée, « Ok Nabu » activé, micro coupé.
        return {"speaker.is_playing": lambda: son(t), "media_player.is_announcing": lambda: annonce(t),
                "switch.is_on": lambda: True, "lambda": lambda: True, "micro_wake_word.is_running": lambda: False,
                "voice_assistant.is_running": lambda: False, "script.is_running": lambda: False}[nom]()

    t, file = 0, list(actions)
    while file:
        [(nom, valeur)] = file.pop(0).items()
        if nom == "wait_until":
            limite = t + int(valeur["timeout"].rstrip("s")) if "timeout" in valeur else fin
            while not vrai(valeur["condition"], t) and t < limite:
                t += 1
            if t >= fin:
                return None
        elif nom == "if":
            file = list(valeur["then"] if vrai(valeur["condition"], t) else valeur.get("else", [])) + file
        elif nom == "script.execute":
            assert valeur == "tab5_micro_apres_le_son"
            file = list(actions)
        else:
            assert nom == "micro_wake_word.start", nom
            return t
    return None


@pytest.mark.parametrize("silences,annonce_jusqua,attendu,cas", [
    ([(100, 999)], 100, 100, "la musique finit : le micro repart aussitôt"),
    ([(40, 50), (100, 999)], 100, 100, "10 s de coupure : il attend la vraie fin"),
    ([(20, 50), (60, 90), (120, 999)], 120, 120, "deux coupures de 30 s : chaque reprise relance l'attente"),
    ([(40, 999)], 999, 75, "lecteur coincé en annonce : 35 s après le dernier son"),
    ([(40, 999)], 60, 60, "le flux s'arrête pendant la coupure : pas plus longtemps que l'annonce"),
    ([(0, 5), (100, 999)], 100, 100, "les 180 s tombent pendant une coupure"),
])
def test_une_coupure_du_son_ne_rend_pas_le_bus_au_micro(silences, annonce_jusqua, attendu, cas):
    """28/12/2026 : 2 s sans son arrêtent le haut-parleur au milieu d'un morceau (changement de
    titre, flux coupé). Le micro prenait alors le bus I2S, et la suite restait muette."""
    assert _micro_reprend_a(lambda t: not any(a <= t < b for a, b in silences), lambda t: t < annonce_jusqua) == attendu, cas


def test_l_annonce_parlee_attend_la_fin_du_passage(alarme):
    """Demandée pendant la mélodie, elle trouvait le bus I2S repris par le micro : 3 s de silence
    (journal du 29/12/2026, « Parent bus is busy »). Ordre : mélodie, annonce, puis micro."""
    parle = str(_script(alarme, "tab5_alarm_speak"))
    assert "alarm_annonce_due" in parle and "tab5_reveil_annonce" not in parle
    cycle = _cycle(alarme)
    demande = _rang(cycle, "esphome.tab5_reveil_annonce")
    micro = next(i for i, a in enumerate(cycle) if "micro_wake_word.start" in a)
    voix = [i for i, a in enumerate(cycle) if "if" in a and "is_announcing" in str(a["if"]["condition"])]
    ecoute = next(i for i, a in enumerate(cycle) if a.get("wait_until", {}).get("timeout") == "3000ms")
    assert _rang(cycle, "alarm_rtttl).play") < demande < voix[0] < micro < ecoute < voix[1] == len(cycle) - 1
    # Une annonce qui arrive pendant l'écoute y met fin.
    assert "media_player.is_announcing" in cycle[ecoute]["wait_until"]["condition"]
    etapes = cycle[demande]["if"]["then"]
    # Une piste qui joue encore est arrêtée avant la demande : la voix aurait gardé son volume.
    due, piste, evenement, attente = etapes
    assert "alarm_annonce_due" in str(due) and "tab5_reveil_annonce" in str(evenement) and "is_announcing" in str(attente)
    assert "alarm_piste_en_cours" in str(piste["if"]["condition"]) and "media_player.stop" in piste["if"]["then"][0]
    assert etapes[-1]["wait_until"]["timeout"] == "5s", "HA muet : la sonnerie reprend"
    assert "id(alarm_annonce_due) = false" in str(_script(alarme, "tab5_alarm_ring_start"))


def test_une_voix_qui_n_arrive_pas_ne_fait_pas_taire_le_reveil(alarme):
    """« En annonce » dès l'adresse reçue, même sans un son (35 s, Internet coupé) : au plus 8 s de
    silence, puis l'annonce est arrêtée. Le micro rend le bus avant, même en train de démarrer."""
    for bloc in [a["if"]["then"] for a in _cycle(alarme) if "if" in a and "is_announcing" in str(a["if"]["condition"])]:
        assert "micro_wake_word.stop" in bloc[1]
        fin, silence = bloc[2]["wait_until"]["condition"]["or"]
        assert "is_announcing" in str(fin["not"])
        assert silence["for"]["time"] == "8s"
        annonce, muet = silence["for"]["condition"]["and"]
        assert "media_player.is_announcing" in annonce and "speaker.is_playing" in muet["not"]
        abandon = bloc[3]["if"]
        assert "speaker.is_playing" in str(abandon["condition"]["and"][1]["not"])
        assert abandon["then"][1]["media_player.stop"]["announcement"] in (True, "true")
    # Aucune attente de la boucle sans délai de garde.
    def attentes(noeud):
        if isinstance(noeud, dict):
            yield from ([noeud["wait_until"]] if "wait_until" in noeud else [])
            for v in noeud.values():
                yield from attentes(v)
        elif isinstance(noeud, list):
            for v in noeud:
                yield from attentes(v)
    assert all("timeout" in a for a in attentes(_cycle(alarme)))


def test_la_voix_ne_reste_pas_au_volume_du_debut_de_la_sonnerie(alarme):
    """30/12/2026 : elle sortait au volume laissé par la mélodie, le bas du crescendo : 50 dB sous une
    réponse ordinaire. Le banc (tools/reveil) mesure le niveau ; ici, ce qu'il ne joue pas."""
    cycle = _cycle(alarme)
    voix = [a["if"]["then"] for a in cycle if "if" in a and "is_announcing" in str(a["if"]["condition"])]
    assert len(voix) == 2
    for bloc in voix:
        regle = bloc[0]["lambda"]
        # Sur le haut-parleur : par le lecteur, il deviendrait le volume de la tablette.
        assert "id(tab5_speaker).set_volume(alarm_voice_gain(" in regle and "speaker_player" not in regle
        # Une piste de plus de 90 s joue encore : ce n'est pas une voix.
        assert "if (!id(alarm_piste_en_cours))" in regle
    assert "MEDIA_PLAYER_STATE_ANNOUNCING)\n  id(alarm_piste_en_cours) = false;" in cycle[0]["lambda"]
    assert "id(alarm_piste_en_cours) = false" in str(_script(alarme, "tab5_alarm_ring_start"))
    url = next(s["then"] for s in _si(cycle) if "media_player.play_media" in str(s["then"]))
    piste = next(s["then"] for s in _si(url) if "'timeout': '90s'" in str(s["then"]))
    assert "id(alarm_piste_en_cours) =" in piste[-1]["lambda"]
    # Chaque carte dit ce que son codec supporte : au-dessus de 75 %, celui de la 7B sature.
    for carte, course, maxi in (("carte-tab5.yaml", "96.0", "1.0"), ("carte-waveshare-7b.yaml", "127.5", "0.75")):
        texte = lire("Tab5", "paquets", carte)
        assert f'carte_volume_course_db: "{course}"' in texte and f'carte_volume_max: "{maxi}"' in texte, carte


def test_l_ampli_est_eteint_quand_la_sortie_son_s_ouvre_et_se_ferme(alarme):
    """29/12/2026 : ouvrir et fermer la sortie son s'entend, un petit clac à chaque passage.
    L'éteindre après la fermeture (premier essai) laissait le clac."""
    melodie = next(s["then"] for s in _si(_cycle(alarme)) if "alarm_rtttl).play(" in str(s["then"]))
    eteint = next(i for i, a in enumerate(melodie) if "tab5_alarm_ampli_eteindre" in str(a))
    # Une voix déjà en cours compte : la mélodie l'attend, sa dernière note vient plus tard.
    assert "id(alarm_voix_passage) =" in melodie[eteint - 1]["lambda"]
    assert "MEDIA_PLAYER_STATE_ANNOUNCING" in melodie[eteint - 1]["lambda"]
    assert melodie[eteint]["if"]["condition"] == {"not": {"speaker.is_playing": "tab5_speaker"}}
    joue, ouverte, marge, allume, si_ouverte, fin = melodie[eteint + 1:eteint + 7]
    assert "alarm_melody_passage(" in joue["lambda"]
    assert ouverte["wait_until"]["condition"] == {"speaker.is_playing": "tab5_speaker"}
    assert marge == {"delay": "100ms"} and allume == {"switch.turn_on": "speaker_enable"}
    # Sortie pas ouverte, ou voix au milieu : l'heure de la dernière note est inconnue, on n'éteint pas.
    assert si_ouverte["if"]["condition"] == {"speaker.is_playing": "tab5_speaker"}
    notes, eteindre = si_ouverte["if"]["then"]
    assert "alarm_melody_passage_notes_ms(" in notes["delay"]
    assert eteindre["if"] == {"condition": {"lambda": "return !id(alarm_voix_passage);"},
                              "then": [{"script.execute": "tab5_alarm_ampli_eteindre"}]}
    assert "rtttl.is_playing" in str(fin["wait_until"]), "éteint AVANT la fin du passage"


def test_l_ampli_est_toujours_rallume(alarme):
    """Éteint pour de bon, la tablette serait muette jusqu'au redémarrage."""
    attente, _, allume = _script(alarme, "tab5_alarm_ampli_rendre")
    assert allume == {"switch.turn_on": "speaker_enable"} and attente["wait_until"]["timeout"] == "3s"
    assert "tab5_alarm_ampli_rendre" in str(_script(alarme, "tab5_alarm_ring_cleanup"))
    limite = _script(alarme, "tab5_alarm_limite")[1]["if"]["then"]
    for actions in (_script(alarme, "tab5_alarm_stop"), _script(alarme, "tab5_alarm_snooze_now"), limite):
        assert _rang(actions, "tab5_alarm_ampli_eteindre") < _rang(actions, "rtttl.stop")
        assert actions[-1] == {"script.execute": "tab5_alarm_ring_cleanup"}
    # Une voix pendant la sonnerie s'entend, et rien ne l'éteint.
    for carte in ("tab5-hardware.yaml", "carte-waveshare-7b.yaml"):
        lecteur = lire("Tab5", "paquets", carte).split("on_announcement:")[1].split("on_idle:")[0]
        assert "alarm_ringing" in lecteur and "alarm_voix_passage" in lecteur, carte
        assert "switch.turn_on: speaker_enable" in lecteur, carte
    # Mélodie, puis Home Assistant revient : l'adresse joue ampli allumé.
    url = next(s["then"] for s in _si(_cycle(alarme)) if "media_player.play_media" in str(s["then"]))
    assert _rang(url, "'switch.turn_on': 'speaker_enable'") < _rang(url, "media_player.play_media")
    assert "media_player.is_announcing" in str(_script(alarme, "tab5_alarm_ampli_eteindre")[0]["if"]["condition"])


def test_les_globales_du_reveil():
    globales = {g["id"]: g for g in yaml.load(lire("Tab5", "paquets", "tab5-globals.yaml"), Loader=_Chargeur)["globals"]}
    assert globales["alarm_reprise_nvs"]["restore_value"] is True
    # Les réglages (number, select, datetime) lancent tab5_alarm_refresh dès leur setup(), à
    # 800 : la globale doit avoir lu la flash avant, sinon le moteur reçoit 0 et l'efface.
    for nom in ("alarm_reprise_nvs", "alarm_skip_before", "rdv_annonces_nvs"):
        assert globales[nom]["setup_priority"] > 800, nom
    assert globales["alarm_url_muette"]["restore_value"] is False


def test_un_rendez_vous_annonce_le_reste_apres_un_redemarrage(alarme):
    """27/12/2026 : HA repousse sa liste dès la reconnexion, l'annonce faite était redite."""
    globales = {g["id"]: g for g in yaml.load(lire("Tab5", "paquets", "tab5-globals.yaml"), Loader=_Chargeur)["globals"]}
    assert globales["rdv_annonces_nvs"]["restore_value"] is True
    places = re.search(r"ALARM_RDV_MAX = (\d+);", lire("Tab5", "socle", "alarm_clock.h")).group(1)
    assert globales["rdv_annonces_nvs"]["type"] == f"uint32_t[{places}]"
    memoire = str(_script(alarme, "tab5_alarm_memoire"))
    assert 0 <= memoire.find("rdv_restaurer_annonces(") < memoire.find("rdv_copier_annonces("), \
        "copier d'abord effacerait la flash"
    assert {"script.execute": "tab5_alarm_memoire"} in _script(alarme, "tab5_rdv_announce")


def test_le_volume_du_reveil_ne_devient_pas_celui_de_la_tablette(alarme):
    controles = yaml.load(lire("Tab5", "paquets", "tab5-ha-controls.yaml"), Loader=_Chargeur)
    rattrapage = [str(i) for i in controles["interval"] if "speaker_player)->volume" in str(i)]
    assert len(rattrapage) == 1 and "!id(alarm_ringing)" in rattrapage[0]
    # Juste après la sonnerie, le lecteur n'a pas encore repris l'ancien volume.
    remise = _script(alarme, "tab5_alarm_restore_volume")
    assert _rang(remise, "id(volume_push_ts) = millis()") < _rang(remise, "media_player.volume_set")


def test_la_sourdine_de_ha_ne_rend_pas_le_reveil_muet(alarme):
    """27/12/2026 : `set_volume()` ne lève pas un `media_player.volume_mute` de Home Assistant.
    Levée sur le haut-parleur, pas par un `unmute` du lecteur, qui effacerait en flash la
    sourdine voulue : un redémarrage pendant la sonnerie la perdrait."""
    lever = {"speaker.mute_off": "tab5_speaker"}
    cycle = _cycle(alarme)
    assert cycle.index(lever) < _rang(cycle, "play_media"), "à chaque passage, adresse ou mélodie"
    apercu = _script(alarme, "tab5_alarm_preview")
    leve = _rang(apercu, "speaker.mute_off")
    assert leve < _rang(apercu, "alarm_rtttl).play(")
    assert apercu[leve]["if"] == {"condition": {"not": {"speaker.is_playing": "tab5_speaker"}}, "then": [lever]}, \
        "une musique muette ne s'entend pas parce qu'on essaie une mélodie"
    remise = _si(_script(alarme, "tab5_alarm_restore_volume"))[-1]
    assert remise["condition"] == {"and": [{"media_player.is_muted": "speaker_player"},
                                           {"lambda": "return !id(alarm_ringing);"}]}
    assert remise["then"] == [{"speaker.mute_on": "tab5_speaker"}]
    # Le nettoyage baisse alarm_ringing avant, sinon la remise ne se ferait jamais.
    nettoyage = _script(alarme, "tab5_alarm_ring_cleanup")
    assert _rang(nettoyage, "'id': 'alarm_ringing'") < _rang(nettoyage, "tab5_alarm_restore_volume")


def test_repeter_un_essai_n_arme_rien(alarme):
    """28/12/2026 : « Répéter » pendant un « Tester » armait une répétition ; le vrai réveil prévu
    avant elle ne sonnait pas, et l'arrêter le supprimait."""
    repeter = _script(alarme, "tab5_alarm_snooze_now")
    [si] = _si(repeter)
    assert si["condition"] == {"lambda": "return id(alarm_ring_scheduled);"}
    assert "alarm_snooze(" in str(si["then"]) and "esphome.tab5_alarm_snooze" in str(si["then"])
    assert si["else"] == [{"homeassistant.event": {"event": "esphome.tab5_alarm_stop"}}]
    assert str(repeter).count("alarm_snooze(") == 1
    # Le nettoyage remet alarm_ring_scheduled à faux : il vient après.
    assert repeter[-1] == {"script.execute": "tab5_alarm_ring_cleanup"}


def test_arreter_annule_une_repetition_en_attente(alarme):
    """27/12/2026 : la fenêtre Réveil le promet. Pas pendant un « Tester » ni un aperçu : c'est
    eux qu'on arrête, et la répétition qui attend derrière doit rester."""
    arret = _script(alarme, "tab5_alarm_stop")
    for garde in ("!id(alarm_ringing)", "!id(tab5_alarm_preview).is_running()", "alarm_reprise() != 0"):
        assert garde in arret[0]["lambda"]
    assert arret[1] == {"script.stop": "tab5_alarm_preview"}, "après l'avoir regardé"
    assert "alarm_ring_scheduled" in str(_si(arret)[0]["condition"]) and "alarm_dismiss" in str(_si(arret)[0]["then"])


def test_aucune_heure_ne_vient_de_mktime():
    """29/12/2026 : sur la tablette, mktime() ignore le fuseau, et chaque réveil sonnait une
    heure trop tard. Il ne sert qu'à ranger une date ; une heure passe par epoch_local()."""
    trouves = {}
    for f in sorted((REPO / "Tab5").rglob("*")):
        if f.suffix not in (".cpp", ".h", ".yaml") or "tts_library" in str(f):
            continue
        lignes = [li for li in f.read_text(encoding="utf-8").splitlines()
                  if "mktime(" in li and not li.strip().startswith(("//", "#", "*"))]
        if lignes:
            trouves[f.name] = [li.strip() for li in lignes]
    assert trouves == {
        "alarm_clock.cpp": ["return mktime(&t) != static_cast<time_t>(-1);"],
        "tab5_core.cpp": ["return mktime(&out) != static_cast<time_t>(-1);"],
    }


@pytest.fixture(scope="module")
def voix():
    return yaml.load(lire("Tab5", "paquets", "tab5-assist.yaml"), Loader=_Chargeur)


def test_une_erreur_vocale_ne_prend_pas_le_bus_au_reveil(voix):
    """Le micro repartait 2 s après l'erreur sans rien regarder : un réveil parti entre-temps
    perdait son premier passage (40 s de silence)."""
    erreur = voix["voice_assistant"]["on_error"]
    assert "micro_wake_word.start" not in str(erreur)
    assert _rang(erreur, "delay") < _rang(erreur, "tab5_micro_apres_le_son")


def test_une_ecoute_en_attente_ne_s_ouvre_pas_sur_la_sonnerie(alarme, voix):
    """Les scripts qui ouvrent une écoute après une attente sont arrêtés avant la coupure,
    même s'ils l'ouvrent par un autre script (tab5_vocal_ecouter)."""
    ouvrent = {"voice_assistant.start"}
    while plus := {s["id"] for s in voix["script"] if s["id"] not in ouvrent
                   and any(repr(o) in str(s["then"]) for o in ouvrent)}:
        ouvrent |= plus
    assert "tab5_assist_toggle" in ouvrent, "le toucher du micro : la recherche ne voit plus rien"
    attendent = {s["id"] for s in voix["script"] if s["id"] in ouvrent
                 and any("delay" in a or "wait_until" in a for a in s["then"])}
    assert attendent == {"tab5_vocal_interrupt_and_listen"}
    depart = _script(alarme, "tab5_alarm_ring_start")
    for nom in attendent:
        assert depart.index({"script.stop": nom}) < depart.index({"script.execute": "tab5_vocal_couper"})


def test_la_sonnerie_rend_le_micro_que_l_assistant_oublie(alarme, voix):
    """ESPHome 2026.12.2 : arrêté pendant que le micro s'ouvre, voice_assistant garde sa prise, et
    le micro garde le bus du haut-parleur jusqu'à la durée maximale."""
    prise = voix["voice_assistant"]["microphone"]["id"]
    rendre = f"id({prise})->stop();"
    # Au départ : dans la foulée de l'arrêt de l'assistant, jamais avant lui.
    depart = _script(alarme, "tab5_alarm_ring_start")
    assert depart[depart.index({"script.execute": "tab5_vocal_couper"}) + 1] == {"lambda": rendre}
    assert "voice_assistant.stop" in str(_script(voix, "tab5_vocal_couper"))
    # À chaque passage, avant les deux chemins (adresse de Home Assistant, mélodie), et
    # seulement si l'assistant ne s'en sert pas.
    cycle = _cycle(alarme)
    passage = cycle.index({"lambda": f"if (!id(va)->is_running()) {rendre}"})
    assert passage < next(i for i, a in enumerate(cycle) if "if" in a)
    # « Stop » écoute avec une autre prise.
    assert voix["micro_wake_word"]["microphone"].get("id") != prise


def test_le_filet_du_micro_ne_coupe_pas_une_ecoute_de_melodie(alarme):
    """L'aperçu coupe le micro, puis attend 250 ms avant de jouer : le filet de 10 s, tombé dans ce
    trou, rouvrait le micro et la mélodie restait muette (banc virtuel, 30/12/2026)."""
    filet = next(i for i in alarme["interval"] if "Filet I2S" in str(i))["then"][0]["if"]
    assert "micro_wake_word.start" in str(filet["then"])
    assert {"not": {"script.is_running": "tab5_alarm_preview"}} in filet["condition"]["and"]


def test_la_fin_d_une_voix_ne_coupe_pas_une_ecoute_de_melodie(voix):
    """Même trou de 250 ms : une voix ou une conversation qui finit là rouvrait le micro. L'écoute
    le rend elle-même. Le Tab5, la 7B, et les deux relances de tab5-assist.yaml."""
    garde = {"not": {"script.is_running": "tab5_alarm_preview"}}
    for carte in ("tab5-hardware.yaml", "carte-waveshare-7b.yaml"):
        lecteurs = yaml.load(lire("Tab5", "paquets", carte), Loader=_Chargeur)["media_player"]
        fin = next(m for m in lecteurs if "on_idle" in m)["on_idle"][0]["if"]
        assert "micro_wake_word.start" in str(fin["then"])
        assert garde in fin["condition"][0]["and"], carte
    fin = next(i for i in _si(voix["voice_assistant"]["on_end"]) if "micro_wake_word.start" in str(i["then"]))
    assert garde in fin["condition"]["and"]
    assert garde in _script(voix, "tab5_micro_apres_le_son")[-1]["if"]["else"][0]["if"]["condition"]["and"]


def test_la_sonnerie_arrete_une_ecoute_de_melodie(alarme):
    """Sinon la fin de l'écoute remet le volume de la tablette et rouvre le micro en pleine sonnerie."""
    depart = _script(alarme, "tab5_alarm_ring_start")
    arret = next(i for i, a in enumerate(depart) if "tab5_alarm_preview" in str(a))
    assert depart[arret]["if"] == {"condition": {"script.is_running": "tab5_alarm_preview"},
                                   "then": [{"script.stop": "tab5_alarm_preview"}, {"rtttl.stop": {"id": "alarm_rtttl"}}]}
    assert arret < depart.index({"script.execute": "tab5_alarm_ring_loop"})
