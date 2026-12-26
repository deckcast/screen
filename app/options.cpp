// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "options.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <string_view>

namespace dc::screen::app {

namespace {

/// Reads a full text as a whole number.
std::optional<int> number_from(std::string_view text) {
    int value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size() ? std::optional(value) : std::nullopt;
}

/// Stores a value that can be absent. Returns false when it is absent.
template <class Value>
bool store(Value& target, const std::optional<Value>& value) {
    if (value) {
        target = *value;
    }
    return value.has_value();
}

/// Reads a size such as "1920x1080".
std::optional<PixelSize> size_from(std::string_view text) {
    const auto x = text.find('x');
    if (x == std::string_view::npos) {
        return std::nullopt;
    }
    const auto width = number_from(text.substr(0, x));
    const auto height = number_from(text.substr(x + 1));
    if (!width || !height || *width < 160 || *height < 90 || *width > 8192 || *height > 8192) {
        return std::nullopt;
    }
    return PixelSize{*width, *height};
}

/// Reads a width in percent into a part of the screen.
bool store_percent(f64& target, std::string_view text) {
    const auto percent = number_from(text);
    if (!percent || *percent < static_cast<int>(client::min_window_width * 100) ||
        *percent > static_cast<int>(client::max_window_width * 100)) {
        return false;
    }
    target = *percent / 100.0;
    return true;
}

/// Reads a time in whole seconds, 0 or more.
bool store_seconds(f64& target, std::string_view text) {
    const auto value = number_from(text);
    if (!value || *value < 0) {
        return false;
    }
    target = *value;
    return true;
}

/// One option: its name, its value in the help, its description, and how it stores the value.
struct Option {
    std::string_view name;
    std::string_view value;  ///< Empty for an option with no value.
    std::string_view description;
    bool (*set)(Options& options, const std::string& value);
};

/// Stores a text in a member. An empty text is not permitted.
template <std::string Options::*member>
bool set_text(Options& options, const std::string& value) {
    options.*member = value;
    return !value.empty();
}

/// Turns a switch on.
template <bool Options::*member>
bool set_switch(Options& options, const std::string& /*value*/) {
    options.*member = true;
    return true;
}

/// Stores the corner of the small window.
bool set_corner(Options& options, const std::string& value) {
    const auto anchor = client::zone_anchor_from(value);
    return anchor != client::ZoneAnchor::center && store(options.layout.corner, anchor);
}

/// Stores the address of a program. The pairing needs an encrypted connection.
bool set_program(Options& options, const std::string& value) {
    options.program = value;
    return value.starts_with("https://");
}

/// Stores a size in megabytes, 100 or more.
bool set_cache_size(Options& options, const std::string& value) {
    const auto size = number_from(value);
    options.cache_megabytes = size ? static_cast<u64>(std::max(*size, 0)) : 0;
    return options.cache_megabytes >= 100;
}

/// All options, in the order of the help.
constexpr std::array kOptions{
    Option{"--video", "INPUT", "The main video: a file, or a stream such as udp://239.1.1.1:5000",
           &set_text<&Options::video>},
    Option{"--backup", "FILE", "The video that plays while the main video is lost", &set_text<&Options::backup>},
    Option{"--lyrics", "FILE", "The lyrics: an .lrc file, a .cdg file or a karaoke video", &set_text<&Options::lyrics>},
    Option{"--song", "FILE", "The sound of the song", &set_text<&Options::song>},
    Option{"--start", "SECONDS", "Where the song starts",
           [](Options& o, const std::string& v) { return store_seconds(o.start, v); }},
    Option{"--layout", "NAME", "lyrics-window, video-window, lyrics-band or side-by-side",
           [](Options& o, const std::string& v) { return store(o.layout.layout, client::karaoke_layout_from(v)); }},
    Option{"--corner", "NAME", "The corner of the small window: top-left, top-right, bottom-left or bottom-right",
           [](Options& o, const std::string& v) { return set_corner(o, v); }},
    Option{"--window-width", "PERCENT", "The width of the small window, 25 to 50 percent of the screen",
           [](Options& o, const std::string& v) { return store_percent(o.layout.window_width, v); }},
    Option{"--size", "WxH", "The size of the window in pixels",
           [](Options& o, const std::string& v) { return store(o.size, size_from(v)); }},
    Option{"--screenshot", "FILE", "Write one picture to a PNG file and stop", &set_text<&Options::screenshot>},
    Option{"--display", "", "Show on the full screen of a TV, with no desktop (Linux)", &set_switch<&Options::display>},
    Option{"--hardware-decode", "", "Decode with the video hardware of the board, if it has one (Linux)",
           &set_switch<&Options::hardware>},
    Option{"--status-file", "FILE", "Write the state to a file one time in a second", &set_text<&Options::status_file>},
    Option{"--control", "FILE", "Let Floor or Vox control the screen. The file keeps the pairing",
           &set_text<&Options::control>},
    Option{"--name", "NAME", "The name of the screen for the program", &set_text<&Options::name>},
    Option{"--program", "ADDRESS", "The address of the program, such as https://192.168.1.20:8650", &set_program},
    Option{"--media", "FOLDER", "The folder with the videos that the program can name", &set_text<&Options::media>},
    Option{"--cache", "FOLDER", "The folder for the files that the program sends", &set_text<&Options::cache>},
    Option{"--cache-size", "MB", "The largest size of these files", &set_cache_size},
    Option{"--stats", "", "Write the frame counts and the state of the video to the log", &set_switch<&Options::stats>},
    Option{"--version", "", "Write the version and the licences and stop", &set_switch<&Options::version>},
    Option{"--help", "", "Write this help and stop", &set_switch<&Options::help>},
};

}  // namespace

/// Finds each option in the table.
Result<Options> parse_options(std::span<const std::string> args) {
    Options options;
    for (usize i = 0; i < args.size(); ++i) {
        const std::string& name = args[i];
        const Option* found = nullptr;
        for (const Option& option : kOptions) {
            if (option.name == name) {
                found = &option;
            }
        }
        if (found == nullptr) {
            return fail(ErrorCode::invalid_argument, "Unknown option " + name + ". Use --help for the list.");
        }
        std::string value;
        if (!found->value.empty()) {
            if (++i == args.size()) {
                return fail(ErrorCode::invalid_argument, name + " needs a value");
            }
            value = args[i];
        }
        if (!found->set(options, value)) {
            return fail(ErrorCode::invalid_argument, "\"" + value + "\" is not a correct value for " + name);
        }
    }
    return options;
}

/// Writes one line for each option.
std::string help_text() {
    std::string out = "deckcast-screen shows a video and karaoke lyrics on one screen.\n\nOptions:\n";
    constexpr usize column = 26;
    for (const Option& option : kOptions) {
        std::string line = "  " + std::string(option.name) + " " + std::string(option.value);
        line.resize(std::max(column, line.size() + 1), ' ');
        out += line + std::string(option.description) + "\n";
    }
    return out;
}

}  // namespace dc::screen::app
