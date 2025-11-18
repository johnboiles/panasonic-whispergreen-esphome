from __future__ import annotations

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import uart
from esphome.const import CONF_ID

CODEOWNERS = ["@johnboiles"]

DEPENDENCIES = ["uart"]
AUTO_LOAD = ["fan", "light", "binary_sensor", "sensor"]

CONF_PANASONIC_WHISPERGREEN_ID = "panasonic_whispergreen_id"

panasonic_whispergreen_ns = cg.esphome_ns.namespace("panasonic_whispergreen")
PanasonicWhisperGreenHub = panasonic_whispergreen_ns.class_(
    "PanasonicWhisperGreenHub", cg.Component, uart.UARTDevice
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_ID): cv.declare_id(PanasonicWhisperGreenHub),
    }
).extend(uart.UART_DEVICE_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    cg.add_define("USE_FAN")
    cg.add_define("USE_LIGHT")
    cg.add_define("USE_BINARY_SENSOR")
    cg.add_define("USE_SENSOR")
