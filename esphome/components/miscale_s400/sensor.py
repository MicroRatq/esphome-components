import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import esp32_ble_tracker, sensor
from esphome.const import (
    CONF_ID,
    CONF_MAC_ADDRESS,
    CONF_BINDKEY,
    DEVICE_CLASS_SIGNAL_STRENGTH,
    DEVICE_CLASS_WEIGHT,
    ENTITY_CATEGORY_DIAGNOSTIC,
    ICON_ACCOUNT,
    ICON_COUNTER,
    ICON_HEART_PULSE,
    ICON_SCALE_BATHROOM,
    ICON_TIMELAPSE,
    STATE_CLASS_MEASUREMENT,
    UNIT_DECIBEL_MILLIWATT,
    UNIT_EMPTY,
    UNIT_KILOGRAM,
    UNIT_OHM,
    UNIT_PERCENT,
)

DEPENDENCIES = ["esp32_ble_tracker"]

CONF_AGE = "age"
CONF_HEIGHT = "height"
CONF_SEX = "sex"
CONF_SHOE_WEIGHT = "shoe_weight"
CONF_WEIGHT_RAW = "weight_raw"
CONF_HEART_RATE = "heart_rate"
CONF_HEART_RATE_RAW = "heart_rate_raw"
CONF_IMPEDANCE = "impedance"
CONF_IMPEDANCE_RAW = "impedance_raw"
CONF_PROFILE_ID = "profile_id"
CONF_DEVICE_TIMESTAMP = "device_timestamp"
CONF_RSSI = "rssi"
CONF_BMI = "bmi"
CONF_IDEAL_WEIGHT = "ideal_weight"
CONF_FAT_PERCENTAGE = "fat_percentage"
CONF_WATER_PERCENTAGE = "water_percentage"
CONF_PROTEIN_PERCENTAGE = "protein_percentage"
CONF_MUSCLE_MASS = "muscle_mass"
CONF_BONE_MASS = "bone_mass"
CONF_BMR = "bmr"
CONF_METABOLIC_AGE = "metabolic_age"
CONF_VISCERAL_FAT = "visceral_fat"
miscale_s400_ns = cg.esphome_ns.namespace("miscale_s400")
MiScaleS400 = miscale_s400_ns.class_(
    "MiScaleS400", cg.Component, esp32_ble_tracker.ESPBTDeviceListener
)
Sex = miscale_s400_ns.enum("Sex")
SEX_OPTIONS = {"male": Sex.MALE, "female": Sex.FEMALE}

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(MiScaleS400),
            cv.Required(CONF_MAC_ADDRESS): cv.mac_address,
            cv.Required(CONF_BINDKEY): cv.bind_key,
            cv.Optional(CONF_SEX): cv.enum(SEX_OPTIONS, lower=True),
            cv.Optional(CONF_AGE): cv.int_range(min=1, max=120),
            cv.Optional(CONF_HEIGHT): cv.int_range(min=80, max=250),
            cv.Optional(CONF_SHOE_WEIGHT): sensor.sensor_schema(
                unit_of_measurement=UNIT_KILOGRAM,
                icon=ICON_SCALE_BATHROOM,
                accuracy_decimals=2,
                device_class=DEVICE_CLASS_WEIGHT,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_WEIGHT_RAW): sensor.sensor_schema(
                unit_of_measurement=UNIT_EMPTY,
                icon=ICON_COUNTER,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_HEART_RATE): sensor.sensor_schema(
                unit_of_measurement="bpm",
                icon=ICON_HEART_PULSE,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_HEART_RATE_RAW): sensor.sensor_schema(
                unit_of_measurement=UNIT_EMPTY,
                icon=ICON_COUNTER,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_IMPEDANCE): sensor.sensor_schema(
                unit_of_measurement=UNIT_OHM,
                icon="mdi:waveform",
                accuracy_decimals=1,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_IMPEDANCE_RAW): sensor.sensor_schema(
                unit_of_measurement=UNIT_EMPTY,
                icon=ICON_COUNTER,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_PROFILE_ID): sensor.sensor_schema(
                unit_of_measurement=UNIT_EMPTY,
                icon=ICON_ACCOUNT,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_DEVICE_TIMESTAMP): sensor.sensor_schema(
                unit_of_measurement=UNIT_EMPTY,
                icon=ICON_TIMELAPSE,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_RSSI): sensor.sensor_schema(
                unit_of_measurement=UNIT_DECIBEL_MILLIWATT,
                accuracy_decimals=0,
                device_class=DEVICE_CLASS_SIGNAL_STRENGTH,
                state_class=STATE_CLASS_MEASUREMENT,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_BMI): sensor.sensor_schema(
                unit_of_measurement=UNIT_EMPTY,
                icon="mdi:human",
                accuracy_decimals=1,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_IDEAL_WEIGHT): sensor.sensor_schema(
                unit_of_measurement=UNIT_KILOGRAM,
                icon=ICON_SCALE_BATHROOM,
                accuracy_decimals=2,
                device_class=DEVICE_CLASS_WEIGHT,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_FAT_PERCENTAGE): sensor.sensor_schema(
                unit_of_measurement=UNIT_PERCENT,
                icon="mdi:water-percent",
                accuracy_decimals=1,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_WATER_PERCENTAGE): sensor.sensor_schema(
                unit_of_measurement=UNIT_PERCENT,
                icon="mdi:cup-water",
                accuracy_decimals=1,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_PROTEIN_PERCENTAGE): sensor.sensor_schema(
                unit_of_measurement=UNIT_PERCENT,
                icon="mdi:food-steak",
                accuracy_decimals=1,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_MUSCLE_MASS): sensor.sensor_schema(
                unit_of_measurement=UNIT_KILOGRAM,
                icon="mdi:arm-flex",
                accuracy_decimals=2,
                device_class=DEVICE_CLASS_WEIGHT,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_BONE_MASS): sensor.sensor_schema(
                unit_of_measurement=UNIT_KILOGRAM,
                icon="mdi:bone",
                accuracy_decimals=2,
                device_class=DEVICE_CLASS_WEIGHT,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_BMR): sensor.sensor_schema(
                unit_of_measurement="kcal",
                icon="mdi:fire",
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_METABOLIC_AGE): sensor.sensor_schema(
                unit_of_measurement="yr",
                icon="mdi:calendar-account",
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_VISCERAL_FAT): sensor.sensor_schema(
                unit_of_measurement=UNIT_EMPTY,
                icon="mdi:chart-bell-curve",
                accuracy_decimals=2,
                state_class=STATE_CLASS_MEASUREMENT,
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

    if CONF_SHOE_WEIGHT in config:
        sens = await sensor.new_sensor(config[CONF_SHOE_WEIGHT])
        cg.add(var.set_shoe_weight_sensor(sens))
    if CONF_WEIGHT_RAW in config:
        sens = await sensor.new_sensor(config[CONF_WEIGHT_RAW])
        cg.add(var.set_weight_raw_sensor(sens))
    if CONF_HEART_RATE in config:
        sens = await sensor.new_sensor(config[CONF_HEART_RATE])
        cg.add(var.set_heart_rate_sensor(sens))
    if CONF_HEART_RATE_RAW in config:
        sens = await sensor.new_sensor(config[CONF_HEART_RATE_RAW])
        cg.add(var.set_heart_rate_raw_sensor(sens))
    if CONF_IMPEDANCE in config:
        sens = await sensor.new_sensor(config[CONF_IMPEDANCE])
        cg.add(var.set_impedance_sensor(sens))
    if CONF_IMPEDANCE_RAW in config:
        sens = await sensor.new_sensor(config[CONF_IMPEDANCE_RAW])
        cg.add(var.set_impedance_raw_sensor(sens))
    if CONF_PROFILE_ID in config:
        sens = await sensor.new_sensor(config[CONF_PROFILE_ID])
        cg.add(var.set_profile_id_sensor(sens))
    if CONF_DEVICE_TIMESTAMP in config:
        sens = await sensor.new_sensor(config[CONF_DEVICE_TIMESTAMP])
        cg.add(var.set_device_timestamp_sensor(sens))
    if CONF_RSSI in config:
        sens = await sensor.new_sensor(config[CONF_RSSI])
        cg.add(var.set_rssi_sensor(sens))
    if CONF_BMI in config:
        sens = await sensor.new_sensor(config[CONF_BMI])
        cg.add(var.set_bmi_sensor(sens))
    if CONF_IDEAL_WEIGHT in config:
        sens = await sensor.new_sensor(config[CONF_IDEAL_WEIGHT])
        cg.add(var.set_ideal_weight_sensor(sens))
    if CONF_FAT_PERCENTAGE in config:
        sens = await sensor.new_sensor(config[CONF_FAT_PERCENTAGE])
        cg.add(var.set_fat_percentage_sensor(sens))
    if CONF_WATER_PERCENTAGE in config:
        sens = await sensor.new_sensor(config[CONF_WATER_PERCENTAGE])
        cg.add(var.set_water_percentage_sensor(sens))
    if CONF_PROTEIN_PERCENTAGE in config:
        sens = await sensor.new_sensor(config[CONF_PROTEIN_PERCENTAGE])
        cg.add(var.set_protein_percentage_sensor(sens))
    if CONF_MUSCLE_MASS in config:
        sens = await sensor.new_sensor(config[CONF_MUSCLE_MASS])
        cg.add(var.set_muscle_mass_sensor(sens))
    if CONF_BONE_MASS in config:
        sens = await sensor.new_sensor(config[CONF_BONE_MASS])
        cg.add(var.set_bone_mass_sensor(sens))
    if CONF_BMR in config:
        sens = await sensor.new_sensor(config[CONF_BMR])
        cg.add(var.set_bmr_sensor(sens))
    if CONF_METABOLIC_AGE in config:
        sens = await sensor.new_sensor(config[CONF_METABOLIC_AGE])
        cg.add(var.set_metabolic_age_sensor(sens))
    if CONF_VISCERAL_FAT in config:
        sens = await sensor.new_sensor(config[CONF_VISCERAL_FAT])
        cg.add(var.set_visceral_fat_sensor(sens))
