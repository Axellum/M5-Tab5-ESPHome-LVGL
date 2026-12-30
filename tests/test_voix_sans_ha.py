# -*- coding: utf-8 -*-
"""La voix quand Home Assistant manque (27/12/2026, tab5-assist.yaml).

- Home Assistant coupé en pleine conversation : ESPHome ne déclenche ni `on_end` ni
  `on_error`, seulement `on_client_disconnected`. Sans rangement, `va_stop_armed` reste levé
  et l'extinction auto de l'écran ne joue plus.
- « Okay Nabu » ou un tap sur le micro sans Home Assistant : l'écran le dit.

Ici, la table de décision en vrai C++ et le câblage du YAML seulement : le rendu hors tablette
remplace voice_assistant par un bouchon, ces tests ne rejouent pas une coupure."""
import re
import shutil
import subprocess

import pytest
import yaml
from tests.commun import ChargeurBalisesBrutes, lire

ASSIST = yaml.load(lire("Tab5", "paquets", "tab5-assist.yaml"), Loader=ChargeurBalisesBrutes)


def _script(nom):
    return next(s for s in ASSIST["script"] if s["id"] == nom)["then"]


def _texte(actions):
    return yaml.safe_dump(actions, allow_unicode=True, width=10**6)


def test_decision_du_mot_de_reveil(tmp_path):
    """WakeWord::decide() extraite de tab5_assist.{h,cpp} et compilée telle quelle."""
    gpp = shutil.which("g++")
    if gpp is None:
        pytest.skip("g++ absent (le job python de la CI l'a)")
    blocs = [re.search(r"^namespace WakeWord \{.*?^\}  // namespace WakeWord$",
                       lire("Tab5", "ecran", f).replace("\r\n", "\n"), re.S | re.M).group(0)
             for f in ("tab5_assist.h", "tab5_assist.cpp")]
    source = "#include <cstdint>\n#include <cstdio>\n" + "\n".join(blocs) + """
int main() {
    // réveil sonne, « Stop », volet, réponse en cours, audio, mot actif, HA là
    const bool cas[][7] = {
        {0, 0, 0, 0, 0, 1, 1}, {0, 0, 0, 0, 0, 1, 0}, {0, 0, 0, 0, 1, 1, 0}, {0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 1}, {0, 1, 0, 0, 0, 1, 0}, {0, 1, 1, 0, 0, 1, 0}, {0, 0, 0, 1, 1, 1, 0},
        {1, 0, 0, 0, 0, 1, 0}};
    for (const auto& c : cas) {
        WakeWord::Inputs in{};
        in.alarm_ringing = c[0]; in.is_stop = c[1]; in.volet_en_mouvement = c[2]; in.va_stop_armed = c[3];
        in.audio_busy = c[4]; in.wake_word_enabled = c[5]; in.api_connected = c[6];
        std::puts(WakeWord::action_name(WakeWord::decide(in)));
    }
}
"""
    (tmp_path / "t.cpp").write_text(source, encoding="utf-8")
    subprocess.run([gpp, "-std=c++17", "-Wall", "-Wextra", "-o", str(tmp_path / "t"), str(tmp_path / "t.cpp")], check=True)
    sortie = subprocess.run([str(tmp_path / "t")], check=True, capture_output=True, text=True).stdout.split()
    assert sortie == ["START_PIPELINE", "SANS_HA", "SANS_HA", "IGNORE_INACTIVE", "IGNORE_INACTIVE",
                      "IGNORE_STOP", "VOLET_STOP", "INTERRUPT_LISTEN", "ALARM_STOP"]


def test_coupure_en_pleine_conversation_rangee():
    coupure = ASSIST["voice_assistant"]["on_client_disconnected"][0]["if"]
    assert "id(va_stop_armed)" in _texte(coupure["condition"]) and "is_running()" in _texte(coupure["condition"]), \
        "une coupure au repos ne montre rien"
    assert "tab5_vocal_ha_coupe" in _texte(coupure["then"])
    range_ = _script("tab5_vocal_ha_coupe")
    assert range_[-2] == {"script.execute": "tab5_vocal_disarm_stop"}, "va_stop_armed baissé dans tous les cas"
    # « Ok Nabu » revient par le script qui laisse le bus I2S au son en cours et au réveil.
    assert range_[-1] == {"script.execute": "tab5_micro_apres_le_son"}
    for nom in ("tab5_vocal_ha_coupe", "tab5_vocal_sans_ha", "tab5_vocal_ecouter"):
        assert "micro_wake_word.start" not in _texte(_script(nom)), nom
    question = range_[0]["if"]
    assert "(assist_attend_reponse() || !id(va_stop_armed))" in question["condition"]["lambda"]
    assert "!= media_player::MediaPlayerState::MEDIA_PLAYER_STATE_ANNOUNCING" in question["condition"]["lambda"]
    assert question["then"] == [{"script.execute": "tab5_vocal_sans_ha"}], "question sans réponse : l'écran le dit"
    assert "tab5_vocal_sans_ha" not in _texte(question["else"]), "réponse en cours : elle finit"
    attentes = re.findall(r"wait_until:", _texte(range_))
    assert len(attentes) == len(re.findall(r"timeout:", _texte(range_))) == 3, "aucune attente sans borne"
    # Une conversation neuve n'est pas rangée par la coupure d'avant.
    armer = _script("tab5_vocal_arm_stop")[0]["if"]
    assert armer["else"][:2] == [{"script.stop": "tab5_vocal_ha_coupe"}, {"script.stop": "tab5_vocal_sans_ha"}]
    # Une étape annoncée après la coupure (defer d'ESPHome) n'arme rien : elle range.
    assert armer["condition"]["lambda"] == "return id(va)->get_api_connection() == nullptr;"
    assert armer["then"] == [{"script.execute": "tab5_vocal_ha_coupe"}]
    for etape in ("on_listening", "on_stt_end", "on_tts_start"):
        assert ASSIST["voice_assistant"][etape][-1] == {"script.execute": "tab5_vocal_arm_stop"}, etape


def test_sans_home_assistant_l_ecran_le_dit():
    dire = _script("tab5_vocal_sans_ha")[0]["lambda"]
    assert 'tr("Home Assistant ne répond pas")' in dire
    assert "tab5_show_vocal_response" in dire and "assist_sans_ha_ui(" in dire
    # Le mot de réveil et le doigt : un départ de l'écoute regarde toujours si HA est là.
    branche = next(b["if"]["then"] for b in _script("tab5_wake_word_dispatch")
                   if "WakeWord::SANS_HA" in str(b["if"]["condition"]))
    assert branche == [{"script.execute": "tab5_vocal_sans_ha"}]
    for nom in ("tab5_assist_toggle", "tab5_vocal_interrupt_and_listen"):
        t = _texte(_script(nom))
        assert "tab5_vocal_ecouter" in t and "voice_assistant.start" not in t, nom
    assert "get_api_connection() != nullptr" in _texte(_script("tab5_vocal_ecouter"))
    reveil = _texte(ASSIST["micro_wake_word"]["on_wake_word_detected"])
    assert re.search(r"in\.api_connected\s*=\s*id\(va\)->get_api_connection\(\) != nullptr;", reveil), \
        "la connexion de l'assistant : ni un journal ESPHome ouvert, ni Home Assistant revenu ailleurs"


def test_message_efface_au_retour():
    assert "assist_ha_revenu_ui(" in _texte(ASSIST["voice_assistant"]["on_client_connected"])
