import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC, ICON_CHIP
from esphome.types import ConfigType

from . import CONF_JK_BMS_BLE_ID, JK_BMS_BLE_CHILD_SCHEMA

DEPENDENCIES = ["jk_bms_ble"]

CONF_ERRORS = "errors"
# Device info fields; each has a set_<key>_text_sensor() setter
DEVICE_INFO = (
    "model",
    "hardware_version",
    "software_version",
    "device_name",
    "manufacturing_date",
    "serial_number",
)

CONFIG_SCHEMA = JK_BMS_BLE_CHILD_SCHEMA.extend(
    {
        cv.Optional(key): text_sensor.text_sensor_schema(
            icon=ICON_CHIP, entity_category=ENTITY_CATEGORY_DIAGNOSTIC
        )
        for key in DEVICE_INFO
    }
    | {
        cv.Optional(CONF_ERRORS): text_sensor.text_sensor_schema(
            icon="mdi:alert-circle-outline"
        )
    }
)


async def to_code(config: ConfigType) -> None:
    hub = await cg.get_variable(config[CONF_JK_BMS_BLE_ID])
    for key in (*DEVICE_INFO, CONF_ERRORS):
        if conf := config.get(key):
            sens = await text_sensor.new_text_sensor(conf)
            cg.add(getattr(hub, f"set_{key}_text_sensor")(sens))
