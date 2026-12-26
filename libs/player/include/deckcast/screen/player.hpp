// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The player of one screen: it places the pictures of the zones, and sends the layers to the output.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>
#include <deckcast/client/screen_message.hpp>

#include <deckcast/screen/layer_source.hpp>
#include <deckcast/screen/layout.hpp>
#include <deckcast/screen/output.hpp>

#include <memory>
#include <vector>

namespace dc::screen {

/// A picture and its place.
struct Zone {
    client::ZonePlace place;              ///< Where it is.
    std::shared_ptr<LayerSource> source;  ///< The picture. Each zone needs a source of its own.
};

/// Shows zones on one output.
///
/// - A zone with no picture is not on the screen, so the zones below it are visible there.
/// - A zone with the mark "grow" fills the screen while no other zone with this mark has a picture. A zone that is
///   starting counts as a picture.
/// - When no zone has a picture, the message shows. With no message the screen is black.
class Player {
public:
    /// Replaces the zones. They go from the bottom to the top. A source that was there before continues.
    void set_zones(std::vector<Zone> zones);
    /// Puts one more zone above all others.
    void add_zone(Zone zone);
    /// Sets the message for the time when no zone has a picture, or removes it with nullptr.
    void set_message(std::shared_ptr<LayerSource> message);

    /// Tells if the message is on the screen.
    [[nodiscard]] bool message_open() const noexcept { return message_open_; }

    /// Moves all pictures to a time, in seconds of a steady clock. Presents a frame when something on the screen
    /// changed. Gives true when it presented a frame.
    Result<bool> tick(f64 now, ScreenOutput& output);

private:
    /// A layer without the changed flag, to compare two frames.
    struct Placed {
        const LayerSource* source{nullptr};
        PixelRect area;
        /// Compares both fields.
        friend bool operator==(const Placed&, const Placed&) = default;
    };

    /// Moves the sources, and gives the layers from the bottom to the top.
    std::vector<Layer> place(f64 now, PixelSize screen);

    std::vector<Zone> zones_;
    std::shared_ptr<LayerSource> message_;
    std::vector<Placed> shown_;  ///< The layers of the last frame.
    PixelSize shown_size_;
    bool new_sources_{true};  ///< The output must draw all, because a new source can have the address of an old one.
    bool message_open_{false};
};

}  // namespace dc::screen
