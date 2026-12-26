// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "controller.hpp"

#include <deckcast/base/path.hpp>

#include <algorithm>
#include <utility>
#include <variant>

namespace dc::screen::app {

/// Visits the media of all contents.
std::vector<std::string> program_files(const client::ScreenLayout& layout) {
    std::vector<std::string> ids;
    const auto add = [&ids](const client::ScreenMedia& media) {
        if (media.place == client::MediaPlace::program && std::ranges::find(ids, media.value) == ids.end()) {
            ids.push_back(media.value);
        }
    };
    for (const client::ScreenZone& zone : layout.zones) {
        if (const auto* video = std::get_if<client::VideoContent>(&zone.content)) {
            add(video->video);
            if (video->backup) {
                add(*video->backup);
            }
        } else if (const auto* song = std::get_if<client::SongFileContent>(&zone.content)) {
            add(song->file);
        }
    }
    std::ranges::for_each(layout.prepare, add);
    return ids;
}

/// Starts the link last.
RemoteControl::RemoteControl(RemoteSettings settings)
    : media_(std::move(settings.media)),
      files_(std::move(settings.cache), settings.cache_limit),
      link_(std::move(settings.link), events()) {
    link_.start();
}

/// The threads of the link must end before the members go.
RemoteControl::~RemoteControl() {
    link_.stop();
}

/// Each new event replaces the one before it. A code means that the pairing ended, so an older layout is not valid.
client::ScreenLinkEvents RemoteControl::events() {
    client::ScreenLinkEvents out;
    out.on_code = [this](const std::string& code) {
        files_.want({});
        const std::lock_guard lock(mutex_);
        news_ = {Pairing{code, {}}, std::nullopt, std::nullopt};
    };
    out.on_program = [this](const client::PairedServer& program) {
        files_.set_program(program);
        const std::lock_guard lock(mutex_);
        news_.pairing = Pairing{{}, program.server};
    };
    out.on_layout = [this](client::ScreenLayout layout) {
        files_.want(program_files(layout));
        const std::lock_guard lock(mutex_);
        news_.layout = std::move(layout);
    };
    out.on_song = [this](const client::SongTime& song) {
        const std::lock_guard lock(mutex_);
        news_.song = song;
    };
    return out;
}

/// Moves the news out.
ControlNews RemoteControl::take() {
    const std::lock_guard lock(mutex_);
    return std::exchange(news_, {});
}

/// A stream needs no folder.
std::optional<std::string> RemoteControl::find(const client::ScreenMedia& media) const {
    switch (media.place) {
        case client::MediaPlace::stream: return media.value;
        case client::MediaPlace::screen: return path_to_utf8(media_ / path_from_utf8(media.value));
        case client::MediaPlace::program: break;
    }
    const auto file = files_.find(media.value);
    return file ? std::optional(path_to_utf8(*file)) : std::nullopt;
}

/// Gives a list with no text when all is good.
std::vector<std::string> RemoteControl::problems() const {
    std::string error = files_.error();
    return error.empty() ? std::vector<std::string>{} : std::vector<std::string>{std::move(error)};
}

}  // namespace dc::screen::app
