// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/layout.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace dc::screen {

namespace {

/// The shape of a small window for a picture that can have any shape: the two lines of lyrics and the dots fit well.
constexpr f64 kTextWindowShape = 2.4;
/// The height of the band, as a part of the screen height.
constexpr f64 kBandHeight = 0.24;
/// The width of the video next to the lyrics, as a part of the screen width.
constexpr f64 kSideVideoWidth = 0.6;

/// The names of the layouts, in the order of LayoutKind.
constexpr std::array<std::string_view, 4> kLayoutNames{"lyrics-window", "video-window", "lyrics-band", "side-by-side"};
/// The names of the corners, in the order of Corner.
constexpr std::array<std::string_view, 4> kCornerNames{"top-left", "top-right", "bottom-left", "bottom-right"};

/// Finds a name in a table and gives its enum value.
template <class Enum, usize N>
std::optional<Enum> find_name(const std::array<std::string_view, N>& names, std::string_view name) noexcept {
    const auto it = std::find(names.begin(), names.end(), name);
    return it == names.end() ? std::nullopt : std::optional(static_cast<Enum>(it - names.begin()));
}

/// Rounds a length to a whole pixel.
int pixels(f64 length) noexcept {
    return static_cast<int>(std::lround(length));
}

/// Gives the small window in its corner, with the margin around it.
PixelRect window_rect(const LayoutSettings& s, PixelSize screen, f64 shape) noexcept {
    const f64 margin = std::clamp(s.margin, 0.0, 0.1) * screen.height;
    const f64 part = std::clamp(s.window_width, kMinWindowWidth, kMaxWindowWidth);
    // A tall picture, for example a phone video, must also fit into half of the height.
    const PixelRect limit{0, 0, pixels(part * screen.width), pixels(screen.height * 0.5)};
    PixelRect r = fit_inside(limit, shape > 0.0 ? shape : kTextWindowShape);
    const bool left = s.corner == Corner::top_left || s.corner == Corner::bottom_left;
    const bool top = s.corner == Corner::top_left || s.corner == Corner::top_right;
    r.x = left ? pixels(margin) : screen.width - pixels(margin) - r.width;
    r.y = top ? pixels(margin) : screen.height - pixels(margin) - r.height;
    return r;
}

}  // namespace

/// Calculates the places of each kind of layout.
ScreenLayout make_layout(const LayoutSettings& settings, PixelSize screen, PictureShapes shapes) {
    const PixelRect full{0, 0, screen.width, screen.height};
    if (full.empty()) {
        return {};
    }
    switch (settings.kind) {
        case LayoutKind::video_window: return {window_rect(settings, screen, shapes.video), full, false};
        case LayoutKind::lyrics_band: {
            const int height = pixels(kBandHeight * screen.height);
            return {full, {0, screen.height - height, screen.width, height}, true};
        }
        case LayoutKind::side_by_side: {
            const int width = pixels(kSideVideoWidth * screen.width);
            return {{0, 0, width, screen.height}, {width, 0, screen.width - width, screen.height}, true};
        }
        case LayoutKind::lyrics_window: break;
    }
    return {full, window_rect(settings, screen, shapes.lyrics), true};
}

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

/// Reads the name from the table.
std::string_view to_string(LayoutKind kind) noexcept {
    return kLayoutNames[static_cast<usize>(kind)];
}

/// Reads the name from the table.
std::string_view to_string(Corner corner) noexcept {
    return kCornerNames[static_cast<usize>(corner)];
}

/// Finds the name in the table.
std::optional<LayoutKind> layout_kind_from(std::string_view name) noexcept {
    return find_name<LayoutKind>(kLayoutNames, name);
}

/// Finds the name in the table.
std::optional<Corner> corner_from(std::string_view name) noexcept {
    return find_name<Corner>(kCornerNames, name);
}

}  // namespace dc::screen
