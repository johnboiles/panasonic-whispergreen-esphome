#pragma once

#include "whispergreen/packet.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace whispergreen {

struct Frame {
    Direction direction;
    double start_time;
    double end_time;
    Packet packet;
    std::string channel_name;
    std::filesystem::path source_file;
};

std::vector<Frame> parse_capture_file(const std::filesystem::path& path);

}  // namespace whispergreen




