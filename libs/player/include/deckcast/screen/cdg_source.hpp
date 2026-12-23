// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The source for CD+G files (.cdg): the karaoke graphics of a disc, at the time of the song.

#include <deckcast/base/result.hpp>
#include <deckcast/base/types.hpp>
#include <deckcast/cd/subcode_modes.hpp>

#include <deckcast/screen/layer_source.hpp>
#include <deckcast/screen/song_clock.hpp>

#include <filesystem>
#include <memory>
#include <vector>

namespace dc::screen {

/// Shows the graphics of a CD+G file. Each second of the song has 300 packs, and each pack changes the picture.
class CdgSource final : public LayerSource, public ClockFollower {
public:
    /// Reads a file. The clock must live longer than the source.
    [[nodiscard]] static Result<std::unique_ptr<CdgSource>> open(const std::filesystem::path& file,
                                                                 const SongClock& clock);

    /// Makes the source with the packs of a file: 24 bytes for each pack.
    CdgSource(std::vector<u8> packs, const SongClock& clock);

    /// Applies the packs up to the song time. After a jump back it starts again from the first pack.
    bool update(f64 now) override;

    /// Tells if the song is not over.
    [[nodiscard]] bool visible() const override { return next_ < pack_count(); }

    /// CD+G graphics are for a 4:3 TV.
    [[nodiscard]] f64 shape() const override { return 4.0 / 3.0; }

    /// Draws the graphics with the nearest pixel, so that the letters keep their sharp edges.
    void draw(const PixelView& target) override;

private:
    /// Gives the number of packs in the file.
    [[nodiscard]] usize pack_count() const noexcept;

    std::vector<u8> packs_;
    usize next_{0};  ///< The first pack that is not applied.
    cd::CdgScreen screen_;
    std::vector<u8> rgb_;  ///< The picture of screen_, 3 bytes for each pixel.
    bool rendered_{false};
};

}  // namespace dc::screen
