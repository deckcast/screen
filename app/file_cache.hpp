// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The copies of the files that a program lends to this screen.

#include <deckcast/base/types.hpp>
#include <deckcast/client/pairing.hpp>
#include <deckcast/net/http.hpp>

#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace dc::screen::app {

/// Copies files from the program to a folder of the screen, on a thread of its own.
///
/// A copy that stops continues later. When there is no space, the files that nobody wants go first, the oldest one
/// before the others. All functions are safe on the thread that draws, except the destructor, which waits.
class FileCache {
public:
    /// Makes the client for a program. It must accept only the key of this program.
    using MakeClient = std::function<std::unique_ptr<net::HttpClient>(const client::PairedServer& program)>;

    /// The space of the disk that the copies never use, in bytes.
    static constexpr u64 reserve = 64U << 20U;

    /// Uses a folder, which must have no other files. limit is the largest size of all the copies in bytes. An empty
    /// function makes the usual client.
    FileCache(std::filesystem::path folder, u64 limit, MakeClient make_client = {});
    /// Stops the copy that runs.
    ~FileCache();
    FileCache(const FileCache&) = delete;
    FileCache& operator=(const FileCache&) = delete;

    /// Sets the program that has the files.
    void set_program(client::PairedServer program);
    /// Sets the files that the screen needs, the most important ones first. They replace the files before them.
    void want(std::vector<std::string> ids);

    /// Gives the copy of a file, or no value when it is not complete.
    [[nodiscard]] std::optional<std::filesystem::path> find(const std::string& id) const;
    /// Tells if a file of want() is not complete.
    [[nodiscard]] bool copying() const;
    /// Gives the last failure, or an empty text after a success.
    [[nodiscard]] std::string error() const;

private:
    /// One file to copy.
    struct Job {
        std::string id;
        client::PairedServer program;
    };

    /// Copies the wanted files until the destructor runs.
    void run();
    /// Gives the first wanted file with no copy after the last one that failed. The caller holds the lock.
    [[nodiscard]] std::optional<Job> next_job(const std::string& failed) const;
    /// Copies one file. Gives the failure, or an empty text.
    [[nodiscard]] std::string copy(const Job& job);
    /// Tells if a copy is still necessary.
    [[nodiscard]] bool wanted(const std::string& id) const;
    /// Removes old files until there is space for more bytes.
    void make_room(u64 bytes) const;

    std::filesystem::path folder_;
    u64 limit_;
    MakeClient make_client_;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::optional<client::PairedServer> program_;
    std::vector<std::string> wanted_;
    std::vector<std::string> ready_;  ///< The files of wanted_ that are complete.
    std::string error_;
    bool stopping_{false};
    std::thread thread_;  ///< The last member, so that the thread starts after all others exist.
};

}  // namespace dc::screen::app
