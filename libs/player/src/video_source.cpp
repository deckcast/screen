// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/video_source.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <span>
#include <utility>

namespace dc::screen {

namespace {

/// The buffer of a live stream: enough for a wired network, and a short delay.
constexpr f64 kLiveBuffer = 0.2;
/// The queue keeps at least this number of frames, so that the decoder and the screen do not wait for each other.
constexpr usize kMinFrames = 4;
/// How much a live queue can hold more than its buffer, in seconds.
constexpr f64 kLiveReserve = 0.8;
/// A live stream that is this much behind its buffer goes forward, in seconds.
constexpr f64 kTooFarBehind = 0.4;
/// The song is this much after the frames that are ready: the video jumps, in seconds.
constexpr f64 kSongJump = 1.0;
/// The song goes back by more than this: the video jumps. The corrections of the clock are smaller. In seconds.
constexpr f64 kSongStepBack = 0.15;

}  // namespace

/// Gives the name.
const char* to_string(VideoState state) noexcept {
    switch (state) {
        case VideoState::opening: return "opening";
        case VideoState::playing: return "playing";
        case VideoState::ended: return "ended";
        case VideoState::lost: return "lost";
    }
    return "";
}

/// Looks for "://" in the text.
VideoSettings VideoSettings::from_input(const std::string& input) {
    VideoSettings s;
    s.url = input;
    s.live = input.find("://") != std::string::npos && !input.starts_with("file://");
    s.loop = !s.live;
    s.buffer = s.live ? kLiveBuffer : 0.0;
    return s;
}

// --- VideoSource: the screen side ---------------------------------------------------------

/// Starts the thread when all other members exist.
VideoSource::VideoSource(VideoSettings settings) : settings_(std::move(settings)) {
    thread_ = std::thread([this] { decode_main(); });
}

/// Wakes the thread and waits for it. The reader sees stop_ also while it waits for the network.
VideoSource::~VideoSource() {
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    changed_.notify_all();
    thread_.join();
}

/// Takes all frames that are due, and keeps the last of them.
bool VideoSource::update(f64 now) {
    now_ = now;
    QueueView view;
    VideoState state{VideoState::opening};
    {
        const std::lock_guard lock(mutex_);
        state = stats_.state;
        if (!queue_.empty()) {
            view.first = queue_.front().frame.time();
            view.last = queue_.back().frame.time();
            view.run = queue_.front().run;
        }
    }
    // An empty queue counts from now, and not only after the time limit of the reader.
    if (state == VideoState::opening || view.first) {
        last_good_ = now;
    }
    // The lock is free here, because due_time() can call jump_to().
    const f64 due = due_time(now, view);
    u64 taken = 0;
    {
        const std::lock_guard lock(mutex_);
        while (!queue_.empty() && queue_.front().frame.time() <= due + 1e-6) {
            // The frames of a new connection have a new time, so they need a new due_time() first.
            if (queue_.front().run != current_run_ && taken > 0) {
                break;
            }
            current_ = std::move(queue_.front().frame);
            current_run_ = queue_.front().run;
            queue_.pop_front();
            ++taken;
        }
        if (taken > 0) {
            ++stats_.shown;
            stats_.skipped += taken - 1;
        }
    }
    if (taken > 0) {
        changed_.notify_all();
    }
    return taken > 0;
}

/// Keeps the last frame for a short time when no frames come, because most failures are short.
bool VideoSource::visible() const {
    return static_cast<bool>(current_) && now_ - last_good_ <= settings_.lost_after;
}

/// Scales with the scaler of the source.
void VideoSource::draw(const PixelView& target) {
    const usize count =
        static_cast<usize>(target.stride) * static_cast<usize>(target.height - 1) + static_cast<usize>(target.width);
    static_assert(sizeof(ui::Color) == 4, "A color must be four bytes, in RGBA order");
    const std::span<u8> bytes(reinterpret_cast<u8*>(target.pixels), count * sizeof(ui::Color));
    const auto drawn = scaler_.scale(current_, {bytes, static_cast<usize>(target.stride) * sizeof(ui::Color),
                                                static_cast<u32>(target.width), static_cast<u32>(target.height)});
    if (!drawn.ok()) {
        const std::lock_guard lock(mutex_);
        stats_.error = drawn.error().message;
    }
}

/// Copies the numbers.
VideoStats VideoSource::stats() const {
    const std::lock_guard lock(mutex_);
    return stats_;
}

/// Removes the frames and wakes the decode thread.
void VideoSource::jump_to(f64 seconds) {
    {
        const std::lock_guard lock(mutex_);
        queue_.clear();
        jump_ = seconds;
        ++run_;
        stats_.state = VideoState::opening;
    }
    changed_.notify_all();
}

// --- VideoSource: the decode thread -------------------------------------------------------

/// Opens the input again and again until the source stops.
void VideoSource::decode_main() {
    media::VideoReaderOptions options;
    options.live = settings_.live;
    options.looping = settings_.loop;
    options.threads = settings_.threads;
    options.hardware = settings_.hardware;
    options.timeout = settings_.timeout;
    options.cancel = &stop_;
    Backoff backoff = settings_.backoff;
    while (!stop_) {
        const bool url = settings_.url.find("://") != std::string::npos;
        // The "file:" prefix stops FFmpeg from reading a file name with a colon as a protocol.
        auto reader = media::VideoReader::open_url(url ? settings_.url : "file:" + settings_.url, options);
        if (reader.ok()) {
            {
                const std::lock_guard lock(mutex_);
                ++run_;
                ++stats_.connections;
                const media::VideoStreamInfo& info = reader.value()->info();
                stats_.decoder = info.decoder;
                stats_.size = {static_cast<int>(info.width), static_cast<int>(info.height)};
                stats_.error.clear();
            }
            const u64 before = stats().shown;
            decode(*reader.value());
            if (stats().shown > before) {
                backoff.reset();
            }
        } else {
            set_state(VideoState::lost, reader.error().message);
        }
        std::unique_lock lock(mutex_);
        changed_.wait_for(lock, backoff.next(), [this] { return stop_.load(); });
    }
}

/// Reads frames, and does the jumps between two frames.
void VideoSource::decode(media::VideoReader& reader) {
    while (!stop_) {
        std::optional<f64> jump;
        {
            const std::lock_guard lock(mutex_);
            jump = std::exchange(jump_, std::nullopt);
        }
        if (jump) {
            if (const auto moved = reader.seek(*jump); !moved.ok()) {
                set_state(VideoState::lost, moved.error().message);
                return;
            }
        }
        auto frame = reader.read();
        if (!frame.ok()) {
            set_state(VideoState::lost, frame.error().message);
            return;
        }
        if (frame.value()) {
            enqueue(std::move(frame).value());
            continue;
        }
        if (settings_.live) {
            set_state(VideoState::lost, "The stream ended");
            return;
        }
        set_state(VideoState::ended);
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return stop_ || jump_; });
    }
}

/// Waits for space, then adds the frame.
void VideoSource::enqueue(media::VideoFrame frame) {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return stop_ || jump_ || !full(); });
    if (stop_ || jump_) {
        return;  // The frame is from the old position.
    }
    queue_.push_back({std::move(frame), run_});
    stats_.state = VideoState::playing;
}

/// Compares the time between the first and the last frame with the buffer.
bool VideoSource::full() const {
    if (queue_.size() < kMinFrames) {
        return false;
    }
    return !settings_.live ||
           queue_.back().frame.time() - queue_.front().frame.time() >= settings_.buffer + kLiveReserve;
}

/// Stores the state. A cancel is not a failure.
void VideoSource::set_state(VideoState state, const std::string& error) {
    const std::lock_guard lock(mutex_);
    stats_.state = state;
    if (!stop_) {
        stats_.error = error;
    }
}

// --- Derived sources ----------------------------------------------------------------------

/// Sets the start again when the queue tells that the old start is not correct.
f64 PlayingVideoSource::due_time(f64 now, const QueueView& queue) {
    if (queue.first) {
        const f64 buffer = settings().buffer;
        // A frame that is due for more than the time of some frames: the queue was empty, so the picture stopped.
        const bool late = now - start_ > *queue.first + 0.1 && *queue.first == queue.last;
        const bool behind = settings().live && queue.last - (now - start_) > buffer + kTooFarBehind;
        if (queue.run != run_ || late) {
            run_ = queue.run;
            start_ = now + buffer - *queue.first;
        } else if (behind) {
            start_ = now - (queue.last - buffer);
        }
    }
    return now - start_;
}

/// Compares the song time with the last song time and with the frames that are ready.
f64 SongVideoSource::due_time(f64 now, const QueueView& queue) {
    const f64 due = std::max(0.0, song_time(now));
    const bool back = due < last_due_ - kSongStepBack;
    const bool forward = queue.first && due > queue.last + kSongJump;
    last_due_ = due;
    if (back || forward) {
        jump_to(due);
    }
    return due;
}

}  // namespace dc::screen
