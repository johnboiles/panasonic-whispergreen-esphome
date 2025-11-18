#include "panasonic_whispergreen.h"

#include "esphome/core/log.h"
#include "esphome/core/hal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <optional>
#include <string>

namespace esphome {
namespace panasonic_whispergreen {

static const char *const TAG = "panasonic_whispergreen.fan";

namespace {

struct SpeedCommand {
  const char *label;
  uint8_t register_id;
  std::array<uint8_t, 5> payload;
  uint8_t checksum;
};

constexpr std::array<uint8_t, 5> kOffPayload = {0x00, 0x50, 0x00, 0x00, 0x10};
constexpr uint8_t kOffChecksum = 0xF8;
constexpr uint8_t kOffRegister = 0x00;

constexpr SpeedCommand kSpeedCommands[] = {
    {"low", 0xE1, {0x00, 0x50, 0x10, 0x10, 0x10}, 0xF8},
    {"medium", 0xC3, {0x00, 0x50, 0x30, 0x10, 0x10}, 0xFA},
    {"boost", 0xE6, {0x00, 0x50, 0x80, 0x10, 0x10}, 0xF1},
};

constexpr size_t kSpeedCount = sizeof(kSpeedCommands) / sizeof(SpeedCommand);

std::string payload_to_string(const std::array<uint8_t, 5> &payload) {
  char buffer[3 * payload.size()]{};
  char *out = buffer;
  for (size_t i = 0; i < payload.size(); i++) {
    int written = snprintf(out, 4, "%02X ", payload[i]);
    out += written;
  }
  if (out != buffer) {
    *(out - 1) = '\0';
  }
  return std::string(buffer);
}

uint8_t compute_sum(const std::array<uint8_t, 5> &payload) {
  uint16_t total = 0;
  for (auto value : payload) {
    total += value;
  }
  return static_cast<uint8_t>(total & 0xFF);
}

uint8_t twos_complement(uint8_t value) { return static_cast<uint8_t>(-static_cast<int8_t>(value)); }

}  // namespace

void PanasonicWhisperGreenFan::setup() {
  this->parser_state_ = ParserState::WAIT_STX;
  this->ascii_length_ = 0;
  this->awaiting_checksum_ = false;
  this->active_speed_index_ = 0;
  this->last_command_millis_ = 0;
}

void PanasonicWhisperGreenFan::loop() {
  while (this->available()) {
    uint8_t byte;
    if (!this->read_byte(&byte)) {
      break;
    }
    this->parse_byte(byte);
  }
}

void PanasonicWhisperGreenFan::dump_config() {
  ESP_LOGCONFIG(TAG, "Panasonic WhisperGreen Fan");
  this->dump_traits_(TAG, "  ");
  ESP_LOGCONFIG(TAG, "  Available preset commands:");
  ESP_LOGCONFIG(TAG, "    off        -> payload %s (checksum 0x%02X)", payload_to_string(kOffPayload).c_str(),
                kOffChecksum);
  for (size_t i = 0; i < kSpeedCount; i++) {
    ESP_LOGCONFIG(TAG, "    %s -> payload %s (checksum 0x%02X)", kSpeedCommands[i].label,
                  payload_to_string(kSpeedCommands[i].payload).c_str(), kSpeedCommands[i].checksum);
  }
}

fan::FanTraits PanasonicWhisperGreenFan::get_traits() {
  fan::FanTraits traits;
  traits.set_oscillation(false);
  traits.set_direction(false);
  traits.set_speed(true);
  traits.set_supported_speed_count(kSpeedCount);
  return traits;
}

void PanasonicWhisperGreenFan::control(const fan::FanCall &call) {
  int target_index = this->active_speed_index_;

  if (call.get_state().has_value()) {
    if (!call.get_state().value()) {
      target_index = 0;
    } else if (target_index == 0) {
      target_index = 1;  // default to the first preset if only state requested
    }
  }

  if (call.get_speed().has_value()) {
    int requested = call.get_speed().value();
    requested = std::max(1, std::min(static_cast<int>(kSpeedCount), requested));
    target_index = requested;
  }

  if (target_index != this->active_speed_index_) {
    this->send_command(target_index);
    // Optimistically update; the fan should echo the register change shortly after.
    this->update_state_from_index(target_index);
  } else if (call.get_state().has_value()) {
    // No change needed, but synchronize state to the requested value.
    this->update_state_from_index(target_index);
  }
}

void PanasonicWhisperGreenFan::parse_byte(uint8_t byte) {
  switch (this->parser_state_) {
    case ParserState::WAIT_STX:
      if (byte == 0x02) {
        this->parser_state_ = ParserState::READ_ASCII;
        this->ascii_length_ = 0;
      }
      break;

    case ParserState::READ_ASCII:
      if (byte == 0x03) {
        if (this->ascii_length_ == 0) {
          ESP_LOGW(TAG, "Received ETX with empty payload");
          this->parser_state_ = ParserState::WAIT_STX;
          break;
        }
        this->parser_state_ = ParserState::WAIT_CHECKSUM;
        this->awaiting_checksum_ = true;
      } else if (std::isxdigit(static_cast<unsigned char>(byte))) {
        if (this->ascii_length_ < kPayloadAsciiLength) {
          this->ascii_buffer_[this->ascii_length_++] = static_cast<char>(byte);
        } else {
          ESP_LOGW(TAG, "Payload overrun; discarding frame");
          this->parser_state_ = ParserState::WAIT_STX;
        }
      } else {
        ESP_LOGW(TAG, "Unexpected byte 0x%02X in payload", byte);
        this->parser_state_ = ParserState::WAIT_STX;
      }
      break;

    case ParserState::WAIT_CHECKSUM:
      if (!this->awaiting_checksum_) {
        this->parser_state_ = ParserState::WAIT_STX;
        break;
      }
      this->awaiting_checksum_ = false;
      if (this->ascii_length_ != kPayloadAsciiLength) {
        ESP_LOGW(TAG, "Invalid payload length (%u bytes)", static_cast<unsigned>(this->ascii_length_));
        this->parser_state_ = ParserState::WAIT_STX;
        break;
      }
      {
        std::array<uint8_t, 5> payload{};
        bool valid = true;
        for (size_t i = 0; i < payload.size(); i++) {
          char hi = this->ascii_buffer_[i * 2];
          char lo = this->ascii_buffer_[i * 2 + 1];
          auto convert = [](char c) -> int {
            if (c >= '0' && c <= '9')
              return c - '0';
            if (c >= 'A' && c <= 'F')
              return c - 'A' + 10;
            if (c >= 'a' && c <= 'f')
              return c - 'a' + 10;
            return -1;
          };
          int hi_val = convert(hi);
          int lo_val = convert(lo);
          if (hi_val < 0 || lo_val < 0) {
            valid = false;
            break;
          }
          payload[i] = static_cast<uint8_t>((hi_val << 4) | lo_val);
        }
        if (valid) {
          this->handle_payload(payload, byte);
        } else {
          ESP_LOGW(TAG, "Failed to parse payload hex string");
        }
      }
      this->parser_state_ = ParserState::WAIT_STX;
      this->ascii_length_ = 0;
      break;
  }
}

void PanasonicWhisperGreenFan::handle_payload(const std::array<uint8_t, 5> &payload, uint8_t checksum) {
  uint8_t sum = compute_sum(payload);
  uint8_t twos = twos_complement(sum);
  uint8_t offset = static_cast<uint8_t>(checksum - twos);

  ESP_LOGV(TAG, "RX %s | checksum=0x%02X offset=0x%02X", payload_to_string(payload).c_str(), checksum, offset);

  switch (payload[0]) {
    case 0x01:
      this->handle_register_report(payload[2], payload[4]);
      break;
    case 0x33:
      this->handle_telemetry_33(payload);
      break;
    case 0x51:
      this->handle_event_51(payload, checksum);
      break;
    default:
      break;
  }
}

void PanasonicWhisperGreenFan::handle_register_report(uint8_t reg, uint8_t value) {
  ESP_LOGV(TAG, "Register report 0x%02X = 0x%02X", reg, value);
  if (value != 0x01)
    return;

  if (reg == kOffRegister) {
    this->update_state_from_index(0);
    return;
  }

  for (size_t i = 0; i < kSpeedCount; i++) {
    if (kSpeedCommands[i].register_id == reg) {
      this->update_state_from_index(static_cast<int>(i + 1));
      return;
    }
  }
}

void PanasonicWhisperGreenFan::handle_telemetry_33(const std::array<uint8_t, 5> &payload) {
  this->last_speed_raw_ = payload[1];
  ESP_LOGD(TAG, "Fan telemetry: raw speed 0x%02X flags 0x%02X", payload[1], payload[2]);
}

void PanasonicWhisperGreenFan::handle_event_51(const std::array<uint8_t, 5> &payload, uint8_t checksum) {
  uint16_t value = static_cast<uint16_t>(payload[3] << 8) | payload[4];
  ESP_LOGD(TAG, "Event 0x51 code=0x%02X register=0x%02X value=0x%04X checksum=0x%02X", payload[1], payload[2], value,
           checksum);
}

void PanasonicWhisperGreenFan::update_state_from_index(int index) {
  if (index < 0)
    index = 0;
  if (index > static_cast<int>(kSpeedCount))
    index = static_cast<int>(kSpeedCount);

  this->active_speed_index_ = index;
  this->state = index != 0;
  this->speed = index;
  this->publish_state();
}

void PanasonicWhisperGreenFan::send_command(size_t index) {
  if (millis() - this->last_command_millis_ < 100) {
    ESP_LOGW(TAG, "Command throttled to avoid spamming the bus");
    return;
  }

  std::array<uint8_t, 5> payload{};
  uint8_t checksum = 0;

  if (index == 0) {
    payload = kOffPayload;
    checksum = kOffChecksum;
    ESP_LOGI(TAG, "Sending OFF command");
  } else {
    if (index > kSpeedCount) {
      ESP_LOGW(TAG, "Invalid speed index %u", static_cast<unsigned>(index));
      return;
    }
    const auto &cmd = kSpeedCommands[index - 1];
    payload = cmd.payload;
    checksum = cmd.checksum;
    ESP_LOGI(TAG, "Sending command for %s", cmd.label);
  }

  this->write_byte(0x02);
  std::string ascii_payload;
  for (auto byte : payload) {
    char buf[3];
    snprintf(buf, sizeof(buf), "%02X", byte);
    ascii_payload.append(buf, 2);
    this->write_array(reinterpret_cast<const uint8_t *>(buf), 2);
  }
  this->write_byte(0x03);
  this->write_byte(checksum);
  ESP_LOGV(TAG, "TX %s | checksum=0x%02X", payload_to_string(payload).c_str(), checksum);
  this->last_command_millis_ = millis();
}

}  // namespace panasonic_whispergreen
}  // namespace esphome


