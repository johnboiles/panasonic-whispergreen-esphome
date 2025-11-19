import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import DEVICE_CLASS_POWER, STATE_CLASS_MEASUREMENT, UNIT_WATT

from . import CONF_PANASONIC_WHISPERGREEN_ID, PanasonicWhisperGreenHub

CODEOWNERS = ["@johnboiles"]

CONF_POWER_MULTIPLIER = "power_multiplier"
CONF_POWER_OFFSET = "power_offset"
CONF_KIND = "kind"

KIND_POWER = "power"
KIND_SPEED = "speed"

POWER_SCHEMA = sensor.sensor_schema(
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
        cv.Optional(CONF_KIND, default=KIND_POWER): cv.one_of(KIND_POWER, lower=True),
    }
)

SPEED_SCHEMA = sensor.sensor_schema(
    unit_of_measurement="",
    accuracy_decimals=0,
).extend(
    {
        cv.GenerateID(CONF_PANASONIC_WHISPERGREEN_ID): cv.use_id(
            PanasonicWhisperGreenHub
        ),
        cv.Optional(CONF_KIND, default=KIND_SPEED): cv.one_of(KIND_SPEED, lower=True),
    }
)

CONFIG_SCHEMA = cv.Any(SPEED_SCHEMA, POWER_SCHEMA)


async def to_code(config):
    kind = config.get(CONF_KIND, KIND_POWER)
    hub = await cg.get_variable(config[CONF_PANASONIC_WHISPERGREEN_ID])
    sens = await sensor.new_sensor(config)
    if kind == KIND_SPEED:
        cg.add(hub.set_speed_sensor(sens))
    else:
        cg.add(hub.set_power_sensor(sens))
        cg.add(hub.set_power_multiplier(config[CONF_POWER_MULTIPLIER]))
        cg.add(hub.set_power_offset(config[CONF_POWER_OFFSET]))

