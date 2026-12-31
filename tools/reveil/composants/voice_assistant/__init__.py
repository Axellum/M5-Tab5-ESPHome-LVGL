"""voice_assistant de l'essai du réveil (tools/reveil/) : celui du rendu hors tablette
(Tab5/rendu/composants/voice_assistant), mais il ouvre et ferme le micro comme le vrai, défaut
compris, et son `on_error` se déclenche. Jamais dans le firmware.
"""

from esphome import automation
import esphome.codegen as cg
from esphome.components.rendu_muet import actions_muettes, conditions_fausses
from esphome.components.son_essai import CONF_MICROPHONE, SCHEMA_PRISE, Assistant, cible, nouvelle_prise
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_ON_ERROR

AUTO_LOAD = ["rendu_muet", "son_essai"]

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(Assistant),
        cv.Required(CONF_MICROPHONE): SCHEMA_PRISE,
        cv.Required(CONF_ON_ERROR): automation.validate_automation(single=True),
    },
    extra=cv.ALLOW_EXTRA,
)

actions_muettes("voice_assistant.start_continuous")
conditions_fausses("voice_assistant.connected")
for _action in ("start", "stop"):
    automation.register_apply_action(
        f"voice_assistant.{_action}", cible(Assistant), automation.ApplyCall(f"request_{_action}()")
    )
automation.register_apply_condition("voice_assistant.is_running", cible(Assistant), "is_running()")


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_prise(await nouvelle_prise(config[CONF_MICROPHONE])))
    await automation.build_automation(
        var.get_error_trigger(), [(cg.std_string, "code"), (cg.std_string, "message")], config[CONF_ON_ERROR]
    )
