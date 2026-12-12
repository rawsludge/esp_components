#pragma once

#include "jk_bms_ble_protocol.h"

#include "esphome/components/ble_client/ble_client.h"
#include "esphome/core/component.h"
#include "esphome/core/defines.h"

#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif

namespace esphome::jk_bms_ble {

namespace espbt = esphome::esp32_ble_tracker;

// Read-only JK BMS over BLE. The BMS streams a cell info frame about every second after one 0x96 request;
// the newest valid one is published on every update() so update_interval throttles Home Assistant traffic.
class JkBmsBle final : public ble_client::BLEClientNode, public PollingComponent {
 public:
  void gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                           esp_ble_gattc_cb_param_t *param) override;
  void update() override;
  void dump_config() override;

#ifdef USE_SENSOR
  void set_sensor(SensorId id, sensor::Sensor *s) { this->sensors_[static_cast<size_t>(id)] = s; }
  void set_cell_voltage_sensor(uint8_t index, sensor::Sensor *s) { this->cell_voltage_sensors_[index] = s; }
  void set_cell_resistance_sensor(uint8_t index, sensor::Sensor *s) { this->cell_resistance_sensors_[index] = s; }
#endif
#ifdef USE_BINARY_SENSOR
  void set_binary_sensor(BinarySensorId id, binary_sensor::BinarySensor *s) {
    this->binary_sensors_[static_cast<size_t>(id)] = s;
  }
  void set_online_status_binary_sensor(binary_sensor::BinarySensor *s) { this->online_status_binary_sensor_ = s; }
#endif
#ifdef USE_TEXT_SENSOR
  SUB_TEXT_SENSOR(errors)
  SUB_TEXT_SENSOR(model)
  SUB_TEXT_SENSOR(hardware_version)
  SUB_TEXT_SENSOR(software_version)
  SUB_TEXT_SENSOR(device_name)
  SUB_TEXT_SENSOR(manufacturing_date)
  SUB_TEXT_SENSOR(serial_number)
#endif

 protected:
  void on_frame_(const std::vector<uint8_t> &frame);
  void publish_cell_info_();
  void publish_unavailable_();
  void send_request_(uint8_t command);

  FrameAssembler assembler_;
  std::vector<uint8_t> cell_frame_;  // newest cell info frame not yet published
  std::string software_version_;
  uint16_t write_handle_{0};
  uint16_t notify_handle_{0};
  bool protocol_known_{false};
  bool protocol_32s_{false};

#ifdef USE_SENSOR
  std::array<sensor::Sensor *, SENSOR_COUNT> sensors_{};
  std::array<sensor::Sensor *, MAX_CELLS> cell_voltage_sensors_{};
  std::array<sensor::Sensor *, MAX_CELLS> cell_resistance_sensors_{};
#endif
#ifdef USE_BINARY_SENSOR
  std::array<binary_sensor::BinarySensor *, BINARY_SENSOR_COUNT> binary_sensors_{};
  binary_sensor::BinarySensor *online_status_binary_sensor_{nullptr};
#endif
};

}  // namespace esphome::jk_bms_ble
