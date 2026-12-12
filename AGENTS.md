# Agent instructions

## Component documentation

Every component under `components/` must have a `README.md` in its own folder (`components/<name>/README.md`), written in English. Add it in the same change that adds the component, and update it whenever options or entities change.

Follow the layout of the existing READMEs (`jk_bms_ble`, `srne_ml24xx`, `fendt_caravan`):

- What the component does and which devices it supports
- Requirements (hardware, wiring, ESPHome version)
- Installation as an external component
- A minimal configuration example and the hub options
- Every entity the component offers (sensors, binary sensors, text sensors, switches, selects, numbers, buttons, …) with its config key, unit and meaning
- Troubleshooting, limitations and how to run the tests

Take key names, units, ranges and options from the code, not from memory. Every YAML example in the README must pass `esphome config`.

Also add the component to the table in the root `README.md`.
