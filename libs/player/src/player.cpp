// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/player.hpp>

#include <algorithm>
#include <utility>

namespace dc::screen {

/// Keeps the zones and draws all of them.
void Player::set_zones(std::vector<Zone> zones) {
    zones_ = std::move(zones);
    new_sources_ = true;
}

/// Adds it at the end.
void Player::add_zone(Zone zone) {
    zones_.push_back(std::move(zone));
    new_sources_ = true;
}

/// Keeps the message.
void Player::set_message(std::shared_ptr<LayerSource> message) {
    message_ = std::move(message);
    new_sources_ = true;
}

/// Compares the frame with the last frame.
Result<bool> Player::tick(f64 now, ScreenOutput& output) {
    const PixelSize size = output.size();
    const std::vector<Layer> layers = place(now, size);

    std::vector<Placed> placed;
    bool changed = new_sources_ || size != shown_size_;
    for (const Layer& layer : layers) {
        placed.push_back({layer.source, layer.area});
        changed = changed || layer.changed;
    }
    if (!changed && placed == shown_) {
        return false;
    }
    if (const auto presented = output.present(layers); !presented.ok()) {
        return presented.error();
    }
    shown_ = std::move(placed);
    shown_size_ = size;
    new_sources_ = false;
    return true;
}

/// Updates all sources first, because the place of one zone depends on the other ones.
std::vector<Layer> Player::place(f64 now, PixelSize screen) {
    std::vector<Layer> layers;
    std::vector<const client::ZonePlace*> places;
    bool starting = false;
    int growing = 0;
    for (const Zone& zone : zones_) {
        const bool changed = zone.source->update(now);
        const bool visible = zone.source->visible();
        const bool starts = !visible && zone.source->starting();
        starting = starting || starts;
        growing += (visible || starts) && zone.place.grow ? 1 : 0;
        if (visible) {
            layers.push_back({zone.source.get(), {}, changed || new_sources_});
            places.push_back(&zone.place);
        }
    }
    for (usize i = 0; i < layers.size(); ++i) {
        const bool full = places[i]->grow && growing == 1;
        layers[i].area = place_in_zone(full ? client::ZonePlace{} : *places[i], screen, layers[i].source->shape());
    }
    message_open_ = layers.empty() && !starting && message_ != nullptr;
    if (message_open_) {
        const bool changed = message_->update(now);
        layers.push_back({message_.get(), {0, 0, screen.width, screen.height}, changed || new_sources_});
    }
    return layers;
}

}  // namespace dc::screen
