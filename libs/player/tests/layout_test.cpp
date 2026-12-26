// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/layout.hpp>

#include <deckcast/client/karaoke_layout.hpp>

#include <gtest/gtest.h>

namespace dc::screen {
namespace {

using client::KaraokeLayout;
using client::KaraokeSettings;
using client::ZoneAnchor;

constexpr PixelSize kHd{1920, 1080};

/// Tells if a rectangle is inside the screen.
bool inside(const PixelRect& r, PixelSize screen) {
    return r.x >= 0 && r.y >= 0 && r.x + r.width <= screen.width && r.y + r.height <= screen.height && !r.empty();
}

/// The lyrics window is in its corner, with the margin and the width of the settings.
TEST(Layout, PutsTheWindowInEachCorner) {
    const auto window = [](ZoneAnchor corner) {
        const KaraokeSettings s{KaraokeLayout::lyrics_window, corner, 0.25, 0.05};
        return place_in_zone(client::karaoke_places(s).lyrics, kHd, 4.0 / 3);
    };
    EXPECT_EQ(window(ZoneAnchor::bottom_right), (PixelRect{1920 - 54 - 480, 1080 - 54 - 360, 480, 360}));
    EXPECT_EQ(window(ZoneAnchor::top_left), (PixelRect{54, 54, 480, 360}));
    EXPECT_EQ(window(ZoneAnchor::top_right), (PixelRect{1920 - 54 - 480, 54, 480, 360}));
    EXPECT_EQ(window(ZoneAnchor::bottom_left), (PixelRect{54, 1080 - 54 - 360, 480, 360}));
}

/// All layouts stay inside screens of all shapes, also with settings and pictures outside the usual limits.
TEST(Layout, StaysInsideTheScreen) {
    for (const PixelSize screen : {kHd, PixelSize{1280, 720}, PixelSize{1080, 1920}, PixelSize{161, 91}}) {
        for (const KaraokeLayout layout : {KaraokeLayout::lyrics_window, KaraokeLayout::video_window,
                                           KaraokeLayout::lyrics_band, KaraokeLayout::side_by_side}) {
            const auto places = client::karaoke_places({layout, ZoneAnchor::bottom_right, 9.0, 7.0});
            for (const f64 shape : {0.0, 9.0 / 16, 21.0 / 9}) {
                for (const client::ZonePlace& place : {places.video, places.lyrics}) {
                    EXPECT_TRUE(inside(place_in_zone(place, screen, shape), screen))
                        << client::to_string(layout) << " " << screen.width << " " << shape;
                }
            }
        }
    }
    EXPECT_TRUE(place_in_zone({}, {0, 0}, 1.0).empty());
}

/// Two areas with a common edge have no space between them, also when the edge is not on a pixel.
TEST(Layout, JoinsAreas) {
    client::ZonePlace left;
    left.area = {0.0, 0.0, 1.0 / 3, 1.0};
    client::ZonePlace right;
    right.area = {1.0 / 3, 0.0, 2.0 / 3, 1.0};
    for (const int width : {1366, 1919, 1920}) {
        const PixelRect a = place_in_zone(left, {width, 768}, 0.0);
        const PixelRect b = place_in_zone(right, {width, 768}, 0.0);
        EXPECT_EQ(a.x + a.width, b.x);
        EXPECT_EQ(b.x + b.width, width);
    }
}

/// A picture with no shape gets the shape of its zone.
TEST(Layout, UsesTheShapeOfTheZone) {
    client::ZonePlace place;
    place.shape = 4.0 / 3;
    EXPECT_EQ(place_in_zone(place, kHd, 0.0).size(), (PixelSize{1440, 1080}));
    EXPECT_EQ(place_in_zone(place, kHd, 16.0 / 9).size(), kHd);
}

/// Pictures keep their shape, with black bars above and below or at the sides.
TEST(Layout, FitsAPictureInABox) {
    EXPECT_EQ(fit_inside({0, 0, 1920, 1080}, 4.0 / 3), (PixelRect{240, 0, 1440, 1080}));
    EXPECT_EQ(fit_inside({0, 0, 1920, 1080}, 2.4), (PixelRect{0, 140, 1920, 800}));
    EXPECT_EQ(fit_inside({10, 20, 100, 50}, 0.0), (PixelRect{10, 20, 100, 50}));
}

}  // namespace
}  // namespace dc::screen
