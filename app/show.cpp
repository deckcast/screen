// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "show.hpp"

#include <deckcast/base/path.hpp>
#include <deckcast/base/text.hpp>
#include <deckcast/client/karaoke_layout.hpp>

#include <deckcast/screen/cdg_source.hpp>
#include <deckcast/screen/drawn_source.hpp>

#include "board.hpp"

#include <filesystem>
#include <system_error>
#include <utility>

namespace dc::screen::app {

namespace {

/// The longest time between two reports to the program, in seconds.
constexpr f64 kReportPeriod = 10.0;
/// The shortest time between two reports to the program, in seconds.
constexpr f64 kReportGap = 1.0;

/// Gives a file or an address of the options. It needs no copy, because the user of the options selects the files.
client::ScreenMedia own_media(const std::string& input) {
    return {client::MediaPlace::screen, input};
}

/// Opens the lyrics of the options. The file extension selects the type: .lrc for text, .cdg for CD+G graphics, and
/// all others for a karaoke video.
Result<client::ZoneContent> own_lyrics(const std::string& input, const SongClock& clock) {
    const std::filesystem::path file = path_from_utf8(input);
    const std::string extension = text::ascii_lower(path_to_utf8(file.extension()));
    if (extension == ".lrc") {
        auto lyrics = load_lyrics(file);
        return lyrics.ok() ? Result<client::ZoneContent>(std::move(lyrics).value()) : lyrics.error();
    }
    if (extension == ".cdg") {
        // The stage opens the file again. This look finds a bad file before the window opens.
        if (const auto opened = CdgSource::open(file, clock); !opened.ok()) {
            return opened.error();
        }
    }
    return client::ZoneContent(client::SongFileContent{own_media(input)});
}

/// Makes the zones of the options.
Result<std::vector<client::ScreenZone>> own_zones(const Options& options, const SongClock& clock) {
    std::optional<client::ZoneContent> video;
    std::optional<client::ZoneContent> lyrics;
    if (!options.video.empty()) {
        client::VideoContent content{own_media(options.video), std::nullopt};
        if (!options.backup.empty()) {
            content.backup = own_media(options.backup);
        }
        video = std::move(content);
    }
    if (!options.lyrics.empty()) {
        auto opened = own_lyrics(options.lyrics, clock);
        if (!opened.ok()) {
            return opened.error();
        }
        lyrics = std::move(opened).value();
    }
    return client::karaoke_zones(options.layout, std::move(video), std::move(lyrics));
}

/// Makes the controller that the options ask for.
std::unique_ptr<Controller> remote_control(const Options& options) {
    RemoteSettings settings;
    settings.link.memory = path_from_utf8(options.control);
    settings.link.name = options.name;
    settings.link.address = options.program;
    settings.media = path_from_utf8(options.media);
    settings.cache =
        options.cache.empty() ? settings.link.memory.parent_path() / "program-files" : path_from_utf8(options.cache);
    settings.cache_limit = options.cache_megabytes << 20U;
    return std::make_unique<RemoteControl>(std::move(settings));
}

/// Gives the place of the code: a window in a corner when there is a video, and the full screen when there is none.
client::ZonePlace code_place(bool over_video) {
    client::ZonePlace place;
    if (over_video) {
        // The usual place of the lyrics is the other corner.
        place.area = {0.0, 0.65, 0.4, 0.35};
        place.anchor = client::ZoneAnchor::bottom_left;
        place.margin = 0.05;
        place.shape = CodeSource::window_shape;
    }
    return place;
}

}  // namespace

/// Finds the files of the options by their path, and those of the program with the controller.
Show::Show(Options options, std::unique_ptr<Song> song, std::unique_ptr<Controller> controller)
    : options_(std::move(options)),
      song_(std::move(song)),
      controller_(std::move(controller)),
      stage_(
          player_, song_->clock(), [this] { return controller_ ? controller_->clock() : 0; },
          [this](const client::ScreenMedia& media) {
              return layout_ ? controller_->find(media) : std::optional(media.value);
          },
          {.hardware = options_.hardware}) {}

/// Opens each part that the options name.
Result<std::unique_ptr<Show>> Show::open(const Options& options, std::unique_ptr<Controller> controller) {
    auto song = Song::open(path_from_utf8(options.song));
    if (!song.ok()) {
        return song.error();
    }
    auto zones = own_zones(options, song.value()->clock());
    if (!zones.ok()) {
        return zones.error();
    }
    std::unique_ptr<Show> show(new Show(options, std::move(song).value(), std::move(controller)));
    show->own_zones_ = std::move(zones).value();
    if (!show->controlled()) {
        show->stage_.show(show->own_zones_);
    }
    return show;
}

/// Moves the song clock, then the pictures.
Result<bool> Show::tick(f64 now, ScreenOutput& output) {
    song_->tick(now);
    if (!controller_ && controlled()) {
        start_controller(now);
    }
    if (controller_) {
        follow_controller(now);
    }
    select_message();
    auto shown = player_.tick(now, output);
    if (shown.ok() && shown.value()) {
        ++frames_;
    }
    if (controller_) {
        report(now, output.size());
    }
    return shown;
}

/// The screen stays black until the controller tells if there is a program.
void Show::start_controller(f64 now) {
    std::error_code error;
    const std::filesystem::path folder = path_from_utf8(options_.control).parent_path();
    if (folder.empty() || std::filesystem::is_directory(folder, error) || now - started_ > control_wait) {
        controller_ = remote_control(options_);
    }
}

/// The clock of the program is not regular, so the song follows it at each frame.
void Show::follow_controller(f64 now) {
    ControlNews news = controller_->take();
    if (news.pairing) {
        use_pairing(std::move(*news.pairing));
    }
    if (news.song) {
        program_song_ = *news.song;
    }
    if (news.layout) {
        if (!layout_) {
            // The pictures before the first layout are from the options, so none of them continues.
            stage_.show({});
        }
        layout_ = news.layout->number;
        stage_.show(news.layout->zones);
    }
    if (code_waits_ && !stage_.starting()) {
        code_waits_ = false;
        player_.add_zone({code_place(!own_zones_.empty()), std::make_shared<CodeSource>(pairing_.code)});
    }
    if (layout_) {
        song_->follow(program_song_.position_at(controller_->clock()), now, program_song_.speed);
    }
}

/// A program that has a new address keeps its layout on the screen.
void Show::use_pairing(Pairing pairing) {
    const bool same = pairing.code.empty() && pairing.program == pairing_.program;
    pairing_ = std::move(pairing);
    if (same) {
        return;
    }
    layout_.reset();
    program_song_ = {};
    code_waits_ = !pairing_.code.empty();
    if (pairing_.code.empty()) {
        stage_.show({});
        return;
    }
    stage_.show(own_zones_);
}

/// The message changes only when its text changes.
void Show::select_message() {
    if (controller_ && !layout_ && !pairing_.program.empty()) {
        set_message("Ready", "This screen waits for a picture from " + pairing_.program + ".");
    } else if (controller_ && layout_ && stage_.waiting()) {
        set_message("One moment", "This screen copies its files from " + pairing_.program + ".");
    } else if (!controlled() || stage_.has_video()) {
        set_message("No video", "The picture continues when the video returns.");
    } else {
        set_message({}, {});
    }
}

/// Compares the texts with the last message.
void Show::set_message(const std::string& title, const std::string& text) {
    std::pair<std::string, std::string> next{title, text};
    if (next == message_) {
        return;
    }
    message_ = std::move(next);
    player_.set_message(title.empty() ? nullptr : std::make_shared<MessageSource>(title, text));
}

/// A change goes to the program soon, and all other values go each 10 seconds.
void Show::report(f64 now, PixelSize size) {
    if (pairing_.program.empty()) {
        reported_.reset();
        return;
    }
    const f64 passed = reported_ ? now - reported_->at : kReportPeriod;
    if (passed < kReportGap) {
        return;
    }
    std::vector<std::string> problems = stage_.problems();
    for (std::string& problem : controller_->problems()) {
        problems.push_back(std::move(problem));
    }
    if (passed < kReportPeriod && reported_->layout == layout_ && reported_->problems == problems) {
        return;
    }
    client::ScreenState state;
    state.layout = layout_.value_or(0);
    state.version = SCREEN_VERSION;
    state.width = size.width;
    state.height = size.height;
    state.frames_per_second = reported_ ? static_cast<f64>(frames_ - reported_->frames) / passed : 0.0;
    state.frames_skipped = status().video.skipped;
    state.temperature = board_temperature();
    state.load = board_load();
    state.errors = problems;
    controller_->report(state);
    reported_ = {now, frames_, layout_, std::move(problems)};
}

/// A screen with a code is ready, because the person can use it.
bool Show::ready() const {
    const bool waits = controlled() && !layout_ && (pairing_.code.empty() || code_waits_);
    return !waits && stage_.ready();
}

/// Collects the numbers of the stage.
ShowStatus Show::status() const {
    ShowStatus s;
    s.frames = frames_;
    s.lyrics_open = stage_.lyrics_open();
    s.backup_open = stage_.backup_open();
    s.has_video = stage_.has_video();
    s.video = stage_.video().value_or(VideoStats{});
    s.program = pairing_.program;
    return s;
}

/// Writes the counts of the main video.
std::string Show::stats_line() const {
    std::string line = "screen frames " + std::to_string(frames_);
    if (const auto s = stage_.video()) {
        line += ", video " + std::string(to_string(s->state)) + ", frames " + std::to_string(s->shown) + ", skipped " +
                std::to_string(s->skipped) + ", connections " + std::to_string(s->connections);
        if (!s->error.empty()) {
            line += ", last error: " + s->error;
        }
    }
    return line;
}

}  // namespace dc::screen::app
