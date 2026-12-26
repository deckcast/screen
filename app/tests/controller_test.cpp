// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "controller.hpp"

#include <gtest/gtest.h>

#include <filesystem>

#include "../../libs/player/tests/test_util.hpp"

namespace dc::screen::app {
namespace {

using client::MediaPlace;
using client::ScreenMedia;

/// The files come in the order of their use, each one time. Streams and files of the screen need no copy.
TEST(ProgramFiles, ListsTheFilesOfTheProgram) {
    const ScreenMedia a{MediaPlace::program, "a.mp4"};
    const ScreenMedia b{MediaPlace::program, "b.mp4"};
    const ScreenMedia c{MediaPlace::program, "c.cdg"};
    const ScreenMedia d{MediaPlace::program, "d.cdg"};
    client::ScreenLayout layout;
    layout.zones = {
        {{}, client::VideoContent{{MediaPlace::stream, "udp://239.1.1.1:5000"}, b}},
        {{}, client::VideoContent{a, ScreenMedia{MediaPlace::screen, "own.mp4"}}},
        {{}, client::SongFileContent{c}},
        {{}, client::TextContent{"Text", ""}},
    };
    layout.prepare = {a, d};
    EXPECT_EQ(program_files(layout), (std::vector<std::string>{"b.mp4", "a.mp4", "c.cdg", "d.cdg"}));
}

/// Before the pairing the controller gives a code. Each place of a file has its own folder.
TEST(RemoteControl, GivesACodeAndFindsFiles) {
    const std::filesystem::path folder = test::temp_file("remote");
    std::filesystem::remove_all(folder);
    {
        RemoteSettings settings;
        settings.link.memory = folder / "program.json";
        settings.link.network.loopback = true;
        settings.link.network.port = 53531;
        settings.media = "videos";
        settings.cache = folder / "files";
        settings.cache_limit = 1000;
        RemoteControl control(std::move(settings));
        std::optional<Pairing> pairing;
        ASSERT_TRUE(test::wait_for([&] {
            if (const auto news = control.take(); news.pairing) {
                pairing = news.pairing;
            }
            return pairing.has_value();
        }));
        EXPECT_EQ(pairing->code.size(), 9U);
        EXPECT_EQ(pairing->program, "");
        EXPECT_EQ(control.find({MediaPlace::stream, "udp://239.1.1.1:5000"}), "udp://239.1.1.1:5000");
        EXPECT_EQ(std::filesystem::path(*control.find({MediaPlace::screen, "a.mp4"})),
                  std::filesystem::path("videos") / "a.mp4");
        EXPECT_FALSE(control.find({MediaPlace::program, "a.mp4"}).has_value());
        EXPECT_TRUE(control.problems().empty());
    }
    std::filesystem::remove_all(folder);
}

}  // namespace
}  // namespace dc::screen::app
