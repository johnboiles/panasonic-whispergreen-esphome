import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import DEVICE_CLASS_POWER, STATE_CLASS_MEASUREMENT, UNIT_WATT

from . import CONF_PANASONIC_WHISPERGREEN_ID, PanasonicWhisperGreenHub

CODEOWNERS = ["@johnboiles"]

CONF_POWER_MULTIPLIER = "power_multiplier"
CONF_POWER_OFFSET = "power_offset"

CONFIG_SCHEMA = sensor.sensor_schema(
    unit_of_measurement=UNIT_WATT,
    accuracy_decimals=0,
    device_class=DEVICE_CLASS_POWER,
    state_class=STATE_CLASS_MEASUREMENT,
).extend(
    {
        cv.GenerateID(CONF_PANASONIC_WHISPERGREEN_ID): cv.use_id(
            PanasonicWhisperGreenHub
        ),
        cv.Optional(CONF_POWER_MULTIPLIER, default=0.04): cv.float_,
        cv.Optional(CONF_POWER_OFFSET, default=0.0): cv.float_,
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_PANASONIC_WHISPERGREEN_ID])
    sens = await sensor.new_sensor(config)
    cg.add(hub.set_power_sensor(sens))
    cg.add(hub.set_power_multiplier(config[CONF_POWER_MULTIPLIER]))
    cg.add(hub.set_power_offset(config[CONF_POWER_OFFSET]))

