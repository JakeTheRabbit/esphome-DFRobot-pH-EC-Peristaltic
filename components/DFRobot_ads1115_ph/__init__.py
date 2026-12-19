import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import sensor, switch, text_sensor
from esphome.const import (
    CONF_ID,
    DEVICE_CLASS_VOLTAGE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    UNIT_PERCENT,
    UNIT_PH,
)

CONF_CHANNEL = "channel"
CONF_CALIBRATION_MODE = "calibration_mode"
CONF_ACID_VOLTAGE = "acid_voltage"
CONF_NEUTRALE_VOLTAGE = "neutral_voltage"
CONF_ALKALINE_VOLTAGE = "alkaline_voltage"
CONF_ACID_BUFFER = "acid_buffer"
CONF_NEUTRAL_BUFFER = "neutral_buffer"
CONF_ALKALINE_BUFFER = "alkaline_buffer"
CONF_TEMPERATURE = "temperature"
CONF_TEMPERATURE_SENSOR = "temperature_sensor"
CONF_CALIBRATION_TEMPERATURE = "calibration_temperature"
CONF_TEMPERATURE_COMPENSATION = "temperature_compensation"
CONF_SAMPLES = "samples"
CONF_PH_SENSOR = "ph_sensor"
CONF_RAW_VOLTAGE_SENSOR = "raw_voltage_sensor"
CONF_SLOPE_SENSOR = "slope_sensor"
CONF_STATUS_SENSOR = "status_sensor"
CONF_ADS1115_ID = "id_ads1115"
MULTI_CONF = True

DEPENDENCIES = ['esp32']
AUTO_LOAD = ["sensor", "switch", "text_sensor"]

dfrobot_ads1115_ns = cg.esphome_ns.namespace("dfrobot_ads1115_ph_")
DFRobotADS1115PH = dfrobot_ads1115_ns.class_("DFRobotADS1115PH", cg.PollingComponent)
DIGITAL_SWITCH = dfrobot_ads1115_ns.class_("DigitalSwitch", switch.Switch, cg.Component)
CalibrateAction = dfrobot_ads1115_ns.class_("CalibrateAction", automation.Action, cg.Parented.template(DFRobotADS1115PH))
ResetCalibrationAction = dfrobot_ads1115_ns.class_("ResetCalibrationAction", automation.Action, cg.Parented.template(DFRobotADS1115PH))

ads1115_adc_ns = cg.esphome_ns.namespace("ads1115_adc_")
ADS1115_ADC = ads1115_adc_ns.class_("ADS1115_ADC", cg.Component)


def _validate_buffers(config):
    if not config[CONF_ACID_BUFFER] < config[CONF_NEUTRAL_BUFFER] < config[CONF_ALKALINE_BUFFER]:
        raise cv.Invalid("Buffers must satisfy acid_buffer < neutral_buffer < alkaline_buffer")
    return config


CONFIG_SCHEMA = cv.All(cv.Schema({
      cv.GenerateID(): cv.declare_id(DFRobotADS1115PH),
      cv.GenerateID(CONF_ADS1115_ID): cv.use_id(ADS1115_ADC),
      cv.Required(CONF_CHANNEL): cv.int_range(min=0, max=3),
      # Fallback voltages (mV), used for any point not yet calibrated from Home Assistant.
      # Defaults are DFRobot's nominal V2 board values.
      cv.Optional(CONF_ACID_VOLTAGE, default=2032.44): cv.float_,
      cv.Optional(CONF_NEUTRALE_VOLTAGE, default=1500.0): cv.float_,
      cv.Optional(CONF_ALKALINE_VOLTAGE): cv.float_,
      cv.Optional(CONF_ACID_BUFFER, default=4.0): cv.float_range(min=0, max=14),
      cv.Optional(CONF_NEUTRAL_BUFFER, default=7.0): cv.float_range(min=0, max=14),
      cv.Optional(CONF_ALKALINE_BUFFER, default=10.0): cv.float_range(min=0, max=14),
      cv.Optional(CONF_TEMPERATURE, default=25.0): cv.float_,
      cv.Optional(CONF_TEMPERATURE_SENSOR): cv.use_id(sensor.Sensor),
      cv.Optional(CONF_CALIBRATION_TEMPERATURE, default=25.0): cv.float_,
      cv.Optional(CONF_TEMPERATURE_COMPENSATION, default=False): cv.boolean,
      cv.Optional(CONF_SAMPLES, default=5): cv.int_range(min=1, max=15),
      cv.Required(CONF_PH_SENSOR): sensor.sensor_schema(
                unit_of_measurement=UNIT_PH,
                accuracy_decimals=2,
                state_class=STATE_CLASS_MEASUREMENT,
        ),
      cv.Optional(CONF_RAW_VOLTAGE_SENSOR): sensor.sensor_schema(
                unit_of_measurement="mV",
                accuracy_decimals=1,
                device_class=DEVICE_CLASS_VOLTAGE,
                state_class=STATE_CLASS_MEASUREMENT,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
      cv.Optional(CONF_SLOPE_SENSOR): sensor.sensor_schema(
                unit_of_measurement=UNIT_PERCENT,
                accuracy_decimals=1,
                state_class=STATE_CLASS_MEASUREMENT,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
                icon="mdi:slope-downhill",
        ),
      cv.Optional(CONF_STATUS_SENSOR): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
                icon="mdi:information-outline",
        ),
      cv.Optional(CONF_CALIBRATION_MODE): switch.switch_schema(DIGITAL_SWITCH).extend(cv.COMPONENT_SCHEMA),
    }).extend(cv.polling_component_schema("5s")), _validate_buffers)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    ads1115 = await cg.get_variable(config[CONF_ADS1115_ID])
    cg.add(var.set_ads1115(ads1115))

    cg.add(var.set_ph_sensor(await sensor.new_sensor(config[CONF_PH_SENSOR])))
    if CONF_RAW_VOLTAGE_SENSOR in config:
        cg.add(var.set_raw_voltage_sensor(await sensor.new_sensor(config[CONF_RAW_VOLTAGE_SENSOR])))
    if CONF_SLOPE_SENSOR in config:
        cg.add(var.set_slope_sensor(await sensor.new_sensor(config[CONF_SLOPE_SENSOR])))
    if CONF_STATUS_SENSOR in config:
        cg.add(var.set_status_sensor(await text_sensor.new_text_sensor(config[CONF_STATUS_SENSOR])))
    if CONF_CALIBRATION_MODE in config:
        cg.add(var.set_calibration_mode_switch(await switch.new_switch(config[CONF_CALIBRATION_MODE])))
    if CONF_TEMPERATURE_SENSOR in config:
        cg.add(var.set_temperature_sensor(await cg.get_variable(config[CONF_TEMPERATURE_SENSOR])))

    cg.add(var.set_channel(config[CONF_CHANNEL]))
    cg.add(var.set_temperature(config[CONF_TEMPERATURE]))
    cg.add(var.set_calibration_temperature(config[CONF_CALIBRATION_TEMPERATURE]))
    cg.add(var.set_temperature_compensation(config[CONF_TEMPERATURE_COMPENSATION]))
    cg.add(var.set_samples(config[CONF_SAMPLES]))
    cg.add(var.set_cal_acidVoltage(config[CONF_ACID_VOLTAGE]))
    cg.add(var.set_cal_neutralVoltage(config[CONF_NEUTRALE_VOLTAGE]))
    if CONF_ALKALINE_VOLTAGE in config:
        cg.add(var.set_cal_alkalineVoltage(config[CONF_ALKALINE_VOLTAGE]))
    cg.add(var.set_buffers(config[CONF_ACID_BUFFER], config[CONF_NEUTRAL_BUFFER], config[CONF_ALKALINE_BUFFER]))


ACTION_SCHEMA = automation.maybe_simple_id({cv.GenerateID(): cv.use_id(DFRobotADS1115PH)})


def _register_calibrate(name, point):
    @automation.register_action(f"DFRobot_ads1115_ph.{name}", CalibrateAction, ACTION_SCHEMA, synchronous=True)
    async def _to_code(config, action_id, template_arg, args):
        var = cg.new_Pvariable(action_id, template_arg, point)
        await cg.register_parented(var, config[CONF_ID])
        return var


_register_calibrate("calibrate_acid", 0)
_register_calibrate("calibrate_neutral", 1)
_register_calibrate("calibrate_alkaline", 2)


@automation.register_action("DFRobot_ads1115_ph.reset_calibration", ResetCalibrationAction, ACTION_SCHEMA, synchronous=True)
async def reset_calibration_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var
