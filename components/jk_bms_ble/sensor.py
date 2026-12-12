import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import (
    DEVICE_CLASS_BATTERY,
    DEVICE_CLASS_CURRENT,
    DEVICE_CLASS_DURATION,
    DEVICE_CLASS_POWER,
    DEVICE_CLASS_TEMPERATURE,
    DEVICE_CLASS_VOLTAGE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    ICON_COUNTER,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_AMPERE,
    UNIT_CELSIUS,
    UNIT_EMPTY,
    UNIT_OHM,
    UNIT_PERCENT,
    UNIT_SECOND,
    UNIT_VOLT,
    UNIT_WATT,
)
from esphome.types import ConfigType

from . import CONF_JK_BMS_BLE_ID, JK_BMS_BLE_CHILD_SCHEMA, jk_bms_ble_ns

DEPENDENCIES = ["jk_bms_ble"]

MAX_CELLS = 32
UNIT_AMPERE_HOURS = "Ah"

SensorId = jk_bms_ble_ns.enum("SensorId", is_class=True)


def _schema(unit, accuracy, device_class=cv.UNDEFINED, state_class=STATE_CLASS_MEASUREMENT, **kwargs):
    return sensor.sensor_schema(
        unit_of_measurement=unit,
        accuracy_decimals=accuracy,
        device_class=device_class,
        state_class=state_class,
        **kwargs,
    )


_VOLTAGE = _schema(UNIT_VOLT, 3, DEVICE_CLASS_VOLTAGE)
_CURRENT = _schema(UNIT_AMPERE, 3, DEVICE_CLASS_CURRENT)
_POWER = _schema(UNIT_WATT, 1, DEVICE_CLASS_POWER)
_TEMPERATURE = _schema(UNIT_CELSIUS, 1, DEVICE_CLASS_TEMPERATURE)
_CAPACITY = _schema(UNIT_AMPERE_HOURS, 3, icon="mdi:battery-50")
_CELL_NUMBER = _schema(UNIT_EMPTY, 0, icon="mdi:numeric")

# config key -> (C++ id, schema)
SENSORS = {
    "total_voltage": ("TOTAL_VOLTAGE", _VOLTAGE),
    "current": ("CURRENT", _CURRENT),
    "power": ("POWER", _POWER),
    "charging_power": ("CHARGING_POWER", _POWER),
    "discharging_power": ("DISCHARGING_POWER", _POWER),
    "state_of_charge": ("STATE_OF_CHARGE", _schema(UNIT_PERCENT, 0, DEVICE_CLASS_BATTERY)),
    "state_of_health": ("STATE_OF_HEALTH", _schema(UNIT_PERCENT, 0, icon="mdi:heart-pulse")),
    "capacity_remaining": ("CAPACITY_REMAINING", _CAPACITY),
    "full_charge_capacity": ("FULL_CHARGE_CAPACITY", _CAPACITY),
    "charging_cycles": (
        "CHARGING_CYCLES",
        _schema(UNIT_EMPTY, 0, state_class=STATE_CLASS_TOTAL_INCREASING, icon=ICON_COUNTER),
    ),
    "total_charging_cycle_capacity": (
        "TOTAL_CHARGING_CYCLE_CAPACITY",
        _schema(UNIT_AMPERE_HOURS, 3, state_class=STATE_CLASS_TOTAL_INCREASING, icon=ICON_COUNTER),
    ),
    "total_runtime": (
        "TOTAL_RUNTIME",
        _schema(
            UNIT_SECOND,
            0,
            DEVICE_CLASS_DURATION,
            STATE_CLASS_TOTAL_INCREASING,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    ),
    "min_cell_voltage": ("MIN_CELL_VOLTAGE", _VOLTAGE),
    "max_cell_voltage": ("MAX_CELL_VOLTAGE", _VOLTAGE),
    "min_voltage_cell": ("MIN_VOLTAGE_CELL", _CELL_NUMBER),
    "max_voltage_cell": ("MAX_VOLTAGE_CELL", _CELL_NUMBER),
    "delta_cell_voltage": ("DELTA_CELL_VOLTAGE", _VOLTAGE),
    "average_cell_voltage": ("AVERAGE_CELL_VOLTAGE", _VOLTAGE),
    "mosfet_temperature": ("MOSFET_TEMPERATURE", _TEMPERATURE),
    "temperature_1": ("TEMPERATURE_1", _TEMPERATURE),
    "temperature_2": ("TEMPERATURE_2", _TEMPERATURE),
    "temperature_3": ("TEMPERATURE_3", _TEMPERATURE),
    "temperature_4": ("TEMPERATURE_4", _TEMPERATURE),
    "temperature_5": ("TEMPERATURE_5", _TEMPERATURE),
    "balancing_current": ("BALANCING_CURRENT", _CURRENT),
    "heating_current": ("HEATING_CURRENT", _CURRENT),
}
_CELL_RESISTANCE = _schema(UNIT_OHM, 3, icon="mdi:omega")


def _cell_key(kind: str, index: int) -> str:
    return f"cell_{kind}_{index}"


CONFIG_SCHEMA = JK_BMS_BLE_CHILD_SCHEMA.extend(
    {cv.Optional(key): schema for key, (_, schema) in SENSORS.items()}
    | {
        cv.Optional(_cell_key(kind, i)): schema
        for kind, schema in (("voltage", _VOLTAGE), ("resistance", _CELL_RESISTANCE))
        for i in range(1, MAX_CELLS + 1)
    }
)


async def to_code(config: ConfigType) -> None:
    hub = await cg.get_variable(config[CONF_JK_BMS_BLE_ID])
    for key, (cpp_id, _) in SENSORS.items():
        if conf := config.get(key):
            sens = await sensor.new_sensor(conf)
            cg.add(hub.set_sensor(getattr(SensorId, cpp_id), sens))
    for i in range(1, MAX_CELLS + 1):
        if conf := config.get(_cell_key("voltage", i)):
            cg.add(hub.set_cell_voltage_sensor(i - 1, await sensor.new_sensor(conf)))
        if conf := config.get(_cell_key("resistance", i)):
            cg.add(hub.set_cell_resistance_sensor(i - 1, await sensor.new_sensor(conf)))
