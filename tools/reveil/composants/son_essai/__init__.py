"""Le son de l'essai du réveil (tools/reveil/) : un haut-parleur et un lecteur sans son, mais
dont la sourdine se comporte comme celle d'ESPHome, et un micro sourd qui prend le même bus que
le haut-parleur. Jamais dans le firmware.
"""

from esphome import automation
import esphome.codegen as cg
from esphome.components import media_player
from esphome.components.rendu_muet import AssistantMuet, ReveilMuet
import esphome.config_validation as cv
from esphome.const import CONF_ID

AUTO_LOAD = ["rendu_muet"]

son_essai_ns = cg.esphome_ns.namespace("son_essai")
HautParleur = son_essai_ns.class_("HautParleur", cg.Component)
Lecteur = son_essai_ns.class_("Lecteur", media_player.MediaPlayer, cg.Component)
SourdineAction = son_essai_ns.class_("SourdineAction", automation.Action, cg.Parented.template(HautParleur))
EnMarcheCondition = son_essai_ns.class_(
    "EnMarcheCondition", automation.Condition, cg.Parented.template(HautParleur)
)
Micro = son_essai_ns.class_("Micro", cg.Component)
Prise = son_essai_ns.class_("Prise")
MotDeReveil = son_essai_ns.class_("MotDeReveil", ReveilMuet)
Assistant = son_essai_ns.class_("Assistant", AssistantMuet)

CONFIG_SCHEMA = cv.Schema({})

CONF_MICROPHONE = "microphone"
# Le `microphone:` de voice_assistant et de micro_wake_word.
SCHEMA_PRISE = cv.Schema(
    {cv.GenerateID(): cv.declare_id(Prise), cv.Required(CONF_MICROPHONE): cv.use_id(Micro)},
    extra=cv.ALLOW_EXTRA,
)


async def nouvelle_prise(config):
    return cg.new_Pvariable(config[CONF_ID], await cg.get_variable(config[CONF_MICROPHONE]))


def cible(classe):
    """La cible d'une action sans argument : `x.stop:` ou `x.stop: { id: … }`."""
    return cv.Schema({cv.GenerateID(): cv.use_id(classe)}, extra=cv.ALLOW_EXTRA)


async def to_code(config):
    pass
