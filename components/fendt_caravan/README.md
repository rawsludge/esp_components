# fendt_caravan

ESPHome component for Fendt caravans with the Bluetooth control panel (the panel the Fendt app talks to). It connects to the panel over Bluetooth LE and exposes the caravan's systems to Home Assistant: temperatures, fresh water level, leisure battery, Alde heating, fridge and lights. Most entities can also be controlled.

## Requirements

- An ESP32 board (any variant with Bluetooth LE). ESP8266 is not supported.
- The ESP-IDF framework is recommended.
- A recent ESPHome `dev` build. The component uses recent codegen helpers (`cg.slot_counter`) that a release-channel ESPHome may not have yet.
- Two addresses:
  - `mac_address`: the Bluetooth address of the caravan's panel.
  - `bt_id`: a fixed identifier in MAC address format that the panel expects in the session handshake. It is a static value, not something the component can discover, and it must always be set: the panel drops the link when given any other value.

## Installation

```yaml
external_components:
  - source: github://rawsludge/esp_components
    components: [fendt_caravan]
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
  - mac_address: "AA:BB:CC:DD:EE:FF"  # Bluetooth address of the caravan panel
    id: caravan_ble
    auto_connect: true

fendt_caravan:
  id: caravan
  ble_client_id: caravan_ble
  bt_id: "c0:ee:fb:90:b0:a7"  # fixed identifier the panel expects; required
  main_control_unit:
    id: caravan_mcu
  lighting_unit:
    id: caravan_lighting
  alde_unit:
    id: caravan_alde
  fridge_unit:
    id: caravan_fridge
  battery_one_unit:
    id: caravan_battery

sensor:
  - platform: fendt_caravan
    parent_id: caravan_mcu
    type: temp_in
    name: "Inside temperature"
    id: temp_in
  - platform: fendt_caravan
    parent_id: caravan_battery
    type: battery_level
    name: "Battery level"
```

### Hub options

| Option | Required | Description |
|---|---|---|
| `ble_client_id` | yes | The `ble_client` connected to the panel |
| `bt_id` | yes | Fixed identifier the panel expects in the handshake (MAC address format). Always required |
| `main_control_unit` | yes | Main control unit (temperatures, water, main switch) |
| `lighting_unit` | yes | Lights |
| `alde_unit` | no | Alde heating system |
| `fridge_unit` | no | Fridge |
| `battery_one_unit` | no | Leisure battery monitor |

Each unit takes an `id` and an `update_interval` (default `60s`). Every entity below sets `parent_id` to the `id` of the unit shown in its table, and `type` to the value in the first column.

## Entities

### Sensors (`platform: fendt_caravan` under `sensor:`)

| `type` | Unit | Unit (`parent_id`) |
|---|---|---|
| `temp_in` | °C | `main_control_unit` |
| `temp_out` | °C | `main_control_unit` |
| `water_level` | % | `main_control_unit` |
| `battery_voltage` | V | `battery_one_unit` |
| `battery_current` | A | `battery_one_unit` |
| `battery_level` | % | `battery_one_unit` |
| `battery_remaining_time` | h | `battery_one_unit` |
| `battery_temperature` | °C | `battery_one_unit` |
| `battery_capacity` | Ah | `battery_one_unit` |

### Binary sensors

| `type` | Description | Unit (`parent_id`) |
|---|---|---|
| `power_status` | Panel `LINE_EN` state (power line enabled) | `main_control_unit` |
| `alde_status` | Alde system available | `alde_unit` |
| `fridge_status` | Fridge available | `fridge_unit` |
| `battery_available` | Battery monitor present | `battery_one_unit` |
| `battery_recalibrated` | Battery monitor recalibrated | `battery_one_unit` |

### Text sensors

| `type` | Description | Unit (`parent_id`) |
|---|---|---|
| `software_version` | Control unit software version | `main_control_unit` |
| `panel_version` | Panel version | `main_control_unit` |
| `fridge_power_source` | Current fridge power source | `fridge_unit` |
| `fridge_type` | Fridge model | `fridge_unit` |
| `battery_type` | `Unknown`, `Standard`, `Gel`, `AGM` or `LiFePO4` | `battery_one_unit` |

### Switches

| `type` | Description | Unit (`parent_id`) |
|---|---|---|
| `main_switch` | 12 V main switch | `main_control_unit` |
| `all_lights` | All lights on/off | `main_control_unit` |
| `floor_heater` | Floor heating | `main_control_unit` |
| `alde_heater` | Alde heating on/off | `alde_unit` |
| `alde_heater_gas` | Heat with gas | `alde_unit` |
| `alde_water_heater` | Hot water | `alde_unit` |
| `alde_water_heater_boost` | Hot water boost | `alde_unit` |
| `fridge_status` | Fridge on/off | `fridge_unit` |

### Selects

| `type` | Options | Unit (`parent_id`) |
|---|---|---|
| `alde_heater_electricity` | `Off`, `1 kW`, `2 kW`, `3 kW` | `alde_unit` |
| `fridge_mode` | `Performance`, `Quiet`, `Boost` | `fridge_unit` |
| `fridge_temperature` | `1` … `5` (cooling level) | `fridge_unit` |

### Lights

Each light needs the panel's variable name for that circuit (`LIGHT_SW0`, `LIGHT_DIM1`, …). Use `light_type: switch` for on/off circuits (`LIGHT_SW*`) and `light_type: dimmable` for dimmable ones (`LIGHT_DIM*`). Which number is which room depends on the caravan; switch them one by one to find out.

```yaml
light:
  - platform: fendt_caravan
    parent_id: caravan_lighting
    name: "Awning light"
    variable_name: LIGHT_SW1
    light_type: switch
  - platform: fendt_caravan
    parent_id: caravan_lighting
    name: "Ceiling"
    variable_name: LIGHT_DIM0
    light_type: dimmable
    default_transition_length: 0s
```

### Climate (Alde heating)

A thermostat entity for the Alde heating. It needs the `alde_heater` switch and a temperature sensor (usually `temp_in`). Modes are `off` and `heat`; the target temperature ranges from 5 to 30 °C in 0.5 °C steps and is sent to the Alde system. `heat_action` and `off_action` are optional automations that run when the mode changes.

```yaml
switch:
  - platform: fendt_caravan
    parent_id: caravan_alde
    type: alde_heater
    name: "Alde heater"
    id: alde_heater_switch

climate:
  - platform: fendt_caravan
    parent_id: caravan_alde
    type: alde
    name: "Alde"
    heater_switch: alde_heater_switch
    sensor: temp_in
```

## How it works

- The component opens a session with the panel, using the `bt_id` address in the handshake. Commands are split into BLE-sized chunks; each chunk is only sent after the panel confirms the previous one.
- Each unit asks the panel for its values every `update_interval`.
- If the link drops, the command queue is cleared and a new session starts on the next connection.

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| Connects, then disconnects right away | Wrong `bt_id` value |
| Never connects | Wrong `mac_address`, or the panel is out of range. If the Fendt app on a phone is connected, close it and try again |
| A light does nothing | Wrong `variable_name` or `light_type` for that circuit |
| Alde or fridge entities stay unknown | That unit is not installed, or its unit block is missing in the config |

## Tests

Host tests for the frame handling and value decoders are in the ESPHome fork at `tests/components/fendt_caravan/` (`framing_test.cpp`, `device_decoders_test.cpp`), together with a full example config (`common.yaml`).
