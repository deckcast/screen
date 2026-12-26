// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The position in the song, for the lyrics and the karaoke videos.

#include <deckcast/base/types.hpp>

namespace dc::screen {

/// Gives the position in the song at any time. It runs on its own, and follows the player of the song when that player
/// reports its position. All positions and times are in seconds.
class SongClock {
public:
    /// Starts the song at a position.
    void start(f64 position, f64 now, f64 speed = 1.0) noexcept;

    /// Stops at the current position.
    void pause(f64 now) noexcept;

    /// Tells if the song plays.
    [[nodiscard]] bool running() const noexcept { return speed_ != 0.0; }

    /// Gives the position in the song.
    [[nodiscard]] f64 position(f64 now) const noexcept { return position_ + (now - at_) * speed_; }

    /// Corrects the clock with the position that the player of the song reports. A small difference is corrected in
    /// small steps, because the reports are not regular. A large difference is a jump in the song.
    void follow(f64 reported, f64 now) noexcept { follow(reported, now, speed_); }

    /// Does the same for a song that can also start and stop. A change of the speed is a jump.
    void follow(f64 reported, f64 now, f64 speed) noexcept;

    /// The difference that follow() handles as a jump.
    static constexpr f64 jump = 0.1;

private:
    f64 position_{0.0};
    f64 at_{0.0};
    f64 speed_{0.0};
};

/// A mixin for the sources that follow a song: it keeps the clock and the offset of the source.
class ClockFollower {
public:
    /// Shows the picture earlier (more than 0) or later (less than 0) than the song, in seconds.
    void set_offset(f64 seconds) noexcept { offset_ = seconds; }

protected:
    /// Follows a clock, which must live longer than the source.
    explicit ClockFollower(const SongClock& clock) noexcept : clock_(clock) {}

    /// Gives the position in the song that the source must show.
    [[nodiscard]] f64 song_time(f64 now) const noexcept { return clock_.position(now) + offset_; }

private:
    const SongClock& clock_;
    f64 offset_{0.0};
};

}  // namespace dc::screen
