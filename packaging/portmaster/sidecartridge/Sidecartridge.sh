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
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

# Sound and MIDI devices the firmware sees, for the hardware test log.
echo "firmware: $CFW_NAME $CFW_VERSION, cpu $DEVICE_CPU, display ${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}"
cat /proc/asound/cards /proc/asound/devices 2>&1
ls -l /dev/snd 2>&1

$ESUDO chmod +x "$GAMEDIR/$BINARY"
$GPTOKEYB2 "$BINARY" &
pm_platform_helper "$GAMEDIR/$BINARY"
./$BINARY --fullscreen --no-keyboard --size "${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}" \
  --log-input "$GAMEDIR/conf/input-log.csv"

pm_finish
