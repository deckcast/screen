// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/output.hpp>

#include <algorithm>
#include <utility>

namespace dc::screen {

/// Makes the uncovered parts black, then lets each source draw.
void mix_layers(std::span<const Layer> layers, const PixelView& target) {
    const bool covered = !layers.empty() && layers.front().area == PixelRect{0, 0, target.width, target.height};
    if (!covered) {
        for (int y = 0; y < target.height; ++y) {
            std::fill_n(target.row(y), target.width, ui::Color{0, 0, 0, 255});
        }
    }
    for (const Layer& layer : layers) {
        layer.source->draw(target.part(layer.area));
    }
}

/// Mixes into an image that nobody uses.
Result<void> MixedOutput::present(std::span<const Layer> layers) {
    const PixelSize screen = size();
    if (screen.width <= 0 || screen.height <= 0) {
        return fail(ErrorCode::invalid_argument, "The screen has no size");
    }
    const auto image = next_image(screen);
    mix_layers(layers, {image->pixels.data(), screen.width, screen.height, screen.width});
    return show(image);
}

/// Moves the pixels of an old frame to a new image, because the address of an image tells its users if it is new.
std::shared_ptr<ui::Image> MixedOutput::next_image(PixelSize size) {
    auto image = std::make_shared<ui::Image>();
    std::shared_ptr<ui::Image>& oldest = frames_[next_];
    next_ = (next_ + 1) % frames_.size();
    if (oldest && oldest.use_count() == 1) {
        image->pixels = std::move(oldest->pixels);
    }
    image->width = size.width;
    image->height = size.height;
    image->pixels.resize(static_cast<usize>(size.width) * static_cast<usize>(size.height));
    oldest = image;
    return image;
}

}  // namespace dc::screen
