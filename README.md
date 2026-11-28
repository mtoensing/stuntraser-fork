# Stuntraser

![Stuntraser cover illustration](portmaster/stuntraser/cover.png)

Native Stunt Race FX prototype for Anbernic RG40XX-H / KNULLI / PortMaster.
Uses the current native game by Jeffrey Wilbur / Strut B and NativeSHVC,
with this repository's SDL2 host and GLES 3.2 renderer.

On the RG40XX-H, a measured 30-second racing interval reaches **59.712 FPS**,
the display's actual 59.711 Hz refresh rate, at 320x240 internally and 640x480
output. Mean frame time: 16.75 ms; 1% low: 58.23 FPS. See PERFORMANCE.md.
The normal PortMaster launcher also passed a 120-second scripted session.
This is an early prototype; all courses and a manually driven complete race
have not yet been checked.

## Build

On Apple Silicon or ARM64 Linux with Docker:

```
git clone --recurse-submodules https://github.com/mtoensing/stuntraser-fork.git
cd stuntraser-fork
scripts/build-arm64.sh
scripts/deploy-rg40xx.sh
```

The standalone Docker image uses the same Ubuntu 22.04 ARM64 toolchain
as Sternenfuchs, with a pinned base-image digest. Output: `dist/stuntraser.zip`.
Deploy uses the Sternenfuchs device address, override with `RG40XX_HOST`.

Supply your own Stunt Race FX (USA) (Rev 1) ROM in `ports/stuntraser`.
SHA-1: `781e376ff453a83c7bcf72339abe6b842efd9c86`.
The launcher extracts only the data regions using the upstream manifest.
ROMs, extracted assets, saves and private paths are excluded from Git/packages.

## Licenses

NativeSHVC is AGPL-3.0; Stunt Race FX decompilation is CC0.
This integration is distributed under AGPL-3.0. See LICENSE.stuntraser and packaged notices.
Stunt Race FX game data belongs to its respective copyright holders and is not included.
Complete corresponding source: this repository and its pinned NativeSHVC submodule.

## Controls

Use the d-pad or left stick to steer; the face buttons accelerate, brake and
boost with the native game's standard controller layout. Start confirms menus
and pauses the race; L/R perform sharp turns. Select + Start opens the native
settings. PortMaster's exit combination is managed by its normal gptokeyb helper.

The first start compiles and links the shader programs before the game starts,
which currently takes around 25 seconds on the H700. The first course load also
builds its terrain. These loading costs are excluded from the steady racing
measurement. Audio uses the firmware SDL2/ALSA path; controller mapping uses
PortMaster's database, with an RG40XX-H fallback for direct SSH starts.

[Original upstream README](README.upstream.md)
