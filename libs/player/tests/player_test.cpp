// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/player.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <utility>

#include "test_util.hpp"

namespace dc::screen {
namespace {

using test::ColorSource;

constexpr ui::Color kRed{255, 0, 0, 255};
constexpr ui::Color kGreen{0, 255, 0, 255};
constexpr ui::Color kBlue{0, 0, 255, 255};
constexpr ui::Color kBlack{0, 0, 0, 255};

/// A player on a picture of 320 x 180 with a red main video and green lyrics.
class PlayerTest : public ::testing::Test {
protected:
    /// Makes the sources.
    void SetUp() override {
        auto main = std::make_unique<ColorSource>(kRed);
        auto lyrics = std::make_unique<ColorSource>(kGreen);
        main_ = main.get();
        lyrics_ = lyrics.get();
        lyrics_->shown = false;
        player_.set_main(std::move(main));
        player_.set_lyrics(std::move(lyrics));
    }

    /// Shows a frame. Gives true when the picture changed.
    bool tick(f64 now) {
        const auto shown = player_.tick(now, output_);
        EXPECT_TRUE(shown.ok());
        return shown.ok() && shown.value();
    }

    /// Gives a pixel of the last frame.
    ui::Color at(int x, int y) const { return output_.image()->at(x, y); }

    Player player_;
    PictureOutput output_{{320, 180}};
    ColorSource* main_{nullptr};
    ColorSource* lyrics_{nullptr};
};

/// The lyrics open when they are visible, and close when the song is over.
TEST_F(PlayerTest, OpensTheLyricsWhileSomebodySings) {
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(270, 150), kRed);
    lyrics_->shown = true;
    EXPECT_TRUE(tick(0.1));
    EXPECT_TRUE(player_.lyrics_open());
    EXPECT_EQ(at(270, 150), kGreen);
    EXPECT_EQ(at(20, 20), kRed);
    EXPECT_EQ(at(319, 179), kRed) << "the margin";
    lyrics_->shown = false;
    EXPECT_TRUE(tick(0.2));
    EXPECT_EQ(at(270, 150), kRed);
}

/// A frame with no change does not go to the output.
TEST_F(PlayerTest, PresentsOnlyChanges) {
    EXPECT_TRUE(tick(0.0));
    const auto first = output_.image();
    EXPECT_FALSE(tick(0.1));
    EXPECT_EQ(output_.image(), first);
    main_->changed = true;
    EXPECT_TRUE(tick(0.2));
    EXPECT_FALSE(tick(0.3));
    player_.set_layout({LayoutKind::side_by_side});
    EXPECT_FALSE(tick(0.4)) << "the layout has no effect while nobody sings";
}

/// With the video in the window, the lyrics fill the screen and the video covers them.
TEST_F(PlayerTest, PutsTheVideoInTheWindow) {
    player_.set_layout({LayoutKind::video_window, Corner::top_left});
    lyrics_->shown = true;
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(20, 20), kRed);
    EXPECT_EQ(at(200, 150), kGreen);
}

/// The parts of the screen with no picture are black.
TEST_F(PlayerTest, KeepsTheShapeWithBlackBars) {
    main_->aspect = 4.0 / 3;
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(20, 90), kBlack);
    EXPECT_EQ(at(160, 90), kRed);
    EXPECT_EQ(at(300, 90), kBlack);
}

/// The backup exists only while the main video is lost. The lyrics stay on the screen.
TEST_F(PlayerTest, PlaysTheBackupWhileTheVideoIsLost) {
    int made = 0;
    player_.set_backup([&made] {
        ++made;
        return std::make_unique<ColorSource>(kBlue);
    });
    lyrics_->shown = true;
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(made, 0);
    main_->shown = false;
    EXPECT_TRUE(tick(1.0));
    EXPECT_TRUE(player_.main_lost());
    EXPECT_EQ(at(20, 20), kBlue);
    EXPECT_EQ(at(270, 150), kGreen);
    tick(1.1);
    EXPECT_EQ(made, 1);
    main_->shown = true;
    EXPECT_TRUE(tick(2.0));
    EXPECT_EQ(at(20, 20), kRed);
    EXPECT_FALSE(player_.main_lost());
}

/// A new video has some time to start: the screen is black, then the message shows.
TEST_F(PlayerTest, WaitsBeforeTheMessage) {
    main_->shown = false;
    EXPECT_FALSE(tick(0.0) && output_.image()->at(160, 90) != kBlack);
    EXPECT_FALSE(player_.main_lost());
    EXPECT_TRUE(tick(Player::start_grace + 0.1));
    EXPECT_TRUE(player_.main_lost());
    EXPECT_NE(at(5, 5), kBlack) << "the background of the message";
}

/// The lyrics window covers a part of the message, so the lyrics fill the screen when there is no video.
TEST_F(PlayerTest, GivesTheScreenToTheLyricsWithNoVideo) {
    lyrics_->shown = true;
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(20, 20), kRed);
    main_->shown = false;
    EXPECT_TRUE(tick(1.0));
    EXPECT_TRUE(player_.main_lost());
    EXPECT_EQ(at(160, 90), kGreen);
    main_->shown = true;
    EXPECT_TRUE(tick(2.0));
    EXPECT_EQ(at(20, 20), kRed);
}

/// A player with no video shows the message at once.
TEST(PlayerMessage, ShowsWithNoVideo) {
    Player player;
    PictureOutput output({320, 180});
    ASSERT_TRUE(player.tick(0.0, output).ok());
    ASSERT_NE(output.image(), nullptr);
    EXPECT_NE(output.image()->at(5, 5), kBlack);
    PictureOutput none({0, 0});
    EXPECT_FALSE(player.tick(1.0, none).ok());
}

}  // namespace
}  // namespace dc::screen
