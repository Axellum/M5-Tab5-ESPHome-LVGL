"""rtttl de l'essai du réveil (tools/reveil/) : une mélodie sans haut-parleur, mais qui dure,
s'arrête et se voit dans le journal. Prend la place de celle du rendu hors tablette
(Tab5/rendu/composants/rtttl), où rien ne joue jamais. Jamais dans le firmware.
"""

from esphome import automation
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

AUTO_LOAD = ["son_essai"]

rtttl_essai_ns = cg.esphome_ns.namespace("rtttl_essai")
Melodie = rtttl_essai_ns.class_("Melodie", cg.Component)
ArretAction = rtttl_essai_ns.class_("ArretAction", automation.Action, cg.Parented.template(Melodie))
JoueCondition = rtttl_essai_ns.class_("JoueCondition", automation.Condition, cg.Parented.template(Melodie))

CONFIG_SCHEMA = cv.ensure_list(
    cv.Schema({cv.GenerateID(): cv.declare_id(Melodie)}, extra=cv.ALLOW_EXTRA)
)

# `rtttl.play` n'est pas déclarée : le réveil joue par une lambda (tests/test_includes_esphome.py).
_CIBLE = automation.maybe_simple_id({cv.GenerateID(): cv.use_id(Melodie)})


async def _to_code(config, objet_id, template_arg, args):
    var = cg.new_Pvariable(objet_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var


automation.register_action("rtttl.stop", ArretAction, _CIBLE, synchronous=True)(_to_code)
automation.register_condition("rtttl.is_playing", JoueCondition, _CIBLE)(_to_code)


async def to_code(config):
    for conf in config:
        var = cg.new_Pvariable(conf[CONF_ID])
        await cg.register_component(var, conf)
