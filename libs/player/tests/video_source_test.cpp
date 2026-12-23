// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include <deckcast/screen/video_source.hpp>

#include <deckcast/base/path.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "test_util.hpp"

namespace dc::screen {
namespace {

using namespace std::chrono_literals;

/// The number of frames in the test video: 4 s.
constexpr u32 kFrames = 100;

/// Tests with a video in which the grey level tells the number of the frame.
class VideoSourceTest : public ::testing::Test {
protected:
    /// Gives settings for the test video. One decoder thread: TSan does not see the locks in FFmpeg.
    VideoSettings settings(bool loop = false) const {
        VideoSettings s;
        s.url = path_to_utf8(file_.path());
        s.loop = loop;
        s.threads = 1;
        s.backoff = Backoff{20ms, 50ms};
        return s;
    }

    /// Gives the number of the frame on the screen.
    static f64 frame_number(VideoSource& source) {
        std::vector<ui::Color> pixels(64 * 36);
        source.draw({pixels.data(), 64, 36, 64});
        return (pixels[18 * 64 + 32].r - test::grey_of(0)) / 2.0;
    }

    const test::TempFile file_{std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()) + ".mpg"};
};

/// Files play in a loop, and addresses are live streams with a buffer.
TEST(VideoSettings, KnowsFilesAndStreams) {
    EXPECT_TRUE(VideoSettings::from_input("C:\\music\\clip.mp4").loop);
    EXPECT_FALSE(VideoSettings::from_input("file:///clip.mp4").live);
    const auto stream = VideoSettings::from_input("udp://239.1.1.1:5000");
    EXPECT_TRUE(stream.live);
    EXPECT_FALSE(stream.loop);
    EXPECT_GT(stream.buffer, 0.0);
}

/// The frames show at their times after the first frame, and the video starts again at its end.
TEST_F(VideoSourceTest, PlaysAtItsOwnSpeed) {
    ASSERT_TRUE(test::write_video(file_.path(), kFrames));
    PlayingVideoSource source(settings(true));
    EXPECT_FALSE(source.visible());
    ASSERT_TRUE(test::wait_for([&] { return source.update(100.0); }));
    EXPECT_TRUE(source.visible());
    EXPECT_NEAR(source.shape(), 16.0 / 9, 0.05);
    EXPECT_NEAR(frame_number(source), 0, 2);
    // Go through 5 s of the video in steps of one frame. Each step waits until the decoder has the frame.
    f64 now = 100.0;
    for (u32 i = 1; i < kFrames + 25; ++i) {
        now += 0.04;
        ASSERT_TRUE(test::wait_for([&] { return source.update(now); })) << i;
        if (i % 10 == 0) {
            EXPECT_NEAR(frame_number(source), i % kFrames, 2) << i;
        }
    }
    EXPECT_FALSE(source.update(now + 0.001));
    EXPECT_EQ(source.stats().skipped, 0U);
    EXPECT_EQ(source.stats().connections, 1U);
}

/// After a time with no frames, the video continues from the frame where it stopped.
TEST_F(VideoSourceTest, ContinuesAfterAStop) {
    ASSERT_TRUE(test::write_video(file_.path(), kFrames));
    PlayingVideoSource source(settings(true));
    ASSERT_TRUE(test::wait_for([&] { return source.update(0.0); }));
    // The program did not run for 60 s, so some frames are late. The video then runs at its speed again.
    f64 now = 60.0;
    ASSERT_TRUE(test::wait_for([&] {
        now += 0.002;
        source.update(now);
        return source.stats().shown > 10;
    }));
    EXPECT_LT(frame_number(source), 40);
}

/// The karaoke video follows the song, also when the song jumps forward and back.
TEST_F(VideoSourceTest, FollowsTheSong) {
    ASSERT_TRUE(test::write_video(file_.path(), kFrames));
    SongClock clock;
    clock.start(0.0, 0.0);
    SongVideoSource source(settings(), clock);
    ASSERT_TRUE(test::wait_for([&] { return source.update(0.0); }));
    for (const f64 position : {3.0, 0.4, 2.0}) {
        clock.start(position, 1.0);
        EXPECT_TRUE(test::wait_for([&] {
            source.update(1.0);
            return std::abs(frame_number(source) - position * 25) <= 2;
        })) << position
            << ": frame " << frame_number(source);
    }
    // At the end, the video leaves the screen. A jump back starts it again.
    clock.start(3.9, 2.0);
    f64 now = 2.0;
    EXPECT_TRUE(test::wait_for([&] {
        now += 0.02;
        source.update(now);
        return !source.visible();
    }));
    clock.start(1.0, now);
    EXPECT_TRUE(test::wait_for([&] {
        source.update(now);
        return source.visible() && std::abs(frame_number(source) - 25) <= 2;
    }));
}

/// A video that is not there is lost. The source finds it when it comes.
TEST_F(VideoSourceTest, TriesAgainUntilTheVideoComes) {
    PlayingVideoSource source(settings());
    ASSERT_TRUE(test::wait_for([&] {
        source.update(0.0);
        return source.stats().state == VideoState::lost;
    }));
    EXPECT_FALSE(source.stats().error.empty());
    EXPECT_FALSE(source.visible());
    const test::TempFile other("other.mpg");
    ASSERT_TRUE(test::write_video(other.path(), 10));
    std::filesystem::rename(other.path(), file_.path());
    EXPECT_TRUE(test::wait_for([&] { return source.update(1.0); }));
    EXPECT_TRUE(source.visible());
    EXPECT_TRUE(source.stats().error.empty());
}

/// A live stream that ends is lost: the last frame stays for a short time, and the source connects again.
TEST_F(VideoSourceTest, ConnectsAgainAfterALiveStreamEnds) {
    ASSERT_TRUE(test::write_video(file_.path(), 10));
    VideoSettings s = settings();
    s.live = true;
    PlayingVideoSource source(std::move(s));
    f64 now = 0.0;
    ASSERT_TRUE(test::wait_for([&] {
        now += 0.002;
        source.update(now);
        return source.stats().connections >= 3;
    }));
    EXPECT_TRUE(source.visible());
}

/// A source that waits for the network stops at once.
TEST(VideoSourceStream, StopsWhileItWaits) {
    auto settings = VideoSettings::from_input("udp://127.0.0.1:47812");
    settings.timeout = 60s;
    const auto start = std::chrono::steady_clock::now();
    {
        const PlayingVideoSource source(std::move(settings));
        std::this_thread::sleep_for(100ms);
    }
    EXPECT_LT(std::chrono::steady_clock::now() - start, 3s);
}

}  // namespace
}  // namespace dc::screen
