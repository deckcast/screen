// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/drawn_source.hpp>

#include <deckcast/base/file_bytes.hpp>
#include <deckcast/base/path.hpp>
#include <deckcast/client/screen_lyrics.hpp>
#include <deckcast/ui/brand.hpp>
#include <deckcast/ui/label.hpp>
#include <deckcast/ui/layout.hpp>

#include <algorithm>
#include <optional>
#include <utility>

namespace dc::screen {

namespace {

/// The size of the lyrics in logical pixels: a line of about 24 letters, the next line and the dots.
constexpr ui::Size kLyricsSize{460, 150};
/// The size of a question in logical pixels. The view fits its text to each size.
constexpr ui::Size kQuestionSize{960, 540};
/// The size of a message in logical pixels.
constexpr ui::Size kMessageSize{560, 315};
/// The size of a pairing code in logical pixels: the code fills most of the width.
constexpr ui::Size kCodeSize{300, 300 / static_cast<f32>(CodeSource::window_shape)};

/// Gives the lines of the lyrics display.
std::vector<ui::LyricLine> display_lines(const client::LyricsContent& lyrics) {
    std::vector<ui::LyricLine> out;
    for (const client::ScreenLyricLine& line : lyrics.lines) {
        std::vector<ui::LyricWord> words;
        for (const client::ScreenWord& word : line.words) {
            words.emplace_back(word.text, word.start);
        }
        out.emplace_back(std::move(words), line.end);
    }
    return out;
}

/// Gives the question of the quiz display.
ui::Question display_question(const client::QuestionContent& content) {
    ui::Question out{content.title, content.text, content.choices, std::nullopt, {}};
    if (content.right) {
        out.right = *content.right;
        out.counts.assign(content.counts.begin(), content.counts.end());
    }
    return out;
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
LyricsSource::LyricsSource(const client::LyricsContent& lyrics, const SongClock& clock)
    : DrawnSource(kLyricsSize), ClockFollower(clock) {
    for (const client::ScreenLyricLine& line : lyrics.lines) {
        end_ = std::max(end_, line.end + hold);
    }
    view_ = &root().set_content(std::make_unique<ui::LyricsView>(display_lines(lyrics)));
}

/// Gives the time to the view. The view asks for a repaint only when a word or a dot changes.
bool LyricsSource::update(f64 now) {
    time_ = song_time(now);
    view_->set_time(time_);
    return root().needs_repaint();
}

// --- QuestionSource -----------------------------------------------------------------------

/// Puts a QuestionView on the full area, with the time of now.
QuestionSource::QuestionSource(const client::QuestionContent& content, ProgramClock clock)
    : DrawnSource(kQuestionSize), clock_(std::move(clock)), opens_ns_(content.opens_ns), closes_ns_(content.closes_ns) {
    view_ = &root().set_content(std::make_unique<ui::QuestionView>(display_question(content)));
    update(0.0);
}

/// Gives the time to the view. The view asks for a repaint only when the picture changes.
bool QuestionSource::update(f64 /*now*/) {
    const auto seconds = [](s64 ns) { return static_cast<f64>(ns) / 1e9; };
    const s64 time = clock_();
    view_->set_time({seconds(opens_ns_ - time), seconds(closes_ns_ - time), seconds(closes_ns_ - opens_ns_)});
    return root().needs_repaint();
}

// --- MessageSource ------------------------------------------------------------------------

/// Puts the DeckCast symbol, the title and the text in a column.
MessageSource::MessageSource(const std::string& title, const std::string& text) : DrawnSource(kMessageSize) {
    auto column = std::make_unique<ui::Stack>(ui::Axis::vertical, 14.0F);
    column->set_align(ui::Align::center).set_justify(ui::Justify::center);
    column->add(std::make_unique<ui::BrandMark>(ui::Mark::deckcast, 72.0F));
    column->add(std::make_unique<ui::Label>(title, ui::TextRole::display, ui::TextAlign::center));
    if (!text.empty()) {
        column->add(std::make_unique<ui::Label>(text, ui::TextRole::body, ui::TextAlign::center));
    }
    root().set_content(std::move(column));
}

// --- CodeSource ---------------------------------------------------------------------------

/// Puts the code above the text.
CodeSource::CodeSource(const std::string& code) : DrawnSource(kCodeSize) {
    auto column = std::make_unique<ui::Stack>(ui::Axis::vertical, 8.0F);
    column->set_align(ui::Align::center).set_justify(ui::Justify::center);
    column->add(std::make_unique<ui::Label>(code, ui::TextRole::display, ui::TextAlign::center));
    column->add(std::make_unique<ui::Label>("Type this code in your DeckCast program", ui::TextRole::body,
                                            ui::TextAlign::center));
    root().set_content(std::move(column));
}

// --- Lyrics files -------------------------------------------------------------------------

/// Reads the file and checks that it has lines.
Result<client::LyricsContent> load_lyrics(const std::filesystem::path& file) {
    const auto text = read_text_file(file);
    if (!text.ok()) {
        return text.error();
    }
    client::LyricsContent lyrics = client::lyrics_from_lrc(text.value());
    if (lyrics.lines.empty()) {
        return fail(ErrorCode::parse, path_to_utf8(file) + " has no timed lyrics");
    }
    return lyrics;
}

}  // namespace dc::screen
