// Purpose: Resolve keyboard actions and paint the same geometry used for hit
// testing.
#include "board.h"
#include "layout.h"
#include "palette.h"
#include <cairo.h>
#include <ctype.h>
#include <math.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
Board board = {.selection = START,
               .saved = SPACE_INDEX,
               .hover = -1,
               .pressed = -1,
               .dirty = true};
static const char *commands[] = {
    "left",        "right", "up",      "down",       "select",
    "backspace",   "space", "enter",   "shift",      "symbols",
    "hide",        "show",  "toggle",  "status",     "cursorLeft",
    "cursorRight", "ctrl",  "alt",     "meta",       "fn",
    "nav",         "caps",  "tab",     "escape",     "delete",
    "home",        "end",   "pageUp",  "pageDown",   "cursorUp",
    "cursorDown",  "cycle", "release", "lock-shift", "lock-ctrl",
    "lock-alt"};
static const char *flicks[] = {"select",   "flick-nw", "flick-ne",
                               "flick-sw", "flick-se", "flick-w",
                               "flick-e",  "flick-n",  "flick-s"};
static const char *arrows[] = {"cursorLeft", "cursorRight", "cursorUp",
                               "cursorDown"};

static int corner(const char *action) {
  if (action)
    for (int i = 0; i < (int)COUNT(flicks); i++)
      if (!strcmp(action, flicks[i]))
        return i;
  return -1;
}

bool valid(const char *action) {
  for (size_t i = 0; i < COUNT(commands); i++)
    if (!strcmp(action, commands[i]))
      return true;
  return corner(action) >= 0;
}

static unsigned modifier(const char *name) {
  if (!strcmp(name, "shift"))
    return SHIFT;
  if (!strcmp(name, "ctrl"))
    return CTRL;
  if (!strcmp(name, "alt"))
    return ALT;
  if (!strcmp(name, "meta"))
    return META;
  return 0;
}

static bool active(const char *name) {
  return (modifier(name) & board.mods) ||
         (!strcmp(name, "caps") && board.caps) ||
         (!strcmp(name, "fn") && board.fn) ||
         (!strcmp(name, "nav") && board.nav) ||
         (!strcmp(name, "symbols") && board.symbols);
}

static const char *center(const Key *k, bool label) {
  if (k->y == 0 && board.fn)
    return k->values[1];
  if (board.symbols && strlen(k->values[0]) == 1) {
    for (int i = 2; i <= 4; i++)
      if (strlen(k->values[i]) == 1)
        return k->values[i];
  }
  const char *s = label ? k->labels[0] : k->values[0];
  if (board.mods & ~SHIFT)
    return s;
  if ((board.mods & SHIFT) && (!strcmp(s, "'") || !strcmp(s, "/")))
    return k->values[2];
  static char upper[2];
  if (strlen(s) == 1 && islower((unsigned char)*s) &&
      (board.caps != !!(board.mods & SHIFT))) {
    upper[0] = (char)toupper((unsigned char)*s);
    return upper;
  }
  return s;
}

void release_modifiers(void) {
  board.mods = board.locks = board.output_mods = 0;
  board.caps = board.fn = false;
  board.pressed = -1;
  board.dirty = true;
}

static void change_modifier(unsigned mod, bool lock) {
  if ((board.locks & mod) || ((board.mods & mod) && !lock)) {
    board.mods &= ~mod;
    board.locks &= ~mod;
  } else {
    if (lock || mod == META)
      board.locks |= mod;
    board.mods |= mod;
  }
}

const char *dispatch(const char *action) { return activate(action, false); }

const char *activate(const char *action, bool long_press) {
  if (!valid(action))
    return NULL;
  if (!strcmp(action, "status") || !strcmp(action, "show"))
    return "";
  board.dirty = true;
  if (!strcmp(action, "release")) {
    cancel_stick();
    release_modifiers();
    return "";
  }
  if (!strcmp(action, "cycle")) {
    cancel_stick();
    int old = board.selection;
    board.selection = board.saved;
    board.saved = old;
    board.nav = false;
    return "";
  }
  for (int i = 0; i < 4; i++)
    if (!strcmp(action, commands[i])) {
      if (board.nav) {
        action = arrows[i];
        break;
      }
      board.selection = keys[board.selection].moves[i];
      return "";
    }
  const Key *key = &keys[board.selection];
  int c = corner(action);
  if (c >= 0)
    action = c ? key->values[c] : center(key, false);
  if (!*action)
    return "";
  if (!strncmp(action, "lock-", 5)) {
    long_press = true;
    action += 5;
  }
  unsigned mod = modifier(action);
  if (mod)
    change_modifier(mod, long_press);
  else if (!strcmp(action, "hide") || !strcmp(action, "toggle")) {
    release_modifiers();
    board.closed = true;
  } else if (!strcmp(action, "caps"))
    board.caps = !board.caps;
  else if (!strcmp(action, "symbols")) {
    board.symbols = !board.symbols;
    board.fn = false;
  } else if (!strcmp(action, "fn")) {
    board.fn = !board.fn;
    board.symbols = false;
  } else if (!strcmp(action, "nav"))
    board.nav = !board.nav;
  else {
    board.output_mods = board.mods;
    if (!(board.mods & ~SHIFT) && strlen(action) == 1 &&
        isalpha((unsigned char)*action))
      board.output_mods &= ~SHIFT;
    board.mods = board.locks;
    board.fn = false;
    return action;
  }
  return "";
}

typedef struct {
  double x, y, w, h;
} Rect;
static Rect bounds(const Key *k, int width, int height) {
  double dx = (width - 12) / 100., dy = (height - 44) / 4.;
  return (Rect){8 + k->x * dx, 8 + k->y * dy, k->width * dx - 4, dy - 4};
}
int hit(double x, double y, int width, int height) {
  for (size_t i = 0; i < COUNT(keys); i++) {
    Rect r = bounds(&keys[i], width, height);
    if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
      return (int)i;
  }
  return -1;
}
static void color(cairo_t *c, unsigned rgb) {
  cairo_set_source_rgb(c, (rgb >> 16) / 255., ((rgb >> 8) & 255) / 255.,
                       (rgb & 255) / 255.);
}
static void box(cairo_t *c, Rect b, int r, unsigned rgb) {
  color(c, rgb);
  cairo_new_sub_path(c);
  cairo_arc(c, b.x + b.w - r, b.y + r, r, -M_PI_2, 0);
  cairo_arc(c, b.x + b.w - r, b.y + b.h - r, r, 0, M_PI_2);
  cairo_arc(c, b.x + r, b.y + b.h - r, r, M_PI_2, M_PI);
  cairo_arc(c, b.x + r, b.y + r, r, M_PI, 3 * M_PI_2);
  cairo_close_path(c);
  cairo_fill(c);
}
static void text(cairo_t *c, double x, double y, const char *s, unsigned rgb,
                 int size, bool bold) {
  color(c, rgb);
  cairo_select_font_face(
      c, ((unsigned char)*s) >= 128 ? "DejaVu Sans" : "Fredoka",
      CAIRO_FONT_SLANT_NORMAL,
      bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(c, size);
  cairo_text_extents_t t;
  cairo_text_extents(c, s, &t);
  cairo_move_to(c, x - t.width / 2 - t.x_bearing,
                y - t.height / 2 - t.y_bearing);
  cairo_show_text(c, s);
}
void draw(unsigned char *data, int width, int height) {
  cairo_surface_t *surface = cairo_image_surface_create_for_data(
      data, CAIRO_FORMAT_ARGB32, width, height, width * 4);
  cairo_t *c = cairo_create(surface);
  box(c, (Rect){0, 0, width, height}, 16, PANEL_RGB);
  for (int i = 0; i < (int)COUNT(keys); i++) {
    const Key *k = &keys[i];
    Rect r = bounds(k, width, height);
    bool selected = i == board.selection, pressed = i == board.pressed;
    bool bright = selected || active(k->values[0]) || pressed;
    unsigned fill = bright ? (pressed    ? ACTIVE_RGB
                              : selected ? FOCUS_RGB
                                         : ACTIVE_RGB)
                           : KEY_RGB;
    if (i == board.saved && !pressed) {
      box(c, r, 8, bright ? HINT_RGB : ACTIVE_RGB);
      box(c, (Rect){r.x + 2, r.y + 2, r.w - 4, r.h - 4}, 6, fill);
    } else
      box(c, r, 8, fill);
    int preview = i == board.origin ? corner(board.preview) : -1;
    const char *s = preview > 0 && *k->labels[preview] ? k->labels[preview]
                                                       : center(k, true);
    int size = r.w < 48 || (!strcmp(k->values[0], "nav")) ? 16 : 24;
    if (strlen(s) > 1 && (unsigned char)*s < 128)
      size = r.w < 56 ? 12 : 16;
    text(c, r.x + r.w / 2, r.y + r.h / 2, s,
         bright     ? FLOOR_RGB
         : selected ? ACTIVE_RGB
                    : LABEL_RGB,
         size, selected || bright);
    const int dx[] = {0, -1, 1, -1, 1, -1, 1, 0, 0},
              dy[] = {0, -1, -1, 1, 1, 0, 0, -1, 1};
    for (int j = 1; j <= 8; j++) {
      const char *hint = k->labels[j];
      if (!*hint)
        continue;
      if (!strcmp(k->values[0], "nav") && r.w < 84 && j <= 4) {
        const char *shortcuts[] = {"", "H", "⇞", "E", "⇟"};
        hint = shortcuts[j];
      }
      int font = r.w >= 64 ? 12 : 8;
      double pad =
          strlen(hint) >= 3 && (unsigned char)*hint < 128 ? font * 1.8 : font;
      double x = r.x + r.w / 2 + dx[j] * (r.w / 2 - pad),
             y = r.y + r.h / 2 + dy[j] * (r.h / 2 - font);
      bool on = active(k->values[j]) || preview == j;
      text(c, x, y, hint,
           bright ? FLOOR_RGB
           : on   ? FOCUS_RGB
                  : LABEL_RGB,
           font, on);
    }
  }
  const char *footer = width < 560
                           ? "L3 Type   /   R3 Cycle   /   R Flick"
                           : "Padboard     /     D-pad  Move     /     L3  "
                             "Type     /     R3  Cycle     /     R  Flick     "
                             "/     Start  Close";
  if (board.selection == SPACE_INDEX)
    footer = "R   Move caret     /     R3   Cycle     /     L3   Space";
  if (board.nav)
    footer = width < 400
                 ? "Navigation   /   Select nav to exit"
                 : "Navigation    /    D-pad  Cursor    /    L3 on nav to exit";
  char state[96] = {0};
  if (board.mods) {
    const char *labels[] = {"Shift", "Ctrl", "Alt", "Meta"};
    for (unsigned i = 0; i < 4; i++)
      if (board.mods & (1u << i)) {
        strcat(state, labels[i]);
        strcat(state, board.locks & (1u << i) ? " [lock]   " : " [once]   ");
      }
    footer = state;
  }
  text(c, width / 2., height - 20, footer, LABEL_RGB, 12, false);
  cairo_destroy(c);
  cairo_surface_flush(surface);
  cairo_surface_destroy(surface);
}
