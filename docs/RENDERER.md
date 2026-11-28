# GLES renderer notes

The integration implements the current NativeSHVC `rr.h` interface rather
than running the SNES emulator or the old hybrid port. The game simulates
at the upstream 60 updates/s; draw lists are interpolated by the native game.

KNULLI's SDL2 `mali` video driver supplies the framebuffer/EGL surface.
GLES 3.2 is required by the generated shaders, and is verified on this device.
Vulkan, X11, Wayland and SDL3 are not used.

- SPIR-V is generated only at build time and translated to GLSL ES 3.2.
- The driver exposes zero vertex shader SSBO blocks. Read-only words are
  vertex-pulled from an R32UI texture. Indexed mesh geometry uses the engine's
  existing integer textures; no CPU rasterizer is involved.
- Uniform blocks are uploaded once per frame, with aligned ranges per draw.
- The logical top row is GL texture row zero. Targets retain that convention;
  presentation flips once in the final framebuffer blit.
- Affine pixel coordinates use `p * clip_w` vertex outputs and
  `interpolated_p * gl_FragCoord.w` in fragment shaders.
- Mesh clipping uses perspective-interpolated homogeneous plane distances
  and fragment discard. Other programs do not receive this test.
- Dedicated depth targets use 32-bit floating point, including the native
  game's reversed 1/Z depth and matching polygon offset sign. Shared targets
  use depth24/stencil8. MSAA is disabled.
- CPU-written textures retain a complete CPU shadow, and cycle three GL
  texture objects so partial atlas updates preserve untouched cells without
  overwriting the GPU's previous input. Render targets are not shadowed.
- Three packet arenas and one queued frame allow game and render threads to
  overlap without reusing packet storage still read by the renderer.
- Extra scenery is culled against a camera-space distance limit of 8192 units. Near-list
  geometry and parked tyres remain visible. `STUNTRASER_DRAW_DISTANCE=0` uses
  the old near-list profile. `STUNTRASER_FULL_DISTANCE=1` enables the full
  upstream distance.

The backend currently uses shader-based vertex pulling instead of a separate
vertex/index buffer layout because that is the native renderer interface.
GPU rasterization, depth testing and instanced mesh draws remain hardware based.

Readbacks and per-frame CSV logging are diagnostic options. Readbacks should
be disabled for final performance measurements. Upstream renderer conformance
coverage, all courses and every picture mode are not yet validated here.
