// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The sources that the player draws itself with the widgets of dc_ui: the lyrics, the quiz and the messages.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>
#include <deckcast/client/screen_message.hpp>
#include <deckcast/ui/lyrics.hpp>
#include <deckcast/ui/question.hpp>
#include <deckcast/ui/root.hpp>
#include <deckcast/ui/surface.hpp>

#include <deckcast/screen/layer_source.hpp>
#include <deckcast/screen/song_clock.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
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
    LyricsSource(const client::LyricsContent& lyrics, const SongClock& clock);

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

/// Shows a question of the quiz, with the count-down before it and the time to answer. All the screens of a room use
/// the clock of the program, so that they open the question together.
class QuestionSource final : public DrawnSource {
public:
    /// Gives the time of the program in nanoseconds.
    using ProgramClock = std::function<s64()>;

    /// Makes the source. What the clock uses must live longer than the source.
    QuestionSource(const client::QuestionContent& content, ProgramClock clock);

    /// Moves the bar and the count-down. The time of the frame is not necessary.
    bool update(f64 now) override;

    /// A question always has a picture.
    [[nodiscard]] bool visible() const override { return true; }

private:
    ProgramClock clock_;
    s64 opens_ns_;
    s64 closes_ns_;
    ui::QuestionView* view_{nullptr};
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

/// Shows a pairing code in large letters, and what to do with it. It is also easy to read in a small window.
class CodeSource final : public DrawnSource {
public:
    /// The shape (width / height) that fits the code best.
    static constexpr f64 window_shape = 2.4;

    /// Makes the source with a code, for example "K7QM-3XPD".
    explicit CodeSource(const std::string& code);

    /// A new code needs a new source.
    bool update(f64 /*now*/) override { return false; }

    /// A code always has a picture.
    [[nodiscard]] bool visible() const override { return true; }
};

/// Reads an LRC file. It gives an error when the file has no timed lines.
[[nodiscard]] Result<client::LyricsContent> load_lyrics(const std::filesystem::path& file);

}  // namespace dc::screen
