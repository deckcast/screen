// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "file_cache.hpp"

#include <deckcast/base/path.hpp>
#include <deckcast/client/screen_message.hpp>

#include <deckcast/screen/backoff.hpp>

#include <algorithm>
#include <chrono>
#include <system_error>
#include <utility>

namespace dc::screen::app {

namespace fs = std::filesystem;

namespace {

/// The longest time with no data before a copy stops and starts again.
constexpr std::chrono::milliseconds kSilence{5000};

/// Makes a client that accepts only the key of the program.
std::unique_ptr<net::HttpClient> pinned_client(const client::PairedServer& program) {
    net::CurlClientOptions options;
    options.user_agent = "DeckCast-Screen";
    options.max_redirects = 0;
    options.pinned_key = program.server_key;
    options.use_proxy = false;
    return net::make_curl_client(options);
}

/// Tells if a list has a text.
bool contains(const std::vector<std::string>& list, const std::string& text) {
    return std::ranges::find(list, text) != list.end();
}

}  // namespace

/// Starts the thread.
FileCache::FileCache(fs::path folder, u64 limit, MakeClient make_client)
    : folder_(std::move(folder)), limit_(limit), make_client_(std::move(make_client)) {
    if (!make_client_) {
        make_client_ = pinned_client;
    }
    thread_ = std::thread([this] { run(); });
}

/// The progress function of a copy sees the flag.
FileCache::~FileCache() {
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_all();
    thread_.join();
}

/// Wakes the thread.
void FileCache::set_program(client::PairedServer program) {
    {
        const std::lock_guard lock(mutex_);
        program_ = std::move(program);
    }
    changed_.notify_all();
}

/// Looks for the copies of an earlier start. A new time on each of them makes them the last ones to go.
void FileCache::want(std::vector<std::string> ids) {
    {
        const std::lock_guard lock(mutex_);
        wanted_ = std::move(ids);
        ready_.clear();
        error_.clear();
        for (const std::string& id : wanted_) {
            const fs::path file = folder_ / path_from_utf8(id);
            std::error_code error;
            if (fs::is_regular_file(file, error)) {
                fs::last_write_time(file, fs::file_time_type::clock::now(), error);
                ready_.push_back(id);
            }
        }
    }
    changed_.notify_all();
}

/// Uses the list and not the disk, because the screen asks for each frame.
std::optional<fs::path> FileCache::find(const std::string& id) const {
    const std::lock_guard lock(mutex_);
    return contains(ready_, id) ? std::optional(folder_ / path_from_utf8(id)) : std::nullopt;
}

/// Compares the two lists.
bool FileCache::copying() const {
    const std::lock_guard lock(mutex_);
    return std::ranges::any_of(wanted_, [this](const std::string& id) { return !contains(ready_, id); });
}

/// Gives the text.
std::string FileCache::error() const {
    const std::lock_guard lock(mutex_);
    return error_;
}

/// After a failure, the next file gets its turn, so that one bad file does not stop the others.
void FileCache::run() {
    Backoff backoff{std::chrono::milliseconds{500}, std::chrono::milliseconds{15000}};
    std::string failed;
    std::unique_lock lock(mutex_);
    while (!stopping_) {
        const std::optional<Job> job = next_job(failed);
        if (!job) {
            changed_.wait(lock);
            continue;
        }
        lock.unlock();
        std::string error = copy(*job);
        lock.lock();
        if (error.empty()) {
            if (contains(wanted_, job->id)) {
                ready_.push_back(job->id);
            }
            error_.clear();
            failed.clear();
            backoff.reset();
        } else if (contains(wanted_, job->id) && !stopping_) {
            error_ = std::move(error);
            failed = job->id;
            changed_.wait_for(lock, backoff.next());
        }
    }
}

/// Starts after the failed file and goes around.
std::optional<FileCache::Job> FileCache::next_job(const std::string& failed) const {
    if (!program_) {
        return std::nullopt;
    }
    std::vector<std::string> order = wanted_;
    if (const auto at = std::ranges::find(order, failed); at != order.end()) {
        std::ranges::rotate(order, at + 1);
    }
    const auto found = std::ranges::find_if(order, [this](const std::string& id) { return !contains(ready_, id); });
    return found == order.end() ? std::nullopt : std::optional(Job{*found, *program_});
}

/// Continues the part of an earlier try. It makes the folder each time, because a person can remove it.
std::string FileCache::copy(const Job& job) {
    std::error_code no_folder;
    fs::create_directories(folder_, no_folder);
    if (no_folder) {
        return "Cannot make the folder " + path_to_utf8(folder_);
    }
    net::HttpRequest request;
    request.url = job.program.url + std::string(client::screen_files_path) + net::url_encode(job.id);
    request.headers = {{"Authorization", "Bearer " + job.program.token}};
    request.timeout = kSilence;
    net::DownloadOptions options;
    bool room = false;
    options.progress = [&](u64 received, u64 total) {
        if (!room && total > 0) {
            make_room(total - std::min(received, total));
            room = true;
        }
        return wanted(job.id);
    };
    const auto client = make_client_(job.program);
    const auto copied = client->download(request, folder_ / path_from_utf8(job.id), options);
    return copied.ok() ? std::string() : "Cannot copy a file from the program: " + copied.error().message;
}

/// A copy that nobody needs stops.
bool FileCache::wanted(const std::string& id) const {
    const std::lock_guard lock(mutex_);
    return !stopping_ && contains(wanted_, id);
}

/// The parts of old copies go too.
void FileCache::make_room(u64 bytes) const {
    struct Old {
        fs::file_time_type time;
        u64 size;
        fs::path path;
    };
    std::vector<Old> old;
    u64 used = 0;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(folder_, error)) {
        std::error_code ignored;
        const u64 size = entry.is_regular_file(ignored) ? entry.file_size(ignored) : 0;
        used += size;
        fs::path file = entry.path();
        if (file.extension() == ".part") {
            file.replace_extension();
        }
        if (!wanted(path_to_utf8(file.filename()))) {
            old.push_back({entry.last_write_time(ignored), size, entry.path()});
        }
    }
    const fs::space_info space = fs::space(folder_, error);
    u64 available = error ? limit_ : static_cast<u64>(space.available);
    std::ranges::sort(old, {}, &Old::time);
    for (const Old& file : old) {
        if (used + bytes <= limit_ && bytes + reserve <= available) {
            break;
        }
        if (fs::remove(file.path, error)) {
            used -= file.size;
            available += file.size;
        }
    }
}

}  // namespace dc::screen::app
