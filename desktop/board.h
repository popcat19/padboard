// Purpose: Define desktop keyboard state and the compositor boundary.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
  int x, y, width;
  const char *values[9], *labels[9];
  int moves[4];
} Key;

typedef struct {
  int64_t due;
  bool fired;
} Repeat;

typedef enum { SILENT, TICK, THUMP } Feedback;
enum { SHIFT = 1, CTRL = 2, ALT = 4, META = 8 };
typedef struct {
  int selection, saved, hover, origin;
  bool caps, nav, closed, dirty, shift_held;
  bool jumping, previous_nav, combing, slide;
  int previous_key;
  unsigned mods, locks, output_mods, touch_mods;
  const char *preview, *remote_hold;
  Repeat stick_repeat;
  int select_target;
  Feedback feedback;
} Board;

typedef struct {
  int teeth;
  enum { FREE, HORIZONTAL, VERTICAL } axis;
} Comb;

extern Board board;
unsigned modifiers(void);
unsigned modifier(const char *name);
int corner(const char *action);
int comb(Comb *state, double x, double y, double horizontal, double vertical);
const char *caret_action(const Comb *state, int steps);
bool is_space(int index);
double space_travel(int width, int height);
bool refresh_palette(void);
bool valid(const char *action);
const char *dispatch(const char *action);
const char *activate(const char *action, bool long_press);
void cancel_buttons(void);
void cancel_holds(void);
void release_modifiers(void);
void restore_board(unsigned key, unsigned mods, unsigned locks);
void close_overlay(void);
const char *flick(int key, double x, double y);
const char *stick(const char *packet);
const char *left_stick(const char *packet);
void set_combing(bool enabled);
void cancel_left(void);
void leave_nav(void);
int stick_timeout(void);
bool repeatable(int key, const char *action);
int64_t now_ms(void);
void arm_repeat(Repeat *timer, int key, const char *action, int64_t time);
bool fire(Repeat *timer, int64_t time);
const char *repeat(const char *action);
int repeat_timeout(int64_t time);
const char *repeat_due(int64_t time);
void cancel_stick(void);
int caret_steps(void);
int hit(double x, double y, int width, int height);
void draw(unsigned char *data, int width, int height, double scale);
int open_overlay(void);
int update_overlay(bool readable);
bool type_key(const char *text);
int press_key(const char *text);
void release_key(int code);
void touch_area(int width, int height);
void touch_down(int id, double x, double y, int64_t now);
void touch_move(int id, double x, double y, int64_t now);
void touch_up(int id, int64_t now);
void touch_cancel(int id);
bool touching(void);
bool touched(int key, const char **drag);
void drop_touches(void);
void clear_touches(void);
int64_t touch_deadline(void);
const char *touch_due(int64_t now);
void open_haptic(void);
void close_haptic(void);
void play_haptic(Feedback feedback);
Feedback take_feedback(void);
