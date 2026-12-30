"""Le son de l'essai du réveil (tools/reveil/) : un haut-parleur et un lecteur sans son, mais
dont la sourdine se comporte comme celle d'ESPHome. Jamais dans le firmware.
"""

from esphome import automation
import esphome.codegen as cg
from esphome.components import media_player
import esphome.config_validation as cv

son_essai_ns = cg.esphome_ns.namespace("son_essai")
HautParleur = son_essai_ns.class_("HautParleur", cg.Component)
Lecteur = son_essai_ns.class_("Lecteur", media_player.MediaPlayer, cg.Component)
SourdineAction = son_essai_ns.class_("SourdineAction", automation.Action, cg.Parented.template(HautParleur))
EnMarcheCondition = son_essai_ns.class_(
    "EnMarcheCondition", automation.Condition, cg.Parented.template(HautParleur)
)

CONFIG_SCHEMA = cv.Schema({})


async def to_code(config):
    pass
