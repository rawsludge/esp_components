import esphome.codegen as cg
from esphome.components import ble_client
import esphome.config_validation as cv
from esphome.const import CONF_ID
from esphome.types import ConfigType

CODEOWNERS = ["@rawsludge"]
DEPENDENCIES = ["ble_client"]
MULTI_CONF = True

CONF_JK_BMS_BLE_ID = "jk_bms_ble_id"

jk_bms_ble_ns = cg.esphome_ns.namespace("jk_bms_ble")
JkBmsBle = jk_bms_ble_ns.class_(
    "JkBmsBle", ble_client.BLEClientNode, cg.PollingComponent
)

JK_BMS_BLE_CHILD_SCHEMA = cv.Schema(
    {cv.GenerateID(CONF_JK_BMS_BLE_ID): cv.use_id(JkBmsBle)}
)

CONFIG_SCHEMA = (
    cv.Schema({cv.GenerateID(): cv.declare_id(JkBmsBle)})
    .extend(ble_client.BLE_CLIENT_SCHEMA)
    .extend(cv.polling_component_schema("5s"))
)


async def to_code(config: ConfigType) -> None:
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await ble_client.register_ble_node(var, config)
