#!/bin/bash
# Builds the card image of a board.
#
# Usage: system/build.sh BOARD [OUTPUT_DIR] [MAKE_ARGUMENTS]
#   BOARD       pi3
#   OUTPUT_DIR  The folder for the build. The default is build/system-BOARD.
#
# Buildroot keeps its downloads in BR2_DL_DIR and its compiler cache in BR2_CCACHE_DIR. The defaults are
# ~/.cache/deckcast-screen/dl and ~/.cache/deckcast-screen/ccache. The finished image is in OUTPUT_DIR/images.
set -euo pipefail

BUILDROOT_VERSION=2026.02.3
BUILDROOT_SHA256=5a59e7501b0b4ec52c41f4bfa79412320e0b37eae5f719605a258e8d0c6fc7fb

system=$(cd "$(dirname "$0")" && pwd)
board=${1:?The board, for example pi3}
output=$(realpath -m "${2:-$system/../build/system-$board}")
shift $(($# < 2 ? $# : 2))

export BR2_DL_DIR=${BR2_DL_DIR:-$HOME/.cache/deckcast-screen/dl}
export BR2_CCACHE_DIR=${BR2_CCACHE_DIR:-$HOME/.cache/deckcast-screen/ccache}
# Some packages refuse to build for the root user of a container.
export FORCE_UNSAFE_CONFIGURE=1

archive=$BR2_DL_DIR/buildroot-$BUILDROOT_VERSION.tar.xz
source=$output/buildroot-$BUILDROOT_VERSION
mkdir -p "$BR2_DL_DIR" "$output"
if [[ ! -f $archive ]]; then
    curl -fsSL --retry 5 -o "$archive.part" "https://buildroot.org/downloads/${archive##*/}"
    mv "$archive.part" "$archive"
fi
echo "$BUILDROOT_SHA256  $archive" | sha256sum --check --quiet
[[ -d $source ]] || tar -C "$output" -xf "$archive"

make -C "$source" O="$output" BR2_EXTERNAL="$system" "deckcast_screen_${board}_defconfig"
# The player is this repository, so Buildroot does not see its changes on its own.
if [[ -d $output/build/deckcast-screen ]]; then
    make -C "$output" deckcast-screen-rebuild
fi
make -C "$output" "$@"
echo "The image is $output/images/deckcast-screen-$board.img"
