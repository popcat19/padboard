// Purpose: Resolve corner flicks on release or comb the caret on Space.
#include "board.h"
#include "layout.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int teeth, steps;
static bool blocked, displaced;
static long peak;

int caret_steps(void) { return steps; }

static int comb(long x) {
  if (x * teeth < 0)
    teeth = 0;
  int sign = x < 0 ? -1 : 1;
  int before = abs(teeth), after = before;
  long travel = labs(x) * 100;
  // Each threshold rearms only after another 3% of inward travel.
  while (after > 0 && travel < (after * 20 - 3) * 32767L)
    after--;
  while (after < 5 && travel >= (after + 1) * 20 * 32767L - 50)
    after++;
  teeth = sign * after;
  return after > before ? after - before : 0;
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
  teeth = 0;
  reset();
}

const char *stick(const char *packet) {
  steps = 0;
  if (!strcmp(packet, "cycle") || !strcmp(packet, "space") ||
      !strcmp(packet, "backspace") || !strcmp(packet, "release"))
    return dispatch(packet);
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
  if (!peak && (teeth || board.selection == SPACE_INDEX)) {
    if (board.selection != SPACE_INDEX) {
      teeth = 0;
      blocked = magnitude >= 3000L * 3000;
      return "";
    }
    steps = comb(x);
    return !steps ? "" : x < 0 ? "cursorLeft" : "cursorRight";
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
    if (labs(x) * 100 < labs(y) * 41)
      direction = y > 0 ? "flick-n" : "flick-s";
    else if (labs(y) * 100 < labs(x) * 41)
      direction = x > 0 ? "flick-e" : "flick-w";
    else if (x < 0)
      direction = y > 0 ? "flick-nw" : "flick-sw";
    else
      direction = y > 0 ? "flick-ne" : "flick-se";
    if (!board.preview || strcmp(board.preview, direction)) {
      started = now();
      board.dirty = true;
    }
    board.preview = direction;
  }
  return "";
}
