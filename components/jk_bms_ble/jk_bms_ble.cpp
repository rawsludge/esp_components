#include "jk_bms_ble.h"

#include "esphome/core/log.h"

namespace esphome::jk_bms_ble {

static const char *const TAG = "jk_bms_ble";

static constexpr uint16_t SERVICE_UUID = 0xFFE0;
static constexpr uint16_t CHARACTERISTIC_UUID = 0xFFE1;

void JkBmsBle::gattc_event_handler(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if,
                                   esp_ble_gattc_cb_param_t *param) {
  switch (event) {
    case ESP_GATTC_OPEN_EVT:
      break;

    case ESP_GATTC_DISCONNECT_EVT:
    case ESP_GATTC_CLOSE_EVT:
      this->node_state = espbt::ClientState::IDLE;
      this->write_handle_ = 0;
      this->notify_handle_ = 0;
      this->protocol_known_ = false;
      this->assembler_.reset();
      this->cell_frame_.clear();
      this->publish_unavailable_();
      break;

    case ESP_GATTC_SEARCH_CMPL_EVT: {
      auto *chr = this->parent()->get_characteristic(SERVICE_UUID, CHARACTERISTIC_UUID);
      if (chr == nullptr) {
        ESP_LOGE(TAG, "[%s] No characteristic 0xFFE1 in service 0xFFE0, is this a JK BMS?",
                 this->parent()->address_str());
        break;
      }
      // Handles only: the parent may free its characteristic objects once the node reports ESTABLISHED.
      // The JK-BD6 BLE module writes on 0x03 but notifies on 0x05.
      this->write_handle_ = chr->handle;
      this->notify_handle_ = chr->handle == 0x03 ? 0x05 : chr->handle;
      auto status = this->parent()->register_for_notify(this->notify_handle_);
      if (status != ESP_OK)
        ESP_LOGW(TAG, "[%s] register_for_notify failed, status=%d", this->parent()->address_str(), status);
      break;
    }

    case ESP_GATTC_REG_FOR_NOTIFY_EVT:
      if (param->reg_for_notify.status != ESP_GATT_OK || param->reg_for_notify.handle != this->notify_handle_)
        break;
      this->node_state = espbt::ClientState::ESTABLISHED;
      this->send_request_(COMMAND_DEVICE_INFO);
      break;

    case ESP_GATTC_NOTIFY_EVT:
      if (param->notify.handle != this->notify_handle_)
        break;
      if (this->assembler_.feed(param->notify.value, param->notify.value_len,
                                [this](const std::vector<uint8_t> &frame) { this->on_frame_(frame); }) > 0)
        ESP_LOGW(TAG, "Frame with invalid CRC dropped");
      break;

    default:
      break;
  }
}

void JkBmsBle::on_frame_(const std::vector<uint8_t> &frame) {
  switch (frame[4]) {
    case FRAME_TYPE_DEVICE_INFO: {
      auto info = decode_device_info(frame.data());
      this->software_version_ = info.software_version;
      this->protocol_32s_ = software_uses_32s(info.software_version);
      this->protocol_known_ = true;
      ESP_LOGI(TAG, "Device info: %s, hw %s, sw %s, protocol %s", info.model.c_str(), info.hardware_version.c_str(),
               info.software_version.c_str(), this->protocol_32s_ ? "JK02_32S" : "JK02_24S");
#ifdef USE_TEXT_SENSOR
      if (this->model_text_sensor_ != nullptr)
        this->model_text_sensor_->publish_state(info.model);
      if (this->hardware_version_text_sensor_ != nullptr)
        this->hardware_version_text_sensor_->publish_state(info.hardware_version);
      if (this->software_version_text_sensor_ != nullptr)
        this->software_version_text_sensor_->publish_state(info.software_version);
      if (this->device_name_text_sensor_ != nullptr)
        this->device_name_text_sensor_->publish_state(info.device_name);
      if (this->manufacturing_date_text_sensor_ != nullptr)
        this->manufacturing_date_text_sensor_->publish_state(info.manufacturing_date);
      if (this->serial_number_text_sensor_ != nullptr)
        this->serial_number_text_sensor_->publish_state(info.serial_number);
#endif
      break;
    }
    case FRAME_TYPE_CELL_INFO:
      this->cell_frame_ = frame;
      break;
    default:
      break;  // 0x01 settings frame: not decoded
  }
}

void JkBmsBle::update() {
  if (this->node_state != espbt::ClientState::ESTABLISHED)
    return;
  if (!this->protocol_known_) {
    this->send_request_(COMMAND_DEVICE_INFO);
    return;
  }
  // No frame since the last update: first request after connecting, or the BMS stopped streaming
  if (this->cell_frame_.empty()) {
    this->send_request_(COMMAND_CELL_INFO);
#ifdef USE_BINARY_SENSOR
    if (this->online_status_binary_sensor_ != nullptr)
      this->online_status_binary_sensor_->publish_state(false);
#endif
    return;
  }
  this->publish_cell_info_();
}

void JkBmsBle::publish_cell_info_() {
  auto info = decode_cell_info(this->cell_frame_.data(), this->protocol_32s_);
  this->cell_frame_.clear();
  if (!layout_plausible(info)) {
    ESP_LOGE(TAG, "Cell info frame layout not recognised for software %s (JK04 protocol is not supported)",
             this->software_version_.c_str());
    return;
  }
  if (info.errors != 0)
    ESP_LOGW(TAG, "Errors: 0x%08X %s", (unsigned) info.errors, errors_to_string(info.errors).c_str());

#ifdef USE_SENSOR
  for (size_t i = 0; i < SENSOR_COUNT; i++) {
    if (this->sensors_[i] != nullptr)
      this->sensors_[i]->publish_state(info.sensors[i]);
  }
  for (size_t i = 0; i < MAX_CELLS; i++) {
    if (this->cell_voltage_sensors_[i] != nullptr)
      this->cell_voltage_sensors_[i]->publish_state(info.cell_voltages[i]);
    if (this->cell_resistance_sensors_[i] != nullptr)
      this->cell_resistance_sensors_[i]->publish_state(info.cell_resistances[i]);
  }
#endif
#ifdef USE_BINARY_SENSOR
  for (size_t i = 0; i < BINARY_SENSOR_COUNT; i++) {
    if (this->binary_sensors_[i] != nullptr && info.binary_sensors[i] >= 0)
      this->binary_sensors_[i]->publish_state(info.binary_sensors[i] != 0);
  }
  if (this->online_status_binary_sensor_ != nullptr)
    this->online_status_binary_sensor_->publish_state(true);
#endif
#ifdef USE_TEXT_SENSOR
  if (this->errors_text_sensor_ != nullptr)
    this->errors_text_sensor_->publish_state(errors_to_string(info.errors));
#endif
}

void JkBmsBle::publish_unavailable_() {
#ifdef USE_SENSOR
  for (auto *s : this->sensors_) {
    if (s != nullptr)
      s->publish_state(NAN);
  }
  for (size_t i = 0; i < MAX_CELLS; i++) {
    if (this->cell_voltage_sensors_[i] != nullptr)
      this->cell_voltage_sensors_[i]->publish_state(NAN);
    if (this->cell_resistance_sensors_[i] != nullptr)
      this->cell_resistance_sensors_[i]->publish_state(NAN);
  }
#endif
#ifdef USE_BINARY_SENSOR
  if (this->online_status_binary_sensor_ != nullptr)
    this->online_status_binary_sensor_->publish_state(false);
#endif
}

void JkBmsBle::send_request_(uint8_t command) {
  auto frame = build_request(command);
  auto status = esp_ble_gattc_write_char(this->parent()->get_gattc_if(), this->parent()->get_conn_id(),
                                         this->write_handle_, frame.size(), frame.data(), ESP_GATT_WRITE_TYPE_NO_RSP,
                                         ESP_GATT_AUTH_REQ_NONE);
  if (status != ESP_OK)
    ESP_LOGW(TAG, "[%s] Request 0x%02X failed, status=%d", this->parent()->address_str(), command, status);
}

void JkBmsBle::dump_config() {
  ESP_LOGCONFIG(TAG, "JK BMS BLE:\n  Address: %s", this->parent()->address_str());
  LOG_UPDATE_INTERVAL(this);
}

}  // namespace esphome::jk_bms_ble
