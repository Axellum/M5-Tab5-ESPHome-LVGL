"""microphone de l'essai du réveil (tools/reveil/) : celui du rendu hors tablette
(Tab5/rendu/composants/microphone), mais `is_capturing` dit vrai. Jamais dans le firmware.
"""

from esphome import automation
from esphome.components.rendu_muet import actions_muettes, conditions_fausses
from esphome.components.son_essai import Micro
import esphome.config_validation as cv
from esphome.const import CONF_ID

AUTO_LOAD = ["rendu_muet", "son_essai"]
IS_PLATFORM_COMPONENT = True

actions_muettes("microphone.capture", "microphone.stop_capture", "microphone.mute", "microphone.unmute")
conditions_fausses("microphone.is_muted")
automation.register_apply_condition(
    "microphone.is_capturing", automation.maybe_simple_id({cv.GenerateID(CONF_ID): cv.use_id(Micro)}), "is_running()"
)


async def to_code(config):
    pass
