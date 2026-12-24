// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Selects the size and the refresh rate for a TV. It has no hardware access, so the tests can use it.

#include <deckcast/base/types.hpp>

#include <deckcast/screen/layout.hpp>

#include <optional>
#include <span>

namespace dc::screen {

/// A picture format that a TV accepts.
struct DisplayMode {
    PixelSize size;         ///< The size of the picture.
    f64 refresh{0.0};       ///< The pictures in a second.
    bool preferred{false};  ///< The TV asks for this mode.
    bool interlaced{false};
};

/// The largest mode that the player uses.
struct ModeLimit {
    PixelSize size{1920, 1080};
    f64 refresh{60.5};  ///< A little more than 60, because some TVs give 60.02.
};

/// Gives the index of the best mode, or nothing when the list is empty. The mode that the TV asks for wins when it is
/// inside the limit. Else the largest mode inside the limit wins, and then the fastest. When no mode is inside the
/// limit, the smallest wins, because a picture is better than no picture.
[[nodiscard]] std::optional<usize> choose_mode(std::span<const DisplayMode> modes, const ModeLimit& limit = {});

}  // namespace dc::screen
