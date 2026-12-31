// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "stage.hpp"

#include <deckcast/base/path.hpp>
#include <deckcast/base/text.hpp>

#include <deckcast/screen/cdg_source.hpp>

#include <algorithm>
#include <utility>
#include <variant>

namespace dc::screen::app {

namespace {

/// Gives the video that a source shows as its main picture, or nullptr.
const VideoSource* main_video(const FallbackSource* source) {
    return source != nullptr ? dynamic_cast<const VideoSource*>(source->main()) : nullptr;
}

/// Tells if a file has the graphics of a CD+G disc.
bool is_cdg(const std::filesystem::path& file) {
    return text::ascii_lower(path_to_utf8(file.extension())) == ".cdg";
}

}  // namespace

/// Keeps the parts.
Stage::Stage(Player& player, const SongClock& clock, QuestionSource::ProgramClock program_clock, FindMedia find,
             DecodeOptions decode)
    : player_(player),
      clock_(clock),
      program_clock_(std::move(program_clock)),
      find_(std::move(find)),
      decode_(decode) {}

/// Takes each old picture with an equal content one time.
void Stage::show(const std::vector<client::ScreenZone>& zones) {
    std::vector<Shown> next;
    std::vector<Zone> places;
    for (const client::ScreenZone& zone : zones) {
        const auto old = std::ranges::find_if(
            zones_, [&zone](const Shown& shown) { return shown.source && shown.zone.content == zone.content; });
        next.push_back(old != zones_.end() ? std::exchange(*old, {}) : make(zone));
        next.back().zone.place = zone.place;
        places.push_back({zone.place, next.back().source});
    }
    player_.set_zones(std::move(places));
    zones_ = std::move(next);
}

/// Selects the source for the type of the content.
Stage::Shown Stage::make(const client::ScreenZone& zone) const {
    Shown out{zone, nullptr, nullptr, std::make_shared<std::string>()};
    const auto keep = [&out](std::shared_ptr<FallbackSource> source) {
        out.files = source.get();
        out.source = std::move(source);
    };
    if (const auto* video = std::get_if<client::VideoContent>(&zone.content)) {
        keep(std::make_shared<FallbackSource>(video_maker(video->video),
                                              video->backup ? video_maker(*video->backup) : FallbackSource::Maker{}));
    } else if (const auto* song = std::get_if<client::SongFileContent>(&zone.content)) {
        keep(std::make_shared<FallbackSource>(song_maker(song->file, out.problem)));
    } else if (const auto* lyrics = std::get_if<client::LyricsContent>(&zone.content)) {
        out.source = std::make_shared<LyricsSource>(*lyrics, clock_);
    } else if (const auto* text = std::get_if<client::TextContent>(&zone.content)) {
        out.source = std::make_shared<MessageSource>(text->title, text->text);
    } else if (const auto* question = std::get_if<client::QuestionContent>(&zone.content)) {
        out.source = std::make_shared<QuestionSource>(*question, program_clock_);
    }
    return out;
}

/// The source tries again by itself, so only a file that is not there yet gives nothing.
FallbackSource::Maker Stage::video_maker(const client::ScreenMedia& media) const {
    return [find = find_, decode = decode_, media]() -> std::unique_ptr<LayerSource> {
        const auto input = find(media);
        if (!input) {
            return nullptr;
        }
        VideoSettings settings = VideoSettings::from_input(*input);
        settings.hardware = decode.hardware;
        settings.threads = decode.threads;
        return std::make_unique<PlayingVideoSource>(std::move(settings));
    };
}

/// A CD+G file that is not correct does not open a second time.
FallbackSource::Maker Stage::song_maker(const client::ScreenMedia& media, std::shared_ptr<std::string> problem) const {
    return [find = find_, &clock = clock_, decode = decode_, media,
            problem = std::move(problem)]() -> std::unique_ptr<LayerSource> {
        const auto input = problem->empty() ? find(media) : std::nullopt;
        if (!input) {
            return nullptr;
        }
        if (const std::filesystem::path file = path_from_utf8(*input); is_cdg(file)) {
            auto source = CdgSource::open(file, clock);
            if (!source.ok()) {
                *problem = source.error().message;
                return nullptr;
            }
            return std::move(source).value();
        }
        VideoSettings settings;
        settings.url = *input;
        settings.threads = decode.threads;
        return std::make_unique<SongVideoSource>(std::move(settings), clock);
    };
}

/// Looks at the content.
const Stage::Shown* Stage::video_zone() const {
    const auto found = std::ranges::find_if(
        zones_, [](const Shown& shown) { return std::holds_alternative<client::VideoContent>(shown.zone.content); });
    return found != zones_.end() ? &*found : nullptr;
}

/// Asks the main video of the zone.
std::optional<VideoStats> Stage::video() const {
    const Shown* const zone = video_zone();
    const VideoSource* const source = zone != nullptr ? main_video(zone->files) : nullptr;
    return source != nullptr ? std::optional(source->stats()) : std::nullopt;
}

/// The lyrics do not count, because they are not always on the screen.
bool Stage::ready() const {
    return std::ranges::all_of(zones_, [](const Shown& shown) {
        return !std::holds_alternative<client::VideoContent>(shown.zone.content) ||
               (shown.files->main() != nullptr && shown.files->main()->visible());
    });
}

/// A file that cannot open does not come later.
bool Stage::waiting() const {
    return std::ranges::any_of(zones_, [](const Shown& shown) {
        return shown.files != nullptr && shown.files->main() == nullptr && shown.problem->empty();
    });
}

/// Asks all sources that can start.
bool Stage::starting() const {
    return std::ranges::any_of(zones_, [](const Shown& shown) { return shown.source->starting(); });
}

/// Asks all sources.
bool Stage::backup_open() const {
    return std::ranges::any_of(zones_,
                               [](const Shown& shown) { return shown.files != nullptr && shown.files->on_backup(); });
}

/// Asks the sources that follow the song.
bool Stage::lyrics_open() const {
    return std::ranges::any_of(zones_, [](const Shown& shown) {
        const auto& content = shown.zone.content;
        return (std::holds_alternative<client::LyricsContent>(content) ||
                std::holds_alternative<client::SongFileContent>(content)) &&
               shown.source->visible();
    });
}

/// A video that plays again has no problem now.
std::vector<std::string> Stage::problems() const {
    std::vector<std::string> out;
    for (const Shown& shown : zones_) {
        if (!shown.problem->empty()) {
            out.push_back(*shown.problem);
        }
        if (const VideoSource* const video = main_video(shown.files)) {
            const VideoStats stats = video->stats();
            if (stats.state == VideoState::lost) {
                out.push_back("The video is lost: " + stats.error);
            }
        }
    }
    return out;
}

}  // namespace dc::screen::app
