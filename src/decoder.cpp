#include "whispergreen/decoder.hpp"

#include <iomanip>
#include <optional>
#include <sstream>
#include <string_view>

namespace whispergreen {

namespace {

std::string byte_to_string(uint8_t value) {
    std::ostringstream oss;
    oss << "0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
        << static_cast<int>(value);
    return oss.str();
}

struct RegisterDescriptor {
    uint8_t id;
    std::string_view label;
    std::string_view notes;
};

constexpr RegisterDescriptor kRegisterMap[] = {
    {0x00, "preset_slot_0", "Observed when selecting 0 CFM"},
    {0x05, "preset_slot_6", "Appears during ~80 CFM selection"},
    {0x23, "heartbeat", "Baseline status frame every cycle"},
    {0x46, "timer_profile", "Used by 20/40/60 minute boost capture"},
    {0x64, "preset_slot_4", "Appears during higher CFM selection"},
    {0x82, "preset_slot_2", "Appears when stepping through CFM presets"},
    {0xA5, "preset_slot_7", "Appears during ~90 CFM selection"},
    {0xC3, "preset_slot_3", "Appears during ~60 CFM selection"},
    {0xE1, "preset_slot_1", "Appears during ~30 CFM selection"},
    {0xE6, "factory_default", "Seen at power-up and boost/timer modes"},
};

std::string format_register(uint8_t reg) {
    for (const auto& descriptor : kRegisterMap) {
        if (descriptor.id == reg) {
            std::ostringstream oss;
            oss << byte_to_string(reg) << " (" << descriptor.label;
            if (!descriptor.notes.empty()) {
                oss << "; " << descriptor.notes;
            }
            oss << ")";
            return oss.str();
        }
    }
    return byte_to_string(reg);
}

std::optional<int> decode_bcd16(uint16_t value) {
    int result = 0;
    int multiplier = 1;
    for (int nibble = 0; nibble < 4; ++nibble) {
        int digit = value & 0xF;
        if (digit >= 10) {
            return std::nullopt;
        }
        result += digit * multiplier;
        multiplier *= 10;
        value >>= 4;
    }
    return result;
}

std::string_view event_code_label(uint8_t code) {
    switch (code) {
        case 0x20:
            return "parameter update (observed after module commands)";
        case 0x30:
            return "status confirmation";
        default:
            return "unknown";
    }
}

}  // namespace

Interpretation interpret_packet(const Packet& packet) {
    Interpretation result;
    if (packet.payload.empty()) {
        result.summary = "Empty payload";
        return result;
    }

    uint8_t sum = packet.sum();
    uint8_t twos = packet.twos_complement_sum();
    uint8_t offset = packet.checksum_offset();

    std::ostringstream checksum_info;
    checksum_info << "payload_sum=" << byte_to_string(sum)
                  << ", twos_complement=" << byte_to_string(twos)
                  << ", checksum=" << byte_to_string(packet.checksum)
                  << ", checksum_offset=" << byte_to_string(offset);
    result.details.push_back(checksum_info.str());

    const uint8_t type = packet.payload[0];
    switch (type) {
        case 0x01: {
            result.summary = "Register report: group 0x01";
            std::ostringstream oss;
            oss << "register=" << format_register(packet.payload[2])
                << ", value=" << byte_to_string(packet.payload[4]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x13: {
            result.summary = "Status block: group 0x13";
            std::ostringstream oss;
            oss << "descriptor=" << byte_to_string(packet.payload[1])
                << ", code=" << byte_to_string(packet.payload[2]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x21: {
            result.summary = "Status/event: group 0x21";
            std::ostringstream oss;
            oss << "raw bytes=" << packet.payload_hex();
            result.details.push_back(oss.str());
            break;
        }
        case 0x23: {
            result.summary = "Status/event: group 0x23";
            std::ostringstream oss;
            oss << "raw bytes=" << packet.payload_hex();
            result.details.push_back(oss.str());
            break;
        }
        case 0x33: {
            result.summary = "Fan telemetry: group 0x33";
            uint8_t raw_value = packet.payload[1];
            std::ostringstream oss;
            oss << "speed_or_state_raw=" << byte_to_string(raw_value)
                << " (" << static_cast<int>(raw_value) << ")"
                << ", flags=" << byte_to_string(packet.payload[2]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x43: {
            result.summary = "Fan telemetry: group 0x43";
            uint8_t raw_value = packet.payload[1];
            std::ostringstream oss;
            oss << "secondary_status_raw=" << byte_to_string(raw_value)
                << " (" << static_cast<int>(raw_value) << ")"
                << ", flags=" << byte_to_string(packet.payload[2]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x51: {
            result.summary = "Event report: group 0x51";
            uint16_t data_field = static_cast<uint16_t>(
                (static_cast<uint16_t>(packet.payload[3]) << 8) | packet.payload[4]);
            auto bcd_value = decode_bcd16(data_field);
            std::ostringstream oss;
            oss << "event_code=" << byte_to_string(packet.payload[1])
                << " (" << event_code_label(packet.payload[1]) << ")"
                << ", parameter=" << byte_to_string(packet.payload[2])
                << ", data=0x" << std::uppercase << std::hex << std::setw(4)
                << std::setfill('0') << data_field;
            oss << std::dec;
            if (bcd_value) {
                oss << " (bcd=" << *bcd_value << ")";
            }
            oss << ", parameter_label=" << format_register(packet.payload[2]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x61: {
            result.summary = "Status: group 0x61";
            result.details.push_back("raw bytes=" + packet.payload_hex());
            break;
        }
        case 0x00:
        case 0x02:
        case 0x20:
        case 0x22:
        case 0x50:
        case 0x60:
        case 0xA0: {
            result.summary = "Module command";
            std::ostringstream oss;
            oss << "command=" << byte_to_string(packet.payload[0])
                << ", field=" << byte_to_string(packet.payload[1]);
            result.details.push_back(oss.str());
            break;
        }
        default: {
            result.summary = "Unknown group " + byte_to_string(type);
            result.details.push_back("payload=" + packet.payload_hex());
            break;
        }
    }

    return result;
}

}  // namespace whispergreen




