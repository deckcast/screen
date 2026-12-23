// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "show.hpp"

#include <deckcast/base/path.hpp>
#include <deckcast/base/text.hpp>

#include <deckcast/screen/cdg_source.hpp>
#include <deckcast/screen/drawn_source.hpp>

#include <utility>

namespace dc::screen::app {

/// Looks at the extension.
Result<std::unique_ptr<LayerSource>> open_lyrics(const std::filesystem::path& file, const SongClock& clock) {
    const std::string extension = text::ascii_lower(path_to_utf8(file.extension()));
    if (extension == ".lrc") {
        auto lines = load_lyrics(file);
        if (!lines.ok()) {
            return lines.error();
        }
        return std::unique_ptr<LayerSource>(std::make_unique<LyricsSource>(std::move(lines).value(), clock));
    }
    if (extension == ".cdg") {
        auto source = CdgSource::open(file, clock);
        if (!source.ok()) {
            return source.error();
        }
        return std::unique_ptr<LayerSource>(std::move(source).value());
    }
    VideoSettings settings;
    settings.url = path_to_utf8(file);
    return std::unique_ptr<LayerSource>(std::make_unique<SongVideoSource>(std::move(settings), clock));
}

namespace {

/// Gives the settings of a video input, with the decoder that the options ask for.
VideoSettings settings_for(const std::string& input, const Options& options) {
    VideoSettings settings = VideoSettings::from_input(input);
    settings.hardware = options.hardware;
    return settings;
}

}  // namespace

/// Makes each part that the options name.
Result<std::unique_ptr<Show>> Show::open(const Options& options) {
    std::unique_ptr<Show> show(new Show(options));
    auto song = Song::open(path_from_utf8(options.song));
    if (!song.ok()) {
        return song.error();
    }
    show->song_ = std::move(song).value();
    if (!options.lyrics.empty()) {
        auto lyrics = open_lyrics(path_from_utf8(options.lyrics), show->song_->clock());
        if (!lyrics.ok()) {
            return lyrics.error();
        }
        show->player_.set_lyrics(std::move(lyrics).value());
    }
    if (!options.video.empty()) {
        auto video = std::make_unique<PlayingVideoSource>(settings_for(options.video, options));
        show->main_ = video.get();
        show->player_.set_main(std::move(video));
    }
    if (!options.backup.empty()) {
        show->player_.set_backup([settings = settings_for(options.backup, options)] {
            return std::make_unique<PlayingVideoSource>(settings);
        });
    }
    return show;
}

/// Moves the song clock, then the pictures.
Result<bool> Show::tick(f64 now, ScreenOutput& output) {
    song_->tick(now);
    auto shown = player_.tick(now, output);
    if (shown.ok() && shown.value()) {
        ++frames_;
    }
    return shown;
}

/// Collects the numbers of the player and the main video.
ShowStatus Show::status() const {
    ShowStatus s;
    s.frames = frames_;
    s.lyrics_open = player_.lyrics_open();
    s.backup_open = player_.main_lost() && !options_.backup.empty();
    s.has_video = main_ != nullptr;
    if (main_ != nullptr) {
        s.video = main_->stats();
    }
    return s;
}

/// Writes the counts of the main video.
std::string Show::stats_line() const {
    std::string line = "screen frames " + std::to_string(frames_);
    if (main_ != nullptr) {
        const VideoStats s = main_->stats();
        line += ", video " + std::string(to_string(s.state)) + ", frames " + std::to_string(s.shown) + ", skipped " +
                std::to_string(s.skipped) + ", connections " + std::to_string(s.connections);
        if (!s.error.empty()) {
            line += ", last error: " + s.error;
        }
    }
    return line;
}

}  // namespace dc::screen::app
