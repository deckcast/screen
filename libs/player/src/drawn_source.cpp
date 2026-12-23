// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/drawn_source.hpp>

#include <deckcast/base/file_bytes.hpp>
#include <deckcast/base/path.hpp>
#include <deckcast/net/lyrics.hpp>
#include <deckcast/ui/brand.hpp>
#include <deckcast/ui/label.hpp>
#include <deckcast/ui/layout.hpp>

#include <algorithm>
#include <utility>

namespace dc::screen {

namespace {

/// The size of the lyrics in logical pixels: a line of about 24 letters, the next line and the dots.
constexpr ui::Size kLyricsSize{460, 150};
/// The size of a message in logical pixels.
constexpr ui::Size kMessageSize{560, 315};
/// The longest time that a line stays lit when the file does not give its end, in seconds.
constexpr f64 kLongestLine = 8.0;

/// Gives a time in seconds.
f64 seconds(std::chrono::milliseconds time) noexcept {
    return static_cast<f64>(time.count()) / 1000.0;
}

/// Gives a pixel of a surface (0xAARRGGBB) as a color.
ui::Color color_of(u32 argb) noexcept {
    return {static_cast<u8>(argb >> 16), static_cast<u8>(argb >> 8), static_cast<u8>(argb), 255};
}

}  // namespace

// --- DrawnSource --------------------------------------------------------------------------

/// Uses the dark theme, because a bright picture is not pleasant in a dark room.
DrawnSource::DrawnSource(ui::Size design_size)
    : design_size_(design_size), root_(ui::Theme::make(ui::Product::vox, ui::Mode::dark)) {}

/// Paints when necessary, then copies row by row.
void DrawnSource::draw(const PixelView& target) {
    const PixelSize size{target.width, target.height};
    if (!surface_ || size != painted_size_ || root_.needs_repaint()) {
        const f32 scale = std::min(static_cast<f32>(size.width) / design_size_.width,
                                   static_cast<f32>(size.height) / design_size_.height);
        if (!surface_ || size != painted_size_) {
            const ui::Size logical{static_cast<f32>(size.width) / scale, static_cast<f32>(size.height) / scale};
            surface_ = std::make_unique<ui::SoftwareSurface>(logical, scale);
            root_.layout(logical);
            painted_size_ = size;
        }
        root_.paint(surface_->begin());
        surface_->end();
        ++paints_;
    }
    // The surface can be one pixel smaller or larger than the target, because its logical size is rounded.
    const std::span<const u32> pixels = surface_->pixels();
    const int width = surface_->width();
    for (int y = 0; y < target.height; ++y) {
        const u32* from = pixels.data() + static_cast<ssize>(std::min(y, surface_->height() - 1)) * width;
        ui::Color* to = target.row(y);
        const int copied = std::min(width, target.width);
        std::transform(from, from + copied, to, color_of);
        std::fill(to + copied, to + target.width, color_of(from[width - 1]));
    }
}

// --- LyricsSource -------------------------------------------------------------------------

/// Puts a LyricsView on the full area.
LyricsSource::LyricsSource(std::vector<ui::LyricLine> lines, const SongClock& clock)
    : DrawnSource(kLyricsSize), ClockFollower(clock) {
    for (const ui::LyricLine& line : lines) {
        end_ = std::max(end_, line.end + hold);
    }
    view_ = &root().set_content(std::make_unique<ui::LyricsView>(std::move(lines)));
}

/// Gives the time to the view. The view asks for a repaint only when a word or a dot changes.
bool LyricsSource::update(f64 now) {
    time_ = song_time(now);
    view_->set_time(time_);
    return root().needs_repaint();
}

// --- MessageSource ------------------------------------------------------------------------

/// Puts the DeckCast symbol, the title and the text in a column.
MessageSource::MessageSource(const std::string& title, const std::string& text) : DrawnSource(kMessageSize) {
    auto column = std::make_unique<ui::Stack>(ui::Axis::vertical, 14.0F);
    column->set_align(ui::Align::center).set_justify(ui::Justify::center);
    column->add(std::make_unique<ui::BrandMark>(ui::Mark::deckcast, 72.0F));
    column->add(std::make_unique<ui::Label>(title, ui::TextRole::display, ui::TextAlign::center));
    column->add(std::make_unique<ui::Label>(text, ui::TextRole::body, ui::TextAlign::center));
    root().set_content(std::move(column));
}

// --- Lyrics files -------------------------------------------------------------------------

/// Converts the lines of the LRC reader to the lines of the lyrics display.
std::vector<ui::LyricLine> lyrics_from_lrc(std::string_view lrc) {
    const std::vector<net::LyricLine> lines = net::parse_lrc(lrc);
    std::vector<ui::LyricLine> out;
    for (usize i = 0; i < lines.size(); ++i) {
        const net::LyricLine& line = lines[i];
        if (line.text.empty()) {
            continue;
        }
        const f64 start = seconds(line.time);
        f64 end = line.end ? seconds(*line.end) : start + kLongestLine;
        if (i + 1 < lines.size()) {
            end = std::min(end, seconds(lines[i + 1].time));
        }
        if (line.words.empty()) {
            out.push_back(ui::LyricLine::from_text(line.text, start, end));
            continue;
        }
        std::vector<ui::LyricWord> words;
        for (const net::LyricWord& word : line.words) {
            words.emplace_back(word.text, seconds(word.time));
        }
        out.emplace_back(std::move(words), end);
    }
    return out;
}

/// Reads the file and checks that it has lines.
Result<std::vector<ui::LyricLine>> load_lyrics(const std::filesystem::path& file) {
    const auto text = read_text_file(file);
    if (!text.ok()) {
        return text.error();
    }
    std::vector<ui::LyricLine> lines = lyrics_from_lrc(text.value());
    if (lines.empty()) {
        return fail(ErrorCode::parse, path_to_utf8(file) + " has no timed lyrics");
    }
    return lines;
}

}  // namespace dc::screen
