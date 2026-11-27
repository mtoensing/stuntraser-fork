#!/bin/bash
XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
for controlfolder in /opt/system/Tools/PortMaster /opt/tools/PortMaster "$XDG_DATA_HOME/PortMaster" /userdata/system/.local/share/PortMaster /roms/ports/PortMaster; do
  [ -f "$controlfolder/control.txt" ] && break
done
[ -f "$controlfolder/control.txt" ] || { echo "PortMaster control.txt missing"; exit 1; }
source "$controlfolder/control.txt"
[ -f "$controlfolder/mod_${CFW_NAME}.txt" ] && source "$controlfolder/mod_${CFW_NAME}.txt"
get_controls
GAMEDIR="/$directory/ports/stuntraser"
cd "$GAMEDIR" || exit 1
exec > >(tee "$GAMEDIR/log.txt") 2>&1
if [ -S /var/run/pipewire-0 ]; then
  export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/var/run}"
fi
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
export PORT_RESDIR="$GAMEDIR" PORT_SAVEDIR="$GAMEDIR/save"
export STUNTRASER_SWAP_INTERVAL="${STUNTRASER_SWAP_INTERVAL:-0}"
export STUNTRASER_INTERNAL="${STUNTRASER_INTERNAL:-320x240}"
if [ ! -f cart.dat ]; then
  for rom in *.[sS][fFmM][cC]; do
    [ -f "$rom" ] || continue
    python3 extract_assets.py "$rom" . && break
  done
fi
if [ ! -f cart.dat ]; then
  echo 'Place your Stunt Race FX (USA) (Rev 1) .sfc ROM in ports/stuntraser.'
  pm_finish
  exit 1
fi
BIN="$GAMEDIR/stuntraser.${DEVICE_ARCH}"
$ESUDO chmod +x "$BIN"
$GPTOKEYB "stuntraser.${DEVICE_ARCH}" &
pm_platform_helper "$BIN"
CPU_GOV=/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
OLD_CPU_GOV="$(cat "$CPU_GOV" 2>/dev/null)"
restore_cpu() { [ -n "$OLD_CPU_GOV" ] && echo "$OLD_CPU_GOV" > "$CPU_GOV"; }
trap restore_cpu EXIT
[ -w "$CPU_GOV" ] && echo performance > "$CPU_GOV"
"$BIN" "$@"
pm_finish
