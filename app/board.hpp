// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The values of the computer for the state of the screen. Only Linux gives them.

#include <deckcast/base/types.hpp>

#include <optional>

namespace dc::screen::app {

/// Gives the temperature of the chip in degrees Celsius, or no value.
[[nodiscard]] std::optional<f64> board_temperature();

/// Gives the load of the processor in the last minute, or no value. 1 is one busy core.
[[nodiscard]] std::optional<f64> board_load();

}  // namespace dc::screen::app
