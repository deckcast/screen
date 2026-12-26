# Functions that the programs of the screen share. bash reads this file with "source".
# shellcheck shell=bash disable=SC2192

readonly RUN=/run/screen
readonly SETTINGS_FILE=${SETTINGS_FILE:-/boot/screen.conf}
readonly STATUS_FILE=$RUN/status

# The settings and their values when the file does not have them.
declare -A SETTINGS=(
    [NAME]=screen [PROGRAM]= [VIDEO]= [BACKUP]= [LYRICS]= [LAYOUT]=lyrics-window [CORNER]=bottom-right [WINDOW_WIDTH]=35
    [WIFI_NAME]= [WIFI_PASSWORD]= [WIFI_COUNTRY]= [SNMP_USER]= [SNMP_PASSWORD]= [SNMP_COMMUNITY]=
    [TIME_SERVER]=pool.ntp.org
)

# Reads the settings file into SETTINGS. The file is not a script: only known names with a value count.
# Writes a line for each problem, and returns 1 when there is one.
# Usage: load_settings [FILE]
load_settings() {
    local file=${1:-$SETTINGS_FILE} line name value number=0 result=0
    while IFS= read -r line || [[ -n $line ]]; do
        ((++number))
        line=${line%$'\r'}
        [[ $line =~ ^[[:space:]]*(#.*)?$ ]] && continue
        if [[ ! $line =~ ^[[:space:]]*([A-Z_]+)[[:space:]]*=[[:space:]]*(.*)$ ]]; then
            echo "line $number is not NAME=value"
            result=1
            continue
        fi
        name=${BASH_REMATCH[1]} value=${BASH_REMATCH[2]}
        value=${value%"${value##*[![:space:]]}"}
        if [[ ! -v SETTINGS[$name] ]]; then
            echo "line $number: there is no setting with the name $name"
            result=1
            continue
        fi
        SETTINGS[$name]=$value
    done <"$file"
    check_settings || result=1
    return "$result"
}

# Replaces the value of a setting when it does not agree with a pattern, and writes a line for it.
# Usage: must_match NAME PATTERN DEFAULT
must_match() {
    [[ ${SETTINGS[$1]} =~ ^($2)$ ]] && return 0
    echo "$1: \"${SETTINGS[$1]}\" is not a correct value"
    SETTINGS[$1]=$3
    return 1
}

# Checks all the settings. Returns 1 when one is not correct.
check_settings() {
    local result=0
    must_match NAME '[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?' screen || result=1
    must_match PROGRAM '|https://[^[:space:]]+' '' || result=1
    must_match LAYOUT 'lyrics-window|video-window|lyrics-band|side-by-side' lyrics-window || result=1
    must_match CORNER '(top|bottom)-(left|right)' bottom-right || result=1
    must_match WINDOW_WIDTH '2[5-9]|[34][0-9]|50' 35 || result=1
    must_match WIFI_PASSWORD '|.{8,63}' '' || result=1
    must_match WIFI_COUNTRY '|[A-Z][A-Z]' '' || result=1
    must_match SNMP_USER '[A-Za-z0-9_-]*' '' || result=1
    must_match SNMP_PASSWORD '|[^[:space:]"\\]{8,}' '' || result=1
    must_match SNMP_COMMUNITY '[A-Za-z0-9_-]*' '' || result=1
    must_match TIME_SERVER '[A-Za-z0-9.:-]*' pool.ntp.org || result=1
    return "$result"
}

# Gives the full path of a file of the settings. It looks on the settings partition and then on the data partition.
# An address of a stream stays as it is.
# Usage: find_input VALUE
find_input() {
    local dir
    if [[ $1 != *://* && $1 != /* ]]; then
        for dir in /boot/videos /data/videos; do
            [[ -e $dir/$1 ]] && { echo "$dir/$1"; return; }
        done
    fi
    echo "$1"
}

# Gives one value of the status file of the player.
# Usage: player_value NAME
player_value() { sed -n "s/^$1=//p" "$STATUS_FILE" 2>/dev/null; }

# Gives the temperature of the chip in degrees Celsius with one decimal, or nothing.
temperature() { awk '{ printf "%.1f\n", $1 / 1000 }' /sys/class/thermal/thermal_zone0/temp 2>/dev/null; }

# Gives the warning bits of the board as a hexadecimal number: low voltage, and a slow processor because of heat.
throttled() { cat /sys/devices/platform/soc/soc:firmware/get_throttled 2>/dev/null || echo 0; }

# Gives the free memory in MB.
memory_free() { awk '/^MemAvailable/ { printf "%d\n", $2 / 1024 }' /proc/meminfo; }

# Gives the load of the last 1, 5 and 15 minutes.
load() { cut -d' ' -f1-3 /proc/loadavg; }

# Waits for the first picture, so that the other programs do not make the start slower. The longest wait is 15 s.
wait_for_picture() {
    local i
    for ((i = 0; i < 60; ++i)); do
        [[ $(player_value screen_frames) =~ ^[1-9] ]] && return
        sleep 0.25
    done
}

# Waits until the data partition is ready.
wait_for_data() { until [[ -e $RUN/data-ready ]]; do sleep 0.25; done; }

# Sends all that the script writes to the log, with a name. The log can start after the script.
# Usage: log_as NAME
log_as() {
    exec > >(
        until [[ -S /dev/log ]]; do sleep 0.1; done
        exec logger -t "$1"
    ) 2>&1
}

# Does nothing until the settings change. A program that stops would start again and again.
idle() { exec sleep infinity; }
