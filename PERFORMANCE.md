# Performance — hardware work in progress

Device: RG40XX-H, H700, Cortex-A53, Mali-G31; KNULLI SCARAB_H,
Linux 4.9.170 aarch64. Driver reports GLES 3.2 r20p0.

The first native prototype starts, displays the title/menu and reaches a
race with replayed input. SDL2 ALSA audio opens at 48 kHz stereo float when
`XDG_RUNTIME_DIR=/var/run` is set. Physical sound and player controls still
need confirmation beyond the software checks.

## Initial baseline, 2026-11-28

320x240 internal, scaled to 640x480. Stock governors. Release Cortex-A53/LTO.
Upstream novice 4WD replay, engine updates 1800–3599 (30 seconds of racing).

| Metric | Measured |
| --- | ---: |
| Average presentation FPS | 28.41 |
| Mean presentation interval | 35.20 ms |
| 99th percentile interval | 81.90 ms |
| 1% low (inverse mean of slowest 1% intervals) | 9.22 FPS |
| Worst interval | 127.42 ms |
| Samples | 852 |

Raw CSV and summary are in docs/benchmarks. This run included lazy shader
linking and diagnostic screenshots, so it is an early end-to-end baseline,
not a stable warmed-up performance claim. Game logic continued near 60 updates/s.
The screenshot showed missing player geometry, under investigation.

## Findings and ongoing changes

- Vertex SSBO limit is zero on this driver: read-only engine words now use
  R32UI textures in both shader stages.
- GLES lacks upstream's affine interpolation qualifiers and clip-distance
  extension on this driver. Pixel positions are reconstructed from perspective
  varyings; mesh clip planes use interpolated distances and fragment discard.
- UBO uploads per draw are replaced with one frame upload and aligned ranges.
- Repeated texture binds and sampler parameter changes are reduced using a
  binding cache and immutable samplers. New measurements pending.
- CPU governor performance tests restore the previous governor on exit;
  no permanent firmware or clock changes.

Nominal 60 FPS is now measured in a racing interval (see below). A manually
driven complete race remains unverified. Do not equate 60 game
updates, the engine's picture request count, or duplicate presentations with
60 distinct rendered race frames. Timings record engine update/between IDs.

## Subsequent measured stages

| Build stage | Average FPS | 1% low FPS | Mean frame ms |
| --- | ---: | ---: | ---: |
| State cache + CPU performance, ES still active | 29.44 | 11.31 | 33.97 |
| Float depth + paused ES + swap interval 0 | 42.15 | 15.13 | 23.73 |
| Overlapped game/render threads, same scene | 48.04 | 16.81 | 20.81 |

The float-depth target fixes missing player geometry. The earlier depth
fallback is not suitable for this game's reversed 1/Z depth range.
Three frame packet arenas prevent reuse while the next frame is built on
the game thread and the current one is being submitted on the render thread.
Native game updates remain timed by the original engine clock.

These development runs include a diagnostic readback every 120 frames.
Final performance runs must disable it. Starting directly over SSH must pause
EmulationStation and restore it afterwards, as the Sternenfuchs benchmark does;
otherwise its concurrent renderer distorts the result.

## Upload-stall fix

The CPU-written texture ring improves the same racing interval to **58.65 FPS**
(mean 17.05 ms, 1% low 19.46 FPS). Diagnostic readbacks remain enabled in this
run, including a 57.22 ms worst interval. Raw data: `2026-11-28-texture-ring.csv`.

Before the fix, upload submission alone averaged about 9.7 ms in a racing
sample, with a 14.4 ms median: writes to a texture still being sampled waited
for the previous GPU frame. Rotating the CPU-written textures, uniform buffers
and word textures avoids overwriting those inputs.

## Display-rate result, 2026-11-28

Build ID: e1287ce01d8ec005fbbc5bbacd945fd2a2f31592.
Raw data and profile: `2026-11-28-display-rate.*`.

KNULLI `fbset -s` reports **59.711 Hz** for its 640x480-60 panel mode.
The steady racing interval runs at that physical display limit:

| Metric | Measured |
| --- | ---: |
| Average presentation FPS | **59.712** |
| Mean presentation interval | **16.747 ms** |
| 99th percentile interval | **16.955 ms** |
| 1% low (slowest 1% mean) | **58.226 FPS** |
| Worst interval | **17.525 ms** |
| Samples over game updates 1800–3599 | 1,791 |
| Distinct engine update IDs | 1,789 |

320x240 is now also reported to the native game's display/LOD and compositor,
not just used for the final render target. Output is hardware scaled to 640x480.
CPU governor: performance, restored after the run. GPU governor unchanged.
EmulationStation paused for the test and restored afterwards. Swap interval 0;
the firmware's Mali presentation still paces to the physical display.
No screenshot readbacks in this run. The simulation remains at 60 updates/s.
The native game interpolates the race's poses between simulation steps; the
port does not duplicate a low-rate framebuffer or accelerate game logic.

The normal PortMaster launcher passed a 7,200-update (120-second game-clock)
run, including fresh ROM extraction. Extracted `cart.dat` matched the prior
validated extraction byte for byte (SHA-256
`003e21350457513343dab2055e5340d9afe4aac15bcb8e6792d039e45aa035f7`).
This longer run deliberately included one screenshot readback every 600
presentations: updates 1800–7199 averaged 59.512 FPS, p99 17.297 ms,
1% low 37.517 FPS, worst 56.349 ms. Those diagnostic stalls explain the lower
1% low than the separate no-readback performance run. Do not merge their claims.
The process exited normally, PortMaster cleaned up its input helper, the CPU
governor returned to schedutil and EmulationStation resumed.

A fresh recursive clone at e4f8eae rebuilt successfully with the standalone
Docker image. Its ARM64 binary is byte-identical to the development build:
SHA-256 `0f0329eaf808a07254183dc471198ffb6755e12eda3be0f7755ee0d5464ce75e`.
Final binary ELF build ID: d710d9a104e0d542c163f433ce26051802ef8f3c.
The logger change between the clean display-rate run and this final binary only
buffers CSV output; runtime rendering and game logic are unchanged.

Synthetic press/release events injected into the real controller's evdev node
validated the firmware SDL2 mappings for B, A, L1, R1, Select and Start
(each reported 0 → 1 → 0). This verifies the input software path, not a human
physical button test. The native game uses that same SDL2 controller state.
Full manual race completion, subjective audio output and every course remain
outside the measured scope. These results establish the prototype's performance
on this hardware, not a guarantee for every course or firmware.

## Draw distance comparison

Two consecutive runs on the RG40XX-H used the same Easy Ride replay, 320 × 240
internal resolution, and game updates 1800–3599. Frame captures were disabled.
The desktop corner overlays were present in both runs.

| Extra scenery limit | Average FPS | Mean interval | p99 interval | 1% low |
| --- | ---: | ---: | ---: | ---: |
| Near list only | 59.68 | 16.756 ms | 16.908 ms | 55.00 FPS |
| 8192 camera-space units | 59.68 | 16.756 ms | 17.276 ms | 54.79 FPS |

The moderate extension is the default. In this scene it kept the same average
frame rate with a 0.37 ms increase in p99 frame time. Other courses have not been
compared. Set `STUNTRASER_DRAW_DISTANCE=0` to restore the previous profile, or
`STUNTRASER_FULL_DISTANCE=1` to try the uncapped upstream scenery.

## v0.1.0 on the stock KNULLI governor

The release ZIP was extracted and launched through `Stuntraser.sh` on an
RG40XX-H running KNULLI Scarab. Fresh extraction reproduced the existing game
data byte for byte. The launcher completed 3,600 scripted updates and exited
cleanly. The CPU governor remained `schedutil`.

Easy Ride averaged **59.712 FPS** across updates 1800–3599 at 320 × 240
internal resolution and 640 × 480 output. Mean frame interval was 16.747 ms,
p99 was 17.598 ms, and the 1% low was 55.00 FPS. See the
[recorded summary](docs/benchmarks/2026-11-28-v0.1.0-stock.json).
The first course load is outside this interval and can briefly stutter.

## RG34XX-SP on stock KNULLI, 2026-11-28

The RG34XX-SP reports a 720 × 480 display mode (3:2). The port renders at
320 × 240 and scales to the full display, so the 4:3 image stretches
horizontally. The Easy Ride replay completed 3,600 updates through the
PortMaster launcher with the stock `schedutil` CPU governor and no screenshot
readbacks. Updates 1800–3599 averaged **59.54 FPS** (16.80 ms mean, 17.55 ms
p99, 53.07 FPS 1% low). See the
[recorded summary](docs/benchmarks/2026-11-28-rg34xx-sp-stock.json).

On this device the renderer took 29.20 seconds to prepare all 36 shader
programs with an empty cache and 0.05 seconds to load them from the cache.
These times exclude course loading.

## Course selection on the RG40XX-H

The course selection's animated static backdrop previously submitted more than
7,000 individual draw commands per frame. It now uses one wrapping indexed
texture. The generated noise and per-line palette still animate.

On KNULLI with the stock governor, an Easy Ride selection replay held on the
course's records panel for game updates 1020–1799. Average presentation rate
rose from **3.62 FPS** to **59.71 FPS**. The updated run averaged **16.75 ms**
per frame with a **17.51 ms** p99. The baseline included a diagnostic screenshot
readback. This measurement covers the selection panel before the race.

## King's Forest on the RG40XX-H

The first Expert course was replayed with the stock KNULLI governor, 320 × 240
internal resolution and a copy of the tester's settings. Both runs started
with a warm shader cache and used the same driving inputs. The comparison
covers game updates 3610–3799, where the original build dropped to single-digit
presentation rates while the game continued updating near 60 Hz.

The optimized build rejects off-screen forest blocks and trees before the
mountain-occlusion tests. It also uses simpler meshes for the generated trees
outside the course and omits tree parts that cover only a few pixels. The
trees placed along the track keep their original detail. The diagnostic trace
showed up to about 116,000 instanced vertices per frame during the slowdown.

| Hardware measurement | v0.1.4 | Updated build |
| --- | ---: | ---: |
| Presentation FPS, affected section | 3.40 | 57.80 |
| Worst interval, affected section | 570.73 ms | 50.30 ms |
| Presentation FPS, updates 900–3799 | 52.40 | 59.03 |

Frames were measured on the handheld with screenshot readbacks disabled.

## Other Expert courses on the RG40XX-H

Stuntraser v0.1.6, KNULLI stock governor, 320 × 240 internal resolution,
warm shader cache, no screenshot readbacks. Each Expert course was started
directly and ran the same scripted driving input. The figures cover game
updates 600–4049 (about 57.5 seconds of game time). The replay samples
each course and does not cover all racing lines or a full lap.

| Course | Average presentation FPS | p99 interval | Worst interval | Lowest full second |
| --- | ---: | ---: | ---: | ---: |
| Sea Breeze | 59.64 | 17.01 ms | 33.78 ms | 56.73 FPS |
| White Land | 59.68 | 17.29 ms | 33.58 ms | 57.72 FPS |
| Night Cruise | 25.86 | 121.39 ms | 179.67 ms | 12.65 FPS |

Night Cruise had 33 intervals longer than 100 ms. During the drops, the
game still logged around 60 updates per second. The cause of the rendering
slowdown has not been isolated.

## Night Cruise window geometry

The generated city used a separate quad for each lit window. The handheld build
uses a coarser window grid on those buildings. The same RG40XX-H replay and
measurement interval as above gave these results:

| Metric | v0.1.6 | v0.1.7 |
| --- | ---: | ---: |
| Average presentation FPS | 25.86 | 59.71 |
| Lowest full second | 12.65 FPS | 59.08 FPS |
| p99 interval | 121.39 ms | 17.33 ms |
| Worst interval | 179.67 ms | 27.60 ms |
| Frames over 100 ms | 33 | 0 |

## UI resolution on the RG40XX-H

In a 16-second Night Cruise sample (updates 600–1559), rendering the whole
scene at 320 × 240, 480 × 360 and 640 × 480 averaged 59.65, 53.95 and
33.08 presentation FPS respectively. The full scene still defaults to
320 × 240. With native-resolution overlays and the FPS counter enabled, the
same replay averaged 59.71 FPS (p99 17.09 ms). The R3 menu capture was
640 × 480 on the RG40XX-H. The in-race HUD still uses the scene resolution.

## Extended scenery range on Expert courses

On the RG40XX-H, v0.1.8 ran the same replay at both scenery cutoffs with
the stock CPU governor, a warm shader cache, 320 × 240 internal resolution
and no screenshot readbacks. The timed sample covers updates 600–1559.

| Course | Extra scenery cutoff | Average FPS | p99 interval | Worst interval |
| --- | ---: | ---: | ---: | ---: |
| King's Forest | 8192 | 58.46 | 32.54 ms | 37.34 ms |
| King's Forest | 12288 | 56.78 | 32.26 ms | 42.30 ms |
| Night Cruise | 8192 | 59.71 | 17.32 ms | 19.34 ms |
| Night Cruise | 12288 | 59.71 | 17.22 ms | 19.95 ms |

The cutoff governs extra scenery objects. In v0.1.9, Night Cruise defaulted to
12288 and the other courses used 8192. The environment overrides apply to
every course.

## Uncapped scenery screening

The RG40XX-H tested the uncapped extra-scenery setting on every course with
v0.1.9 and the stock governor. To keep the sweep short, the timed sample was
updates 540–719 on each direct launch. A pass required at least 100 samples,
59.4 average FPS, p99 at most 20 ms, and no frame at or above 50 ms.
An uncapped profile passed for course IDs `00–03, 05–09, 0B, 0F, 14, 15`
(hex). Those use the upstream scenery range. Other courses retain the
8192 cutoff. These samples screen the opening sections and do not establish
a full-lap or split-screen frame rate.

King's Forest was checked over the longer updates 540–1019 window. It
averaged 56.54 FPS uncapped and 58.32 FPS at 16384, so its cap stays in place.
Sky Ramp averaged 58.71 FPS uncapped. The other capped courses had slow
frames or too few samples to qualify in this sweep.
