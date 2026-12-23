// Purpose: Resolve corner flicks on release or comb the caret on Space.
#include "board.h"
#include "layout.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Comb stick_comb;
static int steps;
static bool blocked, displaced;
static long peak;

int caret_steps(void) { return steps; }

// Coordinates follow screen axes. Lock only after crossing the first tooth.
int comb(Comb *state, double x, double y, double horizontal, double vertical) {
  if (hypot(x / horizontal, y / vertical) < 3000. / 32767) {
    *state = (Comb){0};
    return 0;
  }
  bool up_down =
      state->axis == VERTICAL || (state->axis == FREE && fabs(y) > fabs(x));
  double value = up_down ? y / vertical : x / horizontal;
  int count = up_down ? 3 : 5;
  if (value * state->teeth < 0)
    state->teeth = 0;
  int before = abs(state->teeth), after = before;
  double travel = fabs(value);
  while (after > 0 && travel < (double)after / count - .03)
    after--;
  while (after < count && travel + .5 / 32767 >= (double)(after + 1) / count)
    after++;
  if (after)
    state->axis = up_down ? VERTICAL : HORIZONTAL;
  int sign = value < 0 ? -1 : 1;
  state->teeth = sign * after;
  return after > before ? sign * (after - before) : 0;
}

const char *caret_action(const Comb *state, int delta) {
  if (!delta)
    return "";
  if (state->axis == VERTICAL)
    return delta < 0 ? "cursorUp" : "cursorDown";
  return delta < 0 ? "cursorLeft" : "cursorRight";
}

static const char *direction;
static int64_t deadline, started;
static int64_t now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
int stick_timeout(void) {
  if (!peak)
    return -1;
  int64_t remaining = deadline - now();
  return remaining > 0 ? (int)remaining : 0;
}

static void reset(void) {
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

const char *flick(double x, double y) {
  if (fabs(x) * 100 < fabs(y) * 41)
    return y > 0 ? "flick-n" : "flick-s";
  if (fabs(y) * 100 < fabs(x) * 41)
    return x > 0 ? "flick-e" : "flick-w";
  if (x < 0)
    return y > 0 ? "flick-nw" : "flick-sw";
  return y > 0 ? "flick-ne" : "flick-se";
}

const char *stick(const char *packet) {
  steps = 0;
  if (!strcmp(packet, "shift-down") || !strcmp(packet, "shift-up")) {
    board.shift_held = !strcmp(packet, "shift-down");
    board.dirty = true;
    return "";
  }
  if (!strcmp(packet, "select") || !strcmp(packet, "enter") ||
      !strcmp(packet, "cycle") || !strcmp(packet, "space") ||
      !strcmp(packet, "backspace") || !strcmp(packet, "release"))
    return dispatch(packet);
  if (!strcmp(packet, "probe"))
    return "";
  if (!strcmp(packet, "reset"))
    return dispatch("release");
  char *end;
  long x = strtol(packet, &end, 10);
  if (end == packet || *end != ' ' || x < -32767 || x > 32767)
    return "";
  const char *second = end + 1;
  long y = strtol(second, &end, 10);
  if (end == second || *end || y < -32767 || y > 32767)
    return "";
  if (stick_timeout() == 0)
    cancel_stick();
  deadline = now() + 5000;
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
    steps = abs(delta);
    return caret_action(&stick_comb, delta);
  }
  if (magnitude < 9000L * 9000 && peak) {
    reset();
    board.selection = board.origin;
    return activate(direction, now() - started >= 600);
  }
  if (magnitude >= 18000L * 18000 && magnitude >= peak) {
    if (!peak)
      board.origin = board.selection;
    // Keep the full vector when the two axes arrive in separate packets.
    peak = magnitude;
    direction = flick(x, y);
    if (!board.preview || strcmp(board.preview, direction)) {
      started = now();
      board.dirty = true;
    }
    board.preview = direction;
  }
  return "";
}
