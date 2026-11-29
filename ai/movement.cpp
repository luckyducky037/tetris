#include "ai/movement.h"

#include <stdexcept>

namespace tetris {

MovementModel MovementModel::parse(const std::string& spec) {
    if (spec == "v1") return v1();
    if (spec == "unlimited") return unlimited(true);
    if (spec == "harddrop") return unlimited(false);
    const std::string prefix = "latency:";
    if (spec.rfind(prefix, 0) == 0) {
        size_t used = 0;
        const int k = std::stoi(spec.substr(prefix.size()), &used);
        if (k < 0 || used != spec.size() - prefix.size()) throw std::invalid_argument("bad latency: " + spec);
        return inputs_per_row_limit(k);
    }
    throw std::invalid_argument("unknown movement model: " + spec);
}

std::string MovementModel::describe() const {
    switch (kind) {
        case MovementKind::V1: return "v1";
        case MovementKind::Unlimited: return soft_drop ? "unlimited" : "harddrop";
        case MovementKind::InputsPerRow: return "latency:" + std::to_string(inputs_per_row);
    }
    return "?";
}

char to_char(Move m) { return "LRCWFDH"[static_cast<int>(m)]; }

}  // namespace tetris
