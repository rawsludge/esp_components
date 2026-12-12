import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import (
    DEVICE_CLASS_BATTERY_CHARGING,
    DEVICE_CLASS_CONNECTIVITY,
    DEVICE_CLASS_PLUG,
    DEVICE_CLASS_RUNNING,
    ENTITY_CATEGORY_DIAGNOSTIC,
)
from esphome.types import ConfigType

from . import CONF_JK_BMS_BLE_ID, JK_BMS_BLE_CHILD_SCHEMA, jk_bms_ble_ns

DEPENDENCIES = ["jk_bms_ble"]

CONF_ONLINE_STATUS = "online_status"
BinarySensorId = jk_bms_ble_ns.enum("BinarySensorId", is_class=True)

# config key -> (C++ id, schema)
BINARY_SENSORS = {
    "charging": (
        "CHARGING",
        binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_BATTERY_CHARGING),
    ),
    "discharging": (
        "DISCHARGING",
        binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_RUNNING),
    ),
    "balancing": (
        "BALANCING",
        binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_RUNNING),
    ),
    "precharging": (
        "PRECHARGING",
        binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_RUNNING),
    ),
    "heating": (
        "HEATING",
        binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_RUNNING),
    ),
    "charger_plugged": (
        "CHARGER_PLUGGED",
        binary_sensor.binary_sensor_schema(device_class=DEVICE_CLASS_PLUG),
    ),
}

CONFIG_SCHEMA = JK_BMS_BLE_CHILD_SCHEMA.extend(
    {
        cv.Optional(key): schema
        for key, (_, schema) in BINARY_SENSORS.items()
    }
    | {
        cv.Optional(CONF_ONLINE_STATUS): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_CONNECTIVITY,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        )
    }
)


async def to_code(config: ConfigType) -> None:
    hub = await cg.get_variable(config[CONF_JK_BMS_BLE_ID])
    for key, (cpp_id, _) in BINARY_SENSORS.items():
        if conf := config.get(key):
            sens = await binary_sensor.new_binary_sensor(conf)
            cg.add(hub.set_binary_sensor(getattr(BinarySensorId, cpp_id), sens))
    if conf := config.get(CONF_ONLINE_STATUS):
        sens = await binary_sensor.new_binary_sensor(conf)
        cg.add(hub.set_online_status_binary_sensor(sens))
