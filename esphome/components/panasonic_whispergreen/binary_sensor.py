import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor

from . import (
    CONF_PANASONIC_WHISPERGREEN_ID,
    PanasonicWhisperGreenHub,
    panasonic_whispergreen_ns,
)

CODEOWNERS = ["@johnboiles"]

PanasonicWhisperGreenPresence = panasonic_whispergreen_ns.class_(
    "PanasonicWhisperGreenPresence", binary_sensor.BinarySensor, cg.Component
)

CONFIG_SCHEMA = binary_sensor.binary_sensor_schema(PanasonicWhisperGreenPresence).extend(
    cv.COMPONENT_SCHEMA
).extend(
    {
        cv.GenerateID(CONF_PANASONIC_WHISPERGREEN_ID): cv.use_id(
            PanasonicWhisperGreenHub
        ),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_PANASONIC_WHISPERGREEN_ID])
    var = await binary_sensor.new_binary_sensor(config)
    await cg.register_component(var, config)
    cg.add(hub.set_presence_sensor(var))

