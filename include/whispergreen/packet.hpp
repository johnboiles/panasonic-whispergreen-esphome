#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace whispergreen {

enum class Direction {
    ModuleToFan,
    FanToModule
};

struct Packet {
    std::vector<uint8_t> payload;
    std::vector<uint8_t> original_payload;
    std::string ascii;
    uint8_t checksum;
    uint8_t checksum_original;

    uint8_t sum() const;
    uint8_t twos_complement_sum() const;
    uint8_t checksum_offset() const;
    std::string payload_hex() const;
    std::string original_payload_hex() const;
    std::string ascii_with_spaces() const;
};

Packet make_packet_from_ascii(const std::string& ascii, uint8_t checksum);

}  // namespace whispergreen




