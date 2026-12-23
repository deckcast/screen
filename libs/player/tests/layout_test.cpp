// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/layout.hpp>

#include <gtest/gtest.h>

namespace dc::screen {
namespace {

constexpr PixelSize kHd{1920, 1080};

/// Tells if a rectangle is inside the screen.
bool inside(const PixelRect& r, PixelSize screen) {
    return r.x >= 0 && r.y >= 0 && r.x + r.width <= screen.width && r.y + r.height <= screen.height && !r.empty();
}

/// The lyrics window is in its corner, with the margin and the width of the settings.
TEST(Layout, PutsTheWindowInEachCorner) {
    LayoutSettings s;
    s.window_width = 0.25;
    s.margin = 0.05;
    const PixelRect window = make_layout(s, kHd, {16.0 / 9, 4.0 / 3}).lyrics;
    EXPECT_EQ(window, (PixelRect{1920 - 54 - 480, 1080 - 54 - 360, 480, 360}));
    s.corner = Corner::top_left;
    EXPECT_EQ(make_layout(s, kHd, {16.0 / 9, 4.0 / 3}).lyrics, (PixelRect{54, 54, 480, 360}));
    s.corner = Corner::top_right;
    EXPECT_EQ(make_layout(s, kHd).lyrics.y, 54);
    s.corner = Corner::bottom_left;
    EXPECT_EQ(make_layout(s, kHd).lyrics.x, 54);
}

/// All layouts stay inside screens of all shapes, also with settings and pictures outside the usual limits.
TEST(Layout, StaysInsideTheScreen) {
    for (const PixelSize screen : {kHd, PixelSize{1280, 720}, PixelSize{1080, 1920}, PixelSize{161, 91}}) {
        for (const LayoutKind kind :
             {LayoutKind::lyrics_window, LayoutKind::video_window, LayoutKind::lyrics_band, LayoutKind::side_by_side}) {
            for (const f64 shape : {0.0, 9.0 / 16, 21.0 / 9}) {
                const ScreenLayout l = make_layout({kind, Corner::bottom_right, 9.0, 7.0}, screen, {shape, shape});
                EXPECT_TRUE(inside(l.video, screen)) << to_string(kind) << " " << screen.width << " " << shape;
                EXPECT_TRUE(inside(l.lyrics, screen)) << to_string(kind) << " " << screen.width << " " << shape;
            }
        }
    }
    EXPECT_TRUE(make_layout({}, {0, 0}).video.empty());
}

/// The video covers the lyrics only when the video is in the window.
TEST(Layout, SelectsTheTopPicture) {
    LayoutSettings s;
    EXPECT_TRUE(make_layout(s, kHd).lyrics_on_top);
    s.kind = LayoutKind::video_window;
    const ScreenLayout l = make_layout(s, kHd);
    EXPECT_FALSE(l.lyrics_on_top);
    EXPECT_EQ(l.lyrics.size(), kHd);
}

/// Side by side uses the full width with no overlap.
TEST(Layout, PutsThePicturesSideBySide) {
    const ScreenLayout l = make_layout({LayoutKind::side_by_side}, kHd);
    EXPECT_EQ(l.video.x + l.video.width, l.lyrics.x);
    EXPECT_EQ(l.lyrics.x + l.lyrics.width, 1920);
}

/// Pictures keep their shape, with black bars above and below or at the sides.
TEST(Layout, FitsAPictureInABox) {
    EXPECT_EQ(fit_inside({0, 0, 1920, 1080}, 4.0 / 3), (PixelRect{240, 0, 1440, 1080}));
    EXPECT_EQ(fit_inside({0, 0, 1920, 1080}, 2.4), (PixelRect{0, 140, 1920, 800}));
    EXPECT_EQ(fit_inside({10, 20, 100, 50}, 0.0), (PixelRect{10, 20, 100, 50}));
}

/// Each name gives its value back, and other names give nothing.
TEST(Layout, ReadsItsNames) {
    EXPECT_EQ(layout_kind_from(to_string(LayoutKind::side_by_side)), LayoutKind::side_by_side);
    EXPECT_EQ(layout_kind_from("lyrics-window"), LayoutKind::lyrics_window);
    EXPECT_EQ(corner_from(to_string(Corner::bottom_left)), Corner::bottom_left);
    EXPECT_FALSE(layout_kind_from("grid").has_value());
    EXPECT_FALSE(corner_from("").has_value());
}

}  // namespace
}  // namespace dc::screen
