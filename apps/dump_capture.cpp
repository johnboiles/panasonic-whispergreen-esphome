#include "whispergreen/capture_parser.hpp"
#include "whispergreen/decoder.hpp"

#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <sstream>

namespace {

std::string direction_to_string(whispergreen::Direction direction) {
    switch (direction) {
        case whispergreen::Direction::ModuleToFan:
            return "module->fan";
        case whispergreen::Direction::FanToModule:
            return "fan->module";
    }
    return "unknown";
}

void print_usage(const char* executable) {
    std::cerr << "Usage: " << executable << " <capture.csv> [more.csv...]\n";
}

std::string byte_to_string(uint8_t value) {
    std::ostringstream oss;
    oss << "0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
        << static_cast<int>(value);
    return oss.str();
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    for (int arg_index = 1; arg_index < argc; ++arg_index) {
        const std::filesystem::path path(argv[arg_index]);
        std::cout << "=== " << path << " ===" << std::endl;
        whispergreen::Frame first_frame{};
        std::vector<whispergreen::Frame> frames;
        try {
            frames = whispergreen::parse_capture_file(path);
        } catch (const std::exception& ex) {
            std::cerr << "Failed to parse " << path << ": " << ex.what() << std::endl;
            return 2;
        }

        if (frames.empty()) {
            std::cout << "No frames found" << std::endl;
            continue;
        }
        double base_time = frames.front().start_time;

        std::map<std::string, std::size_t> histogram;
        for (const auto& frame : frames) {
            const double relative = frame.start_time - base_time;
            const auto interpretation = whispergreen::interpret_packet(frame.packet);

            std::cout << std::fixed << std::setprecision(6)
                      << "[" << relative << "s] "
                      << std::setw(12) << std::left << direction_to_string(frame.direction)
                      << " ascii=" << frame.packet.ascii
                      << " | ascii_spaced=" << frame.packet.ascii_with_spaces()
                      << " | raw_hex=" << frame.packet.original_payload_hex()
                      << " | bytes=" << frame.packet.payload_hex()
                      << " | checksum_raw=" << byte_to_string(frame.packet.checksum_original)
                      << " | checksum=" << byte_to_string(frame.packet.checksum)
                      << " | offset=" << byte_to_string(frame.packet.checksum_offset())
                      << " | " << interpretation.summary
                      << std::endl;

            for (const auto& detail : interpretation.details) {
                std::cout << "    - " << detail << std::endl;
            }

            std::string histogram_key =
                direction_to_string(frame.direction) + " " + frame.packet.ascii;
            histogram[histogram_key] += 1;
        }

        std::cout << "\nSummary for " << path.filename() << ":" << std::endl;
        for (const auto& [key, count] : histogram) {
            std::cout << "  " << std::setw(4) << count << "  " << key << std::endl;
        }
        std::cout << std::endl;
    }

    return 0;
}


