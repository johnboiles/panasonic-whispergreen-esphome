import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import light
from esphome.const import CONF_OUTPUT_ID

from . import (
    CONF_PANASONIC_WHISPERGREEN_ID,
    PanasonicWhisperGreenHub,
    panasonic_whispergreen_ns,
)

CODEOWNERS = ["@johnboiles"]

PanasonicWhisperGreenLight = panasonic_whispergreen_ns.class_(
    "PanasonicWhisperGreenLight", light.LightOutput
)

CONFIG_SCHEMA = light.light_schema(
    PanasonicWhisperGreenLight, light.LightType.BINARY
).extend(
    {
        cv.GenerateID(CONF_PANASONIC_WHISPERGREEN_ID): cv.use_id(
            PanasonicWhisperGreenHub
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_PANASONIC_WHISPERGREEN_ID])
    var = cg.new_Pvariable(config[CONF_OUTPUT_ID])
    cg.add(var.set_parent(hub))
    cg.add(hub.set_light(var))
    await light.register_light(var, config)

