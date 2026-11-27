# Upstream inspection, 2026-11-28

- jeff-strutb/stuntracefx: 61b46e8065c49650e03ce7a1bc2532e56192907a
  (direct Git ancestor of this fork; the native game is under native/stuntracefx).
- jeff-strutb/nativeshvc: c024932eb75a5ef4ee3aec7956b0d593db822135.
  Renderer abstraction: src/render/rr.h. Existing backends: Metal, Vulkan, D3D12.
  Linux host uses X11; replaced here with SDL2. POSIX threading/files retained.
- Mabec-games/Stunt-Race-FX-DECOMP main: 81d848230613ea91db199148de404e466abd552a.
  Branches: native-port d82f1cd6876564e45d2129c99966668bbe88507c,
  reboot fd392edfacce7f5bfc10902ae5846ae2b84d038c.
  The reboot branch already uses NativeSHVC and the native game, with a desktop
  launcher; it provides no GLES backend. Main uses the earlier hybrid port with Super FX interpolation reruns.
  Its GL backend is desktop 3.3, not GLES, and its renderer interface predates
  the current engine. Prefer the current fully native source.
- Sternenfuchs local scripts: ARM64 Ubuntu 22.04 Docker, Cortex-A53 flags,
  LTO, PortMaster control.txt, SDL controller database and non-destructive rsync.
  PGO is intentionally not copied: profiles are game-specific.

- halo-ce-anbernic-rg35xx: 58b7d208363858fb264cfb5aa6da309d92e8b5db.
  Reviewed port/knulli/host/host_sdl2.c and docs/MALI-G31-NOTES.md:
  firmware SDL2, Mali framebuffer driver, per-draw descriptor cost, UBO
  ranges and immutable sampler objects agree with this device's measured needs.
- wellenrennen: dacff4dcdc61e2628b612eae19e7363542c0aa9b.
- PortsMaster/PortMaster-New: d088918627c8f6c452fcc574f4ae1907718f91ad.
