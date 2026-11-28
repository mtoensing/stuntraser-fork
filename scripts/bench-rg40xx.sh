#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TARGET="${RG40XX_USER:-root}@${RG40XX_HOST:-192.168.178.76}"
UPDATES="${1:-3600}"
SWAP="${STUNTRASER_SWAP_INTERVAL:-0}"
INTERNAL="${STUNTRASER_INTERNAL:-320x240}"
SHOTS="${STUNTRASER_SHOT_EVERY:-0}"
DISTANCE="${STUNTRASER_DRAW_DISTANCE:-8192}"
[[ "$UPDATES" =~ ^[0-9]+$ && "$SWAP" =~ ^[01]$ && "$INTERNAL" =~ ^[0-9]+x[0-9]+$ && "$SHOTS" =~ ^[0-9]+$ && "$DISTANCE" =~ ^[0-9]+$ ]] || exit 2
mkdir -p "$ROOT/.work/bench"
python3 "$ROOT/scripts/make-replay.py" "$ROOT/tools/stuntracefx/plays/speed_novice_4wd.sfx" > "$ROOT/.work/bench/novice.input"
scp "$ROOT/.work/bench/novice.input" "$TARGET:/userdata/roms/ports/stuntraser/novice.input"
ssh "$TARGET" "bash -s -- $UPDATES $SWAP $INTERNAL $SHOTS $DISTANCE" <<'REMOTE'
set -euo pipefail
es_pid="$(pidof emulationstation || true)"
cpu=/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor
old_cpu="$(cat "$cpu")"
resume=0
cleanup() {
  echo "$old_cpu" > "$cpu"
  if [ "$resume" = 1 ]; then kill -CONT "$es_pid" 2>/dev/null || true; fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
if [ -n "$es_pid" ] && ! ps -p "$es_pid" -o stat= | grep -q T; then
  kill -STOP "$es_pid"
  resume=1
fi
echo performance > "$cpu"
cd /userdata/roms/ports/stuntraser
mkdir -p bench-save
{
  uname -a
  printf 'internal=%s swap=%s screenshot_every=%s updates=%s draw_distance=%s\n' "$3" "$2" "$4" "$1" "$5"
  cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq
  cat /sys/devices/platform/gpu/devfreq/gpu/cur_freq
  cat /sys/class/thermal/thermal_zone0/temp
} > bench-hardware.txt
XDG_RUNTIME_DIR=/var/run PORT_RESDIR="$PWD" PORT_SAVEDIR="$PWD/bench-save" \
STUNTRASER_SWAP_INTERVAL="$2" STUNTRASER_INTERNAL="$3" STUNTRASER_DRAW_DISTANCE="$5" \
STUNTRASER_TIMINGS="$PWD/timings.csv" STUNTRASER_SHOT_EVERY="$4" \
STUNTRASER_SHOT="$PWD/last.ppm" SRFX_PROFILE=1 \
timeout "$(( $1 / 60 + 120 ))" ./stuntraser.aarch64 --input novice.input --updates "$1" > bench.log 2>&1
REMOTE
scp "$TARGET:/userdata/roms/ports/stuntraser/timings.csv" "$TARGET:/userdata/roms/ports/stuntraser/bench.log" "$TARGET:/userdata/roms/ports/stuntraser/bench-hardware.txt" "$ROOT/.work/bench/"
python3 "$ROOT/scripts/benchmark.py" "$ROOT/.work/bench/timings.csv" 30
