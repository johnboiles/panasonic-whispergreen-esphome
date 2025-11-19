#include "whispergreen/packet.hpp"

#include <cctype>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace whispergreen {

namespace {

uint8_t hex_digit_value(char c) {
    if ('0' <= c && c <= '9') {
        return static_cast<uint8_t>(c - '0');
    }
    if ('a' <= c && c <= 'f') {
        return static_cast<uint8_t>(10 + (c - 'a'));
    }
    if ('A' <= c && c <= 'F') {
        return static_cast<uint8_t>(10 + (c - 'A'));
    }
    throw std::invalid_argument("Non-hex character in payload");
}

}  // namespace

Packet make_packet_from_ascii(const std::string& ascii, uint8_t checksum) {
    if (ascii.size() % 2 != 0) {
        throw std::invalid_argument("Payload length must be even");
    }
    Packet packet;
    packet.ascii = ascii;
    packet.payload.reserve(ascii.size() / 2);
    packet.original_payload.reserve(ascii.size() / 2);
    for (std::size_t i = 0; i < ascii.size(); i += 2) {
        uint8_t low = hex_digit_value(ascii[i]);
        uint8_t high = hex_digit_value(ascii[i + 1]);
        packet.original_payload.push_back(static_cast<uint8_t>((low << 4) | high));
        packet.payload.push_back(static_cast<uint8_t>((high << 4) | low));
    }
    packet.checksum_original = checksum;
    packet.checksum = static_cast<uint8_t>(((checksum & 0x0F) << 4) | ((checksum & 0xF0) >> 4));
    return packet;
}

uint8_t Packet::sum() const {
    uint16_t total = 0;
    for (uint8_t value : payload) {
        total = static_cast<uint16_t>((total + value) & 0xFF);
    }
    return static_cast<uint8_t>(total);
}

uint8_t Packet::twos_complement_sum() const {
    return static_cast<uint8_t>(-static_cast<int>(sum()));
}

uint8_t Packet::checksum_offset() const {
    return static_cast<uint8_t>(checksum - twos_complement_sum());
}

std::string Packet::payload_hex() const {
    std::ostringstream oss;
    for (std::size_t i = 0; i < payload.size(); ++i) {
        if (i != 0) {
            oss << ' ';
        }
        oss << std::uppercase << std::setfill('0') << std::setw(2)
            << std::hex << static_cast<int>(payload[i]);
    }
    return oss.str();
}

std::string Packet::original_payload_hex() const {
    std::ostringstream oss;
    for (std::size_t i = 0; i < original_payload.size(); ++i) {
        if (i != 0) {
            oss << ' ';
        }
        oss << std::uppercase << std::setfill('0') << std::setw(2)
            << std::hex << static_cast<int>(original_payload[i]);
    }
    return oss.str();
}

std::string Packet::ascii_with_spaces() const {
    std::string result;
    result.reserve(ascii.size() + ascii.size() / 2);
    for (std::size_t i = 0; i < ascii.size(); ++i) {
        if (i != 0 && i % 2 == 0) {
            result.push_back(' ');
        }
        result.push_back(ascii[i]);
    }
    return result;
}

}  // namespace whispergreen




