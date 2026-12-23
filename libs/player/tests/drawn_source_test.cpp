// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/drawn_source.hpp>

#include <gtest/gtest.h>

#include <fstream>
#include <vector>

#include "test_util.hpp"

namespace dc::screen {
namespace {

constexpr std::string_view kLrc =
    "[00:01.00]<00:01.00>Sing <00:02.00>along<00:03.00>\n[00:04.00]One two\n[00:05.00]\n[00:20.00]Last line\n";

/// Counts the pixels of a color family: pink pixels are the sung words.
int pink_pixels(LayerSource& source, int width, int height) {
    std::vector<ui::Color> pixels(static_cast<usize>(width) * static_cast<usize>(height));
    source.draw({pixels.data(), width, height, width});
    int count = 0;
    for (const ui::Color c : pixels) {
        EXPECT_EQ(c.a, 255);
        count += c.r > 150 && c.g < 110 ? 1 : 0;
    }
    return count;
}

/// Word times, equal times and pauses go to the lines of the display.
TEST(Lyrics, ReadsLrcLines) {
    const auto lines = lyrics_from_lrc(kLrc);
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_EQ(lines[0].text(), "Sing along");
    EXPECT_DOUBLE_EQ(lines[0].words[1].start, 2.0);
    EXPECT_DOUBLE_EQ(lines[0].end, 3.0);
    EXPECT_DOUBLE_EQ(lines[1].words[1].start, 4.5);
    EXPECT_DOUBLE_EQ(lines[1].end, 5.0) << "the empty line is a pause";
    EXPECT_DOUBLE_EQ(lines[2].end, 28.0);
}

/// Files with no lyrics and files that are not there give errors.
TEST(Lyrics, RefusesBadFiles) {
    const test::TempFile file("empty.lrc");
    EXPECT_EQ(load_lyrics(file.path()).error().code, ErrorCode::not_found);
    std::ofstream(file.path()) << "only text\n";
    EXPECT_EQ(load_lyrics(file.path()).error().code, ErrorCode::parse);
    std::ofstream(file.path()) << kLrc;
    EXPECT_TRUE(load_lyrics(file.path()).ok());
}

/// The words light at their times. The source tells about a change only when a word changes.
TEST(LyricsSource, LightsTheWordsInTime) {
    SongClock clock;
    clock.start(0.0, 0.0);
    LyricsSource source(lyrics_from_lrc(kLrc), clock);
    source.update(0.5);
    EXPECT_TRUE(source.visible());
    const int none = pink_pixels(source, 640, 240);
    EXPECT_TRUE(source.update(1.1));
    const int one = pink_pixels(source, 640, 240);
    EXPECT_FALSE(source.update(1.5));
    EXPECT_TRUE(source.update(2.1));
    const int two = pink_pixels(source, 640, 240);
    EXPECT_GT(one, none);
    EXPECT_GT(two, one);
    EXPECT_EQ(source.paints(), 3U);
}

/// The lyrics leave the screen after the last line. The offset moves them.
TEST(LyricsSource, ClosesAfterTheLastLine) {
    SongClock clock;
    clock.start(0.0, 0.0);
    LyricsSource source(lyrics_from_lrc(kLrc), clock);
    source.update(31.0);
    EXPECT_TRUE(source.visible());
    source.update(32.5);
    EXPECT_FALSE(source.visible());
    source.set_offset(-2.0);
    source.update(32.5);
    EXPECT_TRUE(source.visible());
}

/// The source fills targets of all sizes, and paints again only for a new size.
TEST(MessageSource, FillsEachSize) {
    MessageSource message("No video", "Text");
    EXPECT_FALSE(message.update(0.0));
    for (const PixelSize size : {PixelSize{1920, 1080}, PixelSize{333, 187}, PixelSize{101, 477}}) {
        // A stride with more pixels: the pixels after each row do not change.
        const int stride = size.width + 3;
        const ui::Color mark{1, 2, 3, 4};
        std::vector<ui::Color> pixels(static_cast<usize>(stride) * static_cast<usize>(size.height), mark);
        message.draw({pixels.data(), size.width, size.height, stride});
        message.draw({pixels.data(), size.width, size.height, stride});
        for (int y = 0; y < size.height; ++y) {
            const auto row = static_cast<usize>(y) * static_cast<usize>(stride);
            ASSERT_EQ(pixels[row + static_cast<usize>(size.width) - 1].a, 255);
            ASSERT_EQ(pixels[row + static_cast<usize>(size.width)], mark);
        }
    }
    EXPECT_EQ(message.paints(), 3U);
}

}  // namespace
}  // namespace dc::screen
