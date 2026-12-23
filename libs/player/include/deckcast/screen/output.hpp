// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The outputs: where the player sends the layers. A window and a picture file mix the layers in memory. The output of
/// the device (display_output.hpp) gives each layer to a plane of the display hardware.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>
#include <deckcast/ui/image.hpp>

#include <deckcast/screen/layer_source.hpp>
#include <deckcast/screen/layout.hpp>

#include <array>
#include <memory>
#include <span>

namespace dc::screen {

/// One picture and its place on the screen.
struct Layer {
    LayerSource* source{nullptr};  ///< The picture. It is visible.
    PixelRect area;                ///< The place, inside the screen. The picture covers it.
    bool changed{false};           ///< The picture is not the same as in the last frame.
};

/// A screen that shows layers.
class ScreenOutput {
public:
    /// Lets derived outputs be deleted through the base.
    virtual ~ScreenOutput() = default;
    ScreenOutput(const ScreenOutput&) = delete;
    ScreenOutput& operator=(const ScreenOutput&) = delete;

    /// Gives the size of the screen.
    [[nodiscard]] virtual PixelSize size() const = 0;

    /// Shows a frame. The first layer is at the bottom, and the screen is black where there is no layer. The player
    /// calls it only when a layer, a place or the size changed.
    virtual Result<void> present(std::span<const Layer> layers) = 0;

protected:
    /// Makes the output.
    ScreenOutput() = default;
};

/// Draws the layers into a block of pixels from the bottom to the top. The parts with no layer are black. The function
/// only writes to the target, because the memory of display hardware is slow to read.
void mix_layers(std::span<const Layer> layers, const PixelView& target);

/// The base of the outputs that mix the layers in memory.
class MixedOutput : public ScreenOutput {
public:
    /// Draws the layers into an image from the bottom to the top, and shows the image.
    Result<void> present(std::span<const Layer> layers) final;

protected:
    /// Shows an image. The output can keep it: its pixels do not change while it is in use.
    virtual Result<void> show(std::shared_ptr<const ui::Image> image) = 0;

private:
    /// Gives an image of the size of the screen that nobody uses. It takes the memory of an old frame when it can.
    std::shared_ptr<ui::Image> next_image(PixelSize size);

    std::array<std::shared_ptr<ui::Image>, 3> frames_;  ///< The last frames.
    usize next_{0};
};

/// Keeps the last frame in memory, for picture files and tests.
class PictureOutput final : public MixedOutput {
public:
    /// Makes the output with a size.
    explicit PictureOutput(PixelSize size) : size_(size) {}

    /// Gives the size.
    [[nodiscard]] PixelSize size() const override { return size_; }

    /// Gives the last frame, or nullptr.
    [[nodiscard]] const std::shared_ptr<const ui::Image>& image() const noexcept { return image_; }

protected:
    /// Keeps the image.
    Result<void> show(std::shared_ptr<const ui::Image> image) override {
        image_ = std::move(image);
        return {};
    }

private:
    PixelSize size_;
    std::shared_ptr<const ui::Image> image_;
};

}  // namespace dc::screen
