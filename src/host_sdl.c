/* SDL2 host for NativeSHVC. Uses KNULLI's SDL2 display/input/audio drivers. */
#include "host.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static SDL_Window *window;
static SDL_AudioDeviceID audio;
static host_audio_fn audio_fn;
static void *audio_user;
static SDL_GameController *pads[4];
static char savedir[1024];
void host_set_app_name(const char *d, const char *t) {
  (void)d;
  (void)t;
}
void host_init(int argc, char **argv) {
  (void)argc;
  (void)argv;
  /* KNULLI's Mali framebuffer window can lack SDL keyboard focus.
     Keep reading the controller while PortMaster owns the display. */
  SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1",
                          SDL_HINT_OVERRIDE);
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER)) {
    fprintf(stderr, "SDL: %s\n", SDL_GetError());
    exit(1);
  }
  /* KNULLI normally supplies this through PortMaster. Also cover direct
     SSH launches, without replacing a mapping already provided by the user. */
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    char guid[33];
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), guid, sizeof guid);
    if (!SDL_IsGameController(i) &&
        !strcmp(guid, "19000000010000000100000000010000"))
      SDL_GameControllerAddMapping(
          "19000000010000000100000000010000,ANBERNIC-keys,b:b3,a:b4,dpdown:h0."
          "4,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:b13,leftstick:"
          "b12,dpleft:h0.8,rightshoulder:b8,leftshoulder:b7,righttrigger:b14,"
          "rightstick:b15,dpright:h0.2,back:b9,start:b10,dpup:h0.1,y:b6,x:b5,"
          "guide:b11,platform:Linux,");
  }
  snprintf(savedir, sizeof savedir, "%s",
           getenv("PORT_SAVEDIR") ? getenv("PORT_SAVEDIR") : "save");
  host_mkdir(savedir);
  for (int i = 0, j = 0; i < SDL_NumJoysticks() && j < 4; i++)
    if (SDL_IsGameController(i)) {
      pads[j] = SDL_GameControllerOpen(i);
      if (pads[j]) {
        fprintf(stderr, "Controller %d: %s\n", j,
                SDL_GameControllerName(pads[j]));
        j++;
      }
    }
}
void host_shutdown(void) {
  for (int i = 0; i < 4; i++)
    if (pads[i])
      SDL_GameControllerClose(pads[i]);
  SDL_Quit();
}
const char *host_save_dir(void) { return savedir; }
const char *host_resource_dir(void) {
  const char *p = getenv("PORT_RESDIR");
  return p ? p : ".";
}
void host_set_save_in_game_folder(int on) { (void)on; }
int host_save_in_game_folder(void) { return 1; }
int host_window_open(int w, int h, const char *title) {
  (void)w;
  (void)h;
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  window = SDL_CreateWindow(
      title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640, 480,
      SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN |
          (getenv("STUNTRASER_WINDOWED") ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP));
  if (!window)
    fprintf(stderr, "window: %s\n", SDL_GetError());
  return window != NULL;
}
void host_window_show(void) {}
void host_window_close(void) {
  SDL_DestroyWindow(window);
  window = NULL;
}
int host_window_visible(void) { return window != NULL; }
void *host_window_handle(void) { return window; }
int host_windowed(void) { return 1; }
void host_window_pixels(int *w, int *h) {
  SDL_GL_GetDrawableSize(window, w, h);
  const char *internal = getenv("STUNTRASER_INTERNAL");
  if (!internal)
    internal = "320x240";
  {
    int iw, ih;
    if (sscanf(internal, "%dx%d", &iw, &ih) == 2 && iw > 0 && ih > 0 &&
        iw <= *w && ih <= *h) {
      *w = iw;
      *h = ih;
    }
  }
}
void *host_window_take(int *w, int *h) {
  int x, y;
  host_window_pixels(&x, &y);
  if (w)
    *w = x;
  if (h)
    *h = y;
  return window;
}
void host_window_give(void *p) { (void)p; }
void host_window_watch(void (*fn)(void)) { (void)fn; }
void host_window_points(float *w, float *h) {
  int x, y;
  SDL_GetWindowSize(window, &x, &y);
  *w = x;
  *h = y;
}
void host_window_sizes(int *w, int *h, float *x, float *y) {
  host_window_pixels(w, h);
  host_window_points(x, y);
}
float host_display_scale(void) { return 1; }
int host_full_screen_switch(void) { return 0; }
int host_window_full_screen(void) { return 1; }
void host_window_set_full_screen(int on) { (void)on; }
static int vk(SDL_Keycode k) {
  if (k >= SDLK_a && k <= SDLK_z)
    return k - 32;
  switch (k) {
  case SDLK_UP:
    return 0x26;
  case SDLK_DOWN:
    return 0x28;
  case SDLK_LEFT:
    return 0x25;
  case SDLK_RIGHT:
    return 0x27;
  case SDLK_RETURN:
    return 13;
  case SDLK_ESCAPE:
    return 27;
  case SDLK_SPACE:
    return 32;
  case SDLK_TAB:
    return 9;
  case SDLK_LSHIFT:
  case SDLK_RSHIFT:
    return 0x10;
  case SDLK_BACKSPACE:
    return 8;
  default:
    return k < 128 ? k : 0;
  }
}
int host_poll_event(host_event *ev, uint32_t wait) {
  SDL_Event e;
  memset(ev, 0, sizeof *ev);
  int got = wait ? SDL_WaitEventTimeout(&e, wait == UINT32_MAX ? -1 : (int)wait)
                 : SDL_PollEvent(&e);
  if (!got)
    return 0;
  if (e.type == SDL_QUIT)
    ev->type = HOST_EV_CLOSE;
  if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
    ev->type = HOST_EV_KEY;
    ev->vk = vk(e.key.keysym.sym);
    ev->down = e.type == SDL_KEYDOWN;
  }
  if (e.type == SDL_CONTROLLERDEVICEADDED) {
    SDL_LockJoysticks();
    const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(e.cdevice.which);
    int slot = -1;
    for (int i = 0; i < 4; i++) {
      if (pads[i] && SDL_JoystickInstanceID(
                         SDL_GameControllerGetJoystick(pads[i])) == id) {
        slot = -1;
        break;
      }
      if (!pads[i] && slot < 0)
        slot = i;
    }
    if (slot >= 0)
      pads[slot] = SDL_GameControllerOpen(e.cdevice.which);
    SDL_UnlockJoysticks();
  } else if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
    SDL_LockJoysticks();
    for (int i = 0; i < 4; i++) {
      if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(
                         pads[i])) == e.cdevice.which) {
        SDL_GameControllerClose(pads[i]);
        pads[i] = NULL;
      }
    }
    SDL_UnlockJoysticks();
  }
  return 1;
}
void host_message_box(const char *text, const char *caption) {
  fprintf(stderr, "%s: %s\n", caption, text);
}
static void callback(void *u, Uint8 *data, int bytes) {
  (void)u;
  audio_fn((float *)data, bytes / (2 * sizeof(float)), audio_user);
}
int host_audio_open(int rate, host_audio_fn fn, void *u) {
  SDL_AudioSpec want = {0};
  audio_fn = fn;
  audio_user = u;
  want.freq = rate;
  want.format = AUDIO_F32SYS;
  want.channels = 2;
  want.samples = 1024;
  want.callback = callback;
  audio = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
  if (audio) {
    fprintf(stderr, "Audio driver=%s rate=%d stereo-f32 device opened\n",
            SDL_GetCurrentAudioDriver(), rate);
    SDL_PauseAudioDevice(audio, 0);
  } else
    fprintf(stderr, "audio: %s\n", SDL_GetError());
  return audio != 0;
}
void host_audio_close(void) {
  if (audio)
    SDL_CloseAudioDevice(audio);
  audio = 0;
}
int host_pad_read(int index, host_pad *p) {
  memset(p, 0, sizeof *p);
  if (index < 0 || index >= 4)
    return 0;
  SDL_LockJoysticks();
  if (!pads[index] || !SDL_GameControllerGetAttached(pads[index])) {
    SDL_UnlockJoysticks();
    return 0;
  }
  SDL_GameController *g = pads[index];
  p->x = SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_LEFTX) / 32768.f;
  p->y = SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_LEFTY) / 32768.f;
  static const SDL_GameControllerButton b[] = {
      SDL_CONTROLLER_BUTTON_A,
      SDL_CONTROLLER_BUTTON_B,
      SDL_CONTROLLER_BUTTON_X,
      SDL_CONTROLLER_BUTTON_Y,
      SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
      SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
      SDL_CONTROLLER_BUTTON_BACK,
      SDL_CONTROLLER_BUTTON_START,
      SDL_CONTROLLER_BUTTON_LEFTSTICK,
      SDL_CONTROLLER_BUTTON_RIGHTSTICK,
      SDL_CONTROLLER_BUTTON_INVALID,
      SDL_CONTROLLER_BUTTON_INVALID,
      SDL_CONTROLLER_BUTTON_DPAD_UP,
      SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
      SDL_CONTROLLER_BUTTON_DPAD_DOWN,
      SDL_CONTROLLER_BUTTON_DPAD_LEFT};
  for (int i = 0; i < 16; i++)
    if (b[i] != SDL_CONTROLLER_BUTTON_INVALID &&
        SDL_GameControllerGetButton(g, b[i]))
      p->buttons |= 1u << i;
  p->lt =
      SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.f;
  p->rt =
      SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.f;
  if (p->lt > .5)
    p->buttons |= 1 << 10;
  if (p->rt > .5)
    p->buttons |= 1 << 11;
  static const char *labels[] = {"A",      "B",     "X",    "Y",   "L1", "R1",
                                 "Select", "Start", "L3",   "R3",  "L2", "R2",
                                 "Up",     "Right", "Down", "Left"};
  for (int i = 0; i < 16; i++)
    snprintf(p->label[i], sizeof p->label[i], "%s", labels[i]);
  p->id =
      1 + (uint64_t)SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g));
  snprintf(p->name, sizeof p->name, "%s", SDL_GameControllerName(g));
  SDL_UnlockJoysticks();
  return 1;
}
void host_safe_area(float *l, float *t, float *r, float *b) {
  *l = *t = *r = *b = 0;
}
void host_text_input(int on) { (void)on; }
int host_keyboard_attached(void) { return 0; }
