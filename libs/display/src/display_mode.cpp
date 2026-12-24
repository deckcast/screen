// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/display_mode.hpp>

#include <tuple>

namespace dc::screen {

/// Gives each mode a rank and takes the first mode with the highest rank.
std::optional<usize> choose_mode(std::span<const DisplayMode> modes, const ModeLimit& limit) {
    const auto rank = [&limit](const DisplayMode& m) {
        const s64 area = static_cast<s64>(m.size.width) * m.size.height;
        const bool inside = !m.interlaced && m.size.width <= limit.size.width && m.size.height <= limit.size.height &&
                            m.refresh <= limit.refresh;
        return std::tuple(inside, inside && m.preferred, inside ? area : -area, m.refresh);
    };
    std::optional<usize> best;
    for (usize i = 0; i < modes.size(); ++i) {
        if (!best || rank(modes[i]) > rank(modes[*best])) {
            best = i;
        }
    }
    return best;
}

}  // namespace dc::screen
