#include "ai/weights_io.h"

#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace tetris {

std::vector<double> parse_weights(std::string_view line) {
    std::istringstream in{std::string(line)};
    std::vector<double> w;
    std::string tok;
    while (in >> tok) {
        size_t used = 0;
        double v = 0;
        try {
            v = std::stod(tok, &used);
        } catch (const std::exception&) {
            used = 0;
        }
        if (used != tok.size()) throw std::invalid_argument("not a number: " + tok);
        w.push_back(v);
    }
    return w;
}

std::vector<std::vector<double>> read_weight_file(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<std::vector<double>> out;
    std::string line;
    while (std::getline(f, line)) {
        std::vector<double> w = parse_weights(line);
        if (!w.empty()) out.push_back(std::move(w));
    }
    return out;
}

void write_weights(std::ostream& out, std::span<const double> w) {
    const auto old = out.precision(std::numeric_limits<double>::max_digits10);
    for (size_t i = 0; i < w.size(); ++i) out << (i ? " " : "") << w[i];
    out << '\n';
    out.precision(old);
}

}  // namespace tetris
