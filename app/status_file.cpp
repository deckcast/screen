// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "status_file.hpp"

#include <deckcast/base/path.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <system_error>
#include <utility>

namespace dc::screen::app {

namespace {

/// Writes a number with one decimal.
std::string decimal(f64 value) {
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%.1f", value);
    return text.data();
}

/// Keeps a text on one line.
std::string one_line(std::string text) {
    std::replace_if(text.begin(), text.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return text;
}

}  // namespace

/// Divides the sums.
FrameTimes::Summary FrameTimes::finish(f64 seconds) noexcept {
    Summary s;
    if (count_ > 0 && seconds > 0.0) {
        s.per_second = static_cast<f64>(count_) / seconds;
        s.mean_ms = sum_ / static_cast<f64>(count_) * 1000.0;
        s.longest_ms = longest_ * 1000.0;
    }
    *this = {};
    return s;
}

/// Writes all names in all cases, so that a script does not have to look for them.
std::string format_status(const ShowStatus& show, const FrameTimes::Summary& times, const DisplayStatus& display,
                          f64 now) {
    const VideoStats& v = show.video;
    const std::pair<const char*, std::string> lines[]{
        {"updated", decimal(now)},
        {"video", show.has_video ? to_string(v.state) : "none"},
        {"backup", show.backup_open ? "yes" : "no"},
        {"lyrics", show.lyrics_open ? "yes" : "no"},
        {"program", one_line(show.program)},
        {"decoder", v.decoder},
        {"video_size", v.size.width > 0 ? std::to_string(v.size.width) + "x" + std::to_string(v.size.height) : ""},
        {"frames_shown", std::to_string(v.shown)},
        {"frames_skipped", std::to_string(v.skipped)},
        {"connections", std::to_string(v.connections)},
        {"error", one_line(v.error)},
        {"screen_frames", std::to_string(show.frames)},
        {"frames_per_second", decimal(times.per_second)},
        {"draw_ms", decimal(times.mean_ms)},
        {"draw_ms_longest", decimal(times.longest_ms)},
        {"display", display.mode},
        {"tv", display.connected ? "yes" : "no"},
        {"mixed_frames", std::to_string(display.mixed_frames)},
    };
    std::string out;
    for (const auto& [name, value] : lines) {
        out += std::string(name) + "=" + value + "\n";
    }
    return out;
}

/// Writes a second file and renames it.
Result<void> write_status(const std::filesystem::path& file, const std::string& text) {
    std::filesystem::path part = file;
    part += ".part";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out.flush()) {
            return fail(ErrorCode::io, "Cannot write " + path_to_utf8(part));
        }
    }
    std::error_code error;
    std::filesystem::rename(part, file, error);
    return error ? Result<void>(fail(ErrorCode::io, "Cannot write " + path_to_utf8(file))) : Result<void>{};
}

}  // namespace dc::screen::app
