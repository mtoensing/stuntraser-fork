# Stuntraser

![Stuntraser gameplay cover](https://github.com/mtoensing/stuntraser-fork/blob/main/portmaster/stuntraser/cover.png)

Native Stunt Race FX port for Anbernic RG40XX-H / KNULLI / PortMaster.
Uses the current native game by Jeffrey Wilbur / Strut B and NativeSHVC,
with this repository's SDL2 host and GLES 3.2 renderer.

On the RG40XX-H, a measured 30-second racing interval reaches **59.712 FPS**,
the display's actual 59.711 Hz refresh rate, at 320x240 internally and 640x480
output. Mean frame time: 16.75 ms; 1% low: 58.23 FPS. See PERFORMANCE.md.
The normal PortMaster launcher also passed a 120-second scripted session.
The RG40XX-H on KNULLI is the verified release target. Other firmware and
full manual race completion still need testing.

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

For an offline install on KNULLI, rename the versioned install ZIP to
`stuntraser.zip`, place it unopened in `/userdata/roms/ports/autoinstall/`,
and open PortMaster. Its installer registers the cover and description in the
EmulationStation Ports menu. If the menu was already open, refresh the game
list after installation.

Supply your own Stunt Race FX (USA) (Rev 1) ROM in `ports/stuntraser`.
SHA-1: `781e376ff453a83c7bcf72339abe6b842efd9c86`.
The launcher extracts only the data regions using the upstream manifest.
ROMs, extracted assets, saves and private paths are excluded from Git/packages.

## Licenses

NativeSHVC is AGPL-3.0; Stunt Race FX decompilation is CC0.
This integration is distributed under AGPL-3.0. See the notices in the port folder’s licenses directory.
Stunt Race FX game data belongs to its respective copyright holders and is not included.
Complete corresponding source: this repository and its pinned NativeSHVC submodule.

## Controls

Use D-pad Left/Right or the left stick to steer. In Modern controls, a held
D-pad direction takes priority over the stick. The face buttons accelerate,
brake and boost with the native game's standard controller layout. Start confirms menus
and pauses the race. Start or a face button exits the attract-mode demo.
L/R perform sharp turns. PortMaster handles its exit shortcut.

**Open the settings menu:** Click the right stick (**R3**). You can also
press **Start** during a race or hold **Select** and press **Start**.
In the menu, select **FPS COUNTER** to turn it on or off. It starts off
for new saves and remembers your choice.

A loading message appears in the bottom right while the renderer prepares 36
shader programs. On the RG40XX-H and RG40XX-V, this stage took about 29 seconds
with an empty cache and 0.05–0.06 seconds with a populated cache. The renderer
saves programs on drivers that support program binaries and reuses them on
later launches. A new driver or modified
shader source triggers recompilation. The first course load also builds its
terrain. Steady racing measurements exclude these loading costs. Audio uses the firmware SDL2/ALSA path; controller mapping uses
PortMaster's database, with an RG40XX-H fallback for direct SSH starts.
