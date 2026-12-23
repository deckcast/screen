#!/bin/bash
# Changes the system before Buildroot packs it. $1 is the folder of the system.
set -euo pipefail
target=${1:?The folder of the system}
repo=$(cd "$(dirname "$0")/../.." && pwd)

# inittab starts all programs, so the start scripts of the packages are not used.
rm -rf "${target:?}/etc/init.d"
mkdir -p "$target"/{boot,data}

# bash is the shell of the user. The start scripts of BusyBox stay with sh.
sed -i 's|^\(root:.*:\)/bin/[a-z]*sh$|\1/bin/bash|' "$target/etc/passwd"
grep -q '^root:.*:/bin/bash$' "$target/etc/passwd"
grep -qsx /bin/bash "$target/etc/shells" || echo /bin/bash >>"$target/etc/shells"

# The key of the screen for SSH stays on the data partition.
rm -rf "${target:?}/etc/dropbear"
ln -s /data/ssh "$target/etc/dropbear"

git -C "$repo" -c safe.directory='*' describe --always --dirty --tags >"$target/etc/screen-version" 2>/dev/null ||
    echo unknown >"$target/etc/screen-version"

# A program that is missing would show only when a screen needs it, so look for all of them here.
for program in awk cmp cut deckcast-screen dropbear e2fsck find flock hexdump ip klogd logger logread mdnsd modprobe \
    nano ntpd partx pkill resize2fs sfdisk snmpd sync syslogd udhcpc watchdog wpa_supplicant xargs; do
    for folder in bin sbin usr/bin usr/sbin; do
        [[ -e $target/$folder/$program || -L $target/$folder/$program ]] && continue 2
    done
    echo "post-build: the program $program is missing" >&2
    exit 1
done
