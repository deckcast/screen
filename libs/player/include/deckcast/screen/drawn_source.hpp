// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The sources that the player draws itself with the widgets of dc_ui: the lyrics and the messages.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>
#include <deckcast/ui/lyrics.hpp>
#include <deckcast/ui/root.hpp>
#include <deckcast/ui/surface.hpp>

#include <deckcast/screen/layer_source.hpp>
#include <deckcast/screen/song_clock.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dc::screen {

/// The base of the sources that show a widget. It paints the widget only when the widget changes, and scales it with
/// the size of the target, so that the text is easy to read in a small window and on a full screen.
class DrawnSource : public LayerSource {
public:
    /// Copies the painted widget to the target. It paints the widget first when the widget or the size changed.
    void draw(const PixelView& target) override;

    /// Gives how many times the widget was painted.
    [[nodiscard]] u64 paints() const noexcept { return paints_; }

protected:
    /// Makes a source whose widget needs at least a size in logical pixels.
    explicit DrawnSource(ui::Size design_size);

    /// Gives the widget tree.
    [[nodiscard]] ui::Root& root() noexcept { return root_; }

private:
    ui::Size design_size_;
    ui::Root root_;
    std::unique_ptr<ui::SoftwareSurface> surface_;
    PixelSize painted_size_;
    u64 paints_{0};
};

/// Shows the lyrics of a song, word by word, at the time of the song clock.
class LyricsSource final : public DrawnSource, public ClockFollower {
public:
    /// Makes the source with lines in time order. The clock must live longer than the source.
    LyricsSource(std::vector<ui::LyricLine> lines, const SongClock& clock);

    /// Lights the words that are sung.
    bool update(f64 now) override;

    /// Tells if the song is not over: the lyrics leave the screen some seconds after the last line.
    [[nodiscard]] bool visible() const override { return time_ < end_; }

    /// The time that the lyrics stay after the last line, in seconds.
    static constexpr f64 hold = 4.0;

private:
    ui::LyricsView* view_{nullptr};
    f64 end_{0.0};
    f64 time_{0.0};
};

/// Shows a message in the middle of the screen, for example when there is no video.
class MessageSource final : public DrawnSource {
public:
    /// Makes the source with a title and a text below it.
    MessageSource(const std::string& title, const std::string& text);

    /// A message does not change with the time.
    bool update(f64 /*now*/) override { return false; }

    /// A message always has a picture.
    [[nodiscard]] bool visible() const override { return true; }
};

/// Reads lyrics in LRC format. Lines with word times light each word at its time. In other lines the words get equal
/// times. A line with no text ends the line before it.
[[nodiscard]] std::vector<ui::LyricLine> lyrics_from_lrc(std::string_view lrc);

/// Reads an LRC file. It gives an error when the file has no timed lines.
[[nodiscard]] Result<std::vector<ui::LyricLine>> load_lyrics(const std::filesystem::path& file);

}  // namespace dc::screen
