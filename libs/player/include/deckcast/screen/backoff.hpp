// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The waits between the tries to connect again.

#include <algorithm>
#include <chrono>

namespace dc::screen {

/// Gives longer and longer waits: the first wait, then two times as long after each failure, up to a limit.
class Backoff {
public:
    using Wait = std::chrono::milliseconds;

    /// Sets the first wait and the longest wait.
    constexpr Backoff(Wait first, Wait longest) noexcept : first_(first), longest_(longest), next_(first) {}

    /// Gives the wait after one more failure.
    constexpr Wait next() noexcept {
        const Wait wait = next_;
        next_ = std::min(next_ * 2, longest_);
        return wait;
    }

    /// Starts again with the first wait, after a success.
    constexpr void reset() noexcept { next_ = first_; }

private:
    Wait first_;
    Wait longest_;
    Wait next_;
};

}  // namespace dc::screen
