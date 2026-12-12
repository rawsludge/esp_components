#pragma once

// JK BMS BLE protocol (JK02_24S / JK02_32S frames). Free of ESP-IDF and ESPHome headers so it builds on the host.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace esphome::jk_bms_ble {

static constexpr size_t FRAME_SIZE = 300;  // 32S firmwares send 320 bytes, but the CRC is always at byte 299
static constexpr uint8_t FRAME_TYPE_CELL_INFO = 0x02;
static constexpr uint8_t FRAME_TYPE_DEVICE_INFO = 0x03;
static constexpr uint8_t COMMAND_CELL_INFO = 0x96;
static constexpr uint8_t COMMAND_DEVICE_INFO = 0x97;
static constexpr uint8_t MAX_CELLS = 32;
static constexpr uint8_t MAX_TEMPERATURES = 5;

enum class SensorId : uint8_t {
  TOTAL_VOLTAGE,
  CURRENT,
  POWER,
  CHARGING_POWER,
  DISCHARGING_POWER,
  STATE_OF_CHARGE,
  STATE_OF_HEALTH,
  CAPACITY_REMAINING,
  FULL_CHARGE_CAPACITY,
  CHARGING_CYCLES,
  TOTAL_CHARGING_CYCLE_CAPACITY,
  TOTAL_RUNTIME,
  MIN_CELL_VOLTAGE,
  MAX_CELL_VOLTAGE,
  MIN_VOLTAGE_CELL,
  MAX_VOLTAGE_CELL,
  DELTA_CELL_VOLTAGE,
  AVERAGE_CELL_VOLTAGE,
  MOSFET_TEMPERATURE,
  TEMPERATURE_1,
  TEMPERATURE_2,
  TEMPERATURE_3,
  TEMPERATURE_4,
  TEMPERATURE_5,
  BALANCING_CURRENT,
  HEATING_CURRENT,
  COUNT,
};

enum class BinarySensorId : uint8_t {
  CHARGING,
  DISCHARGING,
  BALANCING,
  PRECHARGING,
  HEATING,
  CHARGER_PLUGGED,
  COUNT,
};

static constexpr size_t SENSOR_COUNT = static_cast<size_t>(SensorId::COUNT);
static constexpr size_t BINARY_SENSOR_COUNT = static_cast<size_t>(BinarySensorId::COUNT);

// Bit N of the error bitmask; empty entries are not reported ("Current sensor anomaly" is set all the time)
static constexpr const char *const ERRORS[32] = {
    "Wire resistance",
    "MOSFET overtemperature",
    "Cell count is not equal to settings",
    "",
    "Battery is fully charged",
    "Battery pack overvoltage",
    "Charge overcurrent",
    "Charge short circuit",
    "Charge overtemperature",
    "Charge undertemperature",
    "Coprocessor communication error",
    "Cell undervoltage",
    "Battery pack undervoltage",
    "Discharge overcurrent",
    "Discharge short circuit",
    "Discharge overtemperature",
    "Charging MOSFET abnormal",
    "Discharging MOSFET abnormal",
    "GPS disconnected",
    "Modify password in time",
    "Discharge on failed",
    "Battery overtemperature",
    "Temperature sensor anomaly",
    "PL module anomaly",
    "SCP release failed",
    "Discharge OCP II",
    "Discharge OCP III",
    "Discharge undertemperature alarm",
    "GPS remote lock",
    "",
    "",
    "",
};

struct CellInfo {
  std::array<float, SENSOR_COUNT> sensors;
  std::array<float, MAX_CELLS> cell_voltages;
  std::array<float, MAX_CELLS> cell_resistances;
  std::array<int8_t, BINARY_SENSOR_COUNT> binary_sensors;  // -1: not reported by this frame version
  uint32_t errors;
};

struct DeviceInfo {
  std::string model;
  std::string hardware_version;
  std::string software_version;
  std::string device_name;
  std::string manufacturing_date;
  std::string serial_number;
};

inline uint8_t crc(const uint8_t *data, size_t length) {
  uint8_t sum = 0;
  for (size_t i = 0; i < length; i++)
    sum += data[i];
  return sum;
}

inline std::array<uint8_t, 20> build_request(uint8_t command) {
  std::array<uint8_t, 20> frame{0xAA, 0x55, 0x90, 0xEB, command};
  frame[19] = crc(frame.data(), 19);
  return frame;
}

// Collects notifications into frames. Bytes before a 0x55 0xAA 0xEB 0x90 preamble belong to the frame in progress;
// ack frames (0xAA 0x55 ...) and "AT\r\n" noise are dropped because they never start a frame or fail the CRC.
class FrameAssembler {
 public:
  // Calls on_frame(const std::vector<uint8_t> &) for every frame with a valid CRC, returns the number of CRC failures
  template<typename F> int feed(const uint8_t *data, size_t length, F &&on_frame) {
    static constexpr uint8_t PREAMBLE[4] = {0x55, 0xAA, 0xEB, 0x90};
    const uint8_t *end = data + length;
    const uint8_t *preamble = std::search(data, end, std::begin(PREAMBLE), std::end(PREAMBLE));
    int crc_errors = 0;
    if (!this->buffer_.empty()) {
      this->buffer_.insert(this->buffer_.end(), data, preamble);
      crc_errors += this->check_(on_frame);
    }
    if (preamble != end) {
      this->buffer_.assign(preamble, end);  // a new preamble drops an incomplete frame
      crc_errors += this->check_(on_frame);
    }
    return crc_errors;
  }
  void reset() { this->buffer_.clear(); }

 protected:
  template<typename F> int check_(F &on_frame) {
    if (this->buffer_.size() < FRAME_SIZE)
      return 0;
    bool valid = crc(this->buffer_.data(), FRAME_SIZE - 1) == this->buffer_[FRAME_SIZE - 1];
    if (valid)
      on_frame(this->buffer_);
    this->buffer_.clear();
    return valid ? 0 : 1;
  }
  std::vector<uint8_t> buffer_;
};

inline std::string errors_to_string(uint32_t mask) {
  std::string result;
  for (uint8_t bit = 0; bit < 32; bit++) {
    if ((mask & (1UL << bit)) == 0 || ERRORS[bit][0] == '\0')
      continue;
    if (!result.empty())
      result += ";";
    result += ERRORS[bit];
  }
  return result;
}

inline CellInfo decode_cell_info(const uint8_t *data, bool protocol_32s) {
  auto u16 = [data](size_t i) -> uint16_t { return uint16_t(data[i]) | (uint16_t(data[i + 1]) << 8); };
  auto u32 = [&](size_t i) -> uint32_t { return uint32_t(u16(i)) | (uint32_t(u16(i + 2)) << 16); };
  // Unconnected temperature probes report -200.0 °C
  auto temperature = [&](size_t i) -> float { return int16_t(u16(i)) == -2000 ? NAN : int16_t(u16(i)) * 0.1f; };

  CellInfo info;
  info.sensors.fill(NAN);
  info.cell_voltages.fill(NAN);
  info.cell_resistances.fill(NAN);
  info.binary_sensors.fill(-1);
  auto set = [&info](SensorId id, float value) { info.sensors[static_cast<size_t>(id)] = value; };
  auto set_bool = [&info](BinarySensorId id, bool value) { info.binary_sensors[static_cast<size_t>(id)] = value; };

  // 32S frames have 8 more cells: the fields up to the resistances shift by 16 bytes, the ones after them by 32
  const size_t off1 = protocol_32s ? 16 : 0;
  const size_t off2 = off1 * 2;
  const uint8_t cells = protocol_32s ? 32 : 24;

  float min_voltage = NAN, max_voltage = NAN, sum = 0;
  uint8_t min_cell = 0, max_cell = 0, present = 0;
  for (uint8_t i = 0; i < cells; i++) {
    float voltage = u16(6 + i * 2) * 0.001f;
    info.cell_voltages[i] = voltage;
    info.cell_resistances[i] = u16(64 + off1 + i * 2) * 0.001f;
    if (voltage <= 0)
      continue;
    present++;
    sum += voltage;
    if (!(voltage >= min_voltage)) {
      min_voltage = voltage;
      min_cell = i + 1;
    }
    if (!(voltage <= max_voltage)) {
      max_voltage = voltage;
      max_cell = i + 1;
    }
  }
  if (present > 0) {
    set(SensorId::MIN_CELL_VOLTAGE, min_voltage);
    set(SensorId::MAX_CELL_VOLTAGE, max_voltage);
    set(SensorId::MIN_VOLTAGE_CELL, min_cell);
    set(SensorId::MAX_VOLTAGE_CELL, max_cell);
    set(SensorId::DELTA_CELL_VOLTAGE, max_voltage - min_voltage);
    set(SensorId::AVERAGE_CELL_VOLTAGE, sum / present);
  }

  float voltage = u32(118 + off2) * 0.001f;
  float current = int32_t(u32(126 + off2)) * 0.001f;
  float power = voltage * current;
  set(SensorId::TOTAL_VOLTAGE, voltage);
  set(SensorId::CURRENT, current);
  set(SensorId::POWER, power);
  set(SensorId::CHARGING_POWER, std::max(0.0f, power));
  set(SensorId::DISCHARGING_POWER, std::max(0.0f, -power));
  set(SensorId::TEMPERATURE_1, temperature(130 + off2));
  set(SensorId::TEMPERATURE_2, temperature(132 + off2));
  if (protocol_32s) {
    set(SensorId::MOSFET_TEMPERATURE, temperature(112 + off2));
    info.errors = u32(134 + off2);
  } else {
    set(SensorId::MOSFET_TEMPERATURE, temperature(134 + off2));
    info.errors = u16(136 + off2);
  }
  set(SensorId::BALANCING_CURRENT, int16_t(u16(138 + off2)) * 0.001f);
  set_bool(BinarySensorId::BALANCING, data[140 + off2] != 0);
  set(SensorId::STATE_OF_CHARGE, data[141 + off2]);
  set(SensorId::CAPACITY_REMAINING, u32(142 + off2) * 0.001f);
  set(SensorId::FULL_CHARGE_CAPACITY, u32(146 + off2) * 0.001f);
  set(SensorId::CHARGING_CYCLES, u32(150 + off2));
  set(SensorId::TOTAL_CHARGING_CYCLE_CAPACITY, u32(154 + off2) * 0.001f);
  set(SensorId::STATE_OF_HEALTH, data[158 + off2]);
  set_bool(BinarySensorId::PRECHARGING, data[159 + off2] != 0);
  set(SensorId::TOTAL_RUNTIME, u32(162 + off2));
  set_bool(BinarySensorId::CHARGING, data[166 + off2] != 0);
  set_bool(BinarySensorId::DISCHARGING, data[167 + off2] != 0);
  set_bool(BinarySensorId::HEATING, data[183 + off2] != 0);
  set(SensorId::HEATING_CURRENT, int16_t(u16(204 + off2)) * 0.001f);
  if (protocol_32s) {
    set_bool(BinarySensorId::CHARGER_PLUGGED, data[213 + off2] != 0);
    set(SensorId::TEMPERATURE_5, temperature(222 + off2));
    set(SensorId::TEMPERATURE_4, temperature(224 + off2));
    set(SensorId::TEMPERATURE_3, temperature(226 + off2));
  }
  return info;
}

inline DeviceInfo decode_device_info(const uint8_t *data) {
  auto text = [data](size_t begin, size_t max_length) {
    return std::string(data + begin, std::find(data + begin, data + begin + max_length, '\0'));
  };
  DeviceInfo info;
  info.model = text(6, 16);
  info.hardware_version = text(22, 8);
  info.software_version = text(30, 8);
  info.device_name = text(46, 16);
  info.manufacturing_date = data[78] == '\0' ? "" : "20" + std::string(data + 78, data + 84);  // YYMMDD
  info.serial_number = text(86, 16);  // 11 chars on older firmwares, 15 on 19.x; user data starts at 102
  return info;
}

// A frame decoded with the wrong layout (24S vs 32S, or a JK04 frame read as JK02) gives cell voltages whose sum is far
// from the pack voltage; under load they differ a little, so the tolerance is loose
inline bool layout_plausible(const CellInfo &info) {
  float sum = 0;
  for (float voltage : info.cell_voltages) {
    if (voltage > 0)
      sum += voltage;
  }
  float total = info.sensors[static_cast<size_t>(SensorId::TOTAL_VOLTAGE)];
  return total > 0 && std::fabs(sum - total) <= total * 0.1f;
}

// The JK02_32S frame layout is used by firmware 11.x and newer
inline bool software_uses_32s(const std::string &software_version) {
  return std::strtoul(software_version.c_str(), nullptr, 10) >= 11;
}

}  // namespace esphome::jk_bms_ble
