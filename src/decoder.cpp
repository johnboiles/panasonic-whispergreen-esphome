#include "whispergreen/decoder.hpp"

#include <iomanip>
#include <sstream>

namespace whispergreen {

namespace {

std::string byte_to_string(uint8_t value) {
    std::ostringstream oss;
    oss << "0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
        << static_cast<int>(value);
    return oss.str();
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
            result.summary = "Keep-alive / status: group 0x01";
            std::ostringstream oss;
            oss << "register=" << byte_to_string(packet.payload[2])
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
                << " (" << static_cast<int>(raw_value) << ")";
            result.details.push_back(oss.str());
            break;
        }
        case 0x43: {
            result.summary = "Fan telemetry: group 0x43";
            uint8_t raw_value = packet.payload[1];
            std::ostringstream oss;
            oss << "secondary_status_raw=" << byte_to_string(raw_value)
                << " (" << static_cast<int>(raw_value) << ")";
            result.details.push_back(oss.str());
            break;
        }
        case 0x51: {
            result.summary = "Event report: group 0x51";
            uint16_t data_field = static_cast<uint16_t>(
                (static_cast<uint16_t>(packet.payload[3]) << 8) | packet.payload[4]);
            std::ostringstream oss;
            oss << "event_code=" << byte_to_string(packet.payload[1])
                << ", parameter=" << byte_to_string(packet.payload[2])
                << ", data=0x" << std::uppercase << std::hex << std::setw(4)
                << std::setfill('0') << data_field;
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




