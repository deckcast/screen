// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// A source with a second one for the time when the first one is lost.

#include <deckcast/base/types.hpp>

#include <deckcast/screen/layer_source.hpp>

#include <functional>
#include <memory>
#include <optional>

namespace dc::screen {

/// Shows a main source, and a backup while the main source is lost.
///
/// - A new main source has start_grace seconds to start. The source is "starting" during that time.
/// - The backup exists only while the main source is lost, so it uses no power before.
/// - A main source that cannot be made yet, for example because its file is not there, is tried again.
class FallbackSource final : public LayerSource {
public:
    /// Makes a source when it is needed. It gives nullptr when that is not possible now, and it must be fast then.
    using Maker = std::function<std::unique_ptr<LayerSource>()>;

    /// The time that a new main source has to show its first picture, in seconds.
    static constexpr f64 start_grace = 5.0;

    /// Makes the main source at once when that is possible. The backup can be empty.
    explicit FallbackSource(Maker main, Maker backup = {});

    /// Moves the main source to the time, and starts or removes the backup.
    bool update(f64 now) override;
    /// Tells if one of the two has a picture.
    [[nodiscard]] bool visible() const override { return shown_ != nullptr; }
    /// Tells if the main source still has time for its first picture.
    [[nodiscard]] bool starting() const override { return starting_; }
    /// Gives the shape of the picture.
    [[nodiscard]] f64 shape() const override { return shown_ != nullptr ? shown_->shape() : 0.0; }
    /// Draws the picture.
    void draw(const PixelView& target) override { shown_->draw(target); }
    /// Gives the planes of the picture.
    [[nodiscard]] std::optional<media::VideoPlanes> planes() const override {
        return shown_ != nullptr ? shown_->planes() : std::nullopt;
    }

    /// Gives the main source, or nullptr when it is not made yet.
    [[nodiscard]] const LayerSource* main() const noexcept { return main_.get(); }
    /// Tells if the backup is on the screen.
    [[nodiscard]] bool on_backup() const noexcept { return shown_ != nullptr && shown_ == backup_.get(); }

private:
    /// Moves the sources, and gives the one to show, or nullptr. changed tells if its picture changed.
    LayerSource* select(f64 now, bool& changed);

    Maker make_main_;
    Maker make_backup_;
    std::unique_ptr<LayerSource> main_;
    std::unique_ptr<LayerSource> backup_;
    LayerSource* shown_{nullptr};
    bool starting_{true};
    std::optional<f64> deadline_;  ///< When the main source must have its first picture.
};

}  // namespace dc::screen
