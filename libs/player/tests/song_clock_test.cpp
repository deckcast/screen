// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/backoff.hpp>
#include <deckcast/screen/song_clock.hpp>

#include <gtest/gtest.h>

#include <chrono>

namespace dc::screen {
namespace {

using namespace std::chrono_literals;

/// The clock runs with its speed, and stops at its position.
TEST(SongClock, RunsAndPauses) {
    SongClock clock;
    EXPECT_FALSE(clock.running());
    EXPECT_DOUBLE_EQ(clock.position(100.0), 0.0);
    clock.start(30.0, 100.0);
    EXPECT_DOUBLE_EQ(clock.position(102.5), 32.5);
    clock.start(clock.position(102.5), 102.5, 1.5);
    EXPECT_DOUBLE_EQ(clock.position(104.5), 35.5);
    clock.pause(104.5);
    EXPECT_FALSE(clock.running());
    EXPECT_DOUBLE_EQ(clock.position(200.0), 35.5);
}

/// Small differences from the player go away in some frames, with no jump. Large differences are jumps.
TEST(SongClock, FollowsThePlayer) {
    SongClock clock;
    clock.start(10.0, 0.0);
    clock.follow(10.05, 0.0);
    EXPECT_NEAR(clock.position(0.0), 10.005, 1e-9);
    f64 now = 0.0;
    for (int frame = 0; frame < 60; ++frame) {
        now += 1.0 / 60;
        clock.follow(10.05 + now, now);
    }
    EXPECT_NEAR(clock.position(now), 11.05, 0.001);
    clock.follow(90.0, now);
    EXPECT_DOUBLE_EQ(clock.position(now), 90.0);
}

/// The waits double up to the limit, and start again after a success.
TEST(Backoff, DoublesUpToTheLimit) {
    Backoff backoff{250ms, 900ms};
    EXPECT_EQ(backoff.next(), 250ms);
    EXPECT_EQ(backoff.next(), 500ms);
    EXPECT_EQ(backoff.next(), 900ms);
    EXPECT_EQ(backoff.next(), 900ms);
    backoff.reset();
    EXPECT_EQ(backoff.next(), 250ms);
}

/// A program that stops and starts the song moves the clock at once.
TEST(SongClock, FollowsTheSpeed) {
    SongClock clock;
    clock.follow(10.0, 0.0, 1.0);
    EXPECT_DOUBLE_EQ(clock.position(1.0), 11.0);
    clock.follow(11.02, 1.0, 0.0);
    EXPECT_FALSE(clock.running());
    EXPECT_DOUBLE_EQ(clock.position(5.0), 11.02);
    clock.follow(11.02, 5.0, 1.0);
    EXPECT_DOUBLE_EQ(clock.position(6.0), 12.02);
}

}  // namespace
}  // namespace dc::screen
