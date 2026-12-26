// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/player.hpp>

#include <deckcast/client/karaoke_layout.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "test_util.hpp"

namespace dc::screen {
namespace {

using test::ColorSource;

constexpr ui::Color kRed{255, 0, 0, 255};
constexpr ui::Color kGreen{0, 255, 0, 255};
constexpr ui::Color kBlue{0, 0, 255, 255};
constexpr ui::Color kBlack{0, 0, 0, 255};

/// A player on a picture of 320 x 180 with a red video below green lyrics.
class PlayerTest : public ::testing::Test {
protected:
    /// Puts both sources in the zones of a lyrics window.
    void SetUp() override {
        lyrics_->shown = false;
        use_layout({});
    }

    /// Puts both sources in the zones of a layout.
    void use_layout(const client::KaraokeSettings& settings) {
        const client::KaraokePlaces places = client::karaoke_places(settings);
        std::vector<Zone> zones{{places.video, video_}, {places.lyrics, lyrics_}};
        if (!places.lyrics_on_top) {
            std::ranges::reverse(zones);
        }
        player_.set_zones(std::move(zones));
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
    std::shared_ptr<ColorSource> video_{std::make_shared<ColorSource>(kRed)};
    std::shared_ptr<ColorSource> lyrics_{std::make_shared<ColorSource>(kGreen)};
};

/// The lyrics open when they are visible, and close when the song is over.
TEST_F(PlayerTest, OpensTheLyricsWhileSomebodySings) {
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(270, 150), kRed);
    lyrics_->shown = true;
    EXPECT_TRUE(tick(0.1));
    EXPECT_EQ(at(270, 150), kGreen);
    EXPECT_EQ(at(20, 20), kRed);
    EXPECT_EQ(at(319, 179), kRed) << "the margin";
    lyrics_->shown = false;
    EXPECT_TRUE(tick(0.2));
    EXPECT_EQ(at(270, 150), kRed);
}

/// A frame with no change does not go to the output. New zones always go, because a new source can have the address of
/// an old one.
TEST_F(PlayerTest, PresentsOnlyChanges) {
    EXPECT_TRUE(tick(0.0));
    const auto first = output_.image();
    EXPECT_FALSE(tick(0.1));
    EXPECT_EQ(output_.image(), first);
    video_->changed = true;
    EXPECT_TRUE(tick(0.2));
    EXPECT_FALSE(tick(0.3));
    use_layout({client::KaraokeLayout::side_by_side});
    EXPECT_TRUE(tick(0.4));
    EXPECT_EQ(at(310, 90), kRed) << "the layout has no effect while nobody sings";
    EXPECT_FALSE(tick(0.5));
}

/// With the video in the window, the lyrics fill the screen and the video covers them.
TEST_F(PlayerTest, PutsTheVideoInTheWindow) {
    use_layout({client::KaraokeLayout::video_window, client::ZoneAnchor::top_left});
    lyrics_->shown = true;
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(20, 20), kRed);
    EXPECT_EQ(at(200, 150), kGreen);
}

/// The parts of the screen with no picture are black.
TEST_F(PlayerTest, KeepsTheShapeWithBlackBars) {
    video_->aspect = 4.0 / 3;
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(20, 90), kBlack);
    EXPECT_EQ(at(160, 90), kRed);
    EXPECT_EQ(at(300, 90), kBlack);
}

/// The lyrics fill the screen when the video is lost. While a video starts, they stay in their window, so that they do
/// not move two times.
TEST_F(PlayerTest, GivesTheScreenToTheLyricsWithNoVideo) {
    lyrics_->shown = true;
    video_->shown = false;
    video_->starts = true;
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(20, 20), kBlack);
    EXPECT_EQ(at(270, 150), kGreen);
    video_->starts = false;
    EXPECT_TRUE(tick(1.0));
    EXPECT_EQ(at(20, 20), kGreen);
    video_->shown = true;
    EXPECT_TRUE(tick(2.0));
    EXPECT_EQ(at(20, 20), kRed);
}

/// The message shows only when no zone has a picture and no zone gets one soon.
TEST_F(PlayerTest, ShowsTheMessageWithNoPicture) {
    player_.set_message(std::make_shared<ColorSource>(kBlue));
    video_->shown = false;
    video_->starts = true;
    tick(0.0);
    EXPECT_FALSE(player_.message_open());
    video_->starts = false;
    EXPECT_TRUE(tick(1.0));
    EXPECT_TRUE(player_.message_open());
    EXPECT_EQ(at(5, 5), kBlue);
    player_.set_message(nullptr);
    EXPECT_TRUE(tick(2.0));
    EXPECT_EQ(at(5, 5), kBlack);
}

/// Zones of a program that are not a karaoke layout: two halves, and one more zone above them.
TEST_F(PlayerTest, ShowsAnyZones) {
    client::ZonePlace left;
    left.area = {0.0, 0.0, 0.5, 1.0};
    client::ZonePlace right;
    right.area = {0.5, 0.0, 0.5, 1.0};
    lyrics_->shown = true;
    player_.set_zones({{left, video_}, {right, lyrics_}});
    client::ZonePlace middle;
    middle.area = {0.4, 0.4, 0.2, 0.2};
    player_.add_zone({middle, std::make_shared<ColorSource>(kBlue)});
    EXPECT_TRUE(tick(0.0));
    EXPECT_EQ(at(10, 90), kRed);
    EXPECT_EQ(at(310, 90), kGreen);
    EXPECT_EQ(at(160, 90), kBlue);
}

/// An output with no size gives an error.
TEST(PlayerOutput, RefusesNoSize) {
    Player player;
    PictureOutput none({0, 0});
    EXPECT_FALSE(player.tick(1.0, none).ok());
}

}  // namespace
}  // namespace dc::screen
