"""Lecteur de l'essai du réveil : retient le volume et la sourdine que Home Assistant envoie."""

import esphome.codegen as cg
from esphome.components import media_player
import esphome.config_validation as cv

from . import HautParleur, Lecteur

CONF_HAUT_PARLEUR = "haut_parleur"

CONFIG_SCHEMA = media_player.media_player_schema(Lecteur).extend(
    {cv.Required(CONF_HAUT_PARLEUR): cv.use_id(HautParleur)}
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = await media_player.new_media_player(config)
    await cg.register_component(var, config)
    cg.add(var.set_haut_parleur(await cg.get_variable(config[CONF_HAUT_PARLEUR])))
