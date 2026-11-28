#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
docker build -t stuntraser-dev:22.04 - < Dockerfile
docker run --rm -v "$ROOT:/src" -w /src stuntraser-dev:22.04 bash -euc '
python3 scripts/shaders.py
cmake -S . -B build/arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS="-mcpu=cortex-a53" -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON
cmake --build build/arm64 -j6
mkdir -p dist
stage=$(mktemp -d dist/.package.XXXXXX)
trap "rm -rf -- $stage" EXIT
mkdir -p "$stage/stuntraser/shaders"
install -m 755 build/arm64/stuntraser "$stage/stuntraser/stuntraser.aarch64"
cp build/shaders/* "$stage/stuntraser/shaders/"
cp portmaster/stuntraser/{assets.csv,extract_assets.py,SOURCE.txt,cover.png,icon.png,"your rom here.txt"} "$stage/stuntraser/"
cp -r portmaster/stuntraser/licenses "$stage/stuntraser/"
install -m 755 portmaster/Stuntraser.sh "$stage/Stuntraser.sh"
cp portmaster/{port.json,gameinfo.xml,screenshot.png,README.md} "$stage/"
cp "$stage/stuntraser/cover.png" "$stage/cover.png"
file "$stage/stuntraser/stuntraser.aarch64"
readelf -d "$stage/stuntraser/stuntraser.aarch64" | grep NEEDED
(
  cd "$stage"
  zip -qr stuntraser-pr.zip Stuntraser.sh stuntraser port.json README.md gameinfo.xml cover.png screenshot.png
  mv port.json README.md gameinfo.xml screenshot.png stuntraser/
  zip -qr stuntraser.zip Stuntraser.sh stuntraser
)
cp -r "$stage/stuntraser" dist/
cp "$stage/Stuntraser.sh" "$stage/"*.zip dist/
(cd dist && sha256sum stuntraser.zip stuntraser-pr.zip > SHA256SUMS.txt)
'
