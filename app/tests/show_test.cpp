// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "show.hpp"

#include <deckcast/base/path.hpp>

#include <gtest/gtest.h>

#include <fstream>

#include "../../libs/player/tests/test_util.hpp"

namespace dc::screen::app {
namespace {

/// A show with lyrics and no video shows the lyrics over the message.
TEST(Show, ShowsLyricsFromTheOptions) {
    const test::TempFile file("show.LRC");
    std::ofstream(file.path()) << "[00:01.00]One two three\n[00:04.00]Four\n";
    Options options;
    options.lyrics = path_to_utf8(file.path());
    options.start = 2.0;
    auto show = Show::open(options);
    ASSERT_TRUE(show.ok()) << show.error().message;
    ASSERT_TRUE(show.value()->start(10.0).ok());
    EXPECT_TRUE(show.value()->ready());
    PictureOutput output({640, 360});
    EXPECT_TRUE(show.value()->tick(10.0, output).value());
    EXPECT_FALSE(show.value()->tick(10.01, output).value());
    EXPECT_TRUE(show.value()->tick(12.0, output).value()) << "the next line";
    EXPECT_EQ(show.value()->stats_line(), "screen frames 2");
}

/// Files that are not correct stop the program before the window opens.
TEST(Show, RefusesBadFiles) {
    Options options;
    options.lyrics = "no-such-file.lrc";
    EXPECT_FALSE(Show::open(options).ok());
    options.lyrics = "no-such-file.cdg";
    EXPECT_FALSE(Show::open(options).ok());
    options.lyrics.clear();
    options.song = "no-such-file.flac";
    EXPECT_FALSE(Show::open(options).ok());
}

}  // namespace
}  // namespace dc::screen::app
