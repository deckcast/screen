// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/cdg_source.hpp>

#include <deckcast/base/file_bytes.hpp>
#include <deckcast/base/path.hpp>
#include <deckcast/cd/cdg.hpp>

#include <algorithm>
#include <span>
#include <utility>

namespace dc::screen {

namespace {

constexpr int kWidth = static_cast<int>(cd::cdg_width);
constexpr int kHeight = static_cast<int>(cd::cdg_height);

/// Tells if a pack changes the picture: a CD+G or a CD+EG pack.
bool draws(std::span<const u8> pack) noexcept {
    const u8 command = pack[0] & 0x3FU;
    return command == cd::cdg_command || command == cd::cdeg_command;
}

}  // namespace

/// Reads the file and checks that it has graphics.
Result<std::unique_ptr<CdgSource>> CdgSource::open(const std::filesystem::path& file, const SongClock& clock) {
    auto bytes = read_whole_file(file);
    if (!bytes.ok()) {
        return bytes.error();
    }
    const std::span<const u8> data(bytes.value());
    bool found = false;
    for (usize at = 0; !found && at + cd::cdg_pack_bytes <= data.size(); at += cd::cdg_pack_bytes) {
        found = draws(data.subspan(at, cd::cdg_pack_bytes));
    }
    if (!found) {
        return fail(ErrorCode::parse, path_to_utf8(file) + " has no CD+G graphics");
    }
    return std::make_unique<CdgSource>(std::move(bytes).value(), clock);
}

/// Keeps the packs.
CdgSource::CdgSource(std::vector<u8> packs, const SongClock& clock)
    : ClockFollower(clock), packs_(std::move(packs)), rgb_(cd::cdg_width * cd::cdg_height * 3) {}

/// Divides the file by the size of a pack.
usize CdgSource::pack_count() const noexcept {
    return packs_.size() / cd::cdg_pack_bytes;
}

/// Applies the packs that are due. The parity of the packs is not checked, because many .cdg files do not have it.
bool CdgSource::update(f64 now) {
    const f64 due = std::max(0.0, song_time(now)) * static_cast<f64>(cd::subcode_packs_per_second);
    const usize target = std::min(static_cast<usize>(due), pack_count());
    bool changed = !rendered_;
    if (target < next_) {
        screen_.reset();
        next_ = 0;
        changed = true;
    }
    for (; next_ < target; ++next_) {
        const std::span<const u8> pack(packs_.data() + next_ * cd::cdg_pack_bytes, cd::cdg_pack_bytes);
        if (draws(pack)) {
            screen_.apply(pack);
            changed = true;
        }
    }
    if (changed) {
        screen_.render(rgb_);
        rendered_ = true;
    }
    return changed;
}

/// Finds the source pixel of each target pixel. Target rows with the same source row are copied.
void CdgSource::draw(const PixelView& target) {
    int drawn_row = -1;
    for (int y = 0; y < target.height; ++y) {
        const int source_row = y * kHeight / target.height;
        ui::Color* to = target.row(y);
        if (source_row == drawn_row) {
            std::copy_n(target.row(y - 1), target.width, to);
            continue;
        }
        drawn_row = source_row;
        const u8* from = rgb_.data() + static_cast<ssize>(source_row) * kWidth * 3;
        for (int x = 0; x < target.width; ++x) {
            const u8* pixel = from + static_cast<ssize>(x * kWidth / target.width) * 3;
            to[x] = {pixel[0], pixel[1], pixel[2], 255};
        }
    }
}

}  // namespace dc::screen
