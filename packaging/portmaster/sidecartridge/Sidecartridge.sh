#!/bin/bash

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR="/$directory/ports/sidecartridge"
BINARY="sidecartridge.${DEVICE_ARCH}"

cd "$GAMEDIR" || exit 1
mkdir -p "$GAMEDIR/conf"
# The log outlives a signal to the whole group, so that the last lines get in.
> "$GAMEDIR/log.txt" && exec > >(trap '' TERM INT HUP; exec tee "$GAMEDIR/log.txt") 2>&1

export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

# Sound and MIDI devices the firmware sees, for the hardware test log.
echo "firmware: $CFW_NAME $CFW_VERSION, cpu $DEVICE_CPU, display ${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}"
cat /proc/asound/cards /proc/asound/devices 2>&1
ls -l /dev/snd 2>&1

# The app may move the sound server's default output (USB audio). Remember where it
# was, and put it back afterwards even if the app was stopped from outside.
sc_pactl() { XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/var/run}" LANG=C pactl "$@"; }
HOME_SINK="$(sc_pactl get-default-sink 2>/dev/null)"
echo "route: default output at launch: ${HOME_SINK:-unknown}"

# Full speed while the app runs. The sound is made in short bursts, and the firmware's setting may
# slow the processor down between them, so that a burst comes too late. Every group of cores (policy)
# gets its own setting back afterwards. full_speed = 0 in the config file leaves them alone.
SC_CPUFREQ="${SC_CPUFREQ:-/sys/devices/system/cpu/cpufreq}" # another folder only in the test
SPEED_CHANGED=()                                            # "folder governor" of what was changed

# full_speed from the file the app reads, by the app's rules: # starts a comment, the last good line counts.
sc_full_speed() {
  local file=conf/sidecartridge.cfg line key val on=1
  [ -r "$file" ] || file=sidecartridge.cfg
  [ -r "$file" ] || { echo 1; return; }
  while IFS= read -r line || [ -n "$line" ]; do
    line="${line%%#*}"
    key="${line%%=*}"; key="${key//[[:space:]]/}"
    [ "$key" = full_speed ] || continue
    val="${line#*=}"; val="${val//[[:space:]]/}"
    case "$val" in
      0|no|false|off) on=0 ;;
      1|yes|true|on)  on=1 ;;
    esac
  done < "$file"
  echo "$on"
}

sc_governor() { cat "$1/scaling_governor" 2>/dev/null; }
sc_set_governor() { echo "$2" | $ESUDO tee "$1/scaling_governor" >/dev/null 2>&1; }
sc_mhz() {
  local khz
  khz="$(cat "$1/scaling_cur_freq" 2>/dev/null)"
  case "$khz" in ''|*[!0-9]*) echo "speed not known" ;; *) echo "$((khz / 1000)) MHz" ;; esac
}

sc_speed_up() {
  local dir name was now
  if [ "$(sc_full_speed)" = 0 ]; then
    echo "speed: full_speed is off in the config file, the processor is left alone"
    return
  fi
  for dir in "$SC_CPUFREQ"/policy*; do
    name="${dir##*/}"
    was="$(sc_governor "$dir")"
    if [ -z "$was" ]; then
      echo "speed: no processor setting to read in $SC_CPUFREQ, going on without"
    elif [ "$was" = performance ]; then
      echo "speed: $name is at performance already ($(sc_mhz "$dir")), left alone"
    elif ! grep -qw performance "$dir/scaling_available_governors" 2>/dev/null; then
      echo "speed: $name stays at $was, performance is not offered"
    else
      SPEED_CHANGED+=("$dir $was") # before the change, so that no signal falls in between
      sc_set_governor "$dir" performance
      now="$(sc_governor "$dir")"
      if [ "$now" = performance ]; then
        echo "speed: $name was $was, is performance while the app runs ($(sc_mhz "$dir"))"
      else
        unset "SPEED_CHANGED[$((${#SPEED_CHANGED[@]} - 1))]"
        echo "speed: $name stays at ${now:-$was}, the change was refused"
      fi
    fi
  done
}

sc_speed_back() {
  local entry dir name was found now
  for entry in "${SPEED_CHANGED[@]}"; do
    dir="${entry% *}"; was="${entry##* }"; name="${dir##*/}"
    found="$(sc_governor "$dir")"
    sc_set_governor "$dir" "$was"
    now="$(sc_governor "$dir")"
    [ "$found" = performance ] || echo "speed: $name was changed to ${found:-nothing} by something else meanwhile"
    if [ "$now" = "$was" ]; then
      echo "speed: $name restored to $was ($(sc_mhz "$dir"))"
    else
      echo "speed: $name could not be restored to $was, it is ${now:-not readable}"
    fi
  done
  SPEED_CHANGED=()
}

# Asked to stop: the setting goes back first, in case the script is killed next, then the app is told.
# There is no EXIT trap on purpose: the launcher has one of its own, and ours would replace it.
APP_PID=
sc_stop() {
  sc_speed_back
  [ -n "$APP_PID" ] || exit 143
  kill -TERM "$APP_PID" 2>/dev/null
}

$ESUDO chmod +x "$GAMEDIR/$BINARY"
$GPTOKEYB2 "$BINARY" &
pm_platform_helper "$GAMEDIR/$BINARY"

trap sc_stop TERM INT HUP
sc_speed_up
# In the background, because the shell answers a signal only while it waits, not while a program runs.
./$BINARY --fullscreen --no-keyboard --size "${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}" \
  --log-input "$GAMEDIR/conf/input-log.csv" <&0 &
APP_PID=$!
wait "$APP_PID"
while kill -0 "$APP_PID" 2>/dev/null; do wait "$APP_PID"; done # a signal ends a wait early
sc_speed_back
trap - TERM INT HUP

# Only if that output still exists: one that was unplugged is left to the sound server.
if [ -n "$HOME_SINK" ] && [ "$(sc_pactl get-default-sink 2>/dev/null)" != "$HOME_SINK" ] &&
   sc_pactl list short sinks 2>/dev/null | cut -f2 | grep -qxF "$HOME_SINK"; then
  sc_pactl set-default-sink "$HOME_SINK" && echo "route: default output restored to $HOME_SINK"
fi

pm_finish
