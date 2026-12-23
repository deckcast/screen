// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/player.hpp>

#include <algorithm>
#include <utility>

namespace dc::screen {

/// Prepares the message.
Player::Player(LayoutSettings settings)
    : settings_(settings), message_("No video", "The picture continues when the video returns.") {}

/// Replaces the source and shows the next frame in all cases.
void Player::set_main(std::unique_ptr<LayerSource> source) {
    shown_.clear();
    main_ = std::move(source);
    main_started_ = false;
    main_deadline_.reset();
}

/// Keeps the maker, and removes a backup from the old maker.
void Player::set_backup(SourceMaker maker) {
    shown_.clear();
    backup_.reset();
    make_backup_ = std::move(maker);
}

/// Replaces the source and shows the next frame in all cases.
void Player::set_lyrics(std::unique_ptr<LayerSource> source) {
    shown_.clear();
    lyrics_ = std::move(source);
}

/// The next frame uses the new places.
void Player::set_layout(const LayoutSettings& settings) {
    settings_ = settings;
}

/// Updates the sources, places them, and compares the frame with the last frame.
Result<bool> Player::tick(f64 now, ScreenOutput& output) {
    const bool lyrics_changed = lyrics_ && lyrics_->update(now);
    lyrics_open_ = lyrics_ && lyrics_->visible();
    const PixelSize size = output.size();
    const std::vector<Layer> layers = place(background(now), lyrics_changed, size);

    std::vector<Placed> placed;
    bool changed = size != shown_size_;
    for (const Layer& layer : layers) {
        placed.push_back({layer.source, layer.area});
        changed = changed || layer.changed;
    }
    if (!changed && placed == shown_) {
        return false;
    }
    if (const auto presented = output.present(layers); !presented.ok()) {
        return presented.error();
    }
    shown_ = std::move(placed);
    shown_size_ = size;
    return true;
}

/// Starts the backup when the main video goes, and removes it when the main video returns.
Layer Player::background(f64 now) {
    if (main_) {
        const bool changed = main_->update(now);
        if (main_->visible()) {
            main_lost_ = false;
            main_started_ = true;
            backup_.reset();
            return {main_.get(), {}, changed};
        }
        if (!main_deadline_) {
            main_deadline_ = now + start_grace;
        }
        if (!main_started_ && now < *main_deadline_) {
            return {};
        }
    }
    main_lost_ = true;
    if (!backup_ && make_backup_) {
        backup_ = make_backup_();
    }
    if (backup_) {
        const bool changed = backup_->update(now);
        if (backup_->visible()) {
            return {backup_.get(), {}, changed};
        }
    }
    return {&message_, {}, false};
}

/// Fits each picture in its box of the layout, and leaves out the layers with no source.
std::vector<Layer> Player::place(Layer video, bool lyrics_changed, PixelSize screen) const {
    const f64 video_shape = video.source != nullptr ? video.source->shape() : 0.0;
    const f64 lyrics_shape = lyrics_open_ ? lyrics_->shape() : 0.0;
    ScreenLayout layout{{0, 0, screen.width, screen.height}, {}, true};
    if (lyrics_open_) {
        layout = make_layout(settings_, screen, {video_shape, lyrics_shape});
        // A window would cover a part of the message. The guests need the lyrics more, so the lyrics get the screen.
        if (video.source == &message_ && layout.lyrics_on_top) {
            layout.lyrics = {0, 0, screen.width, screen.height};
            video.source = nullptr;
        }
    }
    video.area = fit_inside(layout.video, video_shape);
    const Layer lyrics{lyrics_open_ ? lyrics_.get() : nullptr, fit_inside(layout.lyrics, lyrics_shape), lyrics_changed};
    std::vector<Layer> layers{video, lyrics};
    if (!layout.lyrics_on_top) {
        std::swap(layers[0], layers[1]);
    }
    std::erase_if(layers, [](const Layer& layer) { return layer.source == nullptr; });
    return layers;
}

}  // namespace dc::screen
