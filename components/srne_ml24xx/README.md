# srne_ml24xx

ESPHome external component for SRNE ML24xx series MPPT solar charge controllers, over Modbus RTU (SRNE protocol v3.9).

It reads live values, daily and total statistics, faults, device information and per-day history, and exposes them to Home Assistant. It can also change the controller's settings (battery type, charge voltages, load mode and more), switch the load on and off, clear the history and run a factory reset.

## Requirements

- An ESP32 or ESP8266.
- A MAX3232 RS232 to TTL converter between the controller's RS232 port and the ESP (see [Wiring](#wiring)). The port uses 9600 baud, 8N1.
- An ESPHome version that has `cg.HubFunction` and the `sensor.sub_sensors` helpers: ESPHome `dev` from November 2026 or later.

## Installation

Add the component to your ESPHome YAML from this repository:

```yaml
external_components:
  - source: github://rawsludge/esp_components
    components: [srne_ml24xx]
```

## Wiring

The controller's communication port uses RS232 voltage levels, which would damage the ESP if connected directly. A small MAX3232 converter module sits in between:

![MAX3232 RS232 to TTL converter module](docs/max3232_module.png)

The module has two sides. The TTL side connects to the ESP, the RS232 side to the controller. The arrows on the board show the data direction of each pin.

```
 SRNE controller               MAX3232 module                    ESP32
 (RS232 port)          RS232 side        TTL side
                                                          
     TX  ───────────────►  RX              TX  ───────────────►  RX  (GPIO16)
     RX  ◄───────────────  TX              RX  ◄───────────────  TX  (GPIO17)
     GND ────────────────  GND             GND ────────────────  GND
                                           VCC ◄───────────────  3.3V
```

- **Power:** the module's TTL side VCC is powered from the ESP's **3.3V** pin, so its TTL signals match the ESP's 3.3 V logic. Do not power it from 5V: the TTL outputs would then be 5 V, which the ESP's RX pin does not tolerate.
- **TX/RX cross over** on both sides: the transmit pin of one device goes to the receive pin of the next.
- **Ground** must be shared between all three devices.
- The GPIO pins are the ones used in the configuration example below (`tx_pin: GPIO17`, `rx_pin: GPIO16`); any free pins work if the `uart:` block is changed to match.
- The pinout of the controller's RS232 connector differs between models; check the controller's manual for which pins carry TX, RX and GND.

## Configuration

Minimal example:

```yaml
uart:
  tx_pin: GPIO17
  rx_pin: GPIO16
  baud_rate: 9600

modbus:

srne_ml24xx:
  - id: srne0
    address: 0x01
    update_interval: 10s

sensor:
  - platform: srne_ml24xx
    battery_level:
      name: "Battery level"
    battery_voltage:
      name: "Battery voltage"
    solar_panel_power:
      name: "Solar panel power"
    load_power:
      name: "Load power"
    daily_power_generation:
      name: "Daily power generation"

text_sensor:
  - platform: srne_ml24xx
    charging_state:
      name: "Charging state"
```

### Hub options

| Option | Default | Description |
|---|---|---|
| `id` | | ID of the controller, used by the platforms below. |
| `address` | `0x01` | Modbus address of the controller. |
| `modbus_id` | | ID of the `modbus` bus. Only needed with more than one bus. |
| `update_interval` | `10s` | How often the controller is read. |

Each platform below takes `srne_ml24xx_id`, which is needed only when you have more than one controller. Every entry is optional and takes the usual ESPHome entity options (`name`, `filters`, `internal` and so on). Each platform needs at least one entry.

## Sensors

### Live values

| Key | Unit |
|---|---|
| `battery_level` | % |
| `battery_voltage` | V |
| `battery_charging_current` | A |
| `battery_temperature` | °C |
| `controller_temperature` | °C |
| `load_voltage` | V |
| `load_current` | A |
| `load_power` | W |
| `load_brightness` | % |
| `solar_panel_voltage` | V |
| `solar_panel_current` | A |
| `solar_panel_power` | W |

### Today

`daily_battery_voltage_min`, `daily_battery_voltage_max`, `daily_charging_current_max`, `daily_discharging_current_max`, `daily_charging_power_max`, `daily_discharging_power_max`, `daily_charging_amp_hours`, `daily_discharging_amp_hours`, `daily_power_generation`, `daily_power_consumption`

### Totals

`total_operating_days`, `total_battery_over_discharges`, `total_battery_full_charges`, `total_charging_amp_hours`, `total_discharging_amp_hours`, `total_power_generation`, `total_power_consumption`

### Ratings

`max_system_voltage`, `rated_charging_current`, `rated_discharging_current`, `recognized_system_voltage`

### History

The controller keeps statistics for past days. `history` reads them for the days you list; day 1 is yesterday, and the maximum is 1023. Day 0 (today) is already covered by the `daily_*` sensors.

```yaml
sensor:
  - platform: srne_ml24xx
    history:
      - day: 1
        power_generation:
          name: "Power generation yesterday"
        battery_voltage_max:
          name: "Battery voltage max yesterday"
```

Each day can have: `battery_voltage_min`, `battery_voltage_max`, `charging_current_max`, `discharging_current_max`, `charging_power_max`, `discharging_power_max`, `charging_amp_hours`, `discharging_amp_hours`, `power_generation`, `power_consumption`.

Each listed day adds one Modbus request per update.

## Binary sensors

| Key | Description |
|---|---|
| `load_status` | Load output is on. |
| `mains_power_supply` | On when powered from mains, off when powered from the battery. |

Faults (problem sensors): `battery_over_discharge`, `battery_over_voltage`, `battery_under_voltage`, `load_short_circuit`, `load_over_power`, `load_open_circuit`, `controller_temperature_too_high`, `battery_high_temperature_charging_prohibited`, `battery_high_temperature_discharging_prohibited`, `battery_low_temperature_charging_stopped`, `battery_low_temperature_discharging_prohibited`, `photovoltaic_input_over_power`, `photovoltaic_input_over_voltage`, `solar_panel_working_point_over_voltage`, `solar_panel_reversely_connected`, `battery_reversely_connected`, `no_battery_detected`, `overcharge_protection`, `capacitor_over_voltage`, `induction_probe_damaged`.

## Text sensors

| Key | Description |
|---|---|
| `charging_state` | Deactivated, Activated, MPPT, Equalizing, Boost, Floating or Current limiting. |
| `product_model` | Model name. |
| `product_type` | Controller or Inverter. |
| `software_version` | Firmware version. |
| `hardware_version` | Hardware version. |
| `serial_number` | Serial number. |

The device information is read once, until the first successful read.

## Settings

The `number`, `select` and `switch` platforms change settings stored in the controller's EEPROM. When any of them is configured, the settings are also read on every update, so Home Assistant shows the current values. A setting is shown as changed only after the controller confirms the write.

### Numbers

| Key | Range | Unit |
|---|---|---|
| `charging_current_limit` | 0–100, step 0.01 | A |
| `nominal_battery_capacity` | 1–65535 | Ah |
| `over_voltage_threshold` | 7–17, step 0.1 | V |
| `charging_limit_voltage` | 7–17, step 0.1 | V |
| `equalizing_charging_voltage` | 7–17, step 0.1 | V |
| `boost_charging_voltage` | 7–17, step 0.1 | V |
| `floating_charging_voltage` | 7–17, step 0.1 | V |
| `boost_charging_recovery_voltage` | 7–17, step 0.1 | V |
| `over_discharge_recovery_voltage` | 7–17, step 0.1 | V |
| `under_voltage_warning_level` | 7–17, step 0.1 | V |
| `over_discharge_voltage` | 7–17, step 0.1 | V |
| `discharging_limit_voltage` | 7–17, step 0.1 | V |
| `over_discharge_time_delay` | 0–120 | s |
| `equalizing_charging_time` | 0–300, step 10 | min |
| `boost_charging_time` | 10–300, step 10 | min |
| `equalizing_charging_interval` | 0–255, step 5 | d |
| `temperature_compensation_factor` | 0–5 | mV/°C/2V |
| `light_control_delay` | 0–60 | min |
| `light_control_voltage` | 1–40 | V |

The voltages are given for a 12 V system; the controller scales them for 24, 36 and 48 V systems. `charging_current_limit` is write-only and supported only by some models, so its value is not read back.

### Selects

| Key | Options |
|---|---|
| `battery_type` | Self-customized, Open, Sealed, Gel, Lithium |
| `system_voltage` | 12V, 24V, 36V, 48V, Auto |
| `load_working_mode` | Light control, Light control off after 1–14 h, Manual, Debugging, Normal on |
| `charging_method` | Direct, PWM |

### Switches

| Key | Description |
|---|---|
| `load` | Turns the load output on or off. Works only when `load_working_mode` is Manual. |
| `each_night_on` | Clears the over-discharge mark each night, so the load turns on at least once. |
| `special_power_control` | Special power control mode. |
| `no_charging_below_zero` | Stops charging below 0 °C. |

### Buttons

| Key | Description |
|---|---|
| `clear_history` | Deletes the stored history and statistics. |
| `factory_reset` | Restores the factory settings. |

Example with settings:

```yaml
number:
  - platform: srne_ml24xx
    boost_charging_voltage:
      name: "Boost charging voltage"
    floating_charging_voltage:
      name: "Floating charging voltage"

select:
  - platform: srne_ml24xx
    battery_type:
      name: "Battery type"
    load_working_mode:
      name: "Load working mode"

switch:
  - platform: srne_ml24xx
    load:
      name: "Load"

button:
  - platform: srne_ml24xx
    clear_history:
      name: "Clear history"
```

## Troubleshooting

| Log message | Meaning |
|---|---|
| No response, or values stay unknown | Check the wiring (TX and RX swapped on either side of the MAX3232?), that the module's VCC gets 3.3 V, the shared ground, the baud rate and the Modbus `address`. |
| `Could not queue the read of 0x...` | The Modbus queue is full; increase `update_interval` or list fewer `history` days. |
| `Writing 0x... to 0x... failed with exception 0x..` | The controller refused the setting, usually because the value is out of range for the battery type or model. |

## Safety

Wrong charge voltages can damage the battery. Check the values against your battery's data sheet before changing them, and consider `internal: true` or leaving the settings platforms out if you only want to monitor.
