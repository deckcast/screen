// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// Helpers for the tests: a source with one color, a test video, and waits for the decode thread.

#include <deckcast/base/types.hpp>
#include <deckcast/media/dvd_video.hpp>

#include <deckcast/screen/layer_source.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace dc::screen::test {

/// A source that fills its area with one color. The test sets all that it tells.
class ColorSource final : public LayerSource {
public:
    /// Makes the source with a color.
    explicit ColorSource(ui::Color color) : color_(color) {}
    /// Gives the changed flag one time.
    bool update(f64 /*now*/) override { return std::exchange(changed, false); }
    /// Gives the flag.
    [[nodiscard]] bool visible() const override { return shown; }
    /// Gives the flag.
    [[nodiscard]] bool starting() const override { return starts; }
    /// Gives the value.
    [[nodiscard]] f64 shape() const override { return aspect; }
    /// Fills the target.
    void draw(const PixelView& target) override {
        for (int y = 0; y < target.height; ++y) {
            std::fill_n(target.row(y), target.width, color_);
        }
    }

    bool shown{true};
    bool changed{false};
    bool starts{false};
    f64 aspect{0.0};

private:
    ui::Color color_;
};

/// Gives a path in the temporary folder. The number of the process is not in the name, so each test uses its own name.
inline std::filesystem::path temp_file(const std::string& name) {
    return std::filesystem::temp_directory_path() / ("dc_screen_test_" + name);
}

/// Removes a file when the test ends.
class TempFile {
public:
    /// Takes the name of the file.
    explicit TempFile(const std::string& name) : path_(temp_file(name)) { remove(); }
    /// Removes the file.
    ~TempFile() { remove(); }
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;
    /// Gives the path.
    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

private:
    /// Removes the file if it is there.
    void remove() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }
    std::filesystem::path path_;
};

/// Gives the grey level of a frame of the test video. It goes up with the number of the frame.
inline u8 grey_of(u32 frame) {
    return static_cast<u8>(20 + frame * 2);
}

/// Writes a PAL video of grey frames, 25 in a second. Returns false when the encode fails.
inline bool write_video(const std::filesystem::path& file, u32 frames) {
    auto writer = media::DvdStreamWriter::create(file, {media::TvSystem::pal, true, 4000, 192});
    if (!writer.ok()) {
        return false;
    }
    const std::vector<f32> silence(1920 * 2, 0.0F);
    bool good = true;
    for (u32 i = 0; i < frames; ++i) {
        const media::RgbFrame frame{720, 576, std::vector<u8>(720 * 576 * 3, grey_of(i))};
        good = good && writer.value()->write_frame(frame).ok() && writer.value()->write_audio(silence).ok();
    }
    return good && writer.value()->finish().ok();
}

/// Calls a function each 2 ms until it gives true. Gives false when that takes more than 10 s.
template <class Condition>
bool wait_for(Condition condition) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds{10};
    while (!condition()) {
        if (std::chrono::steady_clock::now() > end) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    return true;
}

}  // namespace dc::screen::test
