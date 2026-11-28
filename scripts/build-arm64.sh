#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
docker build -t stuntraser-dev:22.04 - < Dockerfile
docker run --rm -v "$ROOT:/src" -w /src stuntraser-dev:22.04 bash -euc '
python3 scripts/shaders.py
cmake -S . -B build/arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS="-mcpu=cortex-a53" -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON
cmake --build build/arm64 -j6
mkdir -p dist/stuntraser/shaders
cp build/arm64/stuntraser dist/stuntraser/stuntraser.aarch64
cp build/shaders/* dist/stuntraser/shaders/
cp -r portmaster/stuntraser/. dist/stuntraser/
cp portmaster/Stuntraser.sh dist/
cp portmaster/port.json dist/port.json
cp portmaster/gameinfo.xml dist/gameinfo.xml
cp portmaster/screenshot.png dist/screenshot.png
cp portmaster/stuntraser/cover.png dist/cover.png
cp portmaster/README.md dist/README.md
file dist/stuntraser/stuntraser.aarch64
readelf -d dist/stuntraser/stuntraser.aarch64 | grep NEEDED
cd dist
rm -f stuntraser.zip stuntraser-pr.zip
zip -qr stuntraser.zip Stuntraser.sh stuntraser -x "*/cart.dat" "*.sfc" "*.smc" "*/save/*" "*/log.txt" "*/timings.csv"
zip -qr stuntraser-pr.zip Stuntraser.sh stuntraser port.json README.md gameinfo.xml cover.png screenshot.png -x "*/cart.dat" "*.sfc" "*.smc" "*/save/*" "*/log.txt" "*/timings.csv"
'
