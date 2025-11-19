#include "whispergreen/decoder.hpp"

#include <iomanip>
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

const RegisterDescriptor kRegisterMap[] = {
    {0x00, "preset_slot_0", "Observed when selecting 0 CFM"},
    {0x50, "preset_slot_6", "Appears during ~80 CFM selection"},
    {0x32, "heartbeat", "Baseline status frame every cycle"},
    {0x46, "timer_profile", "Used by 20/40/60 minute boost capture"},
    {0x64, "preset_slot_4", "Appears during higher CFM selection"},
    {0x28, "preset_slot_2", "Appears when stepping through CFM presets"},
    {0x5A, "preset_slot_7", "Appears during ~90 CFM selection"},
    {0x3C, "preset_slot_3", "Appears during ~60 CFM selection"},
    {0x1E, "preset_slot_1", "Appears during ~30 CFM selection"},
    {0x6E, "factory_default", "Seen at power-up and boost/timer modes"},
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

bool decode_bcd16(uint16_t value, int &result) {
    result = 0;
    int multiplier = 1;
    for (int nibble = 0; nibble < 4; ++nibble) {
        int digit = value & 0xF;
        if (digit >= 10) {
            return false;
        }
        result += digit * multiplier;
        multiplier *= 10;
        value >>= 4;
    }
    return true;
}

std::string_view event_code_label(uint8_t code) {
    switch (code) {
        case 0x02:
            return "parameter update (observed after module commands)";
        case 0x03:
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
        case 0x10: {
            result.summary = "Register report: group 0x10";
            std::ostringstream oss;
            oss << "register=" << format_register(packet.payload[2])
                << ", value=" << byte_to_string(packet.payload[4]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x31: {
            result.summary = "Status block: group 0x31";
            std::ostringstream oss;
            oss << "descriptor=" << byte_to_string(packet.payload[1])
                << ", code=" << byte_to_string(packet.payload[2]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x12: {
            result.summary = "Status/event: group 0x12";
            std::ostringstream oss;
            oss << "raw bytes=" << packet.payload_hex();
            result.details.push_back(oss.str());
            break;
        }
        case 0x32: {
            result.summary = "Status/event: group 0x32";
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
        case 0x34: {
            result.summary = "Power telemetry: group 0x34";
            uint8_t raw_value = packet.payload[1];
            std::ostringstream oss;
            oss << "secondary_status_raw=" << byte_to_string(raw_value)
                << " (" << static_cast<int>(raw_value) << ")"
                << ", flags=" << byte_to_string(packet.payload[2]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x15: {
            result.summary = "Event report: group 0x15";
            uint16_t data_field = static_cast<uint16_t>(
                (static_cast<uint16_t>(packet.payload[3]) << 8) | packet.payload[4]);
            int bcd_value = 0;
            bool has_bcd = decode_bcd16(data_field, bcd_value);
            std::ostringstream oss;
            oss << "event_code=" << byte_to_string(packet.payload[1])
                << " (" << event_code_label(packet.payload[1]) << ")"
                << ", parameter=" << byte_to_string(packet.payload[2])
                << ", data=0x" << std::uppercase << std::hex << std::setw(4)
                << std::setfill('0') << data_field;
            oss << std::dec;
            if (has_bcd) {
                oss << " (bcd=" << bcd_value << ")";
            }
            oss << ", parameter_label=" << format_register(packet.payload[2]);
            result.details.push_back(oss.str());
            break;
        }
        case 0x16: {
            result.summary = "Status: group 0x16";
            result.details.push_back("raw bytes=" + packet.payload_hex());
            break;
        }
        case 0x00:
        case 0x02:
        case 0x20:
        case 0x22:
        case 0x05:
        case 0x06:
        case 0x0A: {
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




