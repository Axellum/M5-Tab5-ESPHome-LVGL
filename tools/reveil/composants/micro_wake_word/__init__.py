"""micro_wake_word de l'essai du réveil (tools/reveil/) : celui du rendu hors tablette
(Tab5/rendu/composants/micro_wake_word), mais il ouvre et ferme le micro. Jamais dans le firmware.
"""

from esphome import automation
import esphome.codegen as cg
from esphome.components.rendu_muet import ModeleMuet, actions_muettes, conditions_fausses
from esphome.components.son_essai import CONF_MICROPHONE, SCHEMA_PRISE, MotDeReveil, cible, nouvelle_prise
import esphome.config_validation as cv
from esphome.const import CONF_ID

AUTO_LOAD = ["rendu_muet", "son_essai"]
CONF_MODELS = "models"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(MotDeReveil),
        cv.Required(CONF_MICROPHONE): SCHEMA_PRISE,
        cv.Optional(CONF_MODELS, default=[]): cv.ensure_list(
            cv.Schema({cv.GenerateID(): cv.declare_id(ModeleMuet)}, extra=cv.ALLOW_EXTRA)
        ),
    },
    extra=cv.ALLOW_EXTRA,
)

actions_muettes("micro_wake_word.enable_model", "micro_wake_word.disable_model")
conditions_fausses("micro_wake_word.model_is_enabled")
for _action in ("start", "stop"):
    automation.register_apply_action(
        f"micro_wake_word.{_action}", cible(MotDeReveil), automation.ApplyCall(f"{_action}()")
    )
automation.register_apply_condition("micro_wake_word.is_running", cible(MotDeReveil), "is_running()")


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_prise(await nouvelle_prise(config[CONF_MICROPHONE])))
    for modele in config[CONF_MODELS]:
        cg.new_Pvariable(modele[CONF_ID])
