// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/song_clock.hpp>

#include <cmath>

namespace dc::screen {

/// Keeps the position and the speed from now.
void SongClock::start(f64 position, f64 now, f64 speed) noexcept {
    position_ = position;
    at_ = now;
    speed_ = speed;
}

/// Starts at the current position with no speed.
void SongClock::pause(f64 now) noexcept {
    start(position(now), now, 0.0);
}

/// Jumps, or removes a tenth of the difference.
void SongClock::follow(f64 reported, f64 now, f64 speed) noexcept {
    constexpr f64 step = 0.1;
    const f64 current = position(now);
    const f64 difference = reported - current;
    const bool jumps = speed != speed_ || std::abs(difference) > jump;
    start(jumps ? reported : current + difference * step, now, speed);
}

}  // namespace dc::screen
