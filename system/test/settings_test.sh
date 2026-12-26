#!/bin/bash
# Tests how the screen reads its settings. It needs only bash, so it runs on each computer.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
# shellcheck source=system/board/overlay/usr/lib/screen/common.sh
source "$here/../board/overlay/usr/lib/screen/common.sh"
failures=0
file=$(mktemp)
trap 'rm -f "$file"' EXIT

# Usage: expect NAME VALUE. Compares a setting.
expect() {
    if [[ ${SETTINGS[$1]} != "$2" ]]; then
        echo "FAILED: $1 is \"${SETTINGS[$1]}\", and not \"$2\""
        ((++failures))
    fi
}

# Usage: expect_text TEXT PART. Looks for a part of a text.
expect_text() { [[ $1 == *"$2"* ]] || { echo "FAILED: \"$2\" is not in \"$1\""; ((++failures)); }; }

# The file that comes with the image has no problems.
problems=$(load_settings "$here/../board/boot/screen.conf") || { echo "FAILED: $problems"; ((++failures)); }

# Notes, spaces, the line ends of Windows, and a last line with no end.
# shellcheck disable=SC2016
printf '# note\r\n\r\n NAME = bar-2 \r\nPROGRAM=https://192.168.1.20:8650\r\nVIDEO=my video = 1.mp4\r\nWIFI_PASSWORD=$(reboot) "x"' >"$file"
load_settings "$file" || ((++failures))
expect NAME bar-2
expect PROGRAM https://192.168.1.20:8650
expect VIDEO 'my video = 1.mp4'
# shellcheck disable=SC2016
expect WIFI_PASSWORD '$(reboot) "x"'

# Each bad line gives a text, and the setting keeps a correct value.
printf 'NAME=a b\nLAYOUT=round\nWINDOW_WIDTH=99\nSNMP_PASSWORD=short\nPROGRAM=http://a\nCOLOR=red\nhello\nTIME_SERVER=x;y\n' >"$file"
if load_settings "$file" >/dev/null; then
    echo 'FAILED: the bad settings gave no error'
    ((++failures))
fi
problems=$(load_settings "$file")
for part in NAME LAYOUT WINDOW_WIDTH SNMP_PASSWORD COLOR 'line 7' PROGRAM TIME_SERVER; do expect_text "$problems" "$part"; done
expect NAME screen
expect LAYOUT lyrics-window
expect WINDOW_WIDTH 35
expect SNMP_PASSWORD ''
expect PROGRAM ''
expect TIME_SERVER pool.ntp.org

# Streams and full paths stay as they are.
[[ $(find_input udp://239.1.1.1:5000) == udp://239.1.1.1:5000 && $(find_input /a/b.mp4) == /a/b.mp4 ]] || ((++failures))

((failures == 0)) && echo 'All settings tests passed'
exit $((failures > 0))
