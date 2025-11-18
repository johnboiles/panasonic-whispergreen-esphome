#include "panasonic_whispergreen.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <array>
#include <cctype>
#include <cstdio>
#include <string>

namespace esphome {
namespace panasonic_whispergreen {

static const char *const TAG = "panasonic_whispergreen";

namespace {

struct SpeedCommand {
  const char *label;
  uint8_t register_id;
  std::array<uint8_t, 5> payload;
  uint8_t checksum;
};

constexpr std::array<uint8_t, 5> kFanOffPayload = {0x00, 0x50, 0x00, 0x00, 0x10};
constexpr uint8_t kFanOffChecksum = 0xF8;
constexpr uint8_t kFanOffRegister = 0x00;

constexpr SpeedCommand kSpeedCommands[] = {
    {"low", 0xE1, {0x00, 0x50, 0x10, 0x10, 0x10}, 0xF8},
    {"medium", 0xC3, {0x00, 0x50, 0x30, 0x10, 0x10}, 0xFA},
    {"boost", 0xE6, {0x00, 0x50, 0x80, 0x10, 0x10}, 0xF1},
};

constexpr std::array<uint8_t, 5> kLightOffPayload = {0x22, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t kLightOffChecksum = 0xFC;
constexpr std::array<uint8_t, 5> kLightOnPayload = {0x22, 0x00, 0x10, 0x00, 0x00};
constexpr uint8_t kLightOnChecksum = 0xFD;

constexpr std::array<uint8_t, 5> kKeepalivePingPayload = {0x02, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t kKeepalivePingChecksum = 0xFE;
constexpr std::array<uint8_t, 5> kKeepaliveStatus20Payload = {0x50, 0x20, 0x00, 0x00, 0x00};
constexpr uint8_t kKeepaliveStatus20Checksum = 0xFB;
constexpr std::array<uint8_t, 5> kKeepaliveStatus30Payload = {0x50, 0x30, 0x00, 0x00, 0x00};
constexpr uint8_t kKeepaliveStatus30Checksum = 0xFA;
constexpr uint32_t kKeepaliveIntervalMs = 10'000;

constexpr size_t kSpeedCount = sizeof(kSpeedCommands) / sizeof(SpeedCommand);

std::string payload_to_string(const std::array<uint8_t, 5> &payload) {
  char buffer[3 * payload.size()]{};
  char *out = buffer;
  for (size_t i = 0; i < payload.size(); i++) {
    int written = snprintf(out, 4, "%02X ", payload[i]);
    out += written;
  }
  if (out != buffer)
    *(out - 1) = '\0';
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

void PanasonicWhisperGreenHub::set_fan(PanasonicWhisperGreenFan *fan) { this->fan_ = fan; }

void PanasonicWhisperGreenHub::set_light(PanasonicWhisperGreenLight *light) {
  this->light_ = light;
  if (this->light_ != nullptr) {
    this->light_->handle_remote_state(this->light_state_);
  }
}

void PanasonicWhisperGreenHub::set_presence_sensor(PanasonicWhisperGreenPresence *presence) {
  this->presence_ = presence;
  if (this->presence_ != nullptr) {
    this->presence_->publish_state(this->presence_state_);
  }
}

void PanasonicWhisperGreenHub::set_power_sensor(sensor::Sensor *sensor) { this->power_sensor_ = sensor; }

void PanasonicWhisperGreenHub::setup() {
  this->parser_state_ = ParserState::WAIT_STX;
  this->ascii_length_ = 0;
  this->awaiting_checksum_ = false;
  this->active_speed_index_ = 0;
  this->light_state_ = false;

  this->set_timeout("keepalive_init", 2000, [this]() { this->send_keepalive_cycle(); });
  this->set_interval("keepalive", kKeepaliveIntervalMs, [this]() { this->send_keepalive_cycle(); });
}

void PanasonicWhisperGreenHub::loop() {
  while (this->available()) {
    uint8_t byte;
    if (!this->read_byte(&byte)) {
      break;
    }
    this->parse_byte(byte);
  }
}

void PanasonicWhisperGreenHub::dump_config() {
  ESP_LOGCONFIG(TAG, "Panasonic WhisperGreen Hub");
  ESP_LOGCONFIG(TAG, "  Fan presets:");
  ESP_LOGCONFIG(TAG, "    off        -> payload %s (checksum 0x%02X)", payload_to_string(kFanOffPayload).c_str(),
                kFanOffChecksum);
  for (const auto &cmd : kSpeedCommands) {
    ESP_LOGCONFIG(TAG, "    %s -> payload %s (checksum 0x%02X)", cmd.label, payload_to_string(cmd.payload).c_str(),
                  cmd.checksum);
  }
  ESP_LOGCONFIG(TAG, "  Light commands:");
  ESP_LOGCONFIG(TAG, "    off        -> payload %s (checksum 0x%02X)", payload_to_string(kLightOffPayload).c_str(),
                kLightOffChecksum);
  ESP_LOGCONFIG(TAG, "    on         -> payload %s (checksum 0x%02X)", payload_to_string(kLightOnPayload).c_str(),
                kLightOnChecksum);
  ESP_LOGCONFIG(TAG, "  Keepalive: [02 00 00 00 00], [50 20 00 00 00], [50 30 00 00 00] every %.1f s",
                kKeepaliveIntervalMs / 1000.0f);
  ESP_LOGCONFIG(TAG, "  Power multiplier: %.3f", this->power_multiplier_);
}

void PanasonicWhisperGreenHub::request_fan_speed(int index) {
  if (index < 0)
    index = 0;
  if (index > static_cast<int>(kSpeedCount))
    index = static_cast<int>(kSpeedCount);

  if (millis() - this->last_fan_command_millis_ < 100) {
    ESP_LOGW(TAG, "Fan command throttled to avoid spamming the bus");
    return;
  }

  std::array<uint8_t, 5> payload{};
  uint8_t checksum = 0;
  const char *label = nullptr;

  if (index == 0) {
    payload = kFanOffPayload;
    checksum = kFanOffChecksum;
    label = "fan-off";
  } else {
    const auto &cmd = kSpeedCommands[index - 1];
    payload = cmd.payload;
    checksum = cmd.checksum;
    label = cmd.label;
  }

  this->send_frame(payload, checksum, label);
  this->last_fan_command_millis_ = millis();
}

void PanasonicWhisperGreenHub::request_light_state(bool on) {
  if (millis() - this->last_light_command_millis_ < 100) {
    ESP_LOGW(TAG, "Light command throttled to avoid spamming the bus");
    return;
  }
  if (on) {
    this->send_frame(kLightOnPayload, kLightOnChecksum, "light-on");
  } else {
    this->send_frame(kLightOffPayload, kLightOffChecksum, "light-off");
  }
  this->last_light_command_millis_ = millis();
}

void PanasonicWhisperGreenHub::parse_byte(uint8_t byte) {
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

void PanasonicWhisperGreenHub::handle_payload(const std::array<uint8_t, 5> &payload, uint8_t checksum) {
  uint8_t sum = compute_sum(payload);
  uint8_t twos = twos_complement(sum);
  uint8_t offset = static_cast<uint8_t>(checksum - twos);

  ESP_LOGV(TAG, "RX %s | checksum=0x%02X offset=0x%02X", payload_to_string(payload).c_str(), checksum, offset);

  switch (payload[0]) {
    case 0x01:
      this->handle_register_report(payload[2], payload[4]);
      break;
    case 0x13:
      this->handle_presence_report(payload);
      break;
    case 0x22:
      this->handle_light_status(payload[2]);
      break;
    case 0x33:
      this->handle_telemetry_33(payload);
      break;
    default:
      break;
  }
}

void PanasonicWhisperGreenHub::handle_register_report(uint8_t reg, uint8_t value) {
  if (value != 0x01 || this->fan_ == nullptr)
    return;

  if (reg == kFanOffRegister) {
    this->active_speed_index_ = 0;
    this->fan_->apply_speed_index(0);
    return;
  }
  for (size_t i = 0; i < kSpeedCount; i++) {
    if (kSpeedCommands[i].register_id == reg) {
      this->active_speed_index_ = static_cast<int>(i + 1);
      this->fan_->apply_speed_index(this->active_speed_index_);
      return;
    }
  }
}

void PanasonicWhisperGreenHub::handle_light_status(uint8_t value) {
  bool on = (value != 0x00);
  if (on == this->light_state_)
    return;
  this->light_state_ = on;
  if (this->light_ != nullptr) {
    this->light_->handle_remote_state(on);
  }
}

void PanasonicWhisperGreenHub::handle_telemetry_33(const std::array<uint8_t, 5> &payload) {
  if (this->fan_ != nullptr) {
    this->fan_->apply_raw_speed(payload[1], payload[2]);
  }
  this->handle_power_report(payload[1]);
}

void PanasonicWhisperGreenHub::handle_presence_report(const std::array<uint8_t, 5> &payload) {
  bool present = (payload[1] == 0x20);
  if (present == this->presence_state_)
    return;
  this->presence_state_ = present;
  ESP_LOGI(TAG, "Presence report: b1=0x%02X b2=0x%02X -> %s", payload[1], payload[2],
           present ? "occupied" : "vacant");
  if (this->presence_ != nullptr) {
    this->presence_->publish_state(present);
  }
}

void PanasonicWhisperGreenHub::handle_power_report(uint8_t raw_value) {
  if (this->power_sensor_ == nullptr)
    return;
  const float watts = raw_value * this->power_multiplier_;
  this->power_sensor_->publish_state(watts);
}

void PanasonicWhisperGreenHub::send_keepalive_cycle() {
  ESP_LOGV(TAG, "Sending keepalive sequence");
  this->send_frame(kKeepalivePingPayload, kKeepalivePingChecksum, "keepalive-ping");
  this->send_frame(kKeepaliveStatus20Payload, kKeepaliveStatus20Checksum, "keepalive-status-20");
  this->send_frame(kKeepaliveStatus30Payload, kKeepaliveStatus30Checksum, "keepalive-status-30");
}

void PanasonicWhisperGreenHub::send_frame(const std::array<uint8_t, 5> &payload, uint8_t checksum,
                                          const char *label) {
  this->write_byte(0x02);
  for (auto byte : payload) {
    char buf[3];
    snprintf(buf, sizeof(buf), "%02X", byte);
    this->write_array(reinterpret_cast<const uint8_t *>(buf), 2);
  }
  this->write_byte(0x03);
  this->write_byte(checksum);
  ESP_LOGV(TAG, "TX %s | checksum=0x%02X (%s)", payload_to_string(payload).c_str(), checksum,
           label != nullptr ? label : "n/a");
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
  if (this->parent_ == nullptr)
    return;

  int target_index = this->parent_->current_speed_index();

  if (call.get_state().has_value()) {
    if (!call.get_state().value()) {
      target_index = 0;
    } else if (target_index == 0) {
      target_index = 1;
    }
  }

  if (call.get_speed().has_value()) {
    int requested = call.get_speed().value();
    requested = std::max(1, std::min(static_cast<int>(kSpeedCount), requested));
    target_index = requested;
  }

  this->parent_->request_fan_speed(target_index);
}

void PanasonicWhisperGreenFan::apply_speed_index(int index) {
  index = std::max(0, std::min(static_cast<int>(kSpeedCount), index));
  bool new_state = index != 0;
  bool changed = (this->state != new_state) || (this->speed != index);
  this->state = new_state;
  this->speed = index;
  if (changed) {
    this->publish_state();
  }
}

void PanasonicWhisperGreenFan::apply_raw_speed(uint8_t raw, uint8_t flags) {
  ESP_LOGD(TAG, "Fan telemetry: raw speed 0x%02X flags 0x%02X", raw, flags);
}

light::LightTraits PanasonicWhisperGreenLight::get_traits() {
  light::LightTraits traits;
  traits.set_supported_color_modes({light::ColorMode::ON_OFF});
  return traits;
}

void PanasonicWhisperGreenLight::setup_state(light::LightState *state) {
  this->state_ = state;
  state->current_values_as_binary(&this->current_state_);
}

void PanasonicWhisperGreenLight::write_state(light::LightState *state) {
  bool binary{};
  state->current_values_as_binary(&binary);
  if (this->parent_ != nullptr) {
    this->parent_->request_light_state(binary);
  }
}

void PanasonicWhisperGreenLight::handle_remote_state(bool on) {
  if (this->state_ == nullptr)
    return;
  if (this->current_state_ == on)
    return;
  this->current_state_ = on;
  auto call = this->state_->make_call();
  call.set_state(on);
  call.perform();
}

}  // namespace panasonic_whispergreen
}  // namespace esphome


