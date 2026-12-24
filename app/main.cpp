// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

// deckcast-screen: shows a video and karaoke lyrics on one screen: in a window on a PC, or on the TV of the device.
// docs/window.md has the options.

#include <deckcast/base/about.hpp>
#include <deckcast/base/clock.hpp>
#include <deckcast/base/path.hpp>
#include <deckcast/ui/image.hpp>
#include <deckcast/ui/window.hpp>

#include "about_info.hpp"
#include "display.hpp"
#include "options.hpp"
#include "show.hpp"
#include "window_output.hpp"

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace dc;
namespace app = dc::screen::app;

/// The time between two lines of statistics, in seconds.
constexpr f64 kStatsPeriod = 5.0;
/// The longest wait for the first frame of a screenshot, in seconds.
constexpr f64 kScreenshotWait = 10.0;

/// Gives the time of the steady clock in seconds.
f64 seconds_now() {
    return static_cast<f64>(monotonic_ns()) / 1e9;
}

/// Writes an error to the log and gives the exit code.
int failed(const Error& error) {
    std::fprintf(stderr, "deckcast-screen: %s\n", error.message.c_str());
    return 1;
}

/// Runs the show in memory until the video has a frame, then writes the picture.
int write_screenshot(app::Show& show, const app::Options& options) {
    screen::PictureOutput output(options.size);
    const f64 start = seconds_now();
    if (const auto started = show.start(start); !started.ok()) {
        return failed(started.error());
    }
    // One more frame after the first video frame, so that the lyrics and the video are both on the picture.
    for (bool ready = false; !ready && seconds_now() - start < kScreenshotWait;) {
        ready = show.ready() && output.image() != nullptr;
        if (const auto shown = show.tick(seconds_now(), output); !shown.ok()) {
            return failed(shown.error());
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    if (!output.image()) {
        return failed(fail(ErrorCode::io, "There is no picture"));
    }
    const auto written = ui::write_png(*output.image(), path_from_utf8(options.screenshot));
    return written.ok() ? 0 : failed(written.error());
}

/// Opens the window and runs the show until the window closes.
int run_window(app::Show& show, const app::Options& options) {
    auto created = ui::App::create();
    if (!created.ok()) {
        return failed(created.error());
    }
    ui::App& application = *created.value();
    ui::WindowOptions window_options;
    window_options.title = "DeckCast Screen";
    window_options.size = {static_cast<f32>(options.size.width), static_cast<f32>(options.size.height)};
    auto opened = application.open_window(window_options, ui::Theme::make(ui::Product::deckcast, ui::Mode::dark));
    if (!opened.ok()) {
        return failed(opened.error());
    }
    ui::Window& window = *opened.value();
    app::WindowOutput output(window);
    if (const auto started = show.start(seconds_now()); !started.ok()) {
        return failed(started.error());
    }
    f64 next_stats = seconds_now() + kStatsPeriod;
    window.set_continuous(true);
    window.set_on_frame([&](f64 /*frame_time*/) {
        const f64 now = seconds_now();
        if (const auto shown = show.tick(now, output); !shown.ok()) {
            (void)failed(shown.error());
        }
        if (options.stats && now >= next_stats) {
            next_stats = now + kStatsPeriod;
            std::fprintf(stderr, "deckcast-screen: %s\n", show.stats_line().c_str());
        }
    });
    return application.run();
}

}  // namespace

/// Reads the options and runs the program.
int main(int argc, char** argv) {
    const auto parsed = app::parse_options(std::vector<std::string>(argv + 1, argv + argc));
    if (!parsed.ok()) {
        return failed(parsed.error());
    }
    const app::Options& options = parsed.value();
    if (options.help) {
        std::printf("%s", app::help_text().c_str());
        return 0;
    }
    if (options.version) {
        std::printf("%s", format_about(screen::about_info()).c_str());
        return 0;
    }
    auto show = app::Show::open(options);
    if (!show.ok()) {
        return failed(show.error());
    }
    if (!options.screenshot.empty()) {
        return write_screenshot(*show.value(), options);
    }
    return options.display ? app::run_display(*show.value(), options) : run_window(*show.value(), options);
}
