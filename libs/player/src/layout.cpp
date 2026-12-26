// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/layout.hpp>

#include <algorithm>
#include <cmath>

namespace dc::screen {

namespace {

/// Rounds a length to a whole pixel.
int pixels(f64 length) noexcept {
    return static_cast<int>(std::lround(length));
}

/// Gives the pixels of an area. Two areas with a common edge get no space between them.
PixelRect area_rect(const client::ZoneArea& area, PixelSize screen) noexcept {
    const int left = std::clamp(pixels(area.x * screen.width), 0, screen.width - 1);
    const int top = std::clamp(pixels(area.y * screen.height), 0, screen.height - 1);
    const int right = std::clamp(pixels((area.x + area.width) * screen.width), left + 1, screen.width);
    const int bottom = std::clamp(pixels((area.y + area.height) * screen.height), top + 1, screen.height);
    return {left, top, right - left, bottom - top};
}

}  // namespace

/// Makes the box narrower or lower.
PixelRect fit_inside(const PixelRect& box, f64 shape) noexcept {
    if (shape <= 0.0 || box.empty()) {
        return box;
    }
    PixelRect r = box;
    if (shape * box.height > box.width) {
        r.height = std::clamp(pixels(box.width / shape), 1, box.height);
    } else {
        r.width = std::clamp(pixels(box.height * shape), 1, box.width);
    }
    r.x += (box.width - r.width) / 2;
    r.y += (box.height - r.height) / 2;
    return r;
}

/// Fits the picture in the area, then moves it to its corner.
PixelRect place_in_zone(const client::ZonePlace& zone, PixelSize screen, f64 shape) noexcept {
    if (screen.width <= 0 || screen.height <= 0) {
        return {};
    }
    const PixelRect area = area_rect(zone.area, screen);
    PixelRect r = fit_inside(area, shape > 0.0 ? shape : zone.shape);
    if (zone.anchor == client::ZoneAnchor::center) {
        return r;
    }
    const int margin = pixels(zone.margin * screen.height);
    const bool left = zone.anchor == client::ZoneAnchor::top_left || zone.anchor == client::ZoneAnchor::bottom_left;
    const bool top = zone.anchor == client::ZoneAnchor::top_left || zone.anchor == client::ZoneAnchor::top_right;
    r.x = left ? area.x + margin : area.x + area.width - margin - r.width;
    r.y = top ? area.y + margin : area.y + area.height - margin - r.height;
    r.x = std::clamp(r.x, 0, screen.width - r.width);
    r.y = std::clamp(r.y, 0, screen.height - r.height);
    return r;
}

}  // namespace dc::screen
