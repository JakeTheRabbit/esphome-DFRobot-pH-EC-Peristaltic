import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import i2c
from esphome.const import (
    CONF_ID,
)

MULTI_CONF = True

DEPENDENCIES = ['i2c']

ads1115_adc_ns = cg.esphome_ns.namespace("ads1115_adc_")
ADS1115_ADC = ads1115_adc_ns.class_("ADS1115_ADC", cg.Component, i2c.I2CDevice)

CONFIG_SCHEMA = cv.Schema({
      cv.GenerateID(): cv.declare_id(ADS1115_ADC),
    }).extend(cv.COMPONENT_SCHEMA).extend(i2c.i2c_device_schema(0x48))


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await i2c.register_i2c_device(var, config)
