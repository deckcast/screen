# Architecture

## 1 Parts

| Part | Location | Function |
| --- | --- | --- |
| `screen_player` | `libs/player` | The player: the sources, the layouts, the mix and the change to the backup. It has no window. |
| `screen_display` | `libs/display` | The output of the device: the display hardware of Linux |
| `screen_app` | `app` | The options, the sound of the song, and the window |
| `deckcast-screen` | `app/main.cpp` | The program |

Screen uses these libraries of DeckCast core: `dc_media` (video decode), `dc_ui` (the lyrics display, the drawing and the window), `dc_cd` (CD+G graphics), `dc_net` (the LRC reader) and `dc_audio` (the sound of the song).

## 2 Classes

```
LayerSource                 a picture that can go on the screen
├── VideoSource             decodes on its own thread
│   ├── PlayingVideoSource  a live stream, or a file in a loop
│   └── SongVideoSource     a karaoke video                         + ClockFollower
├── DrawnSource             draws a dc_ui widget
│   ├── LyricsSource        the lyrics, word by word                + ClockFollower
│   └── MessageSource       a message
└── CdgSource               CD+G graphics                           + ClockFollower

ScreenOutput                a screen that shows layers
├── DisplayOutput           the full screen of a TV: the display hardware mixes the layers
└── MixedOutput             mixes the layers in memory
    ├── WindowOutput        a window on a PC
    └── PictureOutput       a picture in memory, for PNG files and tests
```

`ClockFollower` is a mixin. It gives a source the position in the song, from a `SongClock`.

`DisplayOutput` uses the DRM/KMS interface of Linux with atomic updates. Each layer goes to a plane of the display hardware:

- A video goes in as YUV planes. The hardware scales it and converts its colors, so the processor only copies the frame. The copy stays until the decoder and the display can share memory.
- The lyrics and the messages go in as RGB, at the size of their place. They are drawn only when they change.
- The hardware checks each new arrangement of planes first. When it refuses, the processor mixes the layers, and one plane shows the result. Thus the output also works on display hardware with only one plane.
- Two buffers for each plane change places at the refresh of the TV, so that no half picture shows.

## 3 One frame

`Player::tick()` runs one time for each screen frame:

1. It calls `update()` on the sources. Each source tells if its picture changed. `update()` never waits for the network or the decoder.
2. It selects the main video, the backup, or the message.
3. It calculates the places with `make_layout()`. Each picture keeps its shape.
4. It gives the layers to the output, but only when a picture or a place changed.

## 4 Video

A `VideoSource` has a decode thread and a queue of frames. The thread opens the input, decodes it and opens it again after a failure. A `Backoff` gives the waits between the tries.

`update()` takes the frame that is due. The derived class gives the time that is due:

- `PlayingVideoSource` runs from the first frame. It starts its time again after a new connection and after a stop. A live stream that is more than 0.4 seconds behind its buffer goes forward.
- `SongVideoSource` uses the song time. When the song goes back, or goes more than 1 second ahead of the queue, it moves the video.

The last frame stays on the screen for 2 seconds after the frames stop, so that a short failure does not show.

## 5 Song clock

`SongClock` runs on its own. The program that plays the song reports its position, and `follow()` corrects the clock. Small differences go away in small steps, so that the lyrics do not shake. A difference of more than 0.1 seconds is a jump.

In the window program, `Song` plays the sound and reports the position. On the finished device, the position comes through the network from the program that plays the song.

## 6 Speed

The table has the results of `screen_player_bench` on a cloud computer (2.1 GHz x86-64, one thread for the screen).

| Benchmark | Work | Time |
| --- | --- | --- |
| `BM_KaraokeFrame` | A new 720×576 video frame scaled to 1920×1080, with the lyrics in a window | 7.8 ms |
| `BM_LyricsWord/672` | A new word in a lyrics window | 0.8 ms |
| `BM_LyricsWord/1920` | A new word in lyrics on the full screen | 8.8 ms |
| `BM_CdgFrame` | CD+G graphics at 1440×1080 | 1.3 ms |
| `BM_CdgJump` | A jump to the end of a CD+G song of 4 minutes | 5.0 ms |

A screen with 60 frames in a second has 16.7 ms for each frame. Most of the time of a frame is the scale of the video, which the display hardware does on the finished device.
