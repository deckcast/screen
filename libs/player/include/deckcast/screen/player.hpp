// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The player of one screen: it selects the pictures and the layout, and sends the layers to the output.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>

#include <deckcast/screen/drawn_source.hpp>
#include <deckcast/screen/layer_source.hpp>
#include <deckcast/screen/layout.hpp>
#include <deckcast/screen/output.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace dc::screen {

/// Shows the main video, the backup and the lyrics on one output.
///
/// - The main video fills the screen.
/// - When the main video is lost, the backup starts. When there is no backup, a message shows. The main video comes
///   back on its own. The lyrics take the place of the message when they are in a window.
/// - A new main video has start_grace seconds to start. The screen is black during that time.
/// - The lyrics open while they are visible, that is, while somebody sings. Then the layout of the settings applies.
class Player {
public:
    /// Makes a source when the player needs it.
    using SourceMaker = std::function<std::unique_ptr<LayerSource>()>;

    /// The time that a new main video has to show its first frame, in seconds.
    static constexpr f64 start_grace = 5.0;

    /// Makes a player with no pictures. It shows the message.
    explicit Player(LayoutSettings settings = {});

    /// Sets the main video, or removes it with nullptr.
    void set_main(std::unique_ptr<LayerSource> source);
    /// Sets how to make the backup. The backup exists only while the main video is lost, so it uses no power before.
    void set_backup(SourceMaker maker);
    /// Sets the lyrics of the next song, or removes them with nullptr.
    void set_lyrics(std::unique_ptr<LayerSource> source);
    /// Changes the layout.
    void set_layout(const LayoutSettings& settings);

    /// Gives the layout settings.
    [[nodiscard]] const LayoutSettings& layout() const noexcept { return settings_; }
    /// Tells if the lyrics are on the screen.
    [[nodiscard]] bool lyrics_open() const noexcept { return lyrics_open_; }
    /// Tells if the backup or the message replaces the main video.
    [[nodiscard]] bool main_lost() const noexcept { return main_lost_; }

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

    /// Selects the main video, the backup or the message for this frame, and moves it to the time. A layer with no
    /// source is a black screen.
    Layer background(f64 now);
    /// Gives the layers for the screen, from the bottom to the top.
    std::vector<Layer> place(Layer video, bool lyrics_changed, PixelSize screen) const;

    LayoutSettings settings_;
    std::unique_ptr<LayerSource> main_;
    std::unique_ptr<LayerSource> backup_;
    std::unique_ptr<LayerSource> lyrics_;
    SourceMaker make_backup_;
    MessageSource message_;
    std::vector<Placed> shown_;  ///< The layers of the last frame.
    PixelSize shown_size_;
    bool lyrics_open_{false};
    bool main_lost_{false};
    std::optional<f64> main_deadline_;  ///< When a new main video must have its first frame.
    bool main_started_{false};          ///< The main video had a frame.
};

}  // namespace dc::screen
