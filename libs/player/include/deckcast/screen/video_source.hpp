// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#pragma once

/// @file
/// The video sources: live streams, files that play in a loop, and karaoke videos that follow the song.
///
/// Each source decodes on a thread of its own and puts the frames in a queue. The thread connects again when the input
/// is lost. update() takes the frame that is due from the queue, so it never waits for the network or the decoder.

#include <deckcast/base/types.hpp>
#include <deckcast/media/video_reader.hpp>

#include <deckcast/screen/backoff.hpp>
#include <deckcast/screen/layer_source.hpp>
#include <deckcast/screen/song_clock.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace dc::screen {

/// What the decode thread of a video source does.
enum class VideoState : u8 {
    opening,  ///< It opens the input for the first time.
    playing,  ///< It gives frames.
    ended,    ///< The input ended. A jump back in the song starts it again.
    lost,     ///< The input failed. The thread tries again after a wait.
};

/// Gives the English name of a state, for the log.
[[nodiscard]] const char* to_string(VideoState state) noexcept;

/// The settings of a video source.
struct VideoSettings {
    std::string url;       ///< A file name in UTF-8, or a URL such as "udp://239.1.1.1:5000".
    bool live{false};      ///< A live stream: its end is a failure, and the source connects again.
    bool loop{false};      ///< A file that starts again at its end.
    f64 buffer{0.0};       ///< A live stream: the time that frames wait in the queue, so that the network can be late.
    int threads{0};        ///< The decoder threads. 0 uses the number of the hardware.
    bool hardware{false};  ///< Decode with the video hardware of the board, if it has a decoder for the input.
    f64 lost_after{2.0};   ///< The time that the last frame stays on the screen when no more frames come, in seconds.
    std::chrono::milliseconds timeout{3000};  ///< The longest wait for data before the input is lost.
    Backoff backoff{std::chrono::milliseconds{250}, std::chrono::milliseconds{8000}};  ///< The waits between the tries.

    /// Gives the settings for an input of the user: a URL with a protocol is a live stream, and all other text is a
    /// file that plays in a loop.
    [[nodiscard]] static VideoSettings from_input(const std::string& input);
};

/// The numbers of a video source, for the log and the statistics.
struct VideoStats {
    VideoState state{VideoState::opening};  ///< What the decode thread does.
    u64 shown{0};                           ///< The frames that went to the screen.
    u64 skipped{0};       ///< The frames that came too late, or did not have a screen frame of their own.
    u64 connections{0};   ///< How many times the input opened.
    std::string decoder;  ///< The decoder of the last input, for example "h264_v4l2m2m".
    PixelSize size;       ///< The size of the video of the last input.
    std::string error;    ///< The last failure, or empty.
};

/// The base of the video sources. Derived classes tell which time of the video is due.
class VideoSource : public LayerSource {
public:
    /// Stops the decode thread.
    ~VideoSource() override;

    /// Takes the frame that is due.
    bool update(f64 now) final;
    /// Tells if there is a frame, and frames came in the last lost_after seconds.
    [[nodiscard]] bool visible() const final;
    /// Gives the shape of the current frame.
    [[nodiscard]] f64 shape() const final { return current_.display_aspect(); }
    /// Scales the current frame to the target.
    void draw(const PixelView& target) final;
    /// Gives the pixels of the current frame.
    [[nodiscard]] std::optional<media::VideoPlanes> planes() const final { return current_.planes(); }

    /// Gives the numbers of the source.
    [[nodiscard]] VideoStats stats() const;

protected:
    /// What a derived class can use to select the time.
    struct QueueView {
        std::optional<f64> first;  ///< The time of the first frame in the queue.
        f64 last{0.0};             ///< The time of the last frame in the queue, when first has a value.
        u64 run{0};                ///< Changes when the first frame has a new connection or position.
    };

    /// Starts the decode thread.
    explicit VideoSource(VideoSettings settings);

    /// Gives the time of the video that must be on the screen now. It runs on the thread that calls update().
    [[nodiscard]] virtual f64 due_time(f64 now, const QueueView& queue) = 0;

    /// Moves the video to a time. The frames of the old position leave the queue.
    void jump_to(f64 seconds);

    /// Gives the settings.
    [[nodiscard]] const VideoSettings& settings() const noexcept { return settings_; }

private:
    /// One frame in the queue.
    struct Entry {
        media::VideoFrame frame;
        u64 run{0};  ///< The number of the connection or the position that gave the frame.
    };

    /// The body of the decode thread: opens the input, decodes it, and waits before the next try.
    void decode_main();
    /// Decodes until the input ends or fails, or until the source stops.
    void decode(media::VideoReader& reader);
    /// Puts a frame in the queue. Waits while the queue is full. A jump or a stop ends the wait.
    void enqueue(media::VideoFrame frame);
    /// Tells if the queue has enough frames. The caller holds the lock.
    [[nodiscard]] bool full() const;
    /// Sets the state and the last failure.
    void set_state(VideoState state, const std::string& error = {});

    const VideoSettings settings_;

    mutable std::mutex mutex_;
    std::condition_variable changed_;  ///< The queue has space, there is a jump, or the source stops.
    std::deque<Entry> queue_;
    std::optional<f64> jump_;  ///< The position that the decode thread must go to.
    u64 run_{0};               ///< Goes up with each connection and each jump.
    VideoStats stats_;
    std::atomic<bool> stop_{false};

    // Only the thread that calls update() uses these.
    media::VideoFrame current_;
    u64 current_run_{0};
    f64 last_good_{0.0};  ///< The last time that the input gave frames.
    f64 now_{0.0};
    media::VideoScaler scaler_;

    std::thread thread_;  ///< The last member, so that the thread starts after all others exist.
};

/// Plays a live stream, or a file as a background, at its own speed.
class PlayingVideoSource final : public VideoSource {
public:
    /// Starts to play.
    explicit PlayingVideoSource(VideoSettings settings) : VideoSource(std::move(settings)) {}

protected:
    /// Runs from the first frame. The time starts again after a new connection and after a time with no frames, and it
    /// goes forward when a live stream is too far behind.
    [[nodiscard]] f64 due_time(f64 now, const QueueView& queue) override;

private:
    f64 start_{0.0};  ///< The time of the clock at which the video had the time 0.
    u64 run_{0};      ///< The run that start_ is for.
};

/// Plays a karaoke video at the time of the song.
class SongVideoSource final : public VideoSource, public ClockFollower {
public:
    /// Starts to play. The clock must live longer than the source.
    SongVideoSource(VideoSettings settings, const SongClock& clock)
        : VideoSource(std::move(settings)), ClockFollower(clock) {}

protected:
    /// Gives the song time. When the song jumped, it moves the video.
    [[nodiscard]] f64 due_time(f64 now, const QueueView& queue) override;

private:
    f64 last_due_{0.0};  ///< The song time at the last call.
};

}  // namespace dc::screen
