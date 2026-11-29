#include "ai/movement.h"

#include <stdexcept>
#include <vector>

namespace tetris {

namespace {
int parse_int(const std::string& s, const std::string& spec, int min) {
    size_t used = 0;
    int k = 0;
    try {
        k = std::stoi(s, &used);
    } catch (const std::exception&) {
        throw std::invalid_argument("bad movement model: " + spec);
    }
    if (k < min || used != s.size()) throw std::invalid_argument("bad movement model: " + spec);
    return k;
}
}  // namespace

MovementModel MovementModel::parse(const std::string& spec) {
    if (spec == "v1") return v1();
    if (spec == "unlimited") return unlimited(true);
    if (spec == "harddrop") return unlimited(false);
    if (spec == "nes") return das();
    if (spec == "nes-charged") return das(16, 6, 16, true);
    const std::string latency = "latency:";
    if (spec.rfind(latency, 0) == 0) {
        const std::string rest = spec.substr(latency.size());
        if (rest.rfind("1/", 0) == 0) return rows_per_input_limit(parse_int(rest.substr(2), spec, 1));
        return inputs_per_row_limit(parse_int(rest, spec, 0));
    }
    const std::string das_prefix = "das:";
    if (spec.rfind(das_prefix, 0) == 0) {
        std::vector<std::string> parts;
        std::string cur;
        for (char c : spec.substr(das_prefix.size())) {
            if (c == ':') parts.push_back(cur), cur.clear();
            else cur += c;
        }
        parts.push_back(cur);
        if (parts.size() < 2 || parts.size() > 3) throw std::invalid_argument("bad movement model: " + spec);
        const int d = parse_int(parts[0], spec, 1);
        const int r = parse_int(parts[1], spec, 1);
        if (r > d) throw std::invalid_argument("das repeat must be <= delay: " + spec);
        return das(d, r, parts.size() == 3 ? parse_int(parts[2], spec, 1) : d);
    }
    throw std::invalid_argument("unknown movement model: " + spec);
}

std::string MovementModel::describe() const {
    switch (kind) {
        case MovementKind::V1: return "v1";
        case MovementKind::Unlimited: return soft_drop ? "unlimited" : "harddrop";
        case MovementKind::InputsPerRow:
            return rows_per_input > 1 ? "latency:1/" + std::to_string(rows_per_input)
                                      : "latency:" + std::to_string(inputs_per_row);
        case MovementKind::Das:
            if (das_delay == 16 && das_repeat == 6 && tap_interval == 16) return das_precharged ? "nes-charged" : "nes";
            return "das:" + std::to_string(das_delay) + ":" + std::to_string(das_repeat) + ":" + std::to_string(tap_interval) +
                   (das_precharged ? "+charged" : "");
    }
    return "?";
}

char to_char(Move m) { return "LRCWFDH"[static_cast<int>(m)]; }

}  // namespace tetris
