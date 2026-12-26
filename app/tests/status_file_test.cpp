// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "status_file.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace dc::screen::app {
namespace {

/// The numbers of a period, and a new start after it.
TEST(FrameTimes, SummarizesAPeriod) {
    FrameTimes times;
    times.add(0.004);
    times.add(0.008);
    const auto first = times.finish(0.5);
    EXPECT_DOUBLE_EQ(first.per_second, 4.0);
    EXPECT_NEAR(first.mean_ms, 6.0, 1e-9);
    EXPECT_NEAR(first.longest_ms, 8.0, 1e-9);
    EXPECT_DOUBLE_EQ(times.finish(1.0).per_second, 0.0);
}

/// Each value is on a line of its own, and an error with a line break does not make a new line.
TEST(StatusFile, HasOneValueOnEachLine) {
    ShowStatus show;
    show.has_video = true;
    show.lyrics_open = true;
    show.program = "Vox on BAR-PC";
    show.video.state = VideoState::playing;
    show.video.decoder = "h264_v4l2m2m";
    show.video.size = {1920, 1080};
    show.video.error = "first\nsecond=3";
    const std::string text = format_status(show, {29.97, 1.25, 4.0}, {"1920x1080@60", true, 0}, 12.5);
    EXPECT_NE(text.find("updated=12.5\n"), std::string::npos);
    EXPECT_NE(text.find("video=playing\n"), std::string::npos);
    EXPECT_NE(text.find("\nprogram=Vox on BAR-PC\n"), std::string::npos);
    EXPECT_NE(text.find("\ndecoder=h264_v4l2m2m\n"), std::string::npos);
    EXPECT_NE(text.find("\nvideo_size=1920x1080\n"), std::string::npos);
    EXPECT_NE(text.find("\nerror=first second=3\n"), std::string::npos);
    EXPECT_NE(text.find("\nframes_per_second=30.0\n"), std::string::npos);
    EXPECT_NE(text.find("\ntv=yes\n"), std::string::npos);
}

/// The file has the last text, and the temporary file is gone.
TEST(StatusFile, ReplacesTheFile) {
    const auto file = std::filesystem::temp_directory_path() / "dc_screen_status_test";
    ASSERT_TRUE(write_status(file, "a=1\n").ok());
    ASSERT_TRUE(write_status(file, "a=2\n").ok());
    std::ifstream in(file);
    EXPECT_EQ(std::string(std::istreambuf_iterator<char>(in), {}), "a=2\n");
    EXPECT_FALSE(std::filesystem::exists(file.string() + ".part"));
    in.close();
    std::filesystem::remove(file);
}

}  // namespace
}  // namespace dc::screen::app
