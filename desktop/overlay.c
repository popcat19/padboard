// Purpose: Host a non-interactive-keyboard layer with pointer and touch input.
#include "board.h"
#include "layer.h"
#include "virtual.h"
#include <errno.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-cursor.h>
#include <xkbcommon/xkbcommon.h>

static struct wl_display *display;
static struct wl_compositor *compositor;
static struct wl_seat *seat;
static struct wl_shm *shm;
static struct zwlr_layer_shell_v1 *shell;
static struct zwp_virtual_keyboard_manager_v1 *manager;
static struct zwp_virtual_keyboard_v1 *keyboard;
static struct wl_surface *surface, *cursor_surface;
static struct wl_cursor_theme *theme;
static uint32_t seat_name;
static struct xkb_keymap *map;
static int width, height, inset;
// Share of the usable screen height in percent. 0 keeps the compact panel.
static int fill;
static double unit = 1;
static struct {
  struct wl_output *output;
  char name[32];
} outputs[8];
static int output_count;
static int finger = -1;
static struct wl_pointer *pointer;
static struct wl_touch *touch;
static uint32_t modifier_masks[4];
static unsigned held;
static uint32_t pressed_at;
static Comb pointer_comb;
static bool combed;
static wl_fixed_t pointer_x, pointer_y, start_x, start_y;

static uint32_t millis(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint32_t)(now.tv_sec * 1000 + now.tv_nsec / 1000000);
}

static void mask(unsigned mods) {
  uint32_t bits = 0;
  for (unsigned i = 0; i < 4; i++)
    if (mods & (1u << i))
      bits |= modifier_masks[i];
  zwp_virtual_keyboard_v1_modifiers(keyboard, bits, 0, 0, 0);
}

static void sync_keys(unsigned target) {
  const unsigned codes[] = {KEY_LEFTSHIFT, KEY_LEFTCTRL, KEY_LEFTALT,
                            KEY_LEFTMETA};
  for (unsigned i = 0; i < 4; i++) {
    unsigned bit = 1u << i;
    if (!((target ^ held) & bit))
      continue;
    held ^= bit;
    zwp_virtual_keyboard_v1_key(keyboard, millis(), codes[i],
                                (held & bit) ? WL_KEYBOARD_KEY_STATE_PRESSED
                                             : WL_KEYBOARD_KEY_STATE_RELEASED);
    mask(held);
  }
}

static int flush_display(void) {
  while (wl_display_flush(display) < 0) {
    if (errno != EAGAIN)
      return -1;
    struct pollfd p = {wl_display_get_fd(display), POLLOUT, 0};
    if (poll(&p, 1, 500) <= 0)
      return -1;
  }
  return 0;
}

void close_overlay(void) {
  if (!display)
    return;
  if (keyboard) {
    sync_keys(0);
    mask(0);
    zwp_virtual_keyboard_v1_destroy(keyboard);
    // The compositor drops unread requests once the socket closes, which would
    // leave a latched modifier held for every later key.
    wl_display_roundtrip(display);
  }
  wl_display_disconnect(display);
}

static bool init_keyboard(void) {
  struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  if (!context)
    return false;
  map = xkb_keymap_new_from_names(
      context,
      &(struct xkb_rule_names){.layout = "us", .variant = "", .options = ""},
      XKB_KEYMAP_COMPILE_NO_FLAGS);
  xkb_context_unref(context);
  if (!map)
    return false;
  const char *names[] = {XKB_MOD_NAME_SHIFT, XKB_MOD_NAME_CTRL,
                         XKB_MOD_NAME_ALT, XKB_MOD_NAME_LOGO};
  for (unsigned i = 0; i < 4; i++) {
    xkb_mod_index_t index = xkb_keymap_mod_get_index(map, names[i]);
    if (index >= 32)
      return false;
    modifier_masks[i] = 1u << index;
  }
  char *keymap = xkb_keymap_get_as_string(map, XKB_KEYMAP_FORMAT_TEXT_V1);
  if (!keymap)
    return false;
  size_t len = strlen(keymap) + 1;
  int fd = memfd_create("padboard-keymap", MFD_CLOEXEC);
  if (fd < 0 || write(fd, keymap, len) != (ssize_t)len)
    return false;
  keyboard =
      zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(manager, seat);
  zwp_virtual_keyboard_v1_keymap(keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd,
                                 len);
  close(fd);
  free(keymap);
  return true;
}

bool type_key(const char *text) {
  static const struct {
    const char *name;
    xkb_keysym_t symbol;
  } specials[] = {{"space", XKB_KEY_space},
                  {"enter", XKB_KEY_Return},
                  {"backspace", XKB_KEY_BackSpace},
                  {"cursorLeft", XKB_KEY_Left},
                  {"cursorRight", XKB_KEY_Right},
                  {"cursorUp", XKB_KEY_Up},
                  {"cursorDown", XKB_KEY_Down},
                  {"escape", XKB_KEY_Escape},
                  {"tab", XKB_KEY_Tab},
                  {"delete", XKB_KEY_Delete},
                  {"home", XKB_KEY_Home},
                  {"end", XKB_KEY_End},
                  {"pageUp", XKB_KEY_Page_Up},
                  {"pageDown", XKB_KEY_Page_Down}};
  xkb_keysym_t symbol = strlen(text) == 1
                            ? (unsigned char)text[0]
                            : xkb_keysym_from_name(text, XKB_KEYSYM_NO_FLAGS);
  for (size_t i = 0; i < sizeof(specials) / sizeof(*specials); i++)
    if (!strcmp(text, specials[i].name))
      symbol = specials[i].symbol;
  if (symbol == XKB_KEY_NoSymbol)
    return false;
  for (xkb_keycode_t code = 9; code <= xkb_keymap_max_keycode(map); code++) {
    for (unsigned level = 0; level < 2; level++) {
      const xkb_keysym_t *syms;
      if (xkb_keymap_key_get_syms_by_level(map, code, 0, level, &syms) != 1 ||
          syms[0] != symbol)
        continue;
      uint32_t ms = millis();
      unsigned effective = board.output_mods | (level ? SHIFT : 0);
      // Uppercase and shifted punctuation need a temporary level, not a held
      // key.
      if (effective != held)
        mask(effective);
      zwp_virtual_keyboard_v1_key(keyboard, ms, code - 8,
                                  WL_KEYBOARD_KEY_STATE_PRESSED);
      zwp_virtual_keyboard_v1_key(keyboard, ms, code - 8,
                                  WL_KEYBOARD_KEY_STATE_RELEASED);
      if (effective != held)
        mask(held);
      sync_keys(modifiers());
      return true;
    }
  }
  return false;
}

static int at(wl_fixed_t x, wl_fixed_t y) {
  return hit((wl_fixed_to_double(x) - inset) / unit,
             wl_fixed_to_double(y) / unit, (int)lround(width / unit),
             (int)lround(height / unit));
}
static void press(int key, wl_fixed_t x, wl_fixed_t y) {
  cancel_stick();
  cancel_holds();
  pointer_comb = (Comb){0};
  combed = false;
  start_x = x;
  start_y = y;
  pressed_at = millis();
  arm_repeat(&board.pointer_repeat, key, "select", now_ms());
  board.pressed = key;
  board.drag = NULL;
  board.dirty = true;
  if (key >= 0)
    play_haptic(TICK);
}

static void preview_drag(wl_fixed_t x, wl_fixed_t y) {
  double dx = wl_fixed_to_double(x - start_x) / unit;
  double dy = wl_fixed_to_double(start_y - y) / unit;
  if (is_space(board.pressed)) {
    int delta = comb(
        &pointer_comb, dx, -dy,
        space_travel((int)lround(width / unit), (int)lround(height / unit)),
        36);
    if (delta) {
      combed = true;
      board.pointer_repeat.due = 0;
      leave_nav();
      board.selection = board.pressed;
      const char *action = caret_action(&pointer_comb, delta);
      for (int i = 0; i < abs(delta); i++)
        type_key(dispatch(action));
      play_haptic(take_feedback());
    }
    return;
  }
  const char *next = dx * dx + dy * dy >= 12 * 12 ? flick(board.pressed, dx, dy) : NULL;
  if (next != board.drag) {
    pressed_at = millis();
    board.drag = next;
    arm_repeat(&board.pointer_repeat, board.pressed, next ? next : "select",
               now_ms());
    board.dirty = true;
  }
}

static void release(bool commit) {
  if (commit && !combed && !board.pointer_repeat.fired && board.pressed >= 0) {
    if (board.pressed != board.selection)
      leave_nav();
    board.selection = board.pressed;
    const char *text = activate(board.drag ? board.drag : "select",
                                millis() - pressed_at >= 600);
    if (*text)
      type_key(text);
    sync_keys(modifiers());
    // The press already ticked. Only a lock needs its own pulse.
    if (take_feedback() == THUMP)
      play_haptic(THUMP);
  }
  board.pointer_repeat = (Repeat){0};
  board.pressed = -1;
  board.drag = NULL;
  board.dirty = true;
}
static void motion(void *data, struct wl_pointer *p, uint32_t time,
                   wl_fixed_t x, wl_fixed_t y) {
  pointer_x = x;
  pointer_y = y;
  int key = at(x, y);
  if (finger >= 0 || board.pressed >= 0) {
    board.hover = key;
    if (finger < 0)
      preview_drag(x, y);
    return;
  }
  if (key != board.hover || (key >= 0 && key != board.selection)) {
    if (key >= 0) {
      if (key != board.selection)
        leave_nav();
      board.selection = key;
    }
    board.hover = key;
    board.dirty = true;
  }
}
static void enter(void *data, struct wl_pointer *p, uint32_t serial,
                  struct wl_surface *s, wl_fixed_t x, wl_fixed_t y) {
  if (theme) {
    struct wl_cursor *cursor = wl_cursor_theme_get_cursor(theme, "left_ptr");
    if (cursor && cursor->image_count) {
      struct wl_cursor_image *image = cursor->images[0];
      wl_pointer_set_cursor(p, serial, cursor_surface, image->hotspot_x,
                            image->hotspot_y);
      wl_surface_attach(cursor_surface, wl_cursor_image_get_buffer(image), 0,
                        0);
      wl_surface_damage(cursor_surface, 0, 0, image->width, image->height);
      wl_surface_commit(cursor_surface);
    }
  }
  // Enter can be synthetic on reopen, even with the pointer held still.
  pointer_x = x;
  pointer_y = y;
  board.hover = at(x, y);
  board.dirty = true;
}
static void leave(void *data, struct wl_pointer *p, uint32_t serial,
                  struct wl_surface *s) {
  board.hover = -1;
  if (finger < 0)
    release(false);
}
static void button(void *data, struct wl_pointer *p, uint32_t serial,
                   uint32_t time, uint32_t btn, uint32_t state) {
  if (btn != BTN_LEFT || finger >= 0)
    return;
  if (state == WL_POINTER_BUTTON_STATE_PRESSED)
    press(board.hover, pointer_x, pointer_y);
  else
    release(true);
}
static void axis(void *data, struct wl_pointer *p, uint32_t time, uint32_t axis,
                 wl_fixed_t value) {}
static const struct wl_pointer_listener pointer_events = {.enter = enter,
                                                          .leave = leave,
                                                          .motion = motion,
                                                          .button = button,
                                                          .axis = axis};

static void down(void *data, struct wl_touch *t, uint32_t serial, uint32_t time,
                 struct wl_surface *s, int32_t id, wl_fixed_t x, wl_fixed_t y) {
  if (finger >= 0)
    return;
  finger = id;
  press(at(x, y), x, y);
}
static void drag(void *data, struct wl_touch *t, uint32_t time, int32_t id,
                 wl_fixed_t x, wl_fixed_t y) {
  if (finger == id && board.pressed >= 0)
    preview_drag(x, y);
}
static void up(void *data, struct wl_touch *t, uint32_t serial, uint32_t time,
               int32_t id) {
  if (finger != id)
    return;
  finger = -1;
  release(true);
}
static void frame(void *data, struct wl_touch *t) {}
static void cancel(void *data, struct wl_touch *t) {
  finger = -1;
  release(false);
}
static const struct wl_touch_listener touch_events = {
    .down = down, .up = up, .motion = drag, .frame = frame, .cancel = cancel};

static void capabilities(void *data, struct wl_seat *s, uint32_t caps) {
  if (caps & WL_SEAT_CAPABILITY_POINTER) {
    if (!pointer) {
      pointer = wl_seat_get_pointer(s);
      wl_pointer_add_listener(pointer, &pointer_events, NULL);
    }
  } else if (pointer) {
    wl_pointer_destroy(pointer);
    pointer = NULL;
    leave(NULL, NULL, 0, NULL);
  }
  if (caps & WL_SEAT_CAPABILITY_TOUCH) {
    if (!touch) {
      touch = wl_seat_get_touch(s);
      wl_touch_add_listener(touch, &touch_events, NULL);
    }
  } else if (touch) {
    wl_touch_destroy(touch);
    touch = NULL;
    cancel(NULL, NULL);
  }
}
static const struct wl_seat_listener seat_events = {.capabilities =
                                                        capabilities};

static void output_geometry(void *data, struct wl_output *o, int32_t x,
                            int32_t y, int32_t w, int32_t h, int32_t subpixel,
                            const char *make, const char *model,
                            int32_t transform) {}
static void output_mode(void *data, struct wl_output *o, uint32_t flags,
                        int32_t w, int32_t h, int32_t refresh) {}
static void output_done(void *data, struct wl_output *o) {}
static void output_scale(void *data, struct wl_output *o, int32_t factor) {}
static void output_name(void *data, struct wl_output *o, const char *name) {
  snprintf(data, sizeof(outputs[0].name), "%s", name);
}
static void output_description(void *data, struct wl_output *o,
                               const char *description) {}
static const struct wl_output_listener output_events = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
    .name = output_name,
    .description = output_description};

static void global(void *data, struct wl_registry *reg, uint32_t name,
                   const char *interface, uint32_t version) {
#define BIND(obj, protocol)                                                    \
  if (!obj && !strcmp(interface, protocol##_interface.name))                   \
  obj = wl_registry_bind(reg, name, &protocol##_interface, 1)
  BIND(compositor, wl_compositor);
  BIND(shm, wl_shm);
  if (!seat && !strcmp(interface, wl_seat_interface.name))
    seat_name = name;
  BIND(seat, wl_seat);
  BIND(shell, zwlr_layer_shell_v1);
  BIND(manager, zwp_virtual_keyboard_manager_v1);
#undef BIND
  // Names arrived in version 4. Older compositors choose the output.
  if (!strcmp(interface, wl_output_interface.name) && version >= 4 &&
      output_count < 8) {
    struct wl_output *o = wl_registry_bind(reg, name, &wl_output_interface, 4);
    outputs[output_count].output = o;
    wl_output_add_listener(o, &output_events, outputs[output_count].name);
    output_count++;
  }
}
static void removed(void *data, struct wl_registry *reg, uint32_t name) {
  if (name == seat_name)
    board.closed = true;
}
static const struct wl_registry_listener globals = {global, removed};

static void configure(void *data, struct zwlr_layer_surface_v1 *l,
                      uint32_t serial, uint32_t w, uint32_t h) {
  zwlr_layer_surface_v1_ack_configure(l, serial);
  if (!w)
    w = 800;
  if (!h)
    h = 288;
  if (w < 240 || w > 32768 || h < 144 || h > 4096) {
    board.closed = true;
    return;
  }
  width = !fill && w > 816 ? 816 : (int)w;
  height = (int)h;
  inset = ((int)w - width) / 2;
  unit = fill ? fmax(1, fmin(width / 816., height / 288.)) : 1;
  struct wl_region *region = wl_compositor_create_region(compositor);
  wl_region_add(region, inset, 0, width, height);
  wl_surface_set_input_region(surface, region);
  wl_region_destroy(region);
  board.dirty = true;
}
static void closed(void *data, struct zwlr_layer_surface_v1 *l) {
  board.closed = true;
}
static const struct zwlr_layer_surface_v1_listener layer_events = {configure,
                                                                   closed};

static bool paint(void) {
  int total = width + 2 * inset;
  int size = total * height * 4;
  int fd = memfd_create("padboard-surface", MFD_CLOEXEC);
  if (fd < 0 || ftruncate(fd, size) < 0)
    return false;
  unsigned char *pixels =
      mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (pixels == MAP_FAILED)
    return false;
  unsigned char *image = calloc(width * height, 4);
  if (!image)
    return false;
  draw(image, width, height, unit);
  for (int i = 0; i < height; i++)
    memcpy(pixels + 4 * (i * total + inset), image + 4 * i * width, 4 * width);
  free(image);
  munmap(pixels, size);
  struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
  struct wl_buffer *buffer = wl_shm_pool_create_buffer(
      pool, 0, total, height, total * 4, WL_SHM_FORMAT_ARGB8888);
  wl_shm_pool_destroy(pool);
  close(fd);
  wl_surface_attach(surface, buffer, 0, 0);
  wl_surface_damage(surface, 0, 0, total, height);
  wl_surface_commit(surface);
  // This backing file is never reused, so no release callback is needed.
  wl_buffer_destroy(buffer);
  board.dirty = false;
  return true;
}

int update_overlay(bool readable) {
  if (readable && wl_display_dispatch(display) < 0)
    return -1;
  sync_keys(board.closed ? 0 : modifiers());
  if (board.dirty && width && !board.closed && !paint())
    return -1;
  return flush_display();
}

static void measured(void *data, struct zwlr_layer_surface_v1 *l,
                     uint32_t serial, uint32_t w, uint32_t h) {
  zwlr_layer_surface_v1_ack_configure(l, serial);
  *(int *)data = (int)h;
}
static void unmeasured(void *data, struct zwlr_layer_surface_v1 *l) {
  *(int *)data = 0;
}
static const struct zwlr_layer_surface_v1_listener measure_events = {
    measured, unmeasured};

// An unmapped surface anchored to every edge is offered the usable area, which
// already accounts for rotation, scale and bars.
static int usable_height(struct wl_output *output) {
  int area = -1;
  struct wl_surface *s = wl_compositor_create_surface(compositor);
  struct zwlr_layer_surface_v1 *l = zwlr_layer_shell_v1_get_layer_surface(
      shell, s, output, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "padboard-measure");
  zwlr_layer_surface_v1_add_listener(l, &measure_events, &area);
  zwlr_layer_surface_v1_set_anchor(l, ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                          ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT |
                                          ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                          ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM);
  wl_surface_commit(s);
  while (area < 0)
    if (wl_display_dispatch(display) < 0)
      return 0;
  zwlr_layer_surface_v1_destroy(l);
  wl_surface_destroy(s);
  return area;
}

static struct wl_output *chosen_output(void) {
  const char *want = getenv("PADBOARD_OUTPUT");
  for (int i = 0; want && *want && i < output_count; i++)
    if (!strcmp(want, outputs[i].name))
      return outputs[i].output;
  return NULL;
}

int open_overlay(void) {
  display = wl_display_connect(NULL);
  if (!display)
    return -1;
  struct wl_registry *reg = wl_display_get_registry(display);
  wl_registry_add_listener(reg, &globals, NULL);
  if (wl_display_roundtrip(display) < 0 || !seat || !compositor || !shm ||
      !shell || !manager)
    return -1;
  theme = wl_cursor_theme_load(NULL, 24, shm);
  cursor_surface = wl_compositor_create_surface(compositor);
  wl_seat_add_listener(seat, &seat_events, NULL);
  if (!init_keyboard())
    return -1;
  // The registry only announced the outputs, so wait for their names.
  if (wl_display_roundtrip(display) < 0)
    return -1;
  struct wl_output *output = chosen_output();
  const char *share = getenv("PADBOARD_HEIGHT");
  int percent = share ? atoi(share) : 0;
  int area = percent >= 10 && percent <= 100 ? usable_height(output) : 0;
  int target = area * percent / 100;
  fill = target >= 144 ? percent : 0;
  surface = wl_compositor_create_surface(compositor);
  struct zwlr_layer_surface_v1 *l = zwlr_layer_shell_v1_get_layer_surface(
      shell, surface, output, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "padboard");
  zwlr_layer_surface_v1_add_listener(l, &layer_events, NULL);
  zwlr_layer_surface_v1_set_anchor(l, ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                          ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT |
                                          ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM);
  zwlr_layer_surface_v1_set_size(l, 0, fill ? target : 288);
  if (!fill)
    zwlr_layer_surface_v1_set_margin(l, 0, 8, 16, 8);
  zwlr_layer_surface_v1_set_keyboard_interactivity(
      l, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
  wl_surface_commit(surface);
  while (!width && !board.closed)
    if (wl_display_dispatch(display) < 0)
      return -1;
  if (board.closed || update_overlay(false) < 0 ||
      wl_display_roundtrip(display) < 0 || board.closed ||
      update_overlay(false) < 0)
    return -1;
  return wl_display_get_fd(display);
}
