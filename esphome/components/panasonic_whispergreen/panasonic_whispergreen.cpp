#include "panasonic_whispergreen.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <array>
#include <cctype>
#include <cstdio>
#include <iomanip>
#include <sstream>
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

constexpr std::array<uint8_t, 5> kFanOffPayload = {0x00, 0x05, 0x00, 0x00, 0x01};
constexpr uint8_t kFanOffChecksum = 0x8F;
constexpr uint8_t kFanOffRegister = 0x00;
constexpr uint8_t kRegisterActiveValue = 0x10;

constexpr SpeedCommand kSpeedCommands[] = {
    {"low", 0x1E, {0x00, 0x05, 0x01, 0x01, 0x01}, 0x8F},
    {"medium", 0x3C, {0x00, 0x05, 0x03, 0x01, 0x01}, 0xAF},
    {"boost", 0x6E, {0x00, 0x05, 0x08, 0x01, 0x01}, 0x1F},
};

constexpr std::array<uint8_t, 5> kLightOffPayload = {0x22, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t kLightOffChecksum = 0xCF;
constexpr std::array<uint8_t, 5> kLightOnPayload = {0x22, 0x00, 0x01, 0x00, 0x00};
constexpr uint8_t kLightOnChecksum = 0xDF;

constexpr std::array<uint8_t, 5> kKeepalivePingPayload = {0x20, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t kKeepalivePingChecksum = 0xEF;
constexpr std::array<uint8_t, 5> kKeepaliveStatus20Payload = {0x05, 0x02, 0x00, 0x00, 0x00};
constexpr uint8_t kKeepaliveStatus20Checksum = 0xBF;
constexpr std::array<uint8_t, 5> kKeepaliveStatus30Payload = {0x05, 0x03, 0x00, 0x00, 0x00};
constexpr uint8_t kKeepaliveStatus30Checksum = 0xAF;
constexpr uint32_t kKeepaliveIntervalMs = 10'000;

constexpr size_t kSpeedCount = sizeof(kSpeedCommands) / sizeof(SpeedCommand);

constexpr uint8_t kGroupRegisterReport = 0x10;
constexpr uint8_t kGroupPresence = 0x31;
constexpr uint8_t kGroupLightStatus = 0x22;
constexpr uint8_t kGroupFanTelemetry = 0x33;
constexpr uint8_t kGroupPowerTelemetry = 0x34;
constexpr uint8_t kGroupEventReport = 0x15;

constexpr uint8_t kPresenceVacantValue = 0x01;
constexpr uint8_t kPresenceOccupiedValue = 0x02;

std::string payload_to_string(const std::array<uint8_t, 5> &payload) {
  std::ostringstream oss;
  for (size_t i = 0; i < payload.size(); i++) {
    if (i != 0)
      oss << ' ';
    oss << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
        << static_cast<int>(payload[i]);
  }
  return oss.str();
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

void PanasonicWhisperGreenHub::set_speed_sensor(sensor::Sensor *sensor) {
  this->speed_sensor_ = sensor;
  if (this->speed_sensor_ != nullptr && this->speed_valid_) {
    this->speed_sensor_->publish_state(static_cast<float>(this->last_speed_value_));
  }
}

void PanasonicWhisperGreenHub::setup() {
  this->parser_state_ = ParserState::WAIT_STX;
  this->ascii_length_ = 0;
  this->awaiting_checksum_ = false;
  this->active_speed_index_ = 0;
  this->light_state_ = false;
  this->speed_valid_ = false;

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
  ESP_LOGCONFIG(TAG, "  Keepalive: %s, %s, %s every %.1f s",
                payload_to_string(kKeepalivePingPayload).c_str(),
                payload_to_string(kKeepaliveStatus20Payload).c_str(),
                payload_to_string(kKeepaliveStatus30Payload).c_str(),
                kKeepaliveIntervalMs / 1000.0f);
  ESP_LOGCONFIG(TAG, "  Power multiplier: %.3f", this->power_multiplier_);
  ESP_LOGCONFIG(TAG, "  Power offset: %.3f W", this->power_offset_);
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
                char lo = this->ascii_buffer_[i * 2];
                char hi = this->ascii_buffer_[i * 2 + 1];
                auto convert = [](char c) -> int {
                  if (c >= '0' && c <= '9')
                    return c - '0';
                  if (c >= 'A' && c <= 'F')
                    return c - 'A' + 10;
                  if (c >= 'a' && c <= 'f')
                    return c - 'a' + 10;
                  return -1;
                };
                int lo_val = convert(lo);
                int hi_val = convert(hi);
                if (hi_val < 0 || lo_val < 0) {
                  valid = false;
                  break;
                }
                payload[i] = static_cast<uint8_t>((hi_val << 4) | lo_val);
              }
              if (valid) {
                const uint8_t checksum_converted =
                    static_cast<uint8_t>(((byte & 0x0F) << 4) | ((byte & 0xF0) >> 4));
                this->handle_payload(payload, checksum_converted);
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
    case kGroupRegisterReport:
      this->handle_register_report(payload[2], payload[4]);
      break;
    case kGroupPresence:
      this->handle_presence_report(payload);
      break;
    case kGroupLightStatus:
      this->handle_light_status(payload[2]);
      break;
    case kGroupFanTelemetry:
      this->handle_telemetry_33(payload);
      break;
    case kGroupPowerTelemetry:
      this->handle_telemetry_43(payload);
      break;
    case kGroupEventReport:
      this->handle_event_15(payload, checksum);
      break;
    default:
      break;
  }
}

void PanasonicWhisperGreenHub::handle_register_report(uint8_t reg, uint8_t value) {
  if (value != kRegisterActiveValue || this->fan_ == nullptr)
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
  const uint16_t speed_value = static_cast<uint16_t>(((payload[2] & 0x0F) << 8) | payload[1]);
  this->last_speed_value_ = speed_value;
  this->speed_valid_ = true;
  if (this->speed_sensor_ != nullptr) {
    this->speed_sensor_->publish_state(static_cast<float>(speed_value));
  }
}

void PanasonicWhisperGreenHub::handle_telemetry_43(const std::array<uint8_t, 5> &payload) {
  this->handle_power_report(payload);
}

void PanasonicWhisperGreenHub::handle_event_15(const std::array<uint8_t, 5> &payload, uint8_t checksum) {
  const uint16_t data_field = static_cast<uint16_t>((payload[3] << 8) | payload[4]);
  ESP_LOGD(TAG, "Event %s code=0x%02X param=0x%02X data=0x%04X checksum=0x%02X",
           payload_to_string(payload).c_str(), payload[1], payload[2], data_field, checksum);
}

void PanasonicWhisperGreenHub::handle_presence_report(const std::array<uint8_t, 5> &payload) {
  bool present = (payload[1] == kPresenceOccupiedValue);
  if (present == this->presence_state_)
    return;
  this->presence_state_ = present;
  ESP_LOGI(TAG, "Presence report: b1=0x%02X b2=0x%02X -> %s", payload[1], payload[2],
           present ? "occupied" : "vacant");
  if (this->presence_ != nullptr) {
    this->presence_->publish_state(present);
  }
}

void PanasonicWhisperGreenHub::handle_power_report(const std::array<uint8_t, 5> &payload) {
  if (this->power_sensor_ == nullptr)
    return;
  const uint8_t flags = payload[2];
  const uint16_t mantissa = static_cast<uint16_t>(((flags & 0x0F) << 8) | payload[1]);
  const float watts = static_cast<float>(mantissa) * this->power_multiplier_ + this->power_offset_;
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
  auto nibble_to_hex = [](uint8_t nibble) -> char {
    nibble &= 0x0F;
    return static_cast<char>(nibble < 10 ? ('0' + nibble) : ('A' + (nibble - 10)));
  };

  this->write_byte(0x02);
  for (auto byte : payload) {
    char chars[2] = {nibble_to_hex(byte & 0x0F), nibble_to_hex((byte >> 4) & 0x0F)};
    this->write_array(reinterpret_cast<const uint8_t *>(chars), 2);
  }
  this->write_byte(0x03);
  uint8_t checksum_raw = static_cast<uint8_t>(((checksum & 0x0F) << 4) | ((checksum & 0xF0) >> 4));
  this->write_byte(checksum_raw);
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


