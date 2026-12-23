// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The output that shows the screen in a window, for the work on a PC.

#include <deckcast/ui/widget.hpp>
#include <deckcast/ui/window.hpp>

#include <deckcast/screen/output.hpp>

#include <memory>

namespace dc::screen::app {

/// A widget that shows an image over its full area, without borders.
class PictureView final : public ui::Widget {
public:
    /// Shows a new image.
    void set_image(std::shared_ptr<const ui::Image> image);

    /// Gives Role::image.
    [[nodiscard]] ui::Role role() const noexcept override { return ui::Role::image; }

protected:
    /// Uses all the space.
    ui::Size measure_content(ui::Context& /*ctx*/, ui::Size available) override { return available; }
    /// Draws the image.
    void paint(ui::Painter& painter, ui::Context& ctx) const override;

private:
    std::shared_ptr<const ui::Image> image_;
};

/// Shows the frames in a window of dc_ui.
class WindowOutput final : public MixedOutput {
public:
    /// Puts a PictureView in the window. The window must live longer than the output.
    explicit WindowOutput(ui::Window& window);

    /// Gives the size of the window in physical pixels.
    [[nodiscard]] PixelSize size() const override;

protected:
    /// Gives the image to the window.
    Result<void> show(std::shared_ptr<const ui::Image> image) override;

private:
    ui::Window& window_;
    PictureView& view_;
};

}  // namespace dc::screen::app
