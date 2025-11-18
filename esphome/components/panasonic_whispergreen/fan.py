import esphome.codegen as cg
import esphome.config_validation as cv

from esphome.components import fan
from esphome.const import CONF_ID

from . import (
    CONF_PANASONIC_WHISPERGREEN_ID,
    PanasonicWhisperGreenHub,
    panasonic_whispergreen_ns,
)

CODEOWNERS = ["@johnboiles"]

PanasonicWhisperGreenFan = panasonic_whispergreen_ns.class_(
    "PanasonicWhisperGreenFan", fan.Fan
)

CONFIG_SCHEMA = fan.fan_schema(PanasonicWhisperGreenFan).extend(
    {
        cv.GenerateID(CONF_PANASONIC_WHISPERGREEN_ID): cv.use_id(
            PanasonicWhisperGreenHub
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_PANASONIC_WHISPERGREEN_ID])
    var = cg.new_Pvariable(config[CONF_ID])
    cg.add(var.set_parent(hub))
    cg.add(hub.set_fan(var))
    await fan.register_fan(var, config)
