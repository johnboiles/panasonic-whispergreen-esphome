#pragma once

#include "esphome/components/fan/fan.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/light/light_output.h"
#include "esphome/components/light/light_state.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/uart/uart.h"
#include "esphome/core/component.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace esphome {
namespace panasonic_whispergreen {

class PanasonicWhisperGreenFan;
class PanasonicWhisperGreenLight;
class PanasonicWhisperGreenPresence;

class PanasonicWhisperGreenHub : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;

  void set_fan(PanasonicWhisperGreenFan *fan);
  void set_light(PanasonicWhisperGreenLight *light);
  void set_presence_sensor(PanasonicWhisperGreenPresence *presence);
  void set_power_sensor(sensor::Sensor *sensor);
  void set_speed_sensor(sensor::Sensor *sensor);
  void set_power_multiplier(float value) { this->power_multiplier_ = value; }
  void set_power_offset(float value) { this->power_offset_ = value; }

  void request_fan_speed(int index);
  void request_light_state(bool on);

  int current_speed_index() const { return this->active_speed_index_; }
  bool current_light_state() const { return this->light_state_; }

 protected:
  void parse_byte(uint8_t byte);
  void handle_payload(const std::array<uint8_t, 5> &payload, uint8_t checksum);
  void handle_register_report(uint8_t reg, uint8_t value);
  void handle_telemetry_33(const std::array<uint8_t, 5> &payload);
  void handle_telemetry_43(const std::array<uint8_t, 5> &payload);
  void handle_event_15(const std::array<uint8_t, 5> &payload, uint8_t checksum);
  void handle_light_status(uint8_t value);
  void handle_presence_report(const std::array<uint8_t, 5> &payload);
  void handle_power_report(const std::array<uint8_t, 5> &payload);
  void send_keepalive_cycle();
  void send_frame(const std::array<uint8_t, 5> &payload, uint8_t checksum, const char *label);
  void update_state_from_index(int index);

  enum class ParserState {
    WAIT_STX,
    READ_ASCII,
    WAIT_CHECKSUM,
  };

  static constexpr size_t kPayloadAsciiLength = 10;

  ParserState parser_state_{ParserState::WAIT_STX};
  std::array<char, kPayloadAsciiLength> ascii_buffer_{};
  size_t ascii_length_{0};
  bool awaiting_checksum_{false};

  PanasonicWhisperGreenFan *fan_{nullptr};
  PanasonicWhisperGreenLight *light_{nullptr};
  PanasonicWhisperGreenPresence *presence_{nullptr};
  sensor::Sensor *power_sensor_{nullptr};
  sensor::Sensor *speed_sensor_{nullptr};
  int active_speed_index_{0};
  uint8_t last_speed_raw_{0};
  uint32_t last_fan_command_millis_{0};
  uint32_t last_light_command_millis_{0};
  bool light_state_{false};
  bool presence_state_{false};
  float power_multiplier_{0.04f};
  float power_offset_{0.0f};
  uint16_t last_speed_value_{0};
  bool speed_valid_{false};
};

class PanasonicWhisperGreenFan : public fan::Fan {
 public:
  void set_parent(PanasonicWhisperGreenHub *parent) { this->parent_ = parent; }
  fan::FanTraits get_traits() override;
  void control(const fan::FanCall &call) override;

  void apply_speed_index(int index);
  void apply_raw_speed(uint8_t raw, uint8_t flags);

 protected:
  PanasonicWhisperGreenHub *parent_{nullptr};
};

class PanasonicWhisperGreenLight : public light::LightOutput {
 public:
  void set_parent(PanasonicWhisperGreenHub *parent) { this->parent_ = parent; }
  light::LightTraits get_traits() override;
  void setup_state(light::LightState *state) override;
  void write_state(light::LightState *state) override;
  void handle_remote_state(bool on);

 protected:
  PanasonicWhisperGreenHub *parent_{nullptr};
  light::LightState *state_{nullptr};
  bool current_state_{false};
};

class PanasonicWhisperGreenPresence : public binary_sensor::BinarySensor, public Component {
 public:
  void set_parent(PanasonicWhisperGreenHub *parent) { this->parent_ = parent; }

 protected:
  PanasonicWhisperGreenHub *parent_{nullptr};
};

}  // namespace panasonic_whispergreen
}  // namespace esphome


