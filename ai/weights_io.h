// Plain-text weight files: whitespace-separated numbers, one parameter vector per line
// (the v1 format: 30 numbers per line, W1 row-major then W2).
#pragma once

#include <iosfwd>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tetris {

// Throws std::invalid_argument on a token that is not a number.
std::vector<double> parse_weights(std::string_view line);
// Every non-blank line of the file. Throws std::runtime_error if it cannot be read.
std::vector<std::vector<double>> read_weight_file(const std::string& path);
void write_weights(std::ostream& out, std::span<const double> w);

}  // namespace tetris
