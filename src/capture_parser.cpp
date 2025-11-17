#include "whispergreen/capture_parser.hpp"

#include "whispergreen/packet.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace whispergreen {

namespace {

struct Event {
    double time;
    double duration;
    uint8_t value;
    std::string error;
};

std::string trim(std::string value) {
    auto is_space = [](unsigned char ch) { return std::isspace(ch) != 0; };
    while (!value.empty() && is_space(static_cast<unsigned char>(value.front()))) {
        value.erase(value.begin());
    }
    while (!value.empty() && is_space(static_cast<unsigned char>(value.back()))) {
        value.pop_back();
    }
    return value;
}

std::vector<std::string> split_csv_line(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    bool in_quotes = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (in_quotes) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
                field.push_back('"');
                ++i;
            } else if (c == '"') {
                in_quotes = false;
            } else {
                field.push_back(c);
            }
        } else {
            if (c == '"') {
                in_quotes = true;
            } else if (c == ',') {
                fields.push_back(field);
                field.clear();
            } else {
                field.push_back(c);
            }
        }
    }
    fields.push_back(field);
    return fields;
}

Direction infer_direction(const std::string& channel_name) {
    if (channel_name.find("RX") != std::string::npos) {
        return Direction::FanToModule;
    }
    return Direction::ModuleToFan;
}

}  // namespace

std::vector<Frame> parse_capture_file(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("Unable to open capture file: " + path.string());
    }

    std::string header;
    if (!std::getline(input, header)) {
        return {};
    }

    std::map<std::string, std::vector<Event>> channels;
    std::string line;
    while (std::getline(input, line)) {
        if (line.empty()) {
            continue;
        }
        auto fields = split_csv_line(line);
        if (fields.size() < 5) {
            continue;
        }
        std::string name = trim(fields[0]);
        if (name.size() >= 2 && name.front() == '"' && name.back() == '"') {
            name = name.substr(1, name.size() - 2);
        }

        double start_time = 0.0;
        double duration = 0.0;
        try {
            start_time = std::stod(fields[2]);
            duration = std::stod(fields[3]);
        } catch (const std::exception&) {
            continue;
        }

        std::string data_field = trim(fields[4]);
        if (data_field.size() >= 2 && data_field.front() == '"' && data_field.back() == '"') {
            data_field = data_field.substr(1, data_field.size() - 2);
        }
        if (data_field.rfind("0x", 0) != 0 || data_field.size() != 4) {
            continue;
        }
        uint8_t value;
        try {
            value = static_cast<uint8_t>(std::stoi(data_field, nullptr, 16));
        } catch (const std::exception&) {
            continue;
        }

        std::string error_field;
        if (fields.size() > 5) {
            error_field = fields[5];
            if (!error_field.empty() && error_field.front() == '"' && error_field.back() == '"') {
                error_field = error_field.substr(1, error_field.size() - 2);
            }
        }

        channels[name].push_back(Event{start_time, duration, value, error_field});
    }

    std::vector<Frame> frames;
    for (auto& [channel_name, events] : channels) {
        std::sort(events.begin(), events.end(),
                  [](const Event& a, const Event& b) { return a.time < b.time; });

        bool in_packet = false;
        double packet_start = 0.0;
        std::vector<Event> payload_events;
        for (std::size_t idx = 0; idx < events.size(); ++idx) {
            const Event& event = events[idx];
            if (event.value == 0x02) {
                in_packet = true;
                packet_start = event.time;
                payload_events.clear();
                continue;
            }
            if (!in_packet) {
                continue;
            }
            if (event.value == 0x03) {
                if (idx + 1 >= events.size()) {
                    throw std::runtime_error("Malformed capture: ETX without checksum");
                }
                const Event& checksum_event = events[idx + 1];
                idx += 1;
                std::string ascii;
                ascii.reserve(payload_events.size());
                for (const auto& payload_event : payload_events) {
                    ascii.push_back(static_cast<char>(payload_event.value));
                }
                Packet packet = make_packet_from_ascii(ascii, checksum_event.value);
                frames.push_back(Frame{
                    infer_direction(channel_name),
                    packet_start,
                    event.time,
                    std::move(packet),
                    channel_name,
                    path});
                in_packet = false;
                payload_events.clear();
                continue;
            }
            payload_events.push_back(event);
        }
        if (in_packet) {
            throw std::runtime_error("Malformed capture: unterminated packet in " + channel_name);
        }
    }

    std::sort(frames.begin(), frames.end(),
              [](const Frame& a, const Frame& b) { return a.start_time < b.start_time; });

    return frames;
}

}  // namespace whispergreen


