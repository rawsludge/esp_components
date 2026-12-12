# jk_bms_ble

ESPHome component that reads a JK BMS over Bluetooth Low Energy and publishes the data to Home Assistant.

The component only reads from the BMS. It never changes BMS settings.

## Supported devices

- JK BMS models that use the JK02 BLE protocol (firmware 6.x and newer).
- The frame layout is picked from the firmware version the BMS reports:
  - **11.x and newer:** 32-cell layout (`JK02_32S`).
  - **Older firmwares:** 24-cell layout (`JK02_24S`).
- Verified on a JK-B1A8S20P (hardware 19H, firmware 19.34).
- Old units that use the JK04 protocol (for example JK-B5A24S, firmware 8.x) are not supported. The component logs an error for them and publishes nothing, instead of publishing wrong values.

## Requirements

- An ESP32 with Bluetooth. ESP32-S3 and ESP32-C3 also work. ESP8266 has no BLE and is not supported.
- The BMS's MAC address.
- The ESP32 within good BLE range of the BMS. Below about -90 dBm the connection keeps dropping.

### Finding the MAC address

Use any of these:

- The JK BMS app, which shows the address in the device list.
- A BLE scanner app such as nRF Connect. Look for a device that advertises service `FFE0`.
- A temporary `esp32_ble_tracker` config with `logger` at `DEBUG` level, which logs every BLE device it sees.

## Installation

Add the component to your YAML as an external component:

```yaml
external_components:
  - source: github://rawsludge/esp_components
    components: [jk_bms_ble]
```

## Configuration

Minimal example:

```yaml
esp32:
  board: esp32dev
  framework:
    type: esp-idf

esp32_ble_tracker:

ble_client:
  - mac_address: "C8:47:80:00:00:00"  # your BMS
    id: jk_client

jk_bms_ble:
  - ble_client_id: jk_client
    id: bms0
    update_interval: 5s

sensor:
  - platform: jk_bms_ble
    total_voltage:
      name: "Battery voltage"
    current:
      name: "Battery current"
    state_of_charge:
      name: "Battery SOC"
    cell_voltage_1:
      name: "Cell 1 voltage"

binary_sensor:
  - platform: jk_bms_ble
    online_status:
      name: "BMS online"

text_sensor:
  - platform: jk_bms_ble
    errors:
      name: "BMS errors"
```

[`tests/jk_bms_ble/example.yaml`](../../tests/jk_bms_ble/example.yaml) is a complete example that enables every entity.

### Hub options (`jk_bms_ble:`)

| Option | Default | Description |
|---|---|---|
| `ble_client_id` | required | ID of the `ble_client` that connects to the BMS. |
| `id` | auto | ID of this BMS. Set it if you have more than one BMS. |
| `update_interval` | `5s` | How often values are published to Home Assistant. |

The BMS sends a new frame about every second. The component publishes only the newest one on each update, so `update_interval` controls how much data goes to Home Assistant.

If you have more than one BMS, add one `ble_client` and one `jk_bms_ble` entry for each BMS. Then set `jk_bms_ble_id` on each sensor platform to pick the BMS it reads from.

Every entity accepts the usual ESPHome options (`name`, `id`, `filters`, `internal`, and so on).

### Sensors (`sensor:` platform `jk_bms_ble`)

| Key | Unit | Description |
|---|---|---|
| `total_voltage` | V | Pack voltage |
| `current` | A | Pack current. Positive while charging, negative while discharging. |
| `power` | W | Pack power. Positive while charging, negative while discharging. |
| `charging_power` | W | Power while charging, otherwise 0 |
| `discharging_power` | W | Power while discharging, otherwise 0 |
| `state_of_charge` | % | SOC |
| `state_of_health` | % | SOH |
| `capacity_remaining` | Ah | Remaining capacity |
| `full_charge_capacity` | Ah | Capacity of a full pack |
| `charging_cycles` | | Number of charging cycles |
| `total_charging_cycle_capacity` | Ah | Total charged capacity over the battery's life |
| `total_runtime` | s | Time the BMS has been running |
| `min_cell_voltage` / `max_cell_voltage` | V | Lowest and highest cell voltage |
| `min_voltage_cell` / `max_voltage_cell` | | Number of the cell with the lowest and highest voltage |
| `delta_cell_voltage` | V | Highest minus lowest cell voltage |
| `average_cell_voltage` | V | Average of the connected cells |
| `mosfet_temperature` | °C | MOSFET temperature |
| `temperature_1` … `temperature_5` | °C | Temperature probes. Probes 3 to 5 exist only on 32-cell firmwares. A probe that is not connected reports unknown. |
| `balancing_current` | A | Balancer current |
| `heating_current` | A | Heater current |
| `cell_voltage_1` … `cell_voltage_32` | V | Voltage of each cell |
| `cell_resistance_1` … `cell_resistance_32` | Ω | Internal resistance of each cell |

Only add the cell sensors your pack has. For example, a 4S pack needs `cell_voltage_1` to `cell_voltage_4`.

### Binary sensors (`binary_sensor:` platform `jk_bms_ble`)

| Key | Description |
|---|---|
| `charging` | The charging MOSFET is on |
| `discharging` | The discharging MOSFET is on |
| `balancing` | The balancer is active |
| `precharging` | Precharge is active |
| `heating` | The heater is on |
| `charger_plugged` | A charger is detected. Reported only by 32-cell firmwares. |
| `online_status` | On while the BMS is connected and sending data |

### Text sensors (`text_sensor:` platform `jk_bms_ble`)

| Key | Description |
|---|---|
| `errors` | Active alarms separated by `;`, for example `Cell undervoltage;Charge overtemperature`. Empty when there are none. |
| `model` | Model name, for example `JK-B1A8S20P` |
| `hardware_version` | Hardware version |
| `software_version` | Firmware version |
| `device_name` | Name set in the JK app |
| `manufacturing_date` | Manufacturing date as `YYYYMMDD` |
| `serial_number` | Serial number |

The device info fields are read once, after each connection.

## Behaviour

- When the BLE connection drops, the numeric sensors become unknown and `online_status` turns off. The other binary sensors and the text sensors keep their last value. `ble_client` reconnects automatically.
- If the BMS stays connected but stops sending data, the component asks for data again on the next update and turns `online_status` off until data arrives.
- Frames with a bad checksum are dropped and logged as a warning.

## Troubleshooting

Set `logger: level: DEBUG` and look for `jk_bms_ble` lines in the log.

| Log message | Cause |
|---|---|
| `No characteristic 0xFFE1 in service 0xFFE0` | The MAC address belongs to a different device. |
| `register_for_notify failed` | The BMS refused notifications. Power cycle the BMS. Close the JK phone app too: the BMS accepts only one BLE connection at a time. |
| `Cell info frame layout not recognised` | The firmware uses an unsupported layout, probably JK04. |
| `Frame with invalid CRC dropped`, happening often | The BLE signal is weak. Move the ESP32 closer to the BMS. |

## Not supported

- Changing BMS settings, and switches for charging, discharging or balancing.
- Reading the BMS settings (protection thresholds) and its event log.
- The JK04 protocol.

For any of these, see [syssi/esphome-jk-bms](https://github.com/syssi/esphome-jk-bms).

## Development

The protocol code is in [`jk_bms_ble_protocol.h`](jk_bms_ble_protocol.h). It does not depend on ESP-IDF or ESPHome, so it can be tested on a desktop computer. The tests use real BLE captures:

```sh
clang++ -std=c++17 -fsanitize=address,undefined -I components/jk_bms_ble \
  tests/jk_bms_ble/test_protocol.cpp -o /tmp/jk_test && /tmp/jk_test tests/jk_bms_ble
```
