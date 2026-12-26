// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The control of the screen by a program such as Floor or Vox.

#include <deckcast/base/types.hpp>
#include <deckcast/client/screen_link.hpp>
#include <deckcast/client/screen_message.hpp>

#include "file_cache.hpp"

#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace dc::screen::app {

/// The pairing of the screen. One of the two texts is empty.
struct Pairing {
    std::string code;     ///< The code that the person must type, when the screen has no program.
    std::string program;  ///< The name of the program.
};

/// What came from the program since the last look.
struct ControlNews {
    std::optional<Pairing> pairing;              ///< A new code or a program.
    std::optional<client::ScreenLayout> layout;  ///< A new picture.
    std::optional<client::SongTime> song;        ///< A new time of the song.
};

/// Tells a show what to do. The show calls all functions on the thread that draws, so none of them can wait.
class Controller {
public:
    /// Releases the controller.
    virtual ~Controller() = default;

    /// Gives the news, one time.
    [[nodiscard]] virtual ControlNews take() = 0;
    /// Gives the time of the program in nanoseconds, for client::SongTime.
    [[nodiscard]] virtual s64 clock() const = 0;
    /// Gives the input for a video or a file: a path in UTF-8 or an address. No value means that the copy is not ready.
    [[nodiscard]] virtual std::optional<std::string> find(const client::ScreenMedia& media) const = 0;
    /// Gives the problems of the controller for the state of the screen.
    [[nodiscard]] virtual std::vector<std::string> problems() const = 0;
    /// Sends the state of the screen to the program.
    virtual void report(const client::ScreenState& state) = 0;
};

/// The settings of the remote control.
struct RemoteSettings {
    client::ScreenLinkSettings link;  ///< The search, the pairing and the connection.
    std::filesystem::path media;      ///< The folder with the files of the screen itself.
    std::filesystem::path cache;      ///< The folder for the files of the program.
    u64 cache_limit{0};               ///< The largest size of the files of the program in bytes.
};

/// The controller for a program on the network.
class RemoteControl final : public Controller {
public:
    /// Starts to search for programs, or connects to the program that the screen knows.
    explicit RemoteControl(RemoteSettings settings);
    /// Ends the connection.
    ~RemoteControl() override;
    RemoteControl(const RemoteControl&) = delete;
    RemoteControl& operator=(const RemoteControl&) = delete;

    /// Gives the news.
    [[nodiscard]] ControlNews take() override;
    /// Gives the clock of the link.
    [[nodiscard]] s64 clock() const override { return link_.clock(); }
    /// Looks for the media in the folder of its place.
    [[nodiscard]] std::optional<std::string> find(const client::ScreenMedia& media) const override;
    /// Gives the failure of the last copy.
    [[nodiscard]] std::vector<std::string> problems() const override;
    /// Sends the state.
    void report(const client::ScreenState& state) override { link_.report(state); }

private:
    /// Makes the functions that the threads of the link call.
    [[nodiscard]] client::ScreenLinkEvents events();

    std::filesystem::path media_;
    FileCache files_;
    std::mutex mutex_;
    ControlNews news_;
    client::ScreenLink link_;  ///< The last member, because its threads use all others.
};

/// Gives the files of the program that a layout needs: first the ones for its zones, then the ones to prepare.
[[nodiscard]] std::vector<std::string> program_files(const client::ScreenLayout& layout);

}  // namespace dc::screen::app
