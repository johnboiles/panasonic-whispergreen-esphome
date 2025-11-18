import esphome.codegen as cg
import esphome.config_validation as cv

from esphome.components import fan, uart
from esphome.const import CONF_ID

CODEOWNERS = ["@johnboiles"]

panasonic_ns = cg.esphome_ns.namespace("panasonic_whispergreen")
PanasonicWhisperGreenFan = panasonic_ns.class_(
    "PanasonicWhisperGreenFan", fan.Fan, cg.Component, uart.UARTDevice
)

CONFIG_SCHEMA = fan.fan_schema(PanasonicWhisperGreenFan).extend(
    uart.UART_DEVICE_SCHEMA
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await fan.register_fan(var, config)
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)


