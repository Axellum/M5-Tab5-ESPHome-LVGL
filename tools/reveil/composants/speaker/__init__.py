"""speaker de l'essai du réveil (tools/reveil/) : comme celui du rendu hors tablette
(Tab5/rendu/composants/speaker), rien ne joue, mais la sourdine est une vraie
(composants/son_essai). Jamais dans le firmware.
"""

from esphome import automation
import esphome.codegen as cg
from esphome.components.rendu_muet import actions_muettes, conditions_fausses
from esphome.components.son_essai import HautParleur, SourdineAction
import esphome.config_validation as cv
from esphome.const import CONF_ID

AUTO_LOAD = ["rendu_muet", "son_essai"]
IS_PLATFORM_COMPONENT = True

actions_muettes("speaker.play", "speaker.stop", "speaker.finish", "speaker.volume_set")
conditions_fausses("speaker.is_playing", "speaker.is_stopped")

_CIBLE = automation.maybe_simple_id({cv.GenerateID(): cv.use_id(HautParleur)})


def _sourdine(etat: bool):
    async def _to_code(config, objet_id, template_arg, args):
        var = cg.new_Pvariable(objet_id, template_arg, etat)
        await cg.register_parented(var, config[CONF_ID])
        return var

    return _to_code


for _nom, _etat in (("speaker.mute_on", True), ("speaker.mute_off", False)):
    automation.register_action(_nom, SourdineAction, _CIBLE, synchronous=True)(_sourdine(_etat))


async def to_code(config):
    pass
