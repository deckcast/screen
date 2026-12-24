// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/display_mode.hpp>

#include <gtest/gtest.h>

#include <vector>

namespace dc::screen {
namespace {

/// The mode that the TV asks for wins, also when a larger mode is in the list.
TEST(ChooseMode, TakesThePreferredMode) {
    const std::vector<DisplayMode> modes{{{1920, 1080}, 60.0}, {{1360, 768}, 60.0, true}, {{1920, 1080}, 50.0}};
    EXPECT_EQ(choose_mode(modes), 1U);
}

/// A 4K TV asks for 4K, but the player uses full HD at 60 pictures a second.
TEST(ChooseMode, StaysInsideTheLimit) {
    const std::vector<DisplayMode> modes{
        {{3840, 2160}, 60.0, true},        {{1920, 1080}, 120.0}, {{1920, 1080}, 50.0}, {{1920, 1080}, 60.0},
        {{1920, 1080}, 60.0, false, true}, {{1280, 720}, 60.0}};
    EXPECT_EQ(choose_mode(modes), 3U);
}

/// When all modes are too large, the smallest is the best. An empty list gives nothing.
TEST(ChooseMode, TakesTheSmallestAsTheLastChance) {
    const std::vector<DisplayMode> modes{{{3840, 2160}, 30.0, true}, {{2560, 1440}, 60.0}};
    EXPECT_EQ(choose_mode(modes), 1U);
    EXPECT_FALSE(choose_mode({}));
}

}  // namespace
}  // namespace dc::screen
