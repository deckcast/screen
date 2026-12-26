#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Starts the card image in an emulator, and checks what a venue sees and what a technician can do.

The emulator is a general ARM computer and not a Raspberry Pi: the start time, the video hardware, the Wi-Fi, the
temperature and the hardware watchdog need a real board.

It needs qemu-system-aarch64, mtools, an SSH client, and snmpget. Usage: boot_test.py IMAGES_DIR [--keep DIR]
"""

import argparse
import contextlib
import json
import os
import pathlib
import shutil
import socket
import subprocess
import sys
import tempfile
import time

IMAGE = "deckcast-screen-pi3.img"
SNMP = {"user": "monitor", "password": "test-password-1"}
SETTINGS = f"NAME=test-screen\nSNMP_USER={SNMP['user']}\nSNMP_PASSWORD={SNMP['password']}\nTIME_SERVER=\n"
# The emulator is slow, so all waits are long. In seconds.
START_LIMIT = 180
# The color bars of the test video: the place from 0 to 1, and if the color has red, green and blue.
BARS = {0.28: (True, True, False), 0.39: (False, True, True), 0.50: (False, True, False), 0.60: (True, False, True),
        0.71: (True, False, False), 0.82: (False, False, True)}


def run(*command, check=True, **options):
    """Runs a program and gives its output as text."""
    result = subprocess.run([str(c) for c in command], capture_output=True, text=True, **options)
    if check and result.returncode != 0:
        raise AssertionError(f"{' '.join(map(str, command))} failed: {result.stdout}{result.stderr}")
    return result.stdout


def free_port(kind):
    """Gives a port of this computer that no program uses."""
    with socket.socket(socket.AF_INET, kind) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def wait_until(what, condition, limit=START_LIMIT, step=0.5):
    """Calls a function until it gives a value that is true. Gives that value and the time that it took."""
    start = time.monotonic()
    while time.monotonic() - start < limit:
        value = condition()
        if value:
            return value, time.monotonic() - start
        time.sleep(step)
    raise AssertionError(f"After {limit} s: {what}")


class Picture:
    """A picture of the screen, from the PPM file of the emulator."""

    def __init__(self, file):
        data = file.read_bytes()
        # P6, the size, and the largest value, each on a line of its own.
        head, size, largest, self.pixels = data.split(b"\n", 3)
        assert head == b"P6" and largest == b"255", "The picture has a different format"
        self.width, self.height = map(int, size.split())

    def at(self, x, y):
        """Gives the color at a place, with x and y from 0 to 1."""
        at = (int(y * (self.height - 1)) * self.width + int(x * (self.width - 1))) * 3
        return tuple(self.pixels[at:at + 3])

    def dark(self, left, top, right, bottom):
        """Tells if all pixels of a box are black. The decoder can make black a little brighter."""
        row = self.width * 3
        return right <= left or all(max(self.pixels[y * row + left * 3:y * row + right * 3]) <= 8
                                    for y in range(top, bottom))

    def dark_around(self, left, top, right, bottom):
        """Tells if all pixels outside a box are black."""
        return (self.dark(0, 0, self.width, top) and self.dark(0, bottom, self.width, self.height) and
                self.dark(0, top, left, bottom) and self.dark(right, top, self.width, bottom))

    def black(self):
        """Tells if the TV is black. Without a signal, the emulator draws its own note in the middle."""
        x, y = self.width // 2, self.height // 2
        return self.dark_around(x - 160, y - 24, x + 160, y + 24)

    def kind(self):
        """Gives "black", "video", "message", or "other" for all that must not be on the screen."""
        if self.black():
            return "black"
        # The six color bars of the test video. The parts that move can cover some of them.
        found = [tuple(value > 120 for value in self.at(x, 0.3)) for x in BARS]
        if sum(color == bar for color, bar in zip(found, BARS.values())) >= 3:
            return "video"
        # The lyrics can show a moment before the first frame of the video. All around their window is black.
        if self.dark_around(int(self.width * 0.62), int(self.height * 0.70), self.width, self.height):
            return "black"
        # The message has the dark background of the theme in the corners.
        corners = {self.at(x, y) for x in (0.01, 0.99) for y in (0.01, 0.99)}
        return "message" if len(corners) == 1 and max(corners.pop()) < 40 else "other"


class Machine:
    """The emulator with the card image."""

    def __init__(self, images, folder):
        self.images, self.folder = images, folder
        self.disk = folder / "card.img"
        self.key = folder / "key"
        self.ssh_port, self.snmp_port = free_port(socket.SOCK_STREAM), free_port(socket.SOCK_DGRAM)
        self.process = self.qmp = None

    def prepare(self):
        """Copies the image to a larger card, and writes the settings and the SSH key as a user does."""
        shutil.copyfile(self.images / IMAGE, self.disk)
        os.truncate(self.disk, 1 << 30)
        for old in (self.key, self.key.with_suffix(".pub"), self.folder / "known_hosts"):
            old.unlink(missing_ok=True)
        run("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", self.key)
        self.write_settings(SETTINGS)
        self.copy_to_card(self.key.with_suffix(".pub"), "ssh-keys.txt")

    def copy_to_card(self, file, name):
        """Copies a file to the first partition. The machine must be off."""
        # The partition table is at byte 446 of the card, and the first sector of a partition is 8 bytes into its entry.
        with self.disk.open("rb") as card:
            card.seek(446 + 8)
            offset = int.from_bytes(card.read(4), "little") * 512
        run("mcopy", "-o", "-i", f"{self.disk}@@{offset}", file, f"::{name}")

    def write_settings(self, text):
        """Replaces screen.conf. The machine must be off."""
        file = self.folder / "screen.conf"
        file.write_text(text)
        self.copy_to_card(file, "screen.conf")

    def start(self):
        """Turns the power on."""
        control = self.folder / "qmp"
        control.unlink(missing_ok=True)
        self.process = subprocess.Popen([
            "qemu-system-aarch64", "-machine", "virt", "-cpu", "cortex-a53", "-smp", "4", "-m", "1024",
            "-kernel", self.images / "Image.gz",
            "-append", "root=/dev/vda2 rootfstype=squashfs ro rootwait console=ttyAMA0 quiet loglevel=4 panic=1",
            "-drive", f"file={self.disk},format=raw,if=none,id=card", "-device", "virtio-blk-pci,drive=card",
            "-netdev", f"user,id=net,hostfwd=tcp:127.0.0.1:{self.ssh_port}-:22,"
                       f"hostfwd=udp:127.0.0.1:{self.snmp_port}-:161",
            "-device", "virtio-net-pci,netdev=net", "-device", "virtio-gpu-pci,xres=1920,yres=1080",
            "-display", "none", "-serial", f"file:{self.folder}/serial.log", "-qmp", f"unix:{control},server,nowait",
        ])
        wait_until("the emulator does not start", control.exists, 10, 0.1)
        self.qmp = socket.socket(socket.AF_UNIX)
        self.qmp.connect(str(control))
        self.lines = self.qmp.makefile("r")
        self.lines.readline()
        self.command("qmp_capabilities")

    def command(self, name, **arguments):
        """Sends a command to the emulator, and gives the answer. It ignores the events."""
        self.qmp.sendall(json.dumps({"execute": name, "arguments": arguments}).encode() + b"\n")
        while True:
            answer = json.loads(self.lines.readline())
            if "error" in answer:
                raise AssertionError(f"{name}: {answer['error']}")
            if "return" in answer:
                return answer["return"]

    def stop(self):
        """Cuts the power."""
        if self.process:
            self.process.kill()
            self.process.wait()
            self.process = None

    def picture(self, name="screen"):
        """Gives the picture on the screen now."""
        file = self.folder / f"{name}.ppm"
        self.command("screendump", filename=str(file))
        return Picture(file)

    def ssh(self, command, check=True):
        """Runs a command on the screen."""
        return run("ssh", "-i", self.key, "-p", self.ssh_port, "-o", "StrictHostKeyChecking=accept-new", "-o",
                   f"UserKnownHostsFile={self.folder}/known_hosts", "-o", "BatchMode=yes", "-o", "ConnectTimeout=20",
                   "-o", "LogLevel=ERROR", "root@127.0.0.1", command, check=check, timeout=120)

    def snmp(self, oid):
        """Reads one value with SNMP version 3."""
        return run("snmpget", "-v3", "-l", "authPriv", "-u", SNMP["user"], "-a", "SHA-256", "-A", SNMP["password"],
                   "-x", "AES", "-X", SNMP["password"], "-t", "5", "-r", "2", "-Oqv",
                   f"udp:127.0.0.1:{self.snmp_port}", oid, check=False).strip()

    def wait_for_kind(self, kind, limit=START_LIMIT):
        """Looks at the screen until it has a kind of picture. All pictures before it must be black."""
        def look():
            now = self.picture().kind()
            if now not in (kind, "black"):
                shutil.copyfile(self.folder / "screen.ppm", self.folder / "wrong.ppm")
                raise AssertionError(f"The screen has a wrong picture ({now}): {self.folder}/wrong.ppm")
            return now == kind
        return wait_until(f"the screen does not show the {kind}", look, limit, 0.2)[1]

    def wait_for_ssh(self):
        """Waits until a technician can log in."""
        wait_until("SSH does not answer", lambda: "ready" in self.ssh("echo ready", check=False), step=2)


def check_first_start(machine):
    """The first start shows the test video, with no text before it."""
    print(f"  picture after {machine.wait_for_kind('video'):.0f} s in the emulator")
    machine.wait_for_ssh()


def check_technician(machine):
    """The shell, the editor and the values work over SSH."""
    assert machine.ssh("echo $BASH_VERSION").startswith("5."), "bash is not the shell"
    assert "BusyBox" in machine.ssh("busybox | head -1")
    nano = machine.ssh("nano --version")
    assert "--disable-color" not in nano and "--enable-tiny" not in nano, nano
    assert machine.ssh("ls /usr/share/nano/screen.nanorc /usr/share/nano/sh.nanorc")
    status = machine.ssh("screenctl status")
    print("  " + status.replace("\n", "\n  ").rstrip())
    assert "Program        none" in status, status
    machine.ssh("for i in $(seq 30); do [[ -s /data/control/program.json ]] && exit; sleep 1; done; exit 1")
    assert "test-screen" in status and "playing, 1920x1080" in status and "yes, 1920x1080@" in status, status
    size = int(machine.ssh("df -m /data | tail -1 | awk '{ print $2 }'"))
    assert size > 400, f"The data partition did not grow: {size} MB"
    assert "Read-only" in machine.ssh("touch /usr/x 2>&1", check=False), "The system partition is not read-only"
    wait_until("there is no history", lambda: len(machine.ssh("screenctl history").splitlines()) > 1, 30, 2)
    refused = run("ssh", "-p", machine.ssh_port, "-o", "PubkeyAuthentication=no", "-o", "StrictHostKeyChecking=no",
                  "-o", f"UserKnownHostsFile={machine.folder}/other_hosts", "-o", "BatchMode=yes", "root@127.0.0.1",
                  "true", check=False, stdin=subprocess.DEVNULL)
    assert refused == ""


def check_snmp(machine):
    """SNMP version 3 gives the load, the name and our own values."""
    name, _ = wait_until("SNMP does not answer", lambda: machine.snmp("1.3.6.1.2.1.1.5.0"), 60, 2)
    assert "test-screen" in name, name
    assert machine.snmp("1.3.6.1.4.1.2021.10.1.3.1"), "The load is missing"
    # NET-SNMP-EXTEND-MIB::nsExtendOutput1Line."video": the length of the name, and then its letters.
    video = machine.snmp("1.3.6.1.4.1.8072.1.3.2.3.1.1.5." + ".".join(str(ord(c)) for c in "video"))
    assert "playing" in video, video


def check_player_crash(machine):
    """A player that stops or hangs starts again. The screen shows only black or the video."""
    for signal, limit in (("KILL", 60), ("STOP", 90)):
        before = int(machine.ssh("screenctl get player-restarts"))
        machine.ssh(f"pkill -{signal} -x deckcast-screen")
        _, seconds = wait_until(f"the player does not start again after {signal}",
                                lambda: int(machine.ssh("screenctl get player-restarts")) > before, limit, 1)
        machine.wait_for_kind("video", 90)
        print(f"  new player {seconds:.0f} s after the signal {signal}")


def check_kernel_panic(machine):
    """A kernel panic starts the system again, with no text on the screen. The SSH key of the screen stays the same."""
    boot = machine.ssh("cat /proc/sys/kernel/random/boot_id")
    with contextlib.suppress(subprocess.TimeoutExpired):
        machine.ssh("sync; (sleep 1; echo c >/proc/sysrq-trigger) >/dev/null 2>&1 &", check=False)
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        kind = machine.picture().kind()
        assert kind in ("video", "black"), f"The screen has a wrong picture after the panic: {kind}"
        time.sleep(0.2)
    machine.wait_for_kind("video")
    machine.wait_for_ssh()
    assert machine.ssh("cat /proc/sys/kernel/random/boot_id") != boot, "The system did not start again"


def check_power_cuts(machine):
    """Power cuts at different times do not damage the system."""
    for seconds in (3, 8, 15):
        machine.command("system_reset")
        time.sleep(seconds)
    machine.command("system_reset")
    machine.wait_for_kind("video")
    machine.wait_for_ssh()


def check_bad_settings(machine):
    """Settings that are not correct give the message and not a black screen, and SSH works."""
    machine.stop()
    machine.write_settings(SETTINGS + "VIDEO=no.mp4\nLYRICS=no.lrc\nLAYOUT=round\nCOLOR=red\n")
    machine.start()
    machine.wait_for_kind("message")
    machine.wait_for_ssh()
    status = machine.ssh("screenctl status")
    assert "LAYOUT" in status and "COLOR" in status, status


CHECKS = [check_first_start, check_technician, check_snmp, check_player_crash, check_kernel_panic, check_power_cuts,
          check_bad_settings]


def main():
    """Runs all the checks in order. The first failure stops the test."""
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("images", type=pathlib.Path, help="the folder with the image and Image.gz")
    parser.add_argument("--keep", type=pathlib.Path, help="keep the pictures and the logs in this folder")
    arguments = parser.parse_args()
    folder = arguments.keep or pathlib.Path(tempfile.mkdtemp(prefix="screen-boot-"))
    folder.mkdir(parents=True, exist_ok=True)
    machine = Machine(arguments.images.resolve(), folder.resolve())
    try:
        machine.prepare()
        machine.start()
        for check in CHECKS:
            print(f"{check.__name__}: {check.__doc__.splitlines()[0]}", flush=True)
            check(machine)
    except (AssertionError, subprocess.TimeoutExpired) as error:
        print(f"FAILED: {error}")
        return 1
    finally:
        machine.stop()
        if not arguments.keep:
            shutil.rmtree(folder, ignore_errors=True)
    print("All checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
