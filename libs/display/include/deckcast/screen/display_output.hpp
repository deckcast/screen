// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The output of the device: the full screen of a TV, with no desktop and no GPU work.
///
/// The display hardware puts pictures (planes) on top of each other. Each layer goes to a plane of its own, and the
/// hardware scales the video and converts its colors. When the hardware cannot show the layers of a frame, the
/// processor mixes them and one plane shows the result. The Linux interface is DRM/KMS with atomic updates.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>

#include <deckcast/screen/display_mode.hpp>
#include <deckcast/screen/output.hpp>

#include <memory>
#include <span>
#include <string>

namespace dc::screen {

/// The numbers of a display, for the statistics.
struct DisplayStats {
    std::string mode;        ///< The size and the refresh rate, for example "1920x1080@60".
    bool connected{false};   ///< A TV is there.
    u64 hardware_frames{0};  ///< The frames that the display hardware mixed.
    u64 mixed_frames{0};     ///< The frames that the processor mixed.
};

/// Shows the frames on a TV.
class DisplayOutput final : public ScreenOutput {
public:
    /// Finds the first TV and takes control of it. Without a TV, it fails with ErrorCode::not_found. The program can
    /// try again later.
    [[nodiscard]] static Result<std::unique_ptr<DisplayOutput>> open(const ModeLimit& limit = {});
    /// Gives the display back. The screen becomes black.
    ~DisplayOutput() override;

    /// Gives the size of the mode.
    [[nodiscard]] PixelSize size() const override;

    /// Shows a frame at the next refresh of the TV. It waits until the frame before it is on the screen.
    Result<void> present(std::span<const Layer> layers) override;

    /// Waits until the last frame is on the screen, or for the time of one frame when there is no new frame.
    void wait_frame();

    /// Looks if a TV was connected or removed, and starts the picture on a new TV. The new TV can change size(). Call
    /// it about one time in a second.
    Result<void> check_connection();

    /// Gives the numbers.
    [[nodiscard]] const DisplayStats& stats() const noexcept;

private:
    struct Impl;
    /// Keeps the state. Use open().
    explicit DisplayOutput(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

}  // namespace dc::screen
