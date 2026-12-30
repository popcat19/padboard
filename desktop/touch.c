// Purpose: Track every finger, hold modifiers while touched and slide between
// held keys.
#include "board.h"
#include "layout.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// Long enough for a quick tap to latch, short enough to hold for a click.
enum { HOLD = 250, FINGERS = 10 };

typedef struct {
  bool active, tracking, vertical;
  double x, y, speed, distance;
  int64_t moved, sent;
} Caret;

typedef struct {
  bool down, dead, caps, slide;
  int id, key, code;
  unsigned mod, mods;
  double x, y;
  int64_t since;
  const char *drag;
  Repeat repeat;
  Caret caret;
} Finger;

static Finger fingers[FINGERS];
static int area_width, area_height;

void touch_area(int width, int height) {
  area_width = width;
  area_height = height;
}

static Finger *find(int id) {
  for (int i = 0; i < FINGERS; i++)
    if (fingers[i].down && fingers[i].id == id)
      return &fingers[i];
  return NULL;
}

bool touching(void) {
  for (int i = 0; i < FINGERS; i++)
    if (fingers[i].down)
      return true;
  return false;
}

bool touched(int key, const char **drag) {
  for (int i = 0; i < FINGERS; i++)
    if (fingers[i].down && !fingers[i].dead && fingers[i].key == key) {
      *drag = fingers[i].drag;
      return true;
    }
  return false;
}

static unsigned center_modifier(int key) {
  return modifier(keys[key].values[0]);
}

static const char *value(const Finger *f) {
  return keys[f->key].values[f->drag ? corner(f->drag) : 0];
}

static bool momentary(const Finger *f) {
  return modifier(value(f)) || !strcmp(value(f), "caps");
}

static bool holding(const Finger *f) { return f->mod || f->caps || f->code; }

static void count_modifiers(void) {
  board.touch_mods = 0;
  for (int i = 0; i < FINGERS; i++)
    if (fingers[i].down)
      board.touch_mods |= fingers[i].mod;
}

static void engage(Finger *f) {
  f->repeat.due = 0;
  f->mod = modifier(value(f));
  if (!f->mod)
    f->caps = board.caps = true;
  count_modifiers();
  board.dirty = true;
}

// Lifting a held modifier also clears its earlier latch or lock.
static void let_go(Finger *f) {
  if (f->code) {
    int code = f->code;
    f->code = 0;
    bool shared = false;
    for (int i = 0; i < FINGERS; i++)
      shared |= fingers[i].down && fingers[i].code == code;
    if (!shared)
      release_key(code);
  }
  board.mods &= ~f->mod;
  board.locks &= ~f->mod;
  if (f->caps)
    board.caps = false;
  f->mod = 0;
  f->caps = false;
  count_modifiers();
}

static void select_key(int key) {
  if (key != board.selection)
    leave_nav();
  board.selection = key;
}

static void hold_center(Finger *f) {
  select_key(f->key);
  const char *text = activate("select", false);
  take_feedback();
  f->code = *text ? press_key(text) : 0;
}

static bool slides(int key) { return keys[key].y < 3; }

static bool held_in_slide(int key) {
  const char *name = keys[key].values[0];
  return strcmp(name, "meta") && strcmp(name, "nav");
}

static void arm(Finger *f, int64_t now) {
  f->since = now;
  arm_repeat(&f->repeat, f->key, f->drag ? f->drag : "select", now);
  if (momentary(f))
    f->repeat.due = now + HOLD;
}

static void commit(Finger *f) {
  if (f->caret.active || f->repeat.fired)
    return;
  select_key(f->key);
  // A modifier held at press time still applies if it lifts first.
  board.touch_mods |= f->mods;
  const char *text = activate(f->drag ? f->drag : "select", false);
  count_modifiers();
  take_feedback();
  if (*text)
    type_key(text);
}

static bool swiping(void) {
  for (int i = 0; i < FINGERS; i++)
    if (fingers[i].down && !fingers[i].dead && fingers[i].caret.active)
      return true;
  return false;
}

void touch_down(int id, double x, double y, int64_t now) {
  int key = hit(x, y, area_width, area_height);
  Finger *f = NULL;
  for (int i = 0; i < FINGERS && !f; i++)
    if (!fingers[i].down)
      f = &fingers[i];
  // A finger resting beside a swipe would otherwise type.
  if (key < 0 || !f || find(id) || swiping())
    return;
  cancel_stick();
  cancel_buttons();
  // Settle earlier fingers first so rolled keys keep their press order.
  for (int i = 0; i < FINGERS; i++) {
    Finger *other = &fingers[i];
    if (!other->down || other->dead || holding(other))
      continue;
    if (momentary(other))
      engage(other);
    else if (!center_modifier(other->key)) {
      other->dead = true;
      commit(other);
    }
  }
  *f = (Finger){.down = true, .id = id, .key = key, .x = x, .y = y};
  f->mods = board.touch_mods;
  if (board.slide && held_in_slide(key)) {
    f->slide = true;
    if (momentary(f))
      engage(f);
    else
      hold_center(f);
  } else
    arm(f, now);
  board.dirty = true;
  play_haptic(TICK);
}

// Latched modifiers survive, so a selection can continue over several swipes.
static void move_caret(Finger *f, int steps) {
  leave_nav();
  board.selection = f->key;
  const char *action = f->caret.vertical
                           ? (steps < 0 ? "cursorUp" : "cursorDown")
                           : (steps < 0 ? "cursorLeft" : "cursorRight");
  unsigned latched = board.mods;
  for (int i = 0; i < abs(steps); i++) {
    const char *text = dispatch(action);
    board.mods = latched;
    type_key(text);
  }
  take_feedback();
  if (f->caret.speed <= 1.5)
    play_haptic(TICK);
}

// Follows Unexpected Keyboard's space bar: a short swipe moves one step, a
// longer one tracks the finger and speeds up with it.
static void swipe_space(Finger *f, double x, double y, int64_t now) {
  Caret *c = &f->caret;
  double key = key_pitch(area_width), swipe = key * .6, step = key * .3;
  if (!c->active) {
    double dx = x - f->x, dy = y - f->y;
    if (fabs(dx) + fabs(dy) < swipe)
      return;
    *c = (Caret){.active = true,
                 .vertical = fabs(dy) > fabs(dx),
                 .x = x,
                 .y = y,
                 .speed = .5};
    f->repeat.due = 0;
    move_caret(f, (c->vertical ? dy : dx) < 0 ? -1 : 1);
    return;
  }
  double dx = x - c->x, dy = y - c->y, travel = fabs(dx) + fabs(dy);
  if (!c->tracking) {
    if (travel < swipe + step)
      return;
    c->tracking = true;
    c->moved = now;
  }
  double rate = c->speed / step;
  if (c->vertical)
    rate *= .5;
  else if (modifiers() & CTRL)
    rate *= .25;
  c->distance += (c->vertical ? dy : dx) * rate;
  int64_t elapsed = now - c->moved;
  if (elapsed > 0) {
    // Upstream measures pixels on a phone whose keys are about 108 wide.
    double target = fmin(4, 1 + travel / key * 108 / (double)elapsed);
    c->speed += (target - c->speed) * (1 - pow(.95, (double)elapsed));
  }
  c->moved = now;
  c->x = x;
  c->y = y;
  int steps = (int)c->distance;
  if (!steps || now - c->sent < 20)
    return;
  c->distance -= steps;
  c->sent = now;
  move_caret(f, steps);
}

void touch_move(int id, double x, double y, int64_t now) {
  Finger *f = find(id);
  if (!f || f->dead)
    return;
  if (f->slide) {
    int key = hit(x, y, area_width, area_height);
    if (!f->code || !slides(f->key) || key < 0 || key == f->key || !slides(key))
      return;
    let_go(f);
    f->key = key;
    hold_center(f);
    board.dirty = true;
    play_haptic(TICK);
    return;
  }
  double dx = x - f->x, dy = f->y - y;
  if (is_space(f->key)) {
    swipe_space(f, x, y, now);
    return;
  }
  const char *next =
      dx * dx + dy * dy >= 12 * 12 ? flick(f->key, dx, dy) : NULL;
  // A resting finger drifts, so only a labeled corner ends a modifier hold.
  if (next && center_modifier(f->key) && !*keys[f->key].values[corner(next)])
    next = NULL;
  if (next == f->drag)
    return;
  let_go(f);
  f->drag = next;
  arm(f, now);
  board.dirty = true;
}

void touch_up(int id, int64_t now) {
  Finger *f = find(id);
  if (!f)
    return;
  Finger last = *f;
  if (holding(f))
    let_go(f);
  *f = (Finger){0};
  board.dirty = true;
  if (last.dead || last.slide || holding(&last) ||
      (momentary(&last) && now - last.since >= HOLD))
    return;
  commit(&last);
}

void touch_cancel(int id) {
  Finger *f = find(id);
  if (!f)
    return;
  let_go(f);
  *f = (Finger){0};
  board.dirty = true;
}

void drop_touches(void) {
  for (int i = 0; i < FINGERS; i++)
    if (fingers[i].down && !holding(&fingers[i]) && !momentary(&fingers[i]))
      fingers[i].dead = true;
}

void clear_touches(void) {
  for (int i = 0; i < FINGERS; i++)
    if (fingers[i].down)
      touch_cancel(fingers[i].id);
}

int64_t touch_deadline(void) {
  int64_t due = 0;
  for (int i = 0; i < FINGERS; i++) {
    const Finger *f = &fingers[i];
    if (f->down && !f->dead && f->repeat.due && (!due || f->repeat.due < due))
      due = f->repeat.due;
  }
  return due;
}

const char *touch_due(int64_t now) {
  for (int i = 0; i < FINGERS; i++) {
    Finger *f = &fingers[i];
    if (!f->down || f->dead || !f->repeat.due || now < f->repeat.due)
      continue;
    if (momentary(f)) {
      engage(f);
      return "";
    }
    fire(&f->repeat, now);
    select_key(f->key);
    return repeat(f->drag ? f->drag : "select");
  }
  return "";
}
