# Screen on a Raspberry Pi

This is a test version for the Raspberry Pi 3 Model B and B+. The tests of the image ran in an emulator, and not on a board. The Raspberry Pi 1, Zero and Zero W cannot run it.

## 1 Make the card

You need a card of 1 GB or more. All the data on the card is lost.

1. Get `deckcast-screen-pi3.img.xz`. It is an artifact of the [System image](https://github.com/deckcast/screen/actions/workflows/system.yml) workflow. GitHub puts it in a zip file, so take it out first.
2. Write it to the card with [Raspberry Pi Imager](https://www.raspberrypi.com/software/) ("Use custom") or a different card writer. Answer "No" when Imager asks to apply its own settings, because this system does not read them.
3. Put the card in the Pi. Connect the TV first, then the network cable, and the power last.

The TV stays black during the start. Then a moving test picture shows, with lyrics in a small window and a code. This shows that the player works.

## 2 Connect it to a program

A new screen shows a code in the test picture.

1. Connect the screen and the computer with the program to the same network.
2. In Floor or Vox, open the page "Screens", select "Add a screen" and type the code. The code changes after 5 minutes.

The screen then shows what the program sends, also after a new start. It finds the program by itself. If the screen does not show in the program, the network blocks the search. Write the address of the program in `screen.conf`. The status bar of the program shows the name and the port. The port of Vox is 8650, and the port of Floor is 8651.

```
PROGRAM=https://192.168.1.20:8650
```

A screen with a value for `VIDEO` works alone: it plays that video, and no program can control it.

## 3 Settings

The card has a partition with the name `SCREEN`. Each computer can open it.

| File or folder | Contents |
| --- | --- |
| `screen.conf` | The settings: the program, the video, the lyrics, the layout, the name, Wi-Fi and SNMP. Each setting has a note in the file. |
| `ssh-keys.txt` | Your public keys for SSH, one on each line |
| `videos` | Your video and lyrics files. The free space is about 200 MB. For more, use `/data/videos` with SSH. |

To play a file, copy it to `videos` and write its name in `screen.conf`:

```
VIDEO=party.mp4
```

To play a stream, write its address. [window.md](window.md#streams) tells how to make a test stream.

```
VIDEO=udp://239.1.1.1:5000
BACKUP=party.mp4
```

The best format is H.264 with 1080p at 30 frames a second, or less. The board has a hardware decoder for it. The processor of the Pi 3 is too slow for large videos in other formats.

## 4 SSH

SSH accepts only keys, and there is no password. Without a key in `ssh-keys.txt`, SSH is off.

```sh
ssh root@screen.local
```

The shell is bash. `nano` is the full version with colors. The command `screenctl` shows and changes the screen:

| Command | Function |
| --- | --- |
| `screenctl status` | What the screen does now |
| `screenctl stats` | Temperature, load, frames and drawing time, new each 2 seconds |
| `screenctl history` | The values of the last 24 hours, as CSV |
| `screenctl log` | The log. `-f` shows new lines as they come. |
| `screenctl crash` | The kernel log of the last crash |
| `screenctl edit` | Change the settings in nano. The command checks them before the screen uses them. |
| `screenctl restart` | Start the player again |
| `screenctl reboot` | Start the system again |

To copy a video to the card: `scp party.mp4 root@screen.local:/data/videos/`. `VIDEO=party.mp4` finds it there too.

## 5 SNMP

SNMP is off until `SNMP_USER` and `SNMP_PASSWORD` have a value. It uses version 3 with SHA-256 and AES, and only for reading.

```sh
snmpwalk -v3 -l authPriv -u USER -a SHA-256 -A PASSWORD -x AES -X PASSWORD screen.local
```

| Values | Table |
| --- | --- |
| Name, uptime, network | `SNMPv2-MIB`, `IF-MIB` |
| Processor load, memory, card | `UCD-SNMP-MIB`, `HOST-RESOURCES-MIB` |
| Temperature, low voltage, frames, decoder, TV, restarts | `NET-SNMP-EXTEND-MIB`, `nsExtendOutput1Line."temperature"` and more. `screenctl get` gives all the names. |

`SNMP_COMMUNITY` turns on version 2c for old monitoring tools. It sends its password as plain text.

## 6 What to look for in the first test

- How long the TV is black from power on to the first picture.
- If the white bar moves with no jumps, and if the edges of the picture are clean.
- `screenctl status`: the decoder must be `h264_v4l2m2m`. If it is `h264`, the hardware decoder did not start.
- `screenctl stats` for some minutes: the frames in a second (30 for the test picture), the skipped frames and the temperature.
- Any text on the TV, at the start, after a pull of the network cable, or after a pull of the power.
