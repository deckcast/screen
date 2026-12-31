// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "stage.hpp"

#include <deckcast/base/path.hpp>
#include <deckcast/client/screen_lyrics.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <string>

#include "../../libs/player/tests/test_util.hpp"

namespace dc::screen::app {
namespace {

using client::MediaPlace;
using client::ScreenMedia;
using client::ScreenZone;

/// A stage that finds the files of a table. It uses one decoder thread, because TSan does not see the locks in FFmpeg.
class StageTest : public ::testing::Test {
protected:
    /// Shows a frame.
    void tick(f64 now) { ASSERT_TRUE(player_.tick(now, output_).ok()); }

    /// Shows frames until a condition is true.
    template <class Condition>
    bool tick_until(Condition condition) {
        return test::wait_for([&] {
            now_ += 0.02;
            tick(now_);
            return condition();
        });
    }

    SongClock clock_;
    Player player_;
    PictureOutput output_{{320, 180}};
    std::map<std::string, std::string> files_;
    f64 now_{0.0};
    Stage stage_{player_,
                 clock_,
                 [this] { return static_cast<s64>(now_ * 1e9); },
                 [this](const ScreenMedia& media) {
                     const auto found = files_.find(media.value);
                     return found != files_.end() ? std::optional(found->second) : std::nullopt;
                 },
                 {.threads = 1}};
};

/// A video that is in the next layout too continues, also in a different place. An equal layout opens no input again.
TEST_F(StageTest, KeepsTheVideoOfTheNextLayout) {
    const test::TempFile file("stage.mpg");
    ASSERT_TRUE(test::write_video(file.path(), 50));
    files_["v"] = path_to_utf8(file.path());
    ScreenZone video{{}, client::VideoContent{{MediaPlace::program, "v"}, std::nullopt}};
    stage_.show({video});
    EXPECT_FALSE(stage_.ready());
    ASSERT_TRUE(tick_until([&] { return stage_.ready(); }));
    const u64 shown = stage_.video()->shown;
    video.place.area = {0.0, 0.0, 0.5, 1.0};
    stage_.show({video, {{}, client::TextContent{"Title", ""}}});
    EXPECT_TRUE(stage_.ready());
    EXPECT_GE(stage_.video()->shown, shown);
    stage_.show({{{}, client::TextContent{"Title", ""}}});
    EXPECT_FALSE(stage_.has_video());
    EXPECT_FALSE(stage_.video().has_value());
}

/// A question of the quiz fills the screen, and its count-down follows the clock of the program.
TEST_F(StageTest, ShowsAQuestion) {
    client::QuestionContent question{"Question 1 of 2", "Name it", {"A", "B"}, 2'000'000'000, 12'000'000'000};
    stage_.show({{{}, question}});
    const auto blue = [this] {
        return std::ranges::count_if(output_.image()->pixels, [](ui::Color c) { return c.b > 200 && c.r < 130; });
    };
    tick(now_);
    EXPECT_LT(blue(), 100) << "The answers do not show before the question opens.";
    now_ = 2.5;
    tick(now_);
    EXPECT_GT(blue(), 3000);
}

/// A video whose file comes later starts then.
TEST_F(StageTest, WaitsForAFile) {
    const test::TempFile file("stage_late.mpg");
    ASSERT_TRUE(test::write_video(file.path(), 50));
    stage_.show({{{}, client::VideoContent{{MediaPlace::program, "late"}, std::nullopt}}});
    tick(0.0);
    EXPECT_TRUE(stage_.waiting());
    files_["late"] = path_to_utf8(file.path());
    ASSERT_TRUE(tick_until([&] { return stage_.ready(); }));
    EXPECT_FALSE(stage_.waiting());
}

/// The lyrics count as open only while somebody sings.
TEST_F(StageTest, TellsAboutTheLyrics) {
    stage_.show({{{}, client::lyrics_from_lrc("[00:01.00]One two\n[00:03.00]\n")}});
    clock_.start(0.0, 0.0);
    tick(1.5);
    EXPECT_TRUE(stage_.lyrics_open());
    tick(60.0);
    EXPECT_FALSE(stage_.lyrics_open());
}

/// A bad CD+G file and a video that is lost are problems for the program.
TEST_F(StageTest, ListsTheProblems) {
    files_["bad"] = path_to_utf8(test::temp_file("not_there.cdg"));
    files_["lost"] = path_to_utf8(test::temp_file("not_there.mpg"));
    stage_.show({{{}, client::SongFileContent{{MediaPlace::program, "bad"}}},
                 {{}, client::VideoContent{{MediaPlace::program, "lost"}, std::nullopt}}});
    ASSERT_TRUE(tick_until([&] { return stage_.problems().size() == 2; }));
    EXPECT_FALSE(stage_.waiting());
}

}  // namespace
}  // namespace dc::screen::app
