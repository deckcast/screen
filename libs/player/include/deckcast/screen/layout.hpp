// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The layouts of a screen: where the video and the lyrics go. All functions only calculate rectangles.

#include <deckcast/base/types.hpp>

#include <optional>
#include <string_view>

namespace dc::screen {

/// A size in physical pixels.
struct PixelSize {
    int width{0};   ///< The width.
    int height{0};  ///< The height.
    /// Compares both fields.
    friend bool operator==(const PixelSize&, const PixelSize&) = default;
};

/// A rectangle in physical pixels, from the top left corner of the screen.
struct PixelRect {
    int x{0};       ///< The left edge.
    int y{0};       ///< The top edge.
    int width{0};   ///< The width.
    int height{0};  ///< The height.

    /// Tells if the rectangle has no pixels.
    [[nodiscard]] bool empty() const noexcept { return width <= 0 || height <= 0; }
    /// Gives the size.
    [[nodiscard]] PixelSize size() const noexcept { return {width, height}; }
    /// Compares all fields.
    friend bool operator==(const PixelRect&, const PixelRect&) = default;
};

/// How the video and the lyrics share the screen while somebody sings.
enum class LayoutKind : u8 {
    lyrics_window,  ///< The video fills the screen, and the lyrics are in a small window.
    video_window,   ///< The lyrics fill the screen, and the video is in a small window.
    lyrics_band,    ///< The video fills the screen, and the lyrics are in a band at the bottom.
    side_by_side,   ///< The video is at the left and the lyrics are at the right.
};

/// The corner of the screen where the small window goes.
enum class Corner : u8 { top_left, top_right, bottom_left, bottom_right };

/// The smallest width of the small window, as a part of the screen width.
inline constexpr f64 kMinWindowWidth = 0.25;
/// The largest width of the small window, as a part of the screen width.
inline constexpr f64 kMaxWindowWidth = 0.50;

/// The settings of a layout.
struct LayoutSettings {
    LayoutKind kind{LayoutKind::lyrics_window};  ///< How the video and the lyrics share the screen.
    Corner corner{Corner::bottom_right};         ///< Where the small window goes.
    f64 window_width{0.35};  ///< The width of the small window, from kMinWindowWidth to kMaxWindowWidth.
    f64 margin{0.03};        ///< The space at the edges that a TV can hide, as a part of the screen height.
};

/// The places of the two pictures.
struct ScreenLayout {
    PixelRect video;           ///< The video. Its picture keeps its shape in this box.
    PixelRect lyrics;          ///< The lyrics.
    bool lyrics_on_top{true};  ///< The lyrics cover the video, or the video covers the lyrics.
};

/// The shapes (width / height) of the two pictures. A shape of 0 is a picture that can have any shape.
struct PictureShapes {
    f64 video{0.0};   ///< The shape of the video.
    f64 lyrics{0.0};  ///< The shape of the lyrics.
};

/// Calculates the places for a screen. Settings outside their limits get the nearest limit.
[[nodiscard]] ScreenLayout make_layout(const LayoutSettings& settings, PixelSize screen, PictureShapes shapes = {});

/// Gives the largest rectangle with a shape (width / height) in the middle of a box. A shape of 0 gives the box.
[[nodiscard]] PixelRect fit_inside(const PixelRect& box, f64 shape) noexcept;

/// Gives the name of a layout for options and settings files, for example "lyrics-window".
[[nodiscard]] std::string_view to_string(LayoutKind kind) noexcept;
/// Gives the name of a corner for options and settings files, for example "top-left".
[[nodiscard]] std::string_view to_string(Corner corner) noexcept;
/// Finds a layout by its name.
[[nodiscard]] std::optional<LayoutKind> layout_kind_from(std::string_view name) noexcept;
/// Finds a corner by its name.
[[nodiscard]] std::optional<Corner> corner_from(std::string_view name) noexcept;

}  // namespace dc::screen
