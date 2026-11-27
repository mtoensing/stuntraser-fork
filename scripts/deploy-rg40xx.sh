#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${RG40XX_HOST:-192.168.178.76}"
TARGET="${RG40XX_USER:-root}@$HOST"
ssh -o ConnectTimeout=5 "$TARGET" 'mkdir -p /userdata/roms/ports/stuntraser'
rsync -rlptD "$ROOT/dist/stuntraser/" "$TARGET:/userdata/roms/ports/stuntraser/"
scp "$ROOT/dist/Stuntraser.sh" "$TARGET:/userdata/roms/ports/Stuntraser.sh"
