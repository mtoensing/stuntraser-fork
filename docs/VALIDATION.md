# Prototype validation, 2026-11-28

- RG40XX-H: native ARM64 ELF starts with firmware SDL2 and Mali GLES 3.2.
- Title, menus, car selection and Easy Ride race rendered and inspected.
- No-readback 30-second racing interval reaches 59.712 FPS, matching the
  panel's measured 59.711 Hz. Full frame-time data is in PERFORMANCE.md.
- Actual PortMaster script, fresh ROM extraction, 7,200 simulation updates,
  normal exit and helper cleanup passed. No renderer errors in this run.
- Native audio: SDL2 ALSA opens successfully at 48 kHz stereo float.
  Physical audible output has not been independently observed.
- Actual RG40XX-H controller recognized. Synthetic evdev press/release checks
  pass for six buttons through firmware SDL2. Human button presses untested.
- A clean recursive clone builds the exact same ARM64 binary (SHA-256 in
  PERFORMANCE.md), using only the documented Docker build and pinned sources.
- ZIP integrity and sideload layout checked. No ROM, cart.dat or saves in ZIP.
- CPU governor and suspended frontend restored after all test runs.

Not established: human completion of a full three-lap race, every course,
two-player mode, subjective audio quality or other firmware versions.
The automated driving script weaves and deliberately tries many inputs;
it is not a race-winning autopilot. The complete original game remains present.
