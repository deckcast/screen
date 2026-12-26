// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/fallback_source.hpp>

#include <gtest/gtest.h>

#include <memory>

#include "test_util.hpp"

namespace dc::screen {
namespace {

using test::ColorSource;

/// A source whose main picture and backup are colors. The test controls them.
class FallbackTest : public ::testing::Test {
protected:
    /// Makes a function that gives a color and keeps its address.
    static FallbackSource::Maker maker(ColorSource*& out, int& made, const bool& possible) {
        return [&out, &made, &possible]() -> std::unique_ptr<LayerSource> {
            if (!possible) {
                return nullptr;
            }
            auto source = std::make_unique<ColorSource>(ui::Color{1, 2, 3, 255});
            out = source.get();
            ++made;
            return source;
        };
    }

    bool possible_{true};
    ColorSource* main_{nullptr};
    ColorSource* backup_{nullptr};
    int mains_{0};
    int backups_{0};
};

/// The backup exists only while the main source is lost.
TEST_F(FallbackTest, PlaysTheBackupWhileTheMainSourceIsLost) {
    FallbackSource source(maker(main_, mains_, possible_), maker(backup_, backups_, possible_));
    EXPECT_TRUE(source.update(0.0));
    EXPECT_TRUE(source.visible());
    EXPECT_EQ(backups_, 0);
    main_->shown = false;
    EXPECT_TRUE(source.update(1.0)) << "the change is a new picture";
    EXPECT_TRUE(source.on_backup());
    EXPECT_FALSE(source.update(1.1));
    EXPECT_EQ(backups_, 1);
    main_->shown = true;
    EXPECT_TRUE(source.update(2.0));
    EXPECT_FALSE(source.on_backup());
}

/// A new main source has some time to start. After that time the backup comes.
TEST_F(FallbackTest, WaitsForTheStart) {
    FallbackSource source(maker(main_, mains_, possible_), maker(backup_, backups_, possible_));
    main_->shown = false;
    source.update(10.0);
    EXPECT_TRUE(source.starting());
    EXPECT_FALSE(source.visible());
    source.update(10.1 + FallbackSource::start_grace);
    EXPECT_FALSE(source.starting());
    EXPECT_TRUE(source.on_backup());
}

/// A main source whose file comes later replaces the backup.
TEST_F(FallbackTest, TriesAgainToMakeTheMainSource) {
    bool main_possible = false;
    FallbackSource source(maker(main_, mains_, main_possible), maker(backup_, backups_, possible_));
    source.update(0.0);
    EXPECT_EQ(source.main(), nullptr);
    EXPECT_TRUE(source.on_backup());
    main_possible = true;
    source.update(1.0);
    EXPECT_NE(source.main(), nullptr);
    EXPECT_FALSE(source.on_backup());
    EXPECT_EQ(mains_, 1);
}

/// Without a backup there is no picture.
TEST_F(FallbackTest, WorksWithNoBackup) {
    FallbackSource source(maker(main_, mains_, possible_));
    source.update(0.0);
    main_->shown = false;
    EXPECT_TRUE(source.update(1.0));
    EXPECT_FALSE(source.visible());
    EXPECT_FALSE(source.planes().has_value());
}

}  // namespace
}  // namespace dc::screen
