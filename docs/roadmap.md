# Roadmap

| Step | Contents | State |
| --- | --- | --- |
| 1 | Measure video decode, start time and temperature on real boards. The first test board is a Raspberry Pi 3. | The image for the test is ready |
| 2 | The player in a window: streams, lyrics, CD+G and layouts | This version |
| 3 | The system for the device: a small Linux with a fast start, no messages on the screen, a restart after each failure, SSH and SNMP | First image for the Raspberry Pi 3. It ran only in an emulator |
| 4 | Pairing and control from the DeckCast programs | The first pages are in Floor and Vox. Not tested on a real board |
| 5 | The same time on all screens, and the delay of the sound in the room | Not started |
| 6 | Signed updates | Not started |

Open points of step 4:

- The song that plays in Vox or Floor on the screens. The programs have no player yet.
- A test with a real board and a real venue network.
- A search on IPv6 networks.

Open points of step 3:

- The numbers of the real board: the start time, the frames with the hardware decoder, and the temperature.
- Video from the decoder to the display with no copy.
- The decoder as a process of its own, with no other rights.
- Two copies of the system on the card. They come with the signed updates.
- Our own table for SNMP. It needs a number from IANA. Until then, the values are in the "extend" table of net-snmp.
- The statistics box on the TV.

Open points of step 2:

- SRT streams. They need the stream library of core.
- An app icon for Screen. The program uses the icon of the suite.
