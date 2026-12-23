// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/cdg_source.hpp>

#include <gtest/gtest.h>

#include <array>
#include <fstream>
#include <vector>

#include "test_util.hpp"

namespace dc::screen {
namespace {

/// Adds a CD+G pack with an instruction and its data. The parity stays 0, as in many files.
void add_pack(std::vector<u8>& packs, u8 instruction, const std::array<u8, 16>& data) {
    const usize at = packs.size();
    packs.resize(at + 24);
    packs[at] = 0x09;
    packs[at + 1] = instruction;
    std::copy(data.begin(), data.end(), packs.begin() + static_cast<ssize>(at) + 4);
}

/// Makes a file of 2 s: a white color 1 and a clear to color 0 at the start, and a clear to color 1 after 1 s.
std::vector<u8> make_song() {
    std::vector<u8> packs;
    add_pack(packs, 30, {0, 0, 0x3F, 0x3F});  // Load CLUT: color 0 is black and color 1 is white.
    add_pack(packs, 1, {0});                  // Memory preset to color 0.
    packs.resize(300 * 24);
    add_pack(packs, 1, {1});  // Memory preset to color 1.
    packs.resize(600 * 24);
    return packs;
}

/// Gives the color in the middle of the picture.
ui::Color middle(CdgSource& source) {
    std::vector<ui::Color> pixels(64 * 48);
    source.draw({pixels.data(), 64, 48, 64});
    return pixels[24 * 64 + 32];
}

/// The packs apply at 300 in a second, and a jump back starts again from the first pack.
TEST(CdgSource, FollowsTheSong) {
    SongClock clock;
    clock.start(0.0, 0.0);
    CdgSource source(make_song(), clock);
    EXPECT_TRUE(source.update(0.5));
    EXPECT_EQ(middle(source), (ui::Color{0, 0, 0, 255}));
    EXPECT_FALSE(source.update(0.99));
    EXPECT_TRUE(source.update(1.01));
    EXPECT_EQ(middle(source), (ui::Color{255, 255, 255, 255}));
    clock.start(0.2, 1.1);
    EXPECT_TRUE(source.update(1.1));
    EXPECT_EQ(middle(source), (ui::Color{0, 0, 0, 255}));
    EXPECT_TRUE(source.visible());
    source.update(9.0);
    EXPECT_FALSE(source.visible());
}

/// A file with no graphics gives an error.
TEST(CdgSource, ChecksTheFile) {
    const test::TempFile file("song.cdg");
    const SongClock clock;
    EXPECT_EQ(CdgSource::open(file.path(), clock).error().code, ErrorCode::not_found);
    std::ofstream(file.path(), std::ios::binary) << std::string(4800, '\0');
    EXPECT_EQ(CdgSource::open(file.path(), clock).error().code, ErrorCode::parse);
    const auto packs = make_song();
    std::ofstream(file.path(), std::ios::binary)
        .write(reinterpret_cast<const char*>(packs.data()), static_cast<std::streamsize>(packs.size()));
    EXPECT_TRUE(CdgSource::open(file.path(), clock).ok());
}

}  // namespace
}  // namespace dc::screen
