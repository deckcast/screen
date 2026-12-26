// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "show.hpp"

#include <deckcast/base/path.hpp>
#include <deckcast/client/screen_lyrics.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <utility>

#include "../../libs/player/tests/test_util.hpp"

namespace dc::screen::app {
namespace {

/// The state of a FakeController, which the test keeps.
struct FakeState {
    ControlNews news;
    s64 clock{0};
    std::vector<client::ScreenState> reports;
};

/// A controller whose news come from the test.
class FakeController final : public Controller {
public:
    /// Keeps the state.
    explicit FakeController(FakeState& state) : state_(state) {}
    /// Gives the news one time.
    ControlNews take() override { return std::exchange(state_.news, {}); }
    /// Gives the value.
    s64 clock() const override { return state_.clock; }
    /// Has no file of the program.
    std::optional<std::string> find(const client::ScreenMedia& media) const override {
        return media.place == client::MediaPlace::program ? std::nullopt : std::optional(media.value);
    }
    /// Has one problem.
    std::vector<std::string> problems() const override { return {"A problem"}; }
    /// Keeps the state of the screen.
    void report(const client::ScreenState& state) override { state_.reports.push_back(state); }

private:
    FakeState& state_;
};

/// A show with a fake program and no options.
class ControlledShow : public ::testing::Test {
protected:
    /// Opens the show.
    void SetUp() override {
        auto opened = Show::open({}, std::make_unique<FakeController>(program_));
        ASSERT_TRUE(opened.ok());
        show_ = std::move(opened).value();
        ASSERT_TRUE(show_->start(0.0).ok());
    }

    /// Shows a frame. Gives true when the picture changed.
    bool tick(f64 now) { return show_->tick(now, output_).value(); }

    /// Gives the number of pixels that are not black.
    [[nodiscard]] s64 bright() const {
        s64 count = 0;
        for (int y = 0; y < 180; ++y) {
            for (int x = 0; x < 320; ++x) {
                const ui::Color c = output_.image()->at(x, y);
                count += c.r + c.g + c.b > 0 ? 1 : 0;
            }
        }
        return count;
    }

    FakeState program_;
    std::unique_ptr<Show> show_;
    PictureOutput output_{{320, 180}};
};

/// The code, the wait for the program, the layout, and a new code after the program removed the screen.
TEST_F(ControlledShow, GoesFromTheCodeToTheLayout) {
    tick(0.0);
    EXPECT_FALSE(show_->ready());
    program_.news.pairing = Pairing{"K7QM-3XPD", ""};
    EXPECT_TRUE(tick(0.1));
    EXPECT_TRUE(show_->ready());
    EXPECT_GT(bright(), 0);
    EXPECT_TRUE(program_.reports.empty());

    program_.news.pairing = Pairing{"", "Vox"};
    EXPECT_TRUE(tick(0.2));
    EXPECT_FALSE(show_->ready());
    EXPECT_EQ(show_->status().program, "Vox");
    EXPECT_GT(bright(), 0) << "the message";

    program_.news.layout = client::ScreenLayout{7, {}};
    EXPECT_TRUE(tick(0.3));
    EXPECT_EQ(bright(), 0) << "a layout with no zones is a black screen";
    program_.news.layout = client::ScreenLayout{8, {{{}, client::TextContent{"Last call", ""}}}};
    EXPECT_TRUE(tick(0.4));
    EXPECT_GT(bright(), 0);
    program_.news.pairing = Pairing{"", "Vox"};
    EXPECT_FALSE(tick(0.5)) << "a new address of the same program does not change the picture";

    program_.news.pairing = Pairing{"ABCD-EFGH", ""};
    EXPECT_TRUE(tick(0.6));
    EXPECT_EQ(show_->status().program, "");
}

/// The lyrics follow the clock of the program.
TEST_F(ControlledShow, FollowsTheSong) {
    program_.news.pairing = Pairing{"", "Vox"};
    program_.news.layout = client::ScreenLayout{1, {{{}, client::lyrics_from_lrc("[00:01.00]One\n[00:10.00]Two\n")}}};
    program_.news.song = client::SongTime{60.0, 5'000'000'000, 1.0};
    program_.clock = 6'000'000'000;
    tick(0.0);
    EXPECT_FALSE(show_->status().lyrics_open) << "the song is at 61 s";
    program_.news.song = client::SongTime{9.5, 6'000'000'000, 1.0};
    tick(0.1);
    EXPECT_TRUE(show_->status().lyrics_open);
    program_.clock = 7'000'000'000;
    EXPECT_TRUE(tick(1.1)) << "the second line starts";
}

/// The usual controller starts when its folder is there, and the screen is black before.
TEST(Show, WaitsForTheFolderOfThePairing) {
    const std::filesystem::path folder = test::temp_file("control");
    std::filesystem::remove_all(folder);
    Options options;
    options.control = path_to_utf8(folder / "program.json");
    auto show = Show::open(options);
    ASSERT_TRUE(show.ok());
    ASSERT_TRUE(show.value()->start(0.0).ok());
    PictureOutput output({320, 180});
    EXPECT_TRUE(show.value()->tick(0.0, output).value()) << "the black picture";
    EXPECT_FALSE(show.value()->tick(1.0, output).value());
    std::filesystem::create_directories(folder);
    f64 now = 1.0;
    EXPECT_TRUE(test::wait_for([&] {
        now += 0.01;
        (void)show.value()->tick(now, output);
        return show.value()->ready();
    }));
    show.value().reset();
    std::filesystem::remove_all(folder);
}

/// The program gets the state after a change and each 10 seconds.
TEST_F(ControlledShow, ReportsItsState) {
    program_.news.pairing = Pairing{"", "Vox"};
    tick(0.0);
    ASSERT_EQ(program_.reports.size(), 1U);
    EXPECT_EQ(program_.reports[0].width, 320);
    EXPECT_EQ(program_.reports[0].errors, std::vector<std::string>{"A problem"});
    EXPECT_FALSE(program_.reports[0].version.empty());
    tick(5.0);
    EXPECT_EQ(program_.reports.size(), 1U);
    program_.news.layout = client::ScreenLayout{3, {{{}, client::TextContent{"Hello", ""}}}};
    tick(5.1);
    ASSERT_EQ(program_.reports.size(), 2U);
    EXPECT_EQ(program_.reports[1].layout, 3U);
    tick(15.0);
    EXPECT_EQ(program_.reports.size(), 2U);
    tick(15.2);
    EXPECT_EQ(program_.reports.size(), 3U);
}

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
