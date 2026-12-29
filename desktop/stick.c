// Purpose: Resolve flicks, Space caret combing and left-stick D-pad steps.
#include "board.h"
#include "layout.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Comb stick_comb, left_comb;
static bool left_blocked, left_displaced;
static int steps;
static bool blocked, displaced;
static long peak;

int caret_steps(void) { return steps; }

// Coordinates follow screen axes. Lock only after crossing the first tooth.
static int sample(Comb *state, double x, double y, double horizontal,
                  double vertical, bool left) {
  if (hypot(x / horizontal, y / vertical) < 3000. / 32767) {
    *state = (Comb){0};
    return 0;
  }
  bool up_down =
      state->axis == VERTICAL || (state->axis == FREE && fabs(y) > fabs(x));
  double value = up_down ? y / vertical : x / horizontal;
  // Reserve the outer 10% for the second LS step on sticks with a short rim.
  double travel = fabs(value);
  double edge = travel + .5 / 32767;
  // LS keeps its high-water mark until center or a deliberate reversal.
  if (left && edge < 1. / 3)
    return 0;
  if (value * state->teeth < 0)
    state->teeth = 0;
  int before = abs(state->teeth), after = before;
  if (left)
    after = edge >= .9 ? 2 : after > 0 ? after : 1;
  else {
    int count = up_down ? 3 : 5;
    while (after > 0 && travel < (double)after / count - .03)
      after--;
    while (after < count && edge >= (double)(after + 1) / count)
      after++;
  }
  if (after)
    state->axis = up_down ? VERTICAL : HORIZONTAL;
  int sign = value < 0 ? -1 : 1;
  state->teeth = sign * after;
  return after > before ? sign * (after - before) : 0;
}

int comb(Comb *state, double x, double y, double horizontal, double vertical) {
  return sample(state, x, y, horizontal, vertical, false);
}

const char *caret_action(const Comb *state, int delta) {
  if (!delta)
    return "";
  if (state->axis == VERTICAL)
    return delta < 0 ? "cursorUp" : "cursorDown";
  return delta < 0 ? "cursorLeft" : "cursorRight";
}

static const char *peak_direction;
static int64_t deadline, started, peak_started;
int64_t now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
int stick_timeout(void) {
  if (!peak)
    return -1;
  int64_t remaining = deadline - now_ms();
  return remaining > 0 ? (int)remaining : 0;
}

void arm_repeat(Repeat *timer, int key, const char *action, int64_t time) {
  timer->due = repeatable(key, action) ? time + 400 : 0;
}

int repeat_timeout(int64_t time) {
  int64_t due = board.pointer_repeat.due;
  if (!due || (board.stick_repeat.due && board.stick_repeat.due < due))
    due = board.stick_repeat.due;
  return !due ? -1 : due <= time ? 0 : (int)(due - time);
}

static bool fire(Repeat *timer, int64_t time) {
  if (!timer->due || time < timer->due)
    return false;
  timer->due = time + 72;
  timer->fired = true;
  return true;
}

// Repeats type without a tick, so a held key does not buzz.
static const char *repeat(const char *action) {
  const char *output = dispatch(action);
  board.feedback = SILENT;
  return output;
}

const char *repeat_due(int64_t time) {
  if (fire(&board.pointer_repeat, time)) {
    if (board.pressed != board.selection)
      leave_nav();
    board.selection = board.pressed;
    return repeat(board.drag ? board.drag : "select");
  }
  if (fire(&board.stick_repeat, time)) {
    board.selection = board.origin;
    return repeat(board.preview);
  }
  return "";
}

static void reset(void) {
  board.stick_repeat = (Repeat){0};
  if (peak)
    board.dirty = true;
  peak = 0;
  board.preview = NULL;
}

void cancel_stick(void) {
  blocked = displaced;
  stick_comb = (Comb){0};
  reset();
}

const char *flick(int key, double x, double y) {
  const char *const *value = keys[key].values;
  if (fabs(x) * 100 < fabs(y) * 41) {
    if (*value[y > 0 ? 7 : 8])
      return y > 0 ? "flick-n" : "flick-s";
    // Without a straight label, take the nearest labeled corner on that side.
    int left = y > 0 ? 1 : 3;
    if (!*value[left + (x >= 0)] && *value[left + (x < 0)])
      x = x < 0 ? 1 : -1;
  } else if (fabs(y) * 100 < fabs(x) * 41) {
    if (*value[x > 0 ? 6 : 5])
      return x > 0 ? "flick-e" : "flick-w";
    int top = x < 0 ? 1 : 2;
    if (!*value[top + 2 * (y <= 0)] && *value[top + 2 * (y > 0)])
      y = y > 0 ? -1 : 1;
  }
  if (x < 0)
    return y > 0 ? "flick-nw" : "flick-sw";
  return y > 0 ? "flick-ne" : "flick-se";
}

static bool coordinates(const char *packet, long *x, long *y) {
  char *end;
  *x = strtol(packet, &end, 10);
  if (end == packet || *end != ' ' || *x < -32767 || *x > 32767)
    return false;
  const char *second = end + 1;
  *y = strtol(second, &end, 10);
  return end != second && !*end && *y >= -32767 && *y <= 32767;
}

void cancel_left(void) {
  left_blocked = left_displaced;
  left_comb = (Comb){0};
}

void set_combing(bool enabled) {
  left_displaced = false;
  cancel_left();
  board.combing = enabled;
}

const char *left_stick(const char *packet) {
  steps = 0;
  long x, y;
  if (!board.combing || !coordinates(packet, &x, &y))
    return "";
  left_displaced = hypot(x, y) >= 3000;
  if (left_blocked) {
    left_blocked = left_displaced;
    return "";
  }
  int delta = sample(&left_comb, x, -y, 32767, 32767, true);
  if (!delta)
    return "";
  cancel_stick();
  cancel_holds();
  steps = abs(delta);
  if (left_comb.axis == VERTICAL)
    return delta < 0 ? "up" : "down";
  return delta < 0 ? "left" : "right";
}

const char *stick(const char *packet) {
  steps = 0;
  if (!strcmp(packet, "shift-down") || !strcmp(packet, "shift-up")) {
    board.shift_held = !strcmp(packet, "shift-down");
    board.dirty = true;
    return "";
  }
  if (!strcmp(packet, "ctrl") || !strcmp(packet, "alt")) {
    board.remote_hold = NULL;
    return dispatch(packet);
  }
  if (!strcmp(packet, "cycle") || !strcmp(packet, "release"))
    return dispatch(packet);
  if (!strncmp(packet, "repeat-", 7)) {
    if (!board.remote_hold || strcmp(packet + 7, board.remote_hold))
      return "";
    if (!strcmp(board.remote_hold, "select") &&
        board.select_target != board.selection) {
      board.remote_hold = NULL;
      return "";
    }
    return repeat(board.remote_hold);
  }
  static const char *const buttons[] = {
      "select",      "enter",    "space",     "backspace", "left",
      "right",       "up",       "down",      "escape",    "cursorLeft",
      "cursorRight", "cursorUp", "cursorDown"};
  for (size_t i = 0; i < sizeof(buttons) / sizeof(*buttons); i++) {
    if (strcmp(packet, buttons[i]))
      continue;
    if (peak)
      cancel_stick();
    cancel_holds();
    if (strcmp(packet, "escape") &&
        (strcmp(packet, "select") || repeatable(board.selection, packet))) {
      board.remote_hold = buttons[i];
      board.select_target = board.selection;
    }
    return dispatch(buttons[i]);
  }
  if (!strcmp(packet, "probe"))
    return "";
  if (!strcmp(packet, "reset"))
    return dispatch("release");
  long x, y;
  if (!coordinates(packet, &x, &y))
    return "";
  if (stick_timeout() == 0)
    cancel_stick();
  int64_t time = now_ms();
  deadline = time + 5000;
  long magnitude = x * x + y * y;
  displaced = magnitude >= 3000L * 3000;
  if (blocked) {
    if (magnitude < 3000L * 3000)
      blocked = false;
    return "";
  }
  if (!peak && (stick_comb.axis != FREE || board.selection == SPACE_INDEX)) {
    if (board.selection != SPACE_INDEX) {
      cancel_stick();
      return "";
    }
    int delta = comb(&stick_comb, x, -y, 32767, 32767);
    if (delta)
      cancel_holds();
    steps = abs(delta);
    return caret_action(&stick_comb, delta);
  }
  if (magnitude < 9000L * 9000 && peak) {
    bool fired = board.stick_repeat.fired;
    bool quick = time - started < 400;
    const char *direction = quick ? peak_direction : board.preview;
    bool lock = time - (quick ? peak_started : started) >= 600;
    reset();
    if (fired)
      return "";
    board.selection = board.origin;
    return activate(direction, lock);
  }
  if (magnitude >= 18000L * 18000) {
    if (!peak) {
      board.origin = board.selection;
      cancel_holds();
    }
    // Preserve the peak for quick flicks, but follow a held turn below it.
    const char *next = flick(board.origin, x, y);
    if (!board.preview || strcmp(board.preview, next)) {
      // Recentring can arrive as two axis events. Keep the held direction
      // and its lock time through that brief intermediate direction.
      if (board.preview && time - started >= 400) {
        peak_direction = board.preview;
        peak_started = started;
      }
      started = time;
      arm_repeat(&board.stick_repeat, board.origin, next, time);
      board.dirty = true;
      board.preview = next;
    }
    if (magnitude >= peak) {
      peak = magnitude;
      peak_direction = next;
      peak_started = started;
    }
  }
  return "";
}
