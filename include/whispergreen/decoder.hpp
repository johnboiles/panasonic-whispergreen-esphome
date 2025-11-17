#pragma once

#include "whispergreen/packet.hpp"

#include <string>
#include <vector>

namespace whispergreen {

struct Interpretation {
    std::string summary;
    std::vector<std::string> details;
};

Interpretation interpret_packet(const Packet& packet);

}  // namespace whispergreen




