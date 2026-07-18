import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import esp32_ble_tracker, text_sensor
from esphome.const import CONF_BINDKEY, CONF_ID, CONF_MAC_ADDRESS

from .sensor import MiScaleS400

DEPENDENCIES = ["esp32_ble_tracker"]

CONF_SEX = "sex"
CONF_AGE = "age"
CONF_HEIGHT = "height"
CONF_BODY_TYPE = "body_type"

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(MiScaleS400),
            cv.Required(CONF_MAC_ADDRESS): cv.mac_address,
            cv.Required(CONF_BINDKEY): cv.bind_key,
            cv.Optional(CONF_SEX): cv.enum({"male": 0, "female": 1}, lower=True),
            cv.Optional(CONF_AGE): cv.int_range(min=1, max=120),
            cv.Optional(CONF_HEIGHT): cv.int_range(min=80, max=250),
            cv.Optional(CONF_BODY_TYPE): text_sensor.text_sensor_schema(
                icon="mdi:human-male-height",
            ),
        }
    )
    .extend(esp32_ble_tracker.ESP_BLE_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await esp32_ble_tracker.register_ble_device(var, config)

    cg.add(var.set_address(config[CONF_MAC_ADDRESS].as_hex))
    cg.add(var.set_bindkey(config[CONF_BINDKEY]))
    if CONF_SEX in config:
        cg.add(var.set_sex(config[CONF_SEX]))
    if CONF_AGE in config:
        cg.add(var.set_age(config[CONF_AGE]))
    if CONF_HEIGHT in config:
        cg.add(var.set_height(config[CONF_HEIGHT]))

    if CONF_BODY_TYPE in config:
        sens = await text_sensor.new_text_sensor(config[CONF_BODY_TYPE])
        cg.add(var.set_body_type_sensor(sens))
