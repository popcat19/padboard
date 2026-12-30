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
               .select_target = -1,
               .saved = SPACE_INDEX,
               .hover = -1,
               .dirty = true};
static const char *commands[] = {
    "left",      "right",      "up",        "down",       "select",
    "backspace", "space",      "enter",     "shift",      "hide",
    "show",      "toggle",     "status",    "cursorLeft", "cursorRight",
    "ctrl",      "alt",        "meta",      "nav",        "caps",
    "tab",       "escape",     "delete",    "home",       "end",
    "pageUp",    "pageDown",   "cursorUp",  "cursorDown", "cycle",
    "release",   "lock-shift", "lock-ctrl", "lock-alt",   "lock-meta",
    "jump-nav",  "comb",       "slide"};
static const char *flicks[] = {"select",   "flick-nw", "flick-ne",
                               "flick-sw", "flick-se", "flick-w",
                               "flick-e",  "flick-n",  "flick-s"};
static const char *arrows[] = {"cursorLeft", "cursorRight", "cursorUp",
                               "cursorDown"};

int corner(const char *action) {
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

unsigned modifier(const char *name) {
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

bool repeatable(int key, const char *action) {
  int slot = corner(action);
  if ((size_t)key >= COUNT(keys) || slot < 0)
    return false;
  const char *value = keys[key].values[slot];
  return *value && !modifier(value) && strcmp(value, "caps") &&
         strcmp(value, "nav") && strcmp(value, "hide") &&
         strcmp(value, "comb") && strcmp(value, "slide");
}

unsigned modifiers(void) {
  return board.mods | board.touch_mods | (board.shift_held ? SHIFT : 0);
}

static bool active(const char *name) {
  return (modifier(name) & modifiers()) ||
         (!strcmp(name, "caps") && board.caps) ||
         (!strcmp(name, "nav") && board.nav) ||
         (!strcmp(name, "comb") && !board.combing) ||
         (!strcmp(name, "slide") && board.slide);
}

static const char *center(const Key *k, bool label) {
  const char *s = label ? k->labels[0] : k->values[0];
  unsigned mods = modifiers();
  if (mods & ~SHIFT)
    return s;
  if (mods & SHIFT)
    for (size_t i = 0; i < COUNT(shifted); i++)
      if (!strcmp(s, shifted[i][0]))
        return shifted[i][1];
  static char upper[2];
  if (strlen(s) == 1 && islower((unsigned char)*s) &&
      (board.caps != !!(mods & SHIFT))) {
    upper[0] = (char)toupper((unsigned char)*s);
    return upper;
  }
  return s;
}

void cancel_buttons(void) {
  board.stick_repeat = (Repeat){0};
  board.select_target = -1;
  board.remote_hold = NULL;
}

void cancel_holds(void) {
  cancel_buttons();
  drop_touches();
}

void leave_nav(void) { board.nav = board.jumping = false; }

static void return_from_nav(void) {
  if (board.jumping) {
    board.selection = board.previous_key;
    board.nav = board.previous_nav;
    board.jumping = false;
  }
}

void release_modifiers(void) {
  return_from_nav();
  set_combing(false);
  clear_touches();
  board.mods = board.locks = board.output_mods = 0;
  board.caps = board.nav = board.shift_held = false;
  cancel_holds();
  board.dirty = true;
}

void restore_board(unsigned key, unsigned mods, unsigned locks) {
  if (key >= COUNT(keys) || (mods & ~(SHIFT | CTRL | ALT | META)) ||
      (locks & ~mods))
    return;
  board.selection = key;
  board.mods = mods;
  board.locks = locks;
}

static void change_modifier(unsigned mod, bool lock) {
  if ((board.locks & mod) || ((board.mods & mod) && !lock)) {
    board.mods &= ~mod;
    board.locks &= ~mod;
  } else {
    if (lock)
      board.locks |= mod;
    board.mods |= mod;
  }
  board.feedback = board.locks & mod ? THUMP : TICK;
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
  if (!strcmp(action, "jump-nav") || !strcmp(action, "cycle")) {
    cancel_stick();
    cancel_holds();
    cancel_left();
    if (!strcmp(action, "jump-nav")) {
      if (board.jumping)
        return_from_nav();
      else {
        board.previous_key = board.selection;
        board.previous_nav = board.nav;
        board.jumping = board.nav = true;
        board.selection = NAV_INDEX;
      }
      return "";
    }
    return_from_nav();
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
      if (board.preview)
        cancel_stick();
      board.select_target = -1;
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
    return_from_nav();
    board.nav = board.shift_held = false;
    board.output_mods = 0;
    set_combing(false);
    cancel_stick();
    cancel_holds();
    clear_touches();
    board.closed = true;
  } else if (!strcmp(action, "comb")) {
    cancel_stick();
    cancel_holds();
    set_combing(!board.combing);
    board.feedback = TICK;
  } else if (!strcmp(action, "slide")) {
    cancel_stick();
    clear_touches();
    board.slide = !board.slide;
    board.feedback = TICK;
  } else if (!strcmp(action, "caps")) {
    board.caps = !board.caps;
    board.feedback = TICK;
  } else if (!strcmp(action, "nav")) {
    board.feedback = TICK;
    cancel_left();
    if (board.jumping)
      return_from_nav();
    else
      board.nav = !board.nav;
  } else {
    board.output_mods = modifiers();
    if (board.output_mods == SHIFT && strlen(action) == 1)
      board.output_mods = 0;
    board.mods = board.locks;
    board.feedback = TICK;
    return action;
  }
  return "";
}

typedef struct {
  double x, y, w, h;
} Rect;
static Rect bounds(const Key *k, int width, int height) {
  double dx = (width - 12.) / COLUMNS, dy = (height - 44) / 4.;
  return (Rect){8 + k->x * dx, 8 + k->y * dy, k->width * dx - 4, dy - 4};
}
bool is_space(int index) { return index == SPACE_INDEX; }

double space_travel(int width, int height) {
  return bounds(&keys[SPACE_INDEX], width, height).w / 2;
}

int hit(double x, double y, int width, int height) {
  for (size_t i = 0; i < COUNT(keys); i++) {
    Rect r = bounds(&keys[i], width, height);
    if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
      return (int)i;
  }
  return -1;
}
static void color(cairo_t *c, unsigned rgb, double alpha) {
  cairo_set_source_rgba(c, (rgb >> 16) / 255., ((rgb >> 8) & 255) / 255.,
                        (rgb & 255) / 255., alpha);
}
static void box(cairo_t *c, Rect b, int r, unsigned rgb) {
  // Replace the panel under each key so overlapping fills stay at 80%.
  cairo_save(c);
  cairo_set_operator(c, CAIRO_OPERATOR_SOURCE);
  color(c, rgb, .8);
  cairo_new_sub_path(c);
  cairo_arc(c, b.x + b.w - r, b.y + r, r, -M_PI_2, 0);
  cairo_arc(c, b.x + b.w - r, b.y + b.h - r, r, 0, M_PI_2);
  cairo_arc(c, b.x + r, b.y + b.h - r, r, M_PI_2, M_PI);
  cairo_arc(c, b.x + r, b.y + r, r, M_PI, 3 * M_PI_2);
  cairo_close_path(c);
  cairo_fill(c);
  cairo_restore(c);
}
static void text(cairo_t *c, double x, double y, const char *s, unsigned rgb,
                 int size, bool bold) {
  color(c, rgb, 1.);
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
static const char *compact(const char *label) {
  for (size_t i = 0; i < COUNT(compact_labels); i++)
    if (!strcmp(label, compact_labels[i][0]))
      return compact_labels[i][1];
  return label;
}

void draw(unsigned char *data, int width, int height, double scale) {
  cairo_surface_t *surface = cairo_image_surface_create_for_data(
      data, CAIRO_FORMAT_ARGB32, width, height, width * 4);
  cairo_t *c = cairo_create(surface);
  cairo_scale(c, scale, scale);
  width = (int)lround(width / scale);
  height = (int)lround(height / scale);
  box(c, (Rect){0, 0, width, height}, 16, PANEL_RGB);
  for (int i = 0; i < (int)COUNT(keys); i++) {
    const Key *k = &keys[i];
    Rect r = bounds(k, width, height);
    const char *drag = NULL;
    bool selected = i == board.selection, pressed = touched(i, &drag);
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
    int preview = pressed             ? corner(drag)
                  : i == board.origin ? corner(board.preview)
                                      : -1;
    const char *s = preview > 0 && *k->labels[preview] ? k->labels[preview]
                                                       : center(k, true);
    if (r.w < 48)
      s = compact(s);
    int size = r.w < 48 || (!strcmp(k->values[0], "nav")) ? 16 : 24;
    if (strlen(s) > 1 && (unsigned char)*s < 128)
      size = r.w < 32 ? 8 : r.w < 56 ? 12 : 16;
    if (r.w < 80 && !strcmp(k->values[0], "nav"))
      size = 11;
    text(c, r.x + r.w / 2, r.y + r.h / 2, s,
         bright     ? FLOOR_RGB
         : selected ? ACTIVE_RGB
                    : LABEL_RGB,
         size, selected || bright);
    const int dx[] = {0, -1, 1, -1, 1, -1, 1, 0, 0},
              dy[] = {0, -1, -1, 1, 1, 0, 0, -1, 1};
    for (int j = 1; j <= 8; j++) {
      const char *hint = k->labels[j];
      // Letters have no corners in slide mode.
      if (!*hint || (board.slide && k->y < 3))
        continue;
      bool nav = !strcmp(k->values[0], "nav");
      bool ctrl = !strcmp(k->values[0], "ctrl");
      bool narrow = r.w < 52;
      // Diagonal labels do not fit beside the arrows on a narrow Nav key.
      if (nav && narrow && dx[j] && dy[j])
        continue;
      if ((nav && r.w < 110) || narrow || (i == SPACE_INDEX && r.w < 140))
        hint = compact(hint);
      int font = r.w >= 60 ? 11 : 8;
      if (nav && r.w < 110)
        font = 8;
      if (ctrl)
        font = narrow ? 7 : 9;
      double pad = fmax(font, strlen(hint) * font * 0.30 + 3);
      if (ctrl && narrow)
        pad = r.w * .25;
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
  const char *footer;
  if (!board.combing)
    footer = width < 660
                 ? "POINT  /  A Click  /  X Right  /  RS Scroll  /  Select Type"
                 : "POINT   /   A Click   /   X Right click   /   B Back   /   "
                   "Y Forward   /   RS Scroll   /   Select Type";
  else if (board.selection == SPACE_INDEX)
    footer = "RS   5 across / 3 vertical   /   L3 Cycle";
  else
    footer =
        width < 660
            ? "TYPE  /  A Type  /  B Esc  /  X Alt  /  Y Ctrl  /  Select "
              "Point"
            : "TYPE   /   A Type   /   B Esc   /   X Alt   /   Y Ctrl   /  "
              " Start Tab   /   L3 Cycle   /   Select Point";
  if (board.slide)
    footer = "SLIDE   /   Keys stay held   /   Flick Meta up-right to exit";
  if (board.nav) {
    if (board.jumping)
      footer = board.combing ? "D-pad + LS Cursor   /   Start Return"
                             : "D-pad Cursor   /   Start Return";
    else
      footer = board.combing ? "D-pad + LS Cursor   /   R3 on Nav to exit"
                             : "D-pad Cursor   /   R3 on Nav to exit";
  }
  char state[96] = {0};
  if (modifiers()) {
    const char *labels[] = {"Shift", "Ctrl", "Alt", "Meta"};
    for (unsigned i = 0; i < 4; i++)
      if (modifiers() & (1u << i)) {
        strcat(state, labels[i]);
        if ((board.touch_mods & (1u << i)) || (i == 0 && board.shift_held))
          strcat(state, " [held]   ");
        else
          strcat(state, board.locks & (1u << i) ? " [lock]   " : " [once]   ");
      }
    footer = state;
  }
  text(c, width / 2., height - 20, footer, LABEL_RGB, 12, false);
  cairo_destroy(c);
  cairo_surface_flush(surface);
  cairo_surface_destroy(surface);
}
