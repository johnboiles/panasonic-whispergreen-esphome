#pragma once

#include "esphome/components/fan/fan.h"
#include "esphome/components/uart/uart.h"
#include "esphome/core/component.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace esphome {
namespace panasonic_whispergreen {

class PanasonicWhisperGreenFan : public fan::Fan, public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;

  fan::FanTraits get_traits() override;
  void control(const fan::FanCall &call) override;

 protected:
  void parse_byte(uint8_t byte);
  void handle_payload(const std::array<uint8_t, 5> &payload, uint8_t checksum);
  void handle_register_report(uint8_t reg, uint8_t value);
  void handle_telemetry_33(const std::array<uint8_t, 5> &payload);
  void handle_event_51(const std::array<uint8_t, 5> &payload, uint8_t checksum);
  void update_state_from_index(int index);
  void send_command(size_t index);

  enum class ParserState {
    WAIT_STX,
    READ_ASCII,
    WAIT_CHECKSUM,
  };

  static constexpr size_t kPayloadAsciiLength = 10;

  ParserState parser_state_{ParserState::WAIT_STX};
  std::array<char, kPayloadAsciiLength> ascii_buffer_{};
  size_t ascii_length_{0};
  uint8_t expected_checksum_{0};
  bool awaiting_checksum_{false};

  int active_speed_index_{0};
  uint8_t last_speed_raw_{0};
  uint32_t last_command_millis_{0};
};

}  // namespace panasonic_whispergreen
}  // namespace esphome


