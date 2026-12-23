#!/bin/bash
# Makes linux.config, the kernel settings of the screen, from the settings of Raspberry Pi.
# It removes all the modules, and then applies linux.fragment. Use it after a change of the kernel version.
#
# Usage: linux-config.sh KERNEL_SOURCE_DIR
# A cross compiler must be in CROSS_COMPILE, for example aarch64-linux-gnu-.
set -euo pipefail

source_dir=$1
here=$(cd "$(dirname "$0")" && pwd)
export ARCH=arm64 CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}

cd "$source_dir"
make -s bcm2711_defconfig
sed -i 's/^\(CONFIG_[A-Z0-9_a-z]*\)=m$/# \1 is not set/' .config
scripts/kconfig/merge_config.sh -m .config "$here/linux.fragment" >/dev/null
make -s olddefconfig

# A setting that Kconfig refused has a missing dependency. Tell it here, and not on the board.
bad=0
while read -r line; do
    case $line in
        CONFIG_*) grep -qxF "$line" .config || { echo "not applied: $line"; bad=1; } ;;
        "# CONFIG_"*" is not set")
            name=${line#\# }; name=${name% is not set}
            if grep -q "^$name=" .config; then echo "still on: $name"; bad=1; fi ;;
    esac
done <"$here/linux.fragment"
[ "$bad" = 0 ] || exit 1

make -s savedefconfig
{ echo "# Made by linux-config.sh. Change linux.fragment, and not this file."; cat defconfig; } >"$here/linux.config"
echo "drivers in the kernel: $(grep -c '=y$' .config), modules: $(grep -c '=m$' .config)"
