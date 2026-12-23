# The player in a window

`deckcast-screen` shows one screen in a window. All options are optional.

```sh
deckcast-screen --video clip.mp4 --lyrics song.lrc --song song.flac
```

## Options

| Option | Function |
| --- | --- |
| `--video INPUT` | The main video. A file plays in a loop. An address with a protocol is a live stream. |
| `--backup FILE` | The video that plays while the main video is lost |
| `--lyrics FILE` | The lyrics: an `.lrc` file, a `.cdg` file, or a karaoke video |
| `--song FILE` | The sound of the song. The lyrics follow it. Without it, the lyrics start when the program starts. |
| `--start SECONDS` | Where the song starts |
| `--layout NAME` | `lyrics-window` (default), `video-window`, `lyrics-band` or `side-by-side` |
| `--corner NAME` | The corner of the small window: `top-left`, `top-right`, `bottom-left` or `bottom-right` (default) |
| `--window-width PERCENT` | The width of the small window: 25 to 50 percent of the screen. The default is 35. |
| `--size WxH` | The size of the window. The default is `1280x720`. |
| `--screenshot FILE` | Write one picture to a PNG file and stop |
| `--display` | Show on the full screen of a TV, with no desktop. Only on Linux, and only when no desktop uses the display |
| `--hardware-decode` | Decode with the video hardware of the board. Without it, the processor decodes. Only on Linux |
| `--status-file FILE` | Write the state to a file one time in a second: one `name=value` on each line |
| `--stats` | Write the frame counts and the state of the video to the log, one time in 5 seconds |
| `--version`, `--help` | Write the version and the licences, or the list of options |

## Lyrics

- An `.lrc` file with word times (`<00:12.50>`) lights each word at its time. In a file with line times only, the words of a line get equal times.
- A `.cdg` file shows the graphics of a CD+G disc. Give its sound file with `--song`.
- All other files are karaoke videos. The video follows the song. The sound of the video does not play, so give it with `--song` too.

The lyrics close 4 seconds after the last line.

## Streams

Screen reads the streams that FFmpeg reads: MPEG-TS over UDP or RTP multicast, and HLS. SRT is not available yet. The buffer of a live stream is 0.2 seconds.

To make a test stream from a file, use the `ffmpeg` program:

```sh
ffmpeg -re -stream_loop -1 -i clip.mp4 -c copy -f mpegts "udp://239.1.1.1:5000?pkt_size=1316"
deckcast-screen --video udp://239.1.1.1:5000 --backup backup.mp4 --stats
```

When no frames come for 2 seconds, the backup starts. Without a backup, a message shows. If the lyrics are in a window at that time, they fill the screen in place of the message. Screen connects again on its own. The first wait between two tries is 0.25 seconds, and the longest wait is 8 seconds.

## Limits of this version

- The window has no full-screen mode.
- The CPU decodes the video and mixes the pictures. The finished device uses its video hardware for both.
- No program controls the player. The options are fixed when it starts.
