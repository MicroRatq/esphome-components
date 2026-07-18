import esphome.codegen as cg
from esphome import pins
from esphome.components import climate, sensor
import esphome.config_validation as cv
from esphome.const import CONF_PIN, CONF_SENSOR


hisense_ac_ns = cg.global_ns.namespace("")
HisenseAC = hisense_ac_ns.class_("HisenseAC", climate.Climate, cg.Component)


CONFIG_SCHEMA = climate.climate_schema(HisenseAC).extend(
        {
            cv.Optional(CONF_SENSOR): cv.use_id(sensor.Sensor),
            cv.Required(CONF_PIN): pins.gpio_output_pin_schema,
        }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    cg.add_global(cg.RawStatement('#include "esphome/components/hisense_ac/hisense_ac.h"'), prepend=True)
    var = await climate.new_climate(config)
    await cg.register_component(var, config)

    pin = await cg.gpio_pin_expression(config[CONF_PIN])
    cg.add(var.set_ir_pin(pin))

    if CONF_SENSOR in config:
        sens = await cg.get_variable(config[CONF_SENSOR])
        cg.add(var.set_sensor(sens))
