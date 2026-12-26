// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The interface of all pictures that a screen can show: videos, lyrics, CD+G graphics and messages.

#include <deckcast/base/types.hpp>
#include <deckcast/media/video_reader.hpp>
#include <deckcast/ui/color.hpp>

#include <deckcast/screen/layout.hpp>

#include <optional>

namespace dc::screen {

/// A block of pixels in memory that a source draws into. The rows go from the top.
struct PixelView {
    ui::Color* pixels{nullptr};  ///< The first pixel.
    int width{0};                ///< The width in pixels.
    int height{0};               ///< The height in pixels.
    int stride{0};               ///< The pixels from the start of one row to the start of the next row.

    /// Gives the start of a row.
    [[nodiscard]] ui::Color* row(int y) const noexcept { return pixels + static_cast<ssize>(y) * stride; }
    /// Gives a part of the block. The part must be inside the block.
    [[nodiscard]] PixelView part(const PixelRect& r) const noexcept {
        return {row(r.y) + r.x, r.width, r.height, stride};
    }
};

/// One picture that can go on the screen. The player calls all functions on one thread, one time for each screen frame.
/// All times are in seconds, from the steady clock of the output.
class LayerSource {
public:
    /// Lets derived sources be deleted through the base.
    virtual ~LayerSource() = default;
    LayerSource(const LayerSource&) = delete;
    LayerSource& operator=(const LayerSource&) = delete;

    /// Moves the source to a time. Returns true when draw() gives a different picture than at the last call.
    virtual bool update(f64 now) = 0;

    /// Tells if the source has a picture to show now.
    [[nodiscard]] virtual bool visible() const = 0;

    /// Tells if the source has no picture yet, but probably gets one soon. Its zone stays black during that time, so
    /// that the other pictures do not move two times.
    [[nodiscard]] virtual bool starting() const { return false; }

    /// Gives the shape of the picture (width / height), or 0 when it can have any shape.
    [[nodiscard]] virtual f64 shape() const { return 0.0; }

    /// Draws the picture on all pixels of the target, scaled to its size. It is called only while visible() is true.
    virtual void draw(const PixelView& target) = 0;

    /// Gives the picture as YUV planes, when the source has it in that form. Display hardware can scale and convert
    /// them, and then the processor does not have to call draw(). The planes are valid until the next update().
    [[nodiscard]] virtual std::optional<media::VideoPlanes> planes() const { return std::nullopt; }

protected:
    /// Makes the source.
    LayerSource() = default;
};

}  // namespace dc::screen
