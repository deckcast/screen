#!/bin/bash
# Puts the start files, the settings and the system into one card image. Buildroot starts it after the file systems.
set -euo pipefail

board=$(cd "$(dirname "$0")" && pwd)
root=$(mktemp -d)
work=$(mktemp -d)
trap 'rm -rf "${root:?}" "${work:?}"' EXIT
firmware=$BINARIES_DIR/rpi-firmware

mkdir -p "$root/overlays" "$root/videos"
cp "$firmware"/{bootcode.bin,start.elf,fixup.dat,config.txt,cmdline.txt} "$root"
cp "$firmware"/overlays/{vc4-kms-v3d,ramoops}.dtbo "$root/overlays"
cp "$BINARIES_DIR"/*.dtb "$BINARIES_DIR/Image.gz" "$root"
cp -r "$board"/../boot/. "$root"
# The line ends of Windows, so that each text editor can show the files.
sed -i 's/\r*$/\r/' "$root"/screen.conf "$root"/README.txt "$root"/ssh-keys.txt

genimage --rootpath "$root" --tmppath "$work/tmp" --inputpath "$BINARIES_DIR" --outputpath "$BINARIES_DIR" \
    --config "$board/genimage.cfg"
