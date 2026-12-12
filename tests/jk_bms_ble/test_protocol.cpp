// Host test for the JK BMS BLE protocol. Sample frames are BLE captures from github.com/syssi/esphome-jk-bms.
// Run: clang++ -std=c++17 -fsanitize=address,undefined -I components/jk_bms_ble tests/jk_bms_ble/test_protocol.cpp -o /tmp/t && /tmp/t tests/jk_bms_ble

#include "jk_bms_ble_protocol.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace esphome::jk_bms_ble;

static std::vector<uint8_t> load(const char *path) {
  std::ifstream f(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.0005f; }
static float s(const CellInfo &c, SensorId id) { return c.sensors[size_t(id)]; }
static int b(const CellInfo &c, BinarySensorId id) { return c.binary_sensors[size_t(id)]; }

// Feeds the stream as 20-byte notifications like the BMS does, returns frames received
static std::vector<std::vector<uint8_t>> stream(FrameAssembler &a, const std::vector<uint8_t> &bytes, int &crc_errors) {
  std::vector<std::vector<uint8_t>> frames;
  for (size_t i = 0; i < bytes.size(); i += 20)
    crc_errors += a.feed(bytes.data() + i, std::min<size_t>(20, bytes.size() - i),
                         [&](const std::vector<uint8_t> &f) { frames.push_back(f); });
  return frames;
}

int main(int, char **argv) {
  std::string dir = argv[1];
  auto c24 = load((dir + "/cell_info_24s.bin").c_str());
  auto c32 = load((dir + "/cell_info_32s.bin").c_str());
  auto d32 = load((dir + "/device_info_32s.bin").c_str());
  assert(c24.size() == 300 && c32.size() == 300 && d32.size() == 300);

  // Assembly: AT noise, an ack frame, a 320-byte frame (20 trailing bytes), a corrupted frame, a good frame
  std::vector<uint8_t> bytes = {'A', 'T', '\r', '\n'};
  auto ack = build_request(COMMAND_CELL_INFO);
  bytes.insert(bytes.end(), ack.begin(), ack.end());
  bytes.insert(bytes.end(), d32.begin(), d32.end());
  bytes.insert(bytes.end(), 20, 0x00);
  auto bad = c24;
  bad[150] ^= 0xFF;
  bytes.insert(bytes.end(), bad.begin(), bad.end());
  bytes.insert(bytes.end(), c24.begin(), c24.end());
  FrameAssembler a;
  int crc_errors = 0;
  auto frames = stream(a, bytes, crc_errors);
  assert(frames.size() == 2 && crc_errors == 1);
  assert(frames[0][4] == FRAME_TYPE_DEVICE_INFO && frames[1][4] == FRAME_TYPE_CELL_INFO);
  // A truncated frame followed by a new preamble is dropped, the new frame survives
  bytes.assign(c32.begin(), c32.begin() + 120);
  bytes.insert(bytes.end(), c32.begin(), c32.end());
  frames = stream(a, bytes, crc_errors);
  assert(frames.size() == 1 && frames[0] == std::vector<uint8_t>(c32.begin(), c32.end()));

  // Request frame: AA 55 90 EB 96 00.. CRC
  assert(ack[0] == 0xAA && ack[4] == 0x96 && ack[19] == uint8_t(0xAA + 0x55 + 0x90 + 0xEB + 0x96));

  // JK02_24S sample from the reference implementation (16 cells, idle)
  auto i24 = decode_cell_info(c24.data(), false);
  assert(near(i24.cell_voltages[0], 3.327f) && i24.cell_voltages[15] > 3.3f && i24.cell_voltages[16] == 0);
  assert(near(s(i24, SensorId::TOTAL_VOLTAGE), 53.251f));
  assert(near(s(i24, SensorId::CURRENT), 0.0f) && near(s(i24, SensorId::POWER), 0.0f));
  assert(s(i24, SensorId::STATE_OF_CHARGE) == 84 && s(i24, SensorId::STATE_OF_HEALTH) == 100);
  assert(near(s(i24, SensorId::CAPACITY_REMAINING), 68.494f) && near(s(i24, SensorId::FULL_CHARGE_CAPACITY), 81.0f));
  assert(near(s(i24, SensorId::TEMPERATURE_1), 19.0f) && near(s(i24, SensorId::MOSFET_TEMPERATURE), 21.0f));
  assert(std::isnan(s(i24, SensorId::TEMPERATURE_3)) && b(i24, BinarySensorId::CHARGER_PLUGGED) == -1);
  assert(i24.errors == 0 && errors_to_string(i24.errors).empty());
  assert(s(i24, SensorId::AVERAGE_CELL_VOLTAGE) > 3.3f && s(i24, SensorId::MAX_VOLTAGE_CELL) >= 1);
  assert(near(s(i24, SensorId::DELTA_CELL_VOLTAGE), s(i24, SensorId::MAX_CELL_VOLTAGE) - s(i24, SensorId::MIN_CELL_VOLTAGE)));

  // JK02_32S sample (firmware 11.288H, 2 cells, heating on, 0.514 A)
  auto i32 = decode_cell_info(c32.data(), true);
  assert(near(i32.cell_voltages[0], 1.471f) && near(s(i32, SensorId::TOTAL_VOLTAGE), 2.939f));
  assert(near(s(i32, SensorId::CURRENT), -0.197f) && s(i32, SensorId::CHARGING_POWER) == 0.0f);
  assert(near(s(i32, SensorId::DISCHARGING_POWER), 2.939f * 0.197f));
  assert(b(i32, BinarySensorId::HEATING) == 1 && near(s(i32, SensorId::HEATING_CURRENT), 0.514f));
  assert(near(s(i32, SensorId::MOSFET_TEMPERATURE), 21.7f) && near(s(i32, SensorId::FULL_CHARGE_CAPACITY), 40.0f));
  assert(i32.errors == 0x80201);
  assert(errors_to_string(i32.errors) == "Wire resistance;Charge undertemperature;Modify password in time");
  assert(s(i32, SensorId::MIN_VOLTAGE_CELL) >= 1 && s(i32, SensorId::MAX_VOLTAGE_CELL) <= 2);

  // Wrong layout is rejected, correct ones pass
  assert(layout_plausible(i24) && layout_plausible(i32));
  assert(!layout_plausible(decode_cell_info(c32.data(), false)) && !layout_plausible(decode_cell_info(c24.data(), true)));

  auto dev = decode_device_info(d32.data());
  assert(dev.model == "JK_B2A20S20P" && dev.hardware_version == "11.XW" && dev.software_version == "11.288H");
  assert(software_uses_32s(dev.software_version) && !software_uses_32s("10.09") && !software_uses_32s(""));
  assert(dev.serial_number == "3081642035");

  // Real capture: JK-B1A8S20P sw 19.34, 4S LiFePO4, 0x97 + 0x96 requests, 176 notifications
  auto live = load((dir + "/stream_jk_b1a8s20p_sw19.bin").c_str());
  frames = stream(a, live, crc_errors = 0);
  assert(crc_errors == 0 && frames.size() == 31);
  DeviceInfo ldev;
  std::vector<uint8_t> lcell;
  for (auto &f : frames) {
    if (f[4] == FRAME_TYPE_DEVICE_INFO)
      ldev = decode_device_info(f.data());
    if (f[4] == FRAME_TYPE_CELL_INFO)
      lcell = f;
  }
  assert(ldev.model == "JK-B1A8S20P" && ldev.software_version == "19.34" && ldev.serial_number == "605147K28004439");
  auto li = decode_cell_info(lcell.data(), software_uses_32s(ldev.software_version));
  assert(layout_plausible(li) && !layout_plausible(decode_cell_info(lcell.data(), false)));
  assert(near(s(li, SensorId::TOTAL_VOLTAGE), 13.169f) && s(li, SensorId::STATE_OF_CHARGE) == 91);
  assert(near(s(li, SensorId::FULL_CHARGE_CAPACITY), 314.0f) && near(li.cell_voltages[3], 3.292f) && li.cell_voltages[4] == 0);
  assert(b(li, BinarySensorId::CHARGING) == 1 && b(li, BinarySensorId::DISCHARGING) == 1 && li.errors == 0);

  std::printf("all tests passed: name=%s date=%s serial=%s\n", dev.device_name.c_str(), dev.manufacturing_date.c_str(),
              dev.serial_number.c_str());
}
