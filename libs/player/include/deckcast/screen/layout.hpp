// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The places of the pictures on a screen. A program and the options give zones in parts of the screen, and these
/// functions calculate the pixels. See deckcast/client/screen_message.hpp for the zones.

#include <deckcast/base/types.hpp>
#include <deckcast/client/screen_message.hpp>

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

/// Gives the largest rectangle with a shape (width / height) in the middle of a box. A shape of 0 gives the box.
[[nodiscard]] PixelRect fit_inside(const PixelRect& box, f64 shape) noexcept;

/// Calculates where a picture goes in its zone. shape is the shape of the picture, or 0 when it can have any shape.
/// The result is always inside the screen. A screen with no pixels gives an empty rectangle.
[[nodiscard]] PixelRect place_in_zone(const client::ZonePlace& zone, PixelSize screen, f64 shape) noexcept;

}  // namespace dc::screen
