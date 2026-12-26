// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "options.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace dc::screen::app {
namespace {

/// Parses a list of words.
Result<Options> parse(const std::vector<std::string>& args) {
    return parse_options(args);
}

/// Each option stores its value.
TEST(Options, ReadsAllValues) {
    const auto parsed = parse({"--video",
                               "a.mp4",
                               "--backup",
                               "b.mp4",
                               "--lyrics",
                               "c.lrc",
                               "--song",
                               "c.flac",
                               "--start",
                               "12",
                               "--layout",
                               "video-window",
                               "--corner",
                               "top-left",
                               "--window-width",
                               "40",
                               "--size",
                               "1920x1080",
                               "--screenshot",
                               "out.png",
                               "--stats",
                               "--display",
                               "--hardware-decode",
                               "--status-file",
                               "state",
                               "--control",
                               "program.json",
                               "--name",
                               "Bar",
                               "--program",
                               "https://192.168.1.20:8650",
                               "--media",
                               "videos",
                               "--cache",
                               "copies",
                               "--cache-size",
                               "500"});
    ASSERT_TRUE(parsed.ok()) << parsed.error().message;
    const Options& o = parsed.value();
    EXPECT_EQ(o.video, "a.mp4");
    EXPECT_EQ(o.backup, "b.mp4");
    EXPECT_EQ(o.lyrics, "c.lrc");
    EXPECT_EQ(o.song, "c.flac");
    EXPECT_DOUBLE_EQ(o.start, 12.0);
    EXPECT_EQ(o.layout.layout, client::KaraokeLayout::video_window);
    EXPECT_EQ(o.layout.corner, client::ZoneAnchor::top_left);
    EXPECT_DOUBLE_EQ(o.layout.window_width, 0.4);
    EXPECT_EQ(o.size, (PixelSize{1920, 1080}));
    EXPECT_EQ(o.screenshot, "out.png");
    EXPECT_TRUE(o.stats);
    EXPECT_TRUE(o.display);
    EXPECT_TRUE(o.hardware);
    EXPECT_EQ(o.status_file, "state");
    EXPECT_EQ(o.control, "program.json");
    EXPECT_EQ(o.name, "Bar");
    EXPECT_EQ(o.program, "https://192.168.1.20:8650");
    EXPECT_EQ(o.media, "videos");
    EXPECT_EQ(o.cache, "copies");
    EXPECT_EQ(o.cache_megabytes, 500U);
    EXPECT_FALSE(o.help);
}

/// Unknown options, missing values and bad values give errors that name the option.
TEST(Options, RefusesBadValues) {
    EXPECT_NE(parse({"--colour"}).error().message.find("--colour"), std::string::npos);
    EXPECT_NE(parse({"--video"}).error().message.find("--video"), std::string::npos);
    for (const auto& [name, value] : std::vector<std::pair<std::string, std::string>>{{"--start", "-1"},
                                                                                      {"--start", "1x"},
                                                                                      {"--layout", "grid"},
                                                                                      {"--corner", "center"},
                                                                                      {"--program", "http://vox"},
                                                                                      {"--cache-size", "-5"},
                                                                                      {"--window-width", "80"},
                                                                                      {"--size", "1920"},
                                                                                      {"--size", "10x10"},
                                                                                      {"--video", ""}}) {
        const auto parsed = parse({name, value});
        ASSERT_FALSE(parsed.ok()) << name << " " << value;
        EXPECT_NE(parsed.error().message.find(name), std::string::npos);
    }
}

/// The help has all the options.
TEST(Options, HasHelp) {
    const std::string help = help_text();
    for (const char* name : {"--video INPUT", "--backup", "--lyrics", "--window-width PERCENT", "--version"}) {
        EXPECT_NE(help.find(name), std::string::npos) << name;
    }
}

}  // namespace
}  // namespace dc::screen::app
