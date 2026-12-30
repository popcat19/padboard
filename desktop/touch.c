// Purpose: Track every finger, hold modifiers while touched and slide between
// held keys.
#include "board.h"
#include "layout.h"
#include <stdlib.h>
#include <string.h>

// Long enough for a quick tap to latch, short enough to hold for a click.
enum { HOLD = 250, FINGERS = 10 };

typedef struct {
  bool down, dead, combed, caps, slide;
  int id, key, code;
  unsigned mod, mods;
  double x, y;
  int64_t since;
  const char *drag;
  Repeat repeat;
  Comb comb;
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
  if (f->combed || f->repeat.fired)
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

void touch_down(int id, double x, double y, int64_t now) {
  int key = hit(x, y, area_width, area_height);
  Finger *f = NULL;
  for (int i = 0; i < FINGERS && !f; i++)
    if (!fingers[i].down)
      f = &fingers[i];
  if (key < 0 || !f || find(id))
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

static void comb_space(Finger *f, double dx, double dy) {
  int delta =
      comb(&f->comb, dx, -dy, space_travel(area_width, area_height), 36);
  if (!delta)
    return;
  f->combed = true;
  f->repeat.due = 0;
  leave_nav();
  board.selection = f->key;
  const char *action = caret_action(&f->comb, delta);
  for (int i = 0; i < abs(delta); i++)
    type_key(dispatch(action));
  play_haptic(take_feedback());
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
    comb_space(f, dx, dy);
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
