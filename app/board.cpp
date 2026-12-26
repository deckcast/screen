// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "board.hpp"

#include <fstream>

namespace dc::screen::app {

namespace {

/// Reads the first number of a file.
std::optional<f64> number_in(const char* file) {
    std::ifstream in(file);
    f64 value{};
    return in >> value ? std::optional(value) : std::nullopt;
}

}  // namespace

/// The file has thousandths of a degree.
std::optional<f64> board_temperature() {
    const auto value = number_in("/sys/class/thermal/thermal_zone0/temp");
    return value ? std::optional(*value / 1000.0) : std::nullopt;
}

/// The first number is for the last minute.
std::optional<f64> board_load() {
    return number_in("/proc/loadavg");
}

}  // namespace dc::screen::app
