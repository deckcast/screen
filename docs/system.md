# The system of the device

The device runs a small Linux system that is made with [Buildroot](https://buildroot.org). All its files are in `system/`.

## 1 Build the image

```sh
system/build.sh pi3
```

The image is `build/system-pi3/images/deckcast-screen-pi3.img`. A first build makes the compiler tools, the kernel and all the packages, so it takes much longer than the builds after it. The script gets a fixed version of Buildroot and checks its hash. The downloads and the compiler cache stay in `~/.cache/deckcast-screen`.

| Path | Contents |
| --- | --- |
| `configs/` | The Buildroot settings of each board |
| `package/deckcast-screen/` | The Buildroot package of the player. It builds this repository. |
| `board/overlay/` | The start scripts, `screenctl`, and the settings of the tools |
| `board/boot/` | The files that the user sees on the card |
| `board/pi/` | The settings of the Raspberry Pi firmware and kernel, and the partitions |
| `test/` | The tests of the settings and of the image |

`board/pi/linux.config` is made from the kernel settings of Raspberry Pi. `linux-config.sh` removes all the modules, and applies `linux.fragment`. To change the kernel, change `linux.fragment` and start the script again.

## 2 The card

| Partition | Format | Contents |
| --- | --- | --- |
| 1 `SCREEN` | FAT, 256 MB | The firmware, the kernel, the settings and small videos. It is read-only while the system runs. |
| 2 | squashfs | The system. Nothing can write to it. |
| 3 `data` | ext4 | Videos, the pairing with the program, the files that the program sent, the SSH key of the screen, and the logs of crashes. The first start makes it as large as the card. |

The log and the statistics are in memory, so the player does not write to the card during normal work.

## 3 The start

1. The firmware of the board loads the kernel. The rainbow picture is off.
2. The kernel starts with all the necessary drivers inside. There is no initramfs.
3. BusyBox init starts `early`, which mounts the file systems and the settings.
4. The player starts.
5. The player shows a black picture until the data partition is ready, if it has no video of its own. The pairing with the program is on that partition.
6. All other parts wait for the first picture: the network, SSH, SNMP, the time and the statistics.

## 4 No text on the TV

- The kernel has no text console (`CONFIG_VT`), no frame buffer console, no logo and no panic screen (`CONFIG_DRM_PANIC`). Thus there is no code that can draw text.
- The console of the system is `ttynull`. The messages go to the log in memory.
- The player is the only program that uses the display.

## 5 Failures

| Failure | Result |
| --- | --- |
| The stream stops | The last picture for 2 seconds, then the backup video or a message. The player connects again. |
| The program or the network stops | The last layout stays. The player connects again, also when the program has a new address. |
| The player stops | A black screen, and a new player in about 1 second |
| The player hangs | `run` stops it after 15 seconds with no new status, and starts a new one |
| The player fails three times in a row, because of a bad setting | It starts without the settings and shows a message. SSH works. |
| Kernel panic, or a task that hangs for 60 seconds | The system starts again after 1 second. The kernel log stays in memory, and `screenctl crash` shows it. |
| The system hangs | The hardware watchdog starts it again after 15 seconds |
| Power cut | A normal start. The data partition has a journal, and the start checks it. |
| The data partition is damaged | Memory takes its place until the next start |

## 6 Tests

`test/settings_test.sh` tests how the system reads the settings. `test/boot_test.py` starts the image in QEMU and checks these items:

- Each picture during the start is black or the video.
- bash, nano with colors, `screenctl` and SNMP work over the network.
- A player that is killed or stopped starts again.
- A kernel panic and power cuts lead to a normal start, with no text on the screen.
- Bad settings show the message, and SSH works.

```sh
python3 system/test/boot_test.py build/system-pi3/images
```

The display of QEMU has one plane, so there the processor mixes the layers. The virtual display driver of Linux (`vkms`, kernel 6.18) tested the YUV and RGB planes with a video of 1024x576: 30 frames a second, and no frame that the processor mixed. That driver cannot scale.

QEMU is not a Raspberry Pi. It cannot test the start time, the hardware decoder, the scaler of the display, Wi-Fi, the temperature, the hardware watchdog and the log after a panic. These tests need the board.
