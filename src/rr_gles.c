/* NativeSHVC rr.h backend for GLES 3.1. No Vulkan or window-system dependency.
 * Logical texture rows run from GL's bottom upwards; presentation flips once.
 * Single-sample prototype; engine geometry is vertex-pulled from an SSBO.
 */
#include "host.h"
#include "rr.h"
#include "../upstream/nativeshvc/src/engine/shaders/programs.h"
#include <GLES3/gl31.h>
#include <SDL.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define NT 16384
#define NS 256
static SDL_GLContext ctx;
typedef struct {
  GLuint name, fbo, depth, ring[3];
  unsigned char *cpu;
  int slot, dirty;
  int w, h, layers, format, array, fresh, own;
} Texture;
static Texture tex[NT], screens[13], overlay_screen;
static Texture *presented = &screens[12];
static GLuint prog[RR_PROGRAMS][NS], ubo, ssbo, vao;
static uint64_t driver_key;
static unsigned cache_hits, cache_misses;
static int cache_enabled;
static int width, height;
static char *preloaded[5];
static FILE *timings;
static uint64_t last_present;
static unsigned long frames;
static void fatal(const char *s) {
  fprintf(stderr, "GLES: %s (error 0x%x)\n", s, glGetError());
  exit(1);
}
static char *readfile(const char *name) {
  char path[2048];
  snprintf(path, sizeof path, "%s/shaders/%s", host_resource_dir(), name);
  FILE *f = fopen(path, "rb");
  if (!f) {
    fprintf(stderr, "missing shader %s\n", path);
    exit(1);
  }
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  char *s = calloc(n + 1, 1);
  if (fread(s, 1, n, f) != (size_t)n)
    fatal("shader read");
  fclose(f);
  return s;
}
static GLuint compile(GLenum type, const char *s) {
  GLuint v = glCreateShader(type);
  glShaderSource(v, 1, &s, NULL);
  glCompileShader(v);
  GLint ok;
  glGetShaderiv(v, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[8192];
    glGetShaderInfoLog(v, sizeof log, NULL, log);
    fprintf(stderr, "%s\n", log);
    fatal("shader compile");
  }
  return v;
}
/* Include both shader sources and the driver identity. Cache files are
 * local to the save folder and can be discarded at any time. */
static uint64_t hash_string(uint64_t key, const char *s) {
  do {
    key = (key ^ (unsigned char)*s) * UINT64_C(1099511628211);
  } while (*s++);
  return key;
}

#define MAX_PROGRAM_BINARY (16 * 1024 * 1024)

static int load_program(GLuint program, const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file)
    return 0;
  uint32_t header[2];
  GLint linked = GL_FALSE;
  if (fread(header, sizeof *header, 2, file) == 2 && header[1] &&
      header[1] <= MAX_PROGRAM_BINARY) {
    void *data = malloc(header[1]);
    if (data && fread(data, 1, header[1], file) == header[1] &&
        fgetc(file) == EOF) {
      glProgramBinary(program, header[0], data, (GLsizei)header[1]);
      glGetProgramiv(program, GL_LINK_STATUS, &linked);
      /* A driver can reject a previously saved binary. Fall back to GLSL. */
      while (glGetError() != GL_NO_ERROR) {
      }
    }
    free(data);
  }
  fclose(file);
  return linked == GL_TRUE;
}

static void save_program(GLuint program, const char *path) {
  GLint size = 0;
  glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &size);
  if (size <= 0 || size > MAX_PROGRAM_BINARY)
    return;
  void *data = malloc((size_t)size);
  if (!data)
    return;
  GLenum format = 0;
  GLsizei written = 0;
  glGetProgramBinary(program, size, &written, &format, data);
  if (written > 0) {
    char temporary[2100];
    snprintf(temporary, sizeof temporary, "%s.XXXXXX", path);
    int fd = mkstemp(temporary);
    if (fd >= 0) {
      FILE *file = fdopen(fd, "wb");
      if (file) {
        const uint32_t header[] = {format, (uint32_t)written};
        int ok = fwrite(header, sizeof *header, 2, file) == 2 &&
                 fwrite(data, 1, (size_t)written, file) == (size_t)written;
        if (fclose(file) == 0 && ok)
          rename(temporary, path);
      } else {
        close(fd);
      }
      unlink(temporary);
    }
  }
  free(data);
}

static int trace_shader_startup;

static void prepare_program(int p, int g, const char *vertex,
                            const char *fragment, GLuint *vs, GLuint *fs) {
  if (trace_shader_startup)
    fprintf(stderr, "GLES shader %d/%d: prepare\n", p, g);
  GLuint program = glCreateProgram();
  char path[2048];
  uint64_t key = hash_string(hash_string(driver_key, vertex), fragment);
  int length = snprintf(path, sizeof path, "%s/shader-cache/%016" PRIx64 ".bin",
                        host_save_dir(), key);
  int use_cache = cache_enabled && length > 0 && (size_t)length < sizeof path;
  if (use_cache && load_program(program, path)) {
    cache_hits++;
    prog[p][g] = program;
    return;
  }
  cache_misses++;
  if (!*vs) {
    if (trace_shader_startup)
      fprintf(stderr, "GLES shader %d/%d: compile vertex\n", p, g);
    *vs = compile(GL_VERTEX_SHADER, vertex);
  }
  if (!*fs) {
    if (trace_shader_startup)
      fprintf(stderr, "GLES shader %d/%d: compile fragment\n", p, g);
    *fs = compile(GL_FRAGMENT_SHADER, fragment);
  }
  if (use_cache)
    glProgramParameteri(program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
  glAttachShader(program, *vs);
  glAttachShader(program, *fs);
  if (trace_shader_startup)
    fprintf(stderr, "GLES shader %d/%d: link\n", p, g);
  glLinkProgram(program);
  GLint linked;
  glGetProgramiv(program, GL_LINK_STATUS, &linked);
  if (!linked) {
    char log[8192];
    glGetProgramInfoLog(program, sizeof log, NULL, log);
    fprintf(stderr, "program %d/%d: %s\n", p, g, log);
    fatal("link");
  }
  if (use_cache)
    save_program(program, path);
  prog[p][g] = program;
}

static GLenum target(Texture *t) {
  return t->array ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;
}
static void destroy(Texture *t) {
  if (t->cpu) {
    glDeleteTextures(3, t->ring);
    free(t->cpu);
  } else
    glDeleteTextures(1, &t->name);
  glDeleteFramebuffers(1, &t->fbo);
  glDeleteRenderbuffers(1, &t->depth);
  memset(t, 0, sizeof *t);
}
static void create(Texture *t, int w, int h, int layers, int format, int array,
                   int depth, int mips) {
  destroy(t);
  t->w = w;
  t->h = h;
  t->layers = layers;
  t->format = format;
  t->array = array;
  t->fresh = 1;
  t->own = depth == 2;
  glGenTextures(1, &t->name);
  GLenum tt = target(t);
  glBindTexture(tt, t->name);
  GLenum internal = format == RR_R8U    ? GL_R8UI
                    : format == RR_R32U ? GL_R32UI
                                        : GL_RGBA8;
  int levels = 1;
  if (mips) {
    int x = w > h ? w : h;
    while (x > 1) {
      levels++;
      x >>= 1;
    }
  }
  if (array)
    glTexStorage3D(tt, levels, internal, w, h, layers);
  else
    glTexStorage2D(tt, levels, internal, w, h);
  glTexParameteri(tt, GL_TEXTURE_MIN_FILTER,
                  mips ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST);
  glTexParameteri(tt, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(tt, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(tt, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  /* Defined zero contents for every layer and mip. */
  glGenFramebuffers(1, &t->fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
  for (int level = 0; level < levels; level++)
    for (int layer = 0; layer < (array ? layers : 1); layer++) {
      if (array)
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t->name,
                                  level, layer);
      else
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tt,
                               t->name, level);
      if (format == RR_BGRA8) {
        float zero[4] = {0};
        glClearBufferfv(GL_COLOR, 0, zero);
      } else {
        GLuint zero[4] = {0};
        glClearBufferuiv(GL_COLOR, 0, zero);
      }
    }
  if (array)
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t->name, 0,
                              0);
  else
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tt, t->name,
                           0);
  if (depth) {
    glGenRenderbuffers(1, &t->depth);
    glBindRenderbuffer(GL_RENDERBUFFER, t->depth);
    glRenderbufferStorage(
        GL_RENDERBUFFER,
        depth == 2 ? GL_DEPTH_COMPONENT32F : GL_DEPTH24_STENCIL8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,
                              depth == 2 ? GL_DEPTH_ATTACHMENT
                                         : GL_DEPTH_STENCIL_ATTACHMENT,
                              GL_RENDERBUFFER, t->depth);
  }
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    fatal("framebuffer");
}
static Texture *lookup(int id) {
  if (id > 0 && id < NT)
    return &tex[id];
  if (id < 0 && id >= -12)
    return &screens[-id - 1];
  return NULL;
}
int rr_samples(void) { return 1; }
int rr_samples_at_most(int n) {
  (void)n;
  return 1;
}
int rr_depth_own(void) { return 1; }
const char *rr_shader_ext(void) { return "gles"; }
const char *rr_name(void) { return "GLES 3.1 SDL2"; }
/* Draw before the shader compiler starts. The 5x7 glyphs need only
 * framebuffer clears, so the loading message has no shader dependency. */
static void show_loading(SDL_Window *window) {
  static const unsigned char glyphs[][7] = {
      {16, 16, 16, 16, 16, 16, 31}, {14, 17, 17, 17, 17, 17, 14},
      {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 17, 17, 17, 30},
      {31, 4, 4, 4, 4, 4, 31},      {17, 25, 21, 19, 17, 17, 17},
      {14, 17, 16, 23, 17, 17, 14}, {0, 0, 0, 0, 0, 0, 4},
      {0, 0, 0, 0, 0, 0, 4},        {0, 0, 0, 0, 0, 0, 4}};
  int width, height;
  SDL_GL_GetDrawableSize(window, &width, &height);
  const int scale = height >= 400 ? 3 : 2;
  const int left =
      width - 16 - (int)(sizeof glyphs / sizeof *glyphs) * 6 * scale;

  glDisable(GL_SCISSOR_TEST);
  glClearColor(0.04f, 0.07f, 0.12f, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_SCISSOR_TEST);
  glClearColor(0.86f, 0.94f, 1.0f, 1);
  for (size_t letter = 0; letter < sizeof glyphs / sizeof *glyphs; letter++)
    for (int row = 0; row < 7; row++)
      for (int col = 0; col < 5; col++)
        if (glyphs[letter][row] & (16 >> col)) {
          glScissor(left + ((int)letter * 6 + col) * scale,
                    16 + (6 - row) * scale, scale, scale);
          glClear(GL_COLOR_BUFFER_BIT);
        }
  glDisable(GL_SCISSOR_TEST);
  SDL_GL_SwapWindow(window);
}

int rr_open(void) {
  SDL_Window *w = host_window_handle();
  ctx = SDL_GL_CreateContext(w);
  if (!ctx) {
    fprintf(stderr, "GL context: %s\n", SDL_GetError());
    return 0;
  }
  SDL_GL_MakeCurrent(w, ctx);
  SDL_GL_SetSwapInterval(getenv("STUNTRASER_SWAP_INTERVAL")
                             ? atoi(getenv("STUNTRASER_SWAP_INTERVAL"))
                             : 0);
  show_loading(w);
  fprintf(stderr, "SDL video=%s swap=%d\n", SDL_GetCurrentVideoDriver(),
          SDL_GL_GetSwapInterval());
  const char *renderer = (const char *)glGetString(GL_RENDERER);
  int panfrost = renderer && strstr(renderer, "Panfrost");
  trace_shader_startup = panfrost || getenv("STUNTRASER_TRACE_SHADER_STARTUP");
  fprintf(stderr, "GLES vendor=%s renderer=%s version=%s\n",
          glGetString(GL_VENDOR), renderer ? renderer : "unknown",
          glGetString(GL_VERSION));
  if (trace_shader_startup)
    fprintf(stderr, "GLES startup: initialize samplers and buffers\n");
  GLuint samplers[2];
  glGenSamplers(2, samplers);
  for (int i = 0; i < 2; i++) {
    glSamplerParameteri(samplers[i], GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(samplers[i], GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(samplers[i], GL_TEXTURE_WRAP_S,
                        i ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glSamplerParameteri(samplers[i], GL_TEXTURE_WRAP_T,
                        i ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  }
  for (int j = 0; j < RR_TEX_SLOTS; j++)
    glBindSampler(j + 2, samplers[j == 1 || j == 6]);
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glGenBuffers(1, &ubo);
  glGenBuffers(1, &ssbo);
  uint64_t started = host_ticks_ns();
  GLint formats = 0;
  /* Use Mesa's normal shader cache on Panfrost while diagnosing startup. */
  if (panfrost)
    fprintf(stderr, "GLES startup: program binary cache bypassed on Panfrost\n");
  else
    glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
  char directory[2048];
  int length =
      snprintf(directory, sizeof directory, "%s/shader-cache", host_save_dir());
  cache_enabled = formats > 0 && length > 0 &&
                  (size_t)length < sizeof directory && host_mkdir(directory);
  driver_key =
      hash_string(UINT64_C(14695981039346656037), "stuntraser-cache-v1");
  const GLenum identity[] = {GL_VENDOR, GL_RENDERER, GL_VERSION,
                             GL_SHADING_LANGUAGE_VERSION};
  for (size_t i = 0; i < sizeof identity / sizeof *identity; i++) {
    const char *value = (const char *)glGetString(identity[i]);
    driver_key = hash_string(driver_key, value ? value : "");
  }

  char *vertices[RR_PROGRAMS] = {0};
  GLuint vertex_handles[RR_PROGRAMS] = {0};
  for (int k = 0; k < RR_PROGRAMS; k++) {
    /* Stunt Race FX uses the Mode 7 multiplier, not its background pass. */
    if (k == P_MODE7)
      continue;
    char name[64];
    snprintf(name, sizeof name, "%d.vert", k);
    vertices[k] = readfile(name);
    snprintf(name, sizeof name, "%d.frag", k);
    char *fragment = readfile(name);
    GLuint fs = 0;
    prepare_program(k, 0, vertices[k], fragment, &vertex_handles[k], &fs);
    glDeleteShader(fs);
    free(fragment);
  }
  /* Prepare race materials here so a cache miss does not stall mid-race. */
  static const char *materials[] = {"fade.gles", "ground.gles", "ocean.gles",
                                    "pause_blur.gles", "terrain.gles"};
  for (int k = 0; k < 5; k++) {
    int id = NS - 1 - k;
    preloaded[k] = readfile(materials[k]);
    char meshname[80];
    snprintf(meshname, sizeof meshname, "%.*s.mesh.gles",
             (int)(strlen(materials[k]) - 5), materials[k]);
    char *mesh = readfile(meshname);
    GLuint fs = 0, mesh_fs = 0;
    prepare_program(6, id, vertices[6], preloaded[k], &vertex_handles[6], &fs);
    prepare_program(7, id, vertices[7], preloaded[k], &vertex_handles[7], &fs);
    prepare_program(17, id, vertices[17], mesh, &vertex_handles[17], &mesh_fs);
    glDeleteShader(fs);
    glDeleteShader(mesh_fs);
    free(mesh);
  }
  for (int k = 0; k < RR_PROGRAMS; k++) {
    if (vertex_handles[k])
      glDeleteShader(vertex_handles[k]);
    free(vertices[k]);
  }
  fprintf(stderr, "GLES startup: %.2f s (%u cached, %u linked)\n",
          (host_ticks_ns() - started) / 1e9, cache_hits, cache_misses);
  const char *p = getenv("STUNTRASER_TIMINGS");
  if (p) {
    timings = fopen(p, "w");
    if (timings) {
      setvbuf(timings, NULL, _IOFBF, 8 * 1024 * 1024);
      fprintf(timings, "frame,update,between,present_interval_ms,submit_ms,"
                       "upload_ms,passes_ms,swap_ms\n");
    }
  }
  SDL_GL_MakeCurrent(w, NULL);
  return 1;
}
void rr_window(void) {}
int rr_draw(rr_frame *f) {
  SDL_Window *w = host_window_handle();
  SDL_GL_MakeCurrent(w, ctx);
  uint64_t begin = host_ticks_ns();
  host_window_pixels(&width, &height);
  glBindVertexArray(vao);
  glDisable(GL_SCISSOR_TEST);
  glColorMask(1, 1, 1, 1);
  glDepthMask(1);
  glStencilMask(255);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  for (unsigned k = 0; k < f->nshaders; k++) {
    unsigned id = f->shaders[k].id;
    if (id >= NS)
      fatal("shader id");
    char *s = calloc(f->shaders[k].size + 1, 1);
    memcpy(s, f->shaders[k].code, f->shaders[k].size);
    int cached = -1;
    for (int j = 0; j < 5; j++)
      if (!strcmp(s, preloaded[j])) {
        cached = NS - 1 - j;
        break;
      }
    if (cached >= 0) {
      prog[6][id] = prog[6][cached];
      prog[7][id] = prog[7][cached];
      prog[17][id] = prog[17][cached];
    } else
      fatal("unrecognized game material");
    free(s);
    free((void *)f->shaders[k].code);
    f->shaders[k].code = NULL;
  }
  f->nshaders = 0;
  GLuint dirty_ids[NT];
  size_t ndirty = 0;
  for (size_t k = 0; k < f->ntexops; k++) {
    rr_tex_op *o = &f->texops[k];
    if (o->id >= NT)
      fatal("texture id");
    Texture *t = &tex[o->id];
    if (o->op == RR_TEX_CREATE) {
      create(t, o->w, o->h, o->layers ? o->layers : 1, o->format,
             !!(o->flags & RR_TEX_ARRAY), 0, !!(o->flags & RR_TEX_MIPS));
      if (!(o->flags & (RR_TEX_TARGET | RR_TEX_MIPS))) {
        size_t bytes =
            (size_t)t->w * t->h * t->layers * (t->format == RR_R8U ? 1 : 4);
        t->cpu = calloc(bytes, 1);
        if (!t->cpu)
          fatal("texture shadow allocation");
        t->ring[0] = t->name;
      }
      continue;
    }
    if (!t->name)
      fatal("upload without texture");
    GLenum tt = target(t);
    glBindTexture(tt, t->name);
    const void *data = f->upload + o->at;
    void *converted = NULL;
    if (t->format == RR_BGRA8) {
      size_t n = (size_t)o->w * o->h;
      unsigned char *p = malloc(n * 4);
      const unsigned char *s = data;
      for (size_t j = 0; j < n; j++) {
        p[j * 4] = s[j * 4 + 2];
        p[j * 4 + 1] = s[j * 4 + 1];
        p[j * 4 + 2] = s[j * 4];
        p[j * 4 + 3] = s[j * 4 + 3];
      }
      data = converted = p;
    }
    GLenum fmt = t->format == RR_BGRA8 ? GL_RGBA : GL_RED_INTEGER,
           type = t->format == RR_R32U ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE;
    if (t->cpu) {
      int bpp = t->format == RR_R8U ? 1 : 4;
      for (unsigned y = 0; y < o->h; y++)
        memcpy(t->cpu + ((size_t)(o->y + y) * t->w + o->x) * bpp,
               (const unsigned char *)data + (size_t)y * o->w * bpp,
               (size_t)o->w * bpp);
      if (!t->dirty) {
        t->dirty = 1;
        dirty_ids[ndirty++] = o->id;
      }
    } else if (t->array)
      glTexSubImage3D(tt, 0, o->x, o->y, 0, o->w, o->h, 1, fmt, type, data);
    else
      glTexSubImage2D(tt, 0, o->x, o->y, o->w, o->h, fmt, type, data);
    free(converted);
    t->fresh = 0;
  }
  /* Rotate CPU-written textures instead of blocking on last frame's
     texture reads. Shadows preserve partial writes and untouched atlas cells.
   */
  for (size_t k = 0; k < ndirty; k++) {
    Texture *t = &tex[dirty_ids[k]];
    t->dirty = 0;
    if (!t->cpu)
      continue;
    t->slot = (t->slot + 1) % 3;
    GLenum tt = target(t), internal = t->format == RR_R8U    ? GL_R8UI
                                      : t->format == RR_R32U ? GL_R32UI
                                                             : GL_RGBA8;
    if (!t->ring[t->slot]) {
      glGenTextures(1, &t->ring[t->slot]);
      glBindTexture(tt, t->ring[t->slot]);
      if (t->array)
        glTexStorage3D(tt, 1, internal, t->w, t->h, t->layers);
      else
        glTexStorage2D(tt, 1, internal, t->w, t->h);
      glTexParameteri(tt, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(tt, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexParameteri(tt, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(tt, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    t->name = t->ring[t->slot];
    glBindTexture(tt, t->name);
    GLenum fmt = t->format == RR_BGRA8 ? GL_RGBA : GL_RED_INTEGER,
           type = t->format == RR_R32U ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE;
    if (t->array)
      glTexSubImage3D(tt, 0, 0, 0, 0, t->w, t->h, t->layers, fmt, type, t->cpu);
    else
      glTexSubImage2D(tt, 0, 0, 0, t->w, t->h, fmt, type, t->cpu);
  }
  /* Read-only word texture replaces unavailable vertex SSBOs on H700. */
  static GLuint word_ring[3], uniform_ring[3];
  if (!word_ring[0]) {
    glGenTextures(3, word_ring);
    glGenBuffers(3, uniform_ring);
  }
  GLuint words = word_ring[frames % 3];
  ubo = uniform_ring[frames % 3];
  size_t rows = (f->data_words + 1023) / 1024;
  if (!rows)
    rows = 1;
  uint32_t *padded = calloc(rows * 1024, 4);
  if (!padded)
    fatal("word texture allocation");
  memcpy(padded, f->data, f->data_words * 4);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, words);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, 1024, rows, 0, GL_RED_INTEGER,
               GL_UNSIGNED_INT, padded);
  free(padded);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  GLint alignment;
  glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &alignment);
  size_t stride = (sizeof(rr_uniform) + alignment - 1) / alignment * alignment;
  unsigned char *blocks = calloc(f->nuniforms ? f->nuniforms : 1, stride);
  if (!blocks)
    fatal("uniform allocation");
  for (size_t i = 0; i < f->nuniforms; i++)
    memcpy(blocks + i * stride, &f->uniforms[i], sizeof(rr_uniform));
  for (size_t pi = 0; pi < f->npasses; pi++) {
    rr_pass *p = &f->passes[pi];
    int tw = width, th = height;
    if (p->target == RR_TARGET_TEXTURE) {
      tw = tex[p->texture].w;
      th = tex[p->texture].h;
    }
    for (size_t ci = p->first; ci < p->first + p->count; ci++) {
      rr_uniform *u = (rr_uniform *)(blocks + f->cmds[ci].uniform * stride);
      u->f[0][0] = tw;
      u->f[0][1] = th;
      u->f[0][2] = 1;
      u->f[0][3] = 1;
    }
  }
  glBufferData(GL_UNIFORM_BUFFER, (f->nuniforms ? f->nuniforms : 1) * stride,
               blocks, GL_STREAM_DRAW);
  free(blocks);
  uint64_t uploaded = host_ticks_ns();
  int drawable_w, drawable_h;
  SDL_GL_GetDrawableSize(w, &drawable_w, &drawable_h);
  Texture *out = &screens[12];
  GLuint bound_names[RR_TEX_SLOTS];
  GLenum bound_targets[RR_TEX_SLOTS];
  for (int j = 0; j < RR_TEX_SLOTS; j++) {
    bound_names[j] = ~0u;
    bound_targets[j] = 0;
  }
  for (size_t pi = 0; pi < f->npasses; pi++) {
    rr_pass *p = &f->passes[pi];
    Texture *t;
    if (p->target == RR_TARGET_TEXTURE) {
      if (p->texture >= NT)
        fatal("target id");
      t = &tex[p->texture];
    } else {
      int i = p->target == RR_TARGET_EXTRA0    ? 0
              : p->target == RR_TARGET_EXTRA1  ? 1
              : p->target == RR_TARGET_FRAME   ? 2
              : p->target == RR_TARGET_PICTURE ? 3
              : p->target == RR_TARGET_SIDE    ? 4 + p->layer
                                               : 12;
      if (i > 12)
        fatal("side target");
      t = &screens[i];
      if (!t->name || t->w != width || t->h != height ||
          t->own != (p->depth_own != 0))
        create(t, width, height, 1, RR_BGRA8, 0, p->depth_own ? 2 : 1, 0);
      for (int j = 0; j < RR_TEX_SLOTS; j++)
        bound_names[j] = ~0u;
    }
    if (!t->name)
      fatal("pass target missing");
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    if (t->array)
      glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t->name,
                                0, p->layer);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(1, 1, 1, 1);
    glDepthMask(1);
    glStencilMask(255);
    if (!p->load || t->fresh) {
      if (t->format == RR_BGRA8)
        glClearBufferfv(GL_COLOR, 0, p->clear);
      else {
        GLuint c[4] = {(GLuint)p->clear[0], 0, 0, 0};
        glClearBufferuiv(GL_COLOR, 0, c);
      }
      t->fresh = 0;
    }
    if (t->depth) {
      if (t->own) {
        float d = p->depth_clear;
        glClearBufferfv(GL_DEPTH, 0, &d);
      } else
        glClearBufferfi(GL_DEPTH_STENCIL, 0, 1, 0);
    }
    for (size_t ci = p->first; ci < p->first + p->count; ci++) {
      rr_cmd *c = &f->cmds[ci];
      if (!c->vertices || !c->instances)
        continue;
      /* NativeSHVC appends its overlays as the final window commands.
         Keep their logical coordinates and enlarge only the viewport. */
      if (c->program == 11 && p->target == RR_TARGET_WINDOW &&
          pi + 1 == f->npasses && t != &overlay_screen &&
          drawable_w > 0 && drawable_h > 0 &&
          (drawable_w != width || drawable_h != height)) {
        if (!overlay_screen.name || overlay_screen.w != drawable_w ||
            overlay_screen.h != drawable_h) {
          glActiveTexture(GL_TEXTURE0);
          create(&overlay_screen, drawable_w, drawable_h, 1, RR_BGRA8, 0, 0, 0);
        }
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, t->fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, overlay_screen.fbo);
        glBlitFramebuffer(0, 0, t->w, t->h, 0, 0, drawable_w, drawable_h,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
        t = out = &overlay_screen;
      }
      rr_uniform u = f->uniforms[c->uniform];
      u.f[0][0] = t->w;
      u.f[0][1] = t->h;
      u.f[0][2] = 1;
      u.f[0][3] = 1;
      int vx = 0, vy = 0, vw = t->w, vh = t->h;
      if (c->space == RR_SPACE_VIEW && f->aspect > 0) {
        if ((float)vw / vh > f->aspect) {
          vw = (int)(vh * f->aspect + .5f);
          vx = (t->w - vw) / 2;
        } else {
          vh = (int)(vw / f->aspect + .5f);
          vy = (t->h - vh) / 2;
        }
      }
      glViewport(vx, vy, vw, vh);
      if (c->scissor) {
        float sx = (float)vw / (c->space == RR_SPACE_VIEW ? f->width : t->w),
              sy = (float)vh / (c->space == RR_SPACE_VIEW ? f->height : t->h);
        int x = vx + (int)(u.f[2][0] * sx), y = vy + (int)(u.f[2][1] * sy);
        int ex = vx + (int)(u.f[2][2] * sx + .5f),
            ey = vy + (int)(u.f[2][3] * sy + .5f);
        glEnable(GL_SCISSOR_TEST);
        glScissor(x, y, ex > x ? ex - x : 0, ey > y ? ey - y : 0);
      } else
        glDisable(GL_SCISSOR_TEST);
      GLuint program = prog[c->program][c->shader];
      if (!program && c->program == P_MODE7 && c->shader == 0) {
        char *vertex = readfile("3.vert");
        char *fragment = readfile("3.frag");
        GLuint vs = 0, fs = 0;
        prepare_program(P_MODE7, 0, vertex, fragment, &vs, &fs);
        glDeleteShader(vs);
        glDeleteShader(fs);
        free(vertex);
        free(fragment);
        program = prog[P_MODE7][0];
      }
      if (!program)
        fatal("unprepared render program");
      glUseProgram(program);
      glBindBufferRange(GL_UNIFORM_BUFFER, 0, ubo, c->uniform * stride,
                        sizeof(rr_uniform));
      for (int j = 0; j < RR_TEX_SLOTS; j++) {
        Texture *s = lookup(c->tex[j]);
        GLuint name = s ? s->name : 0;
        GLenum tt = s ? target(s) : GL_TEXTURE_2D;
        if (bound_names[j] != name || bound_targets[j] != tt) {
          glActiveTexture(GL_TEXTURE0 + j + 2);
          if (bound_targets[j] && bound_targets[j] != tt)
            glBindTexture(bound_targets[j], 0);
          glBindTexture(tt, name);
          bound_names[j] = name;
          bound_targets[j] = tt;
        }
      }
      glColorMask(c->blend != RR_BLEND_NOCOLOUR, c->blend != RR_BLEND_NOCOLOUR,
                  c->blend != RR_BLEND_NOCOLOUR, c->blend != RR_BLEND_NOCOLOUR);
      if (c->blend == RR_BLEND_OVER && t->format == RR_BGRA8) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      } else
        glDisable(GL_BLEND);
      if (c->depth && t->depth) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(p->depth_greater ? GL_GEQUAL : GL_LEQUAL);
        glDepthMask(c->depth != RR_DEPTH_KEEP);
      } else {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(0);
      }
      if (c->stencil && t->depth) {
        glEnable(GL_STENCIL_TEST);
        glStencilMask(c->write_mask);
        glStencilFunc(c->stencil == RR_STENCIL_SET ? GL_ALWAYS : GL_EQUAL,
                      c->ref, c->read_mask);
        glStencilOp(GL_KEEP,
                    c->stencil == RR_STENCIL_EQUAL_INC ? GL_INCR : GL_KEEP,
                    c->stencil == RR_STENCIL_SET         ? GL_REPLACE
                    : c->stencil == RR_STENCIL_EQUAL_INC ? GL_INCR
                                                         : GL_KEEP);
      } else
        glDisable(GL_STENCIL_TEST);
      if (c->cull) {
        glEnable(GL_CULL_FACE);
        glCullFace(c->cull == RR_CULL_FRONT ? GL_FRONT : GL_BACK);
        glFrontFace(c->front_ccw ? GL_CCW : GL_CW);
      } else
        glDisable(GL_CULL_FACE);
      if (c->bias || c->slope) {
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset((p->depth_greater ? 1 : -1) * c->slope,
                        (p->depth_greater ? 1 : -1) * c->bias);
      } else
        glDisable(GL_POLYGON_OFFSET_FILL);
      glDrawArraysInstanced(GL_TRIANGLES, 0, c->vertices, c->instances);
    }
    if (p->mips) {
      glBindTexture(target(t), t->name);
      glGenerateMipmap(target(t));
    }
  }
  glDisable(GL_SCISSOR_TEST);
  presented = out;
  if (out->name) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, out->fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, out->w, out->h, 0, drawable_h, drawable_w, 0,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
  }
  GLenum error = glGetError();
  if (error != GL_NO_ERROR) {
    fprintf(stderr, "GLES frame %lu error 0x%x\n", frames, error);
    exit(1);
  }
  const char *shot = getenv("STUNTRASER_SHOT");
  unsigned shot_every = getenv("STUNTRASER_SHOT_EVERY")
                            ? strtoul(getenv("STUNTRASER_SHOT_EVERY"), NULL, 10)
                            : 120;
  if (shot && *shot && shot_every && frames % shot_every == shot_every - 1) {
    uint32_t *px = malloc((size_t)out->w * out->h * sizeof *px);
    if (!px)
      fatal("screenshot allocation");
    int sw, sh;
    rr_read(px, &sw, &sh);
    SDL_GL_MakeCurrent(w, ctx);
    FILE *fp = fopen(shot, "wb");
    if (fp) {
      fprintf(fp, "P6\n%d %d\n255\n", sw, sh);
      for (int i = 0; i < sw * sh; i++) {
        fputc(px[i] >> 16 & 255, fp);
        fputc(px[i] >> 8 & 255, fp);
        fputc(px[i] & 255, fp);
      }
      fclose(fp);
    }
    free(px);
  }
  uint64_t submitted = host_ticks_ns();
  SDL_GL_SwapWindow(w);
  uint64_t now = host_ticks_ns();
  if (timings) {
    fprintf(timings, "%lu,%llu,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n", frames,
            (unsigned long long)f->update, f->between,
            last_present ? (now - last_present) / 1e6 : 0, (now - begin) / 1e6,
            (uploaded - begin) / 1e6, (submitted - uploaded) / 1e6,
            (now - submitted) / 1e6);
    if (getenv("STUNTRASER_LIVE_TIMINGS") && frames % 60 == 0)
      fflush(timings);
  }
  last_present = now;
  frames++;
  SDL_GL_MakeCurrent(w, NULL);
  return 1;
}
int rr_read(uint32_t *argb, int *w, int *h) {
  Texture *t = presented;
  if (!t->name) {
    *w = *h = 0;
    return 0;
  }
  *w = t->w;
  *h = t->h;
  if (argb) {
    SDL_GL_MakeCurrent(host_window_handle(), ctx);
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    glReadPixels(0, 0, *w, *h, GL_RGBA, GL_UNSIGNED_BYTE, argb);
    for (int i = 0; i < *w * *h; i++) {
      uint32_t c = argb[i];
      argb[i] = (c & 0xff00ff00) | ((c & 255) << 16) | ((c >> 16) & 255);
    }
    SDL_GL_MakeCurrent(host_window_handle(), NULL);
  }
  return 1;
}
void rr_close(void) {
  if (timings)
    fclose(timings);
  SDL_GL_DeleteContext(ctx);
}
