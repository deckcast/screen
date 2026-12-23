// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "song.hpp"

#include <deckcast/audio/file_reader.hpp>

#include <chrono>
#include <cstdio>
#include <utility>

namespace dc::screen::app {

namespace {

/// The sample rate of the output.
constexpr u32 kSampleRate = 48000;

}  // namespace

/// Loads the file and opens the default sound device.
Result<std::unique_ptr<Song>> Song::open(const std::filesystem::path& file) {
    std::unique_ptr<Song> song(new Song());
    if (file.empty()) {
        return song;
    }
    auto reader = audio::open_file_reader(file, kSampleRate, 2);
    if (!reader.ok()) {
        return reader.error();
    }
    song->player_ = std::make_unique<audio::Player>(audio::PlayerConfig{.sample_rate = kSampleRate});
    if (const auto loaded = song->player_->load(std::move(reader).value()); !loaded.ok()) {
        return loaded.error();
    }
    audio::OutputConfig config;
    config.sample_rate = kSampleRate;
    auto output = audio::AudioOutput::open(config, *song->player_);
    if (!output.ok()) {
        std::fprintf(stderr, "deckcast-screen: no sound: %s\n", output.error().message.c_str());
        return song;
    }
    song->output_ = std::move(output).value();
    return song;
}

/// Stops the device before the player goes.
Song::~Song() {
    if (output_) {
        (void)output_->stop();
    }
}

/// Moves the player, waits a short time for its buffer, and starts the sound and the clock together.
Result<void> Song::start(f64 position, f64 now) {
    clock_.start(position, now);
    if (!output_) {
        return {};
    }
    player_->seek(static_cast<s64>(position * kSampleRate));
    if (const auto started = output_->start(); !started.ok()) {
        return started.error();
    }
    (void)player_->wait_until_buffered(std::chrono::milliseconds{500});
    player_->play();
    return {};
}

/// Follows the player until the sound ends. After that, the clock runs on its own.
void Song::tick(f64 now) {
    if (output_ && player_->playing() && !player_->ended()) {
        clock_.follow(static_cast<f64>(player_->position()) / kSampleRate, now);
    }
}

}  // namespace dc::screen::app
