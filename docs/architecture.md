# Architecture

## 1 Parts

| Part | Location | Function |
| --- | --- | --- |
| `screen_player` | `libs/player` | The player: the sources, the layouts, the mix and the change to the backup. It has no window. |
| `screen_display` | `libs/display` | The output of the device: the display hardware of Linux |
| `screen_app` | `app` | The options, the control by a program, the sound of the song, and the window |
| `deckcast-screen` | `app/main.cpp` | The program |

Screen uses these libraries of DeckCast core: `dc_media` (video decode), `dc_ui` (the lyrics display, the drawing and the window), `dc_cd` (CD+G graphics), `dc_client` (the connection to a program, the layouts and the LRC reader), `dc_net` (the copies of files) and `dc_audio` (the sound of the song).

## 2 Classes

```
LayerSource                 a picture that can go on the screen
├── FallbackSource          a main source, and a backup while it is lost
├── VideoSource             decodes on its own thread
│   ├── PlayingVideoSource  a live stream, or a file in a loop
│   └── SongVideoSource     a karaoke video                         + ClockFollower
├── DrawnSource             draws a dc_ui widget
│   ├── LyricsSource        the lyrics, word by word                + ClockFollower
│   ├── QuestionSource      a question of the quiz, at the time of the program
│   ├── MessageSource       a message
│   └── CodeSource          the code for the pairing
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
- The lyrics, the quiz and the messages go in as RGB, at the size of their place. They are drawn only when they change.
- The hardware checks each new arrangement of planes first. When it refuses, the processor mixes the layers, and one plane shows the result. Thus the output also works on display hardware with only one plane.
- Two buffers for each plane change places at the refresh of the TV, so that no half picture shows.

## 3 One frame

`Player::tick()` runs one time for each screen frame:

1. It calls `update()` on the sources. Each source tells if its picture changed. `update()` never waits for the network or the decoder.
2. It selects the zones that have a picture. With none, it selects the message.
3. It calculates the places with `place_in_zone()`. Each picture keeps its shape. A zone with the mark "grow" fills the screen while no other zone with this mark has a picture.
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

## 6 Control by a program

The screen has one way to show a picture: a list of zones (`client::ScreenZone`). The options and a program make the same list, so the player has no code for the four karaoke layouts.

```
Show                        follows the options or a program
├── Controller              what a program wants
│   └── RemoteControl       a program on the network: client::ScreenLink and FileCache
├── Stage                   makes a source for each zone
└── Player                  places the sources and gives them to the output
```

- `client::ScreenLink` searches, pairs and connects. [The module of core](../external/core/docs/modules/client.md) tells how.
- `RemoteControl` keeps the news of its threads. `Show` takes them at each frame, so the frames never wait for the network.
- `Stage` compares the contents of two layouts. A video that is in both continues with no break, also in a different place.
- `FileCache` copies the files that a layout names. A copy that stops continues later. When the space is too small, the oldest files that the layout does not name go first. 64 MB of the disk always stay free.
- `Show` sends the state of the screen each 10 seconds and after a change: the layout, the frames, the temperature, the load and the problems.

The rules for a program:

- It can name only streams, its own files, and files in the folder of `--media`. A name with a folder is refused.
- The screen accepts only the key that the pairing proved, for the messages and for the files.

## 7 Speed

The table has the results of `screen_player_bench` on a cloud computer (2.1 GHz x86-64, one thread for the screen).

| Benchmark | Work | Time |
| --- | --- | --- |
| `BM_KaraokeFrame` | A new 720×576 video frame scaled to 1920×1080, with the lyrics in a window | 7.8 ms |
| `BM_LyricsWord/672` | A new word in a lyrics window | 0.8 ms |
| `BM_LyricsWord/1920` | A new word in lyrics on the full screen | 8.8 ms |
| `BM_QuestionStep` | One step of a quiz question on the full screen, 5 in a second | 5.0 ms, on a faster computer |
| `BM_CdgFrame` | CD+G graphics at 1440×1080 | 1.3 ms |
| `BM_CdgJump` | A jump to the end of a CD+G song of 4 minutes | 5.0 ms |

A screen with 60 frames in a second has 16.7 ms for each frame. Most of the time of a frame is the scale of the video, which the display hardware does on the finished device.
