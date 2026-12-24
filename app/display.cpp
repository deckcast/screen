// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "display.hpp"

#include <cstdio>

#ifdef SCREEN_HAS_DISPLAY

#include <deckcast/base/clock.hpp>
#include <deckcast/base/path.hpp>

#include <deckcast/screen/display_output.hpp>

#include "status_file.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <memory>
#include <string>
#include <thread>

namespace dc::screen::app {

namespace {

/// The time between two status files, two looks at the connection of the TV, and two tries to find a TV, in seconds.
constexpr f64 kPeriod = 1.0;
/// After this number of frames in a row that do not show, the program stops. The device then starts it again.
constexpr int kMaxFailures = 60;

/// A signal asked the program to stop.
std::atomic<bool> stop_requested{false};
static_assert(std::atomic<bool>::is_always_lock_free, "A signal handler can use only lock-free atomics");

/// Gives the time of the steady clock in seconds.
f64 seconds_now() {
    return static_cast<f64>(monotonic_ns()) / 1e9;
}

/// Writes an error to the log.
void report(const Error& error) {
    std::fprintf(stderr, "deckcast-screen: %s\n", error.message.c_str());
}

/// Writes the state for the file and the log one time in each period.
class Reporter {
public:
    /// Keeps the options. They must live longer than the reporter.
    explicit Reporter(const Options& options) : options_(options), last_(seconds_now()) {}

    /// Adds the work time of a frame.
    void add_frame(f64 work) noexcept { times_.add(work); }

    /// Tells if the period is over.
    [[nodiscard]] bool due(f64 now) const noexcept { return now - last_ >= kPeriod; }

    /// Writes the file and the line, and starts the next period.
    void write(const Show& show, const DisplayStatus& display, f64 now) {
        const FrameTimes::Summary times = times_.finish(now - last_);
        last_ = now;
        if (!options_.status_file.empty()) {
            const auto file = path_from_utf8(options_.status_file);
            if (const auto written = write_status(file, format_status(show.status(), times, display, now));
                !written.ok()) {
                report(written.error());
            }
        }
        if (options_.stats && ++periods_ % 5 == 0) {
            std::fprintf(stderr, "deckcast-screen: %s\n", show.stats_line().c_str());
        }
    }

private:
    const Options& options_;
    FrameTimes times_;
    f64 last_;
    u64 periods_{0};
};

/// Waits for a TV. Gives nullptr when a signal stops the program. The status file tells that there is no TV.
std::unique_ptr<DisplayOutput> wait_for_tv(const Show& show, Reporter& reporter) {
    std::string last_error;
    while (!stop_requested) {
        auto opened = DisplayOutput::open();
        if (opened.ok()) {
            return std::move(opened).value();
        }
        if (opened.error().message != last_error) {
            last_error = opened.error().message;
            report(opened.error());
        }
        reporter.write(show, {}, seconds_now());
        std::this_thread::sleep_for(std::chrono::duration<f64>(kPeriod));
    }
    return nullptr;
}

}  // namespace

/// Shows a frame at each refresh of the TV.
int run_display(Show& show, const Options& options) {
    for (const int signal : {SIGTERM, SIGINT}) {
        std::signal(signal, [](int) { stop_requested = true; });
    }
    Reporter reporter(options);
    const std::unique_ptr<DisplayOutput> output = wait_for_tv(show, reporter);
    if (!output) {
        return 0;
    }
    if (const auto started = show.start(seconds_now()); !started.ok()) {
        report(started.error());
        return 1;
    }
    int failures = 0;
    while (!stop_requested) {
        const f64 start = seconds_now();
        const auto shown = show.tick(start, *output);
        if (!shown.ok()) {
            if (failures++ == 0) {
                report(shown.error());
            }
            if (failures == kMaxFailures) {
                return 1;
            }
        } else if (shown.value()) {
            failures = 0;
            reporter.add_frame(seconds_now() - start);
        }
        output->wait_frame();
        const f64 now = seconds_now();
        if (reporter.due(now)) {
            if (const auto checked = output->check_connection(); !checked.ok()) {
                report(checked.error());
            }
            const DisplayStats& stats = output->stats();
            reporter.write(show, {stats.mode, stats.connected, stats.mixed_frames}, now);
        }
    }
    return 0;
}

}  // namespace dc::screen::app

#else

namespace dc::screen::app {

/// Tells that the build has no display output.
int run_display(Show& /*show*/, const Options& /*options*/) {
    std::fprintf(stderr, "deckcast-screen: this build has no output for display hardware\n");
    return 1;
}

}  // namespace dc::screen::app

#endif
