// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors

// Benchmarks of the work for each screen frame: the pictures, the mix and the lyrics.

#include <deckcast/screen/cdg_source.hpp>
#include <deckcast/screen/drawn_source.hpp>
#include <deckcast/screen/player.hpp>
#include <deckcast/screen/video_source.hpp>

#include <deckcast/base/path.hpp>
#include <deckcast/client/karaoke_layout.hpp>

#include <benchmark/benchmark.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../tests/test_util.hpp"

namespace {

using namespace dc;
using namespace dc::screen;

constexpr PixelSize kHd{1920, 1080};

/// Makes the lyrics of a song: 60 lines of 6 words, 3 s each.
client::LyricsContent make_lyrics() {
    client::LyricsContent lyrics;
    for (int i = 0; i < 60; ++i) {
        client::ScreenLyricLine line;
        for (const char* word : {"These", "are", "the", "words", "we", "sing"}) {
            line.words.push_back({word, i * 3.0 + static_cast<f64>(line.words.size()) * 0.4667});
        }
        line.end = i * 3.0 + 2.8;
        lyrics.lines.push_back(std::move(line));
    }
    return lyrics;
}

/// Makes packs that change the CD+G picture as fast as the disc can: one tile in each pack.
std::vector<u8> make_cdg(usize seconds) {
    std::vector<u8> packs(seconds * 300 * 24);
    for (usize i = 0; i < packs.size(); i += 24) {
        packs[i] = 0x09;
        packs[i + 1] = 6;
        packs[i + 5] = 1;
        packs[i + 6] = static_cast<u8>(i / 24 % 18);
        packs[i + 7] = static_cast<u8>(i / 24 % 50);
        packs[i + 8] = 0x2A;
    }
    return packs;
}

/// A full karaoke frame in full HD: a video of 720 x 576 on the full screen, the lyrics in a window, and the mix. Each
/// frame is a new video frame. Most frames have no new word, as in a song.
void BM_KaraokeFrame(benchmark::State& state) {
    const test::TempFile file("bench.mpg");
    if (!test::write_video(file.path(), 50)) {
        state.SkipWithError("Cannot write the test video");
        return;
    }
    SongClock clock;
    clock.start(0.0, 0.0);
    VideoSettings settings;
    settings.url = path_to_utf8(file.path());
    settings.loop = true;
    Player player;
    const auto video = std::make_shared<PlayingVideoSource>(settings);
    const client::KaraokePlaces places = client::karaoke_places({});
    player.set_zones({{places.video, video}, {places.lyrics, std::make_shared<LyricsSource>(make_lyrics(), clock)}});
    PictureOutput output(kHd);
    f64 now = 0.0;
    (void)test::wait_for([&] { return player.tick(now, output).value() && video->visible(); });
    for (auto _ : state) {
        now += 0.04;
        // The decoder is on its own thread. Wait for it, so that each iteration has a new frame.
        while (!player.tick(now, output).value()) {
        }
        if (now > 170.0) {
            clock.start(0.0, now);
        }
    }
    state.SetItemsProcessed(state.iterations());
}
BENCHMARK(BM_KaraokeFrame)->Unit(benchmark::kMillisecond)->UseRealTime();

/// A new word in the lyrics: the paint of the lyrics and the copy. The argument is the width: a window or a full
/// screen in full HD.
void BM_LyricsWord(benchmark::State& state) {
    SongClock clock;
    clock.start(0.0, 0.0);
    LyricsSource source(make_lyrics(), clock);
    const int width = static_cast<int>(state.range(0));
    const int height = width * 9 / 16;
    std::vector<ui::Color> pixels(static_cast<usize>(width) * static_cast<usize>(height));
    f64 now = 0.1;
    for (auto _ : state) {
        now = now > 170.0 ? 0.1 : now + 0.4667;
        source.update(now);
        source.draw({pixels.data(), width, height, width});
        benchmark::ClobberMemory();
    }
}
BENCHMARK(BM_LyricsWord)->Arg(672)->Arg(1920)->Unit(benchmark::kMicrosecond);

/// One step of a quiz question on a full screen in full HD: the bar and the seconds. There are 5 steps in a second.
void BM_QuestionStep(benchmark::State& state) {
    s64 time = 0;
    QuestionSource source({"Question 3 of 10",
                           "Which band had seven number one songs?",
                           {"The Lumen Coast", "Night Ferry", "Paper Moon", "Harbor Lights"},
                           0,
                           3'600'000'000'000},
                          [&time] { return time; });
    std::vector<ui::Color> pixels(static_cast<usize>(kHd.width) * static_cast<usize>(kHd.height));
    for (auto _ : state) {
        time += 200'000'000;
        source.update(0.0);
        source.draw({pixels.data(), kHd.width, kHd.height, kHd.width});
        benchmark::ClobberMemory();
    }
}
BENCHMARK(BM_QuestionStep)->Unit(benchmark::kMicrosecond);

/// One screen frame of CD+G with the most packs: 5 packs, the picture and the scale to 1440 x 1080.
void BM_CdgFrame(benchmark::State& state) {
    SongClock clock;
    clock.start(0.0, 0.0);
    CdgSource source(make_cdg(240), clock);
    std::vector<ui::Color> pixels(1440 * 1080);
    f64 now = 0.0;
    for (auto _ : state) {
        now = now > 239.0 ? 0.0 : now + 1.0 / 60;
        source.update(now);
        source.draw({pixels.data(), 1440, 1080, 1440});
        benchmark::ClobberMemory();
    }
}
BENCHMARK(BM_CdgFrame)->Unit(benchmark::kMicrosecond);

/// A jump back to the end of a song of 4 minutes: the source applies all 72 000 packs again.
void BM_CdgJump(benchmark::State& state) {
    SongClock clock;
    CdgSource source(make_cdg(240), clock);
    for (auto _ : state) {
        clock.start(239.0, 0.0);
        source.update(0.0);
        clock.start(0.0, 0.0);
        source.update(0.0);
    }
}
BENCHMARK(BM_CdgJump)->Unit(benchmark::kMillisecond);

}  // namespace
