// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/fallback_source.hpp>

#include <utility>

namespace dc::screen {

/// The first try is here, so that the caller sees an error of the file.
FallbackSource::FallbackSource(Maker main, Maker backup)
    : make_main_(std::move(main)), make_backup_(std::move(backup)), main_(make_main_()) {}

/// A change between the two sources is a new picture.
bool FallbackSource::update(f64 now) {
    bool changed = false;
    LayerSource* const next = select(now, changed);
    changed = changed || next != shown_;
    shown_ = next;
    return changed;
}

/// Prefers the main source.
LayerSource* FallbackSource::select(f64 now, bool& changed) {
    if (!main_) {
        main_ = make_main_();
    }
    if (main_) {
        changed = main_->update(now);
        if (main_->visible()) {
            starting_ = false;
            backup_.reset();
            return main_.get();
        }
        if (!deadline_) {
            deadline_ = now + start_grace;
        }
        if (starting_ && now < *deadline_) {
            return nullptr;
        }
    }
    starting_ = false;
    if (!backup_ && make_backup_) {
        backup_ = make_backup_();
    }
    if (!backup_) {
        return nullptr;
    }
    changed = backup_->update(now);
    return backup_->visible() ? backup_.get() : nullptr;
}

}  // namespace dc::screen
