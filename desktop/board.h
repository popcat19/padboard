// Purpose: Define desktop keyboard state and the compositor boundary.
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct {
  int x, y, width;
  const char *values[9], *labels[9];
  int moves[4];
} Key;

enum { SHIFT = 1, CTRL = 2, ALT = 4, META = 8 };
typedef struct {
  int selection, saved, hover, pressed, origin;
  bool caps, nav, closed, dirty, shift_held;
  unsigned mods, locks, output_mods;
  const char *preview, *drag;
} Board;

typedef struct {
  int teeth;
  enum { FREE, HORIZONTAL, VERTICAL } axis;
} Comb;

extern Board board;
unsigned modifiers(void);
int comb(Comb *state, double x, double y, double horizontal, double vertical);
const char *caret_action(const Comb *state, int steps);
bool is_space(int index);
double space_travel(int width, int height);
bool refresh_palette(void);
bool valid(const char *action);
const char *dispatch(const char *action);
const char *activate(const char *action, bool long_press);
void release_modifiers(void);
void close_overlay(void);
const char *flick(double x, double y);
const char *stick(const char *packet);
int stick_timeout(void);
void cancel_stick(void);
int caret_steps(void);
int hit(double x, double y, int width, int height);
void draw(unsigned char *data, int width, int height);
int open_overlay(void);
int update_overlay(bool readable);
bool type_key(const char *text);
