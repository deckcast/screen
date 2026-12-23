// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "window_output.hpp"

#include <cmath>
#include <utility>

namespace dc::screen::app {

/// Keeps the image and asks for a repaint.
void PictureView::set_image(std::shared_ptr<const ui::Image> image) {
    image_ = std::move(image);
    if (root() != nullptr) {
        root()->context().invalidate();
    }
}

/// Draws the image at its own size, so that the painter copies the pixels.
void PictureView::paint(ui::Painter& painter, ui::Context& /*ctx*/) const {
    if (image_) {
        painter.draw_image(image_, bounds(), {});
    } else {
        painter.fill_rect(bounds(), {0, 0, 0, 255}, 0);
    }
}

/// Makes the view the content of the window.
WindowOutput::WindowOutput(ui::Window& window)
    : window_(window), view_(window.root().set_content(std::make_unique<PictureView>())) {}

/// Multiplies the logical size with the scale.
PixelSize WindowOutput::size() const {
    const ui::Size logical = window_.size();
    return {static_cast<int>(std::lround(logical.width * window_.scale())),
            static_cast<int>(std::lround(logical.height * window_.scale()))};
}

/// Shows the image at the next paint.
Result<void> WindowOutput::show(std::shared_ptr<const ui::Image> image) {
    view_.set_image(std::move(image));
    return {};
}

}  // namespace dc::screen::app
