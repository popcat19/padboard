// Purpose: Check desktop rendering, hit bounds and navigation without a
// compositor.
#include "board.h"
#include "layout.h"
#include "palette.h"
#include <assert.h>
#include <cairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char sent[4096];
static void record(char kind, const char *text) {
  size_t used = strlen(sent);
  snprintf(sent + used, sizeof(sent) - used, "%c%s ", kind, text);
}
bool type_key(const char *text) {
  char name[32];
  snprintf(name, sizeof(name), "%s%s%s%s", board.output_mods & CTRL ? "C-" : "",
           board.output_mods & ALT ? "A-" : "",
           board.output_mods & META ? "M-" : "", text);
  record('=', name);
  return true;
}
// Lowercase codes stand in for evdev codes, which ignore Shift.
int press_key(const char *text) {
  record('+', text);
  return *text | 32;
}
void release_key(int code) {
  char name[2] = {(char)code, 0};
  record('-', name);
}
static void expect(const char *want) {
  if (strcmp(sent, want))
    fprintf(stderr, "sent \"%s\", wanted \"%s\"\n", sent, want);
  assert(!strcmp(sent, want));
  *sent = 0;
}

static void locate(const char *name, double *x, double *y) {
  int key = -1;
  for (int i = 0; i < (int)(sizeof(keys) / sizeof(*keys)); i++)
    if (!strcmp(keys[i].values[0], name))
      key = i;
  assert(key >= 0);
  double left = 816, right = 0, top = 288, bottom = 0;
  for (int py = 0; py < 288; py++)
    for (int px = 0; px < 816; px++)
      if (hit(px, py, 816, 288) == key) {
        left = px < left ? px : left;
        right = px > right ? px : right;
        top = py < top ? py : top;
        bottom = py > bottom ? py : bottom;
      }
  *x = (left + right) / 2;
  *y = (top + bottom) / 2;
}
static void touch_start(int id, const char *name, int64_t time) {
  double x, y;
  locate(name, &x, &y);
  touch_area(816, 288);
  touch_down(id, x, y, time);
}
static void touch_drag(int id, const char *name, double dx, double dy,
                       int64_t time) {
  double x, y;
  locate(name, &x, &y);
  touch_move(id, x + dx, y + dy, time);
}

static void touch_hold_test(void) {
  dispatch("release");
  *sent = 0;
  // A quick tap latches for one key.
  touch_start(1, "shift", 0);
  touch_up(1, 100);
  assert(modifiers() == SHIFT);
  touch_start(1, "a", 200);
  touch_up(1, 250);
  assert(!modifiers());
  // A long hold is down only while the finger is, and never latches or locks.
  touch_start(1, "ctrl", 1000);
  assert(!modifiers() && repeat_timeout(1000) == 250);
  assert(!*repeat_due(1250) && modifiers() == CTRL);
  touch_drag(1, "ctrl", 20, 5, 1300);
  assert(modifiers() == CTRL);
  touch_up(1, 3000);
  assert(!modifiers() && !board.locks);
  // Release before the timer runs still counts as a hold.
  touch_start(1, "ctrl", 3100);
  touch_up(1, 3400);
  assert(!modifiers());
  expect("=A ");
  // A second finger types under the hold, more than once.
  touch_start(1, "ctrl", 4000);
  touch_start(2, "c", 4020);
  assert(modifiers() == CTRL);
  touch_up(2, 4060);
  touch_start(2, "v", 4100);
  touch_up(2, 4140);
  assert(modifiers() == CTRL);
  touch_up(1, 4150);
  assert(!modifiers());
  expect("=C-c =C-v ");
  // Gamepad buttons type under a touch hold too.
  touch_start(1, "ctrl", 4500);
  repeat_due(4750);
  board.selection = START;
  assert(!strcmp(stick("select"), "g") && board.output_mods == CTRL);
  assert(modifiers() == CTRL);
  touch_up(1, 4900);
  assert(!modifiers());
  // The modifier may lift first.
  touch_start(1, "shift", 5000);
  touch_start(2, "a", 5020);
  touch_up(1, 5040);
  touch_up(2, 5060);
  expect("=A ");
  assert(!modifiers());
  // Holding clears an earlier latch or lock.
  dispatch("lock-alt");
  touch_start(1, "alt", 6000);
  repeat_due(6250);
  touch_up(1, 6300);
  assert(!modifiers() && !board.locks);
  // A flicked Caps holds as well, and a quick flick still toggles it.
  touch_start(1, "shift", 7000);
  touch_drag(1, "shift", -20, 15, 7050);
  repeat_due(7300);
  assert(board.caps && !modifiers());
  touch_up(1, 7400);
  assert(!board.caps);
  touch_start(1, "shift", 7500);
  touch_drag(1, "shift", -20, 15, 7550);
  touch_up(1, 7600);
  assert(board.caps);
  dispatch("caps");
  // Slow Meta flicks still work after the hold engages.
  set_combing(true);
  touch_start(1, "meta", 8000);
  repeat_due(8250);
  assert(modifiers() == META);
  touch_drag(1, "meta", -20, 15, 8400);
  assert(!modifiers());
  touch_up(1, 8500);
  assert(!board.combing && !modifiers());
  // Rolled letters keep their press order.
  touch_start(1, "a", 9000);
  touch_start(2, "s", 9020);
  touch_up(2, 9040);
  touch_up(1, 9060);
  expect("=a =s ");
  // A held flick repeats and adds nothing on release.
  touch_start(1, "q", 9100);
  touch_drag(1, "q", 15, -15, 9110);
  assert(!strcmp(repeat_due(9510), "1"));
  touch_up(1, 9600);
  expect("");
  clear_touches();
  board.selection = START;
}

static void space_swipe_test(void) {
  dispatch("release");
  *sent = 0;
  // Drift still types a space.
  touch_start(1, "space", 0);
  touch_drag(1, "space", 30, 5, 50);
  touch_up(1, 80);
  expect("=space ");
  // A short swipe moves once, however long the finger rests.
  touch_start(1, "space", 100);
  touch_drag(1, "space", -50, 0, 120);
  touch_drag(1, "space", -100, 0, 140);
  assert(repeat_timeout(140) == -1);
  touch_up(1, 900);
  expect("=cursorLeft ");
  // A long swipe follows the finger and reverses with it.
  touch_start(1, "space", 1000);
  for (int i = 1; i <= 30; i++)
    touch_drag(1, "space", i * 10, 0, 1000 + i * 40);
  assert(strstr(sent, "=cursorRight =cursorRight =cursorRight "));
  assert(!strstr(sent, "Left") && !strstr(sent, "space"));
  *sent = 0;
  for (int i = 29; i >= 0; i--)
    touch_drag(1, "space", i * 10, 0, 2200 + (30 - i) * 40);
  assert(strstr(sent, "=cursorLeft =cursorLeft ") && !strstr(sent, "Right"));
  // Another finger landing during the swipe does nothing.
  *sent = 0;
  touch_start(2, "a", 3500);
  touch_up(2, 3520);
  touch_up(1, 3540);
  expect("");
  // Faster fingers cover more text over the same distance.
  size_t length[2];
  for (int fast = 0; fast < 2; fast++) {
    touch_start(1, "space", 4000);
    for (int i = 1; i <= 20; i++)
      touch_drag(1, "space", i * 10, 0, 4000 + i * (fast ? 4 : 60));
    touch_drag(1, "space", 201, 0, fast ? 4120 : 5300);
    touch_up(1, 5400);
    length[fast] = strlen(sent);
    *sent = 0;
  }
  assert(length[1] > length[0]);
  // Vertical swipes keep their axis.
  touch_start(1, "space", 6000);
  touch_drag(1, "space", 5, -50, 6020);
  touch_drag(1, "space", 60, -60, 6040);
  touch_up(1, 6060);
  expect("=cursorUp ");
  // A latched modifier applies to every step and stays latched.
  dispatch("ctrl");
  touch_start(1, "space", 7000);
  touch_drag(1, "space", 50, 0, 7020);
  touch_up(1, 7040);
  touch_start(1, "space", 7100);
  touch_drag(1, "space", 50, 0, 7120);
  touch_up(1, 7140);
  assert(modifiers() == CTRL);
  expect("=C-cursorRight =C-cursorRight ");
  dispatch("release");
  board.selection = START;
}

static void slide_test(void) {
  dispatch("release");
  *sent = 0;
  touch_start(1, "meta", 0);
  touch_drag(1, "meta", 20, -15, 20);
  touch_up(1, 40);
  assert(board.slide && !modifiers());
  // W to A to D, with drift inside a key and off the panel ignored.
  touch_start(1, "w", 100);
  touch_drag(1, "w", 15, 5, 110);
  touch_drag(1, "a", 0, 0, 200);
  touch_drag(1, "s", 0, 0, 220);
  touch_drag(1, "d", 0, 0, 240);
  touch_move(1, -50, -50, 260);
  expect("+w -w +a -a +s -s +d ");
  // Holds do not repeat here. Clients repeat real keys themselves.
  assert(touch_deadline() == 0);
  // Space and Shift are held beside it.
  touch_start(2, "shift", 300);
  assert(modifiers() == SHIFT);
  touch_start(3, "space", 320);
  touch_drag(3, "space", 60, 0, 330);
  touch_up(3, 340);
  touch_up(2, 350);
  assert(!modifiers());
  // Gamepad input leaves the held key alone.
  stick("right");
  touch_up(1, 400);
  expect("+space -s -d ");
  // Letters do not slide onto the bottom row, nor the other way.
  touch_start(1, "x", 500);
  touch_drag(1, "shift", 0, 0, 510);
  assert(!modifiers());
  touch_up(1, 520);
  touch_start(1, "space", 530);
  touch_drag(1, "b", 0, 0, 540);
  touch_up(1, 550);
  expect("+x -x +space -s ");
  // Two fingers on one key release it once.
  touch_start(1, "w", 600);
  touch_start(2, "w", 610);
  touch_up(1, 620);
  expect("+w +w ");
  touch_up(2, 630);
  expect("-w ");
  // Leaving the mode or closing releases held keys.
  touch_start(1, "w", 700);
  dispatch("slide");
  assert(!board.slide);
  expect("+w -w ");
  touch_up(1, 710);
  dispatch("slide");
  touch_start(1, "d", 800);
  touch_start(2, "ctrl", 810);
  dispatch("hide");
  assert(board.closed && !modifiers());
  expect("+d -d ");
  board.closed = board.slide = false;
  board.selection = START;
}

static void palette_test(void) {
  char dir[] = "build/palette.XXXXXX";
  assert(mkdtemp(dir));
  char *absolute = realpath(dir, NULL);
  assert(absolute && setenv("XDG_CONFIG_HOME", absolute, 1) == 0);
  free(absolute);
  char folder[128], link[160], file[160];
  snprintf(folder, sizeof(folder), "%s/stylix", dir);
  assert(!mkdir(folder, 0700));
  snprintf(link, sizeof(link), "%s/palette.json", folder);
  assert(!refresh_palette());
  for (int i = 0; i < 3; i++) {
    char name[20];
    snprintf(name, sizeof(name), "color%d", i);
    snprintf(file, sizeof(file), "%s/%s", folder, name);
    FILE *f = fopen(file, "w");
    assert(f);
    if (i == 2)
      fputs("{\"base00\":\"0000", f);
    else
      fprintf(f,
              "{\"base00\":\"160909\",\"base01\":\"231010\",\"base02\":"
              "\"381f1f\",\"base04\":\"C76F70\",\"base05\":\"%s\",\"base06\":"
              "\"fbcac8\",\"base07\":\"ffffff\"}",
              i ? "f8a4a3" : "123456");
    fclose(f);
    assert(!symlink(name, link));
    board.dirty = false;
    assert(refresh_palette() == (i < 2));
    assert(board.dirty == (i < 2));
    assert(LABEL_RGB == (i ? 0xf8a4a3 : 0x123456));
    assert(!refresh_palette());
    assert(!unlink(link));
  }
  for (int i = 0; i < 3; i++) {
    snprintf(file, sizeof(file), "%s/color%d", folder, i);
    assert(!unlink(file));
  }
  assert(!rmdir(folder));
  assert(!rmdir(dir));
}

static void corner_test(void) {
  for (int col = 0; col < 10; col++) {
    board.selection = col;
    assert(!*stick("23000 23000"));
    assert(*stick("0 0") == "1234567890"[col]);
    assert(!*stick("-23000 -23000"));
    assert(*stick("0 0") == "!@#$%^&*()"[col]);
    assert(*dispatch("select") == "qwertyuiop"[col]);
  }
  for (int i = 0; i < 12; i++) {
    char name[8];
    snprintf(name, sizeof(name), "F%d", i + 1);
    board.selection = (1 + i / 6) * COLUMNS + i % 6;
    assert(!strcmp(dispatch("flick-ne"), name));
    assert(!strcmp(dispatch("flick-sw"), name));
  }
  board.selection = 0;
  assert(!strcmp(dispatch("flick-nw"), "`"));
  assert(!strcmp(dispatch("flick-se"), "~"));
  dispatch("down");
  assert(!strcmp(dispatch("flick-nw"), "escape"));
  board.selection = SPACE_INDEX - 3;
  assert(!strcmp(dispatch("select"), "tab"));
  board.selection = SPACE_INDEX - 1;
  dispatch("select");
  assert(board.mods == ALT);
  dispatch("space");
  assert(board.output_mods == ALT && !board.mods);
  board.selection = SPACE_INDEX - 4;
  dispatch("select");
  assert(board.mods == SHIFT && !board.locks);
  board.selection = 19;
  assert(!strcmp(dispatch("select"), ":") && !board.output_mods);
  assert(!strcmp(dispatch("select"), ";"));
  assert(!strcmp(dispatch("flick-nw"), "'"));
  assert(!strcmp(dispatch("flick-se"), "\""));
  board.selection = SPACE_INDEX - 4;
  activate("select", true);
  dispatch("space");
  assert(board.mods == SHIFT && board.locks == SHIFT);
  board.selection = 19;
  assert(!strcmp(dispatch("flick-nw"), "'") && !board.output_mods);
  board.selection = 0;
  assert(!strcmp(dispatch("flick-nw"), "`") && !board.output_mods);
  board.selection = SPACE_INDEX - 3;
  assert(!strcmp(dispatch("select"), "tab") && board.output_mods == SHIFT);
  board.selection = SPACE_INDEX - 4;
  dispatch("select");
  assert(!board.mods && !board.locks);
  dispatch("flick-sw");
  assert(board.caps);
  dispatch("flick-sw");
  assert(!board.caps);
  const char *symbols[] = {"<", ">", "?"};
  for (int i = 0; i < 3; i++) {
    board.selection = 27 + i;
    assert(!strcmp(dispatch("flick-nw"), symbols[i]));
    dispatch("shift");
    assert(!strcmp(dispatch("select"), symbols[i]));
  }
  board.selection = SPACE_INDEX + 3;
  assert(!strcmp(dispatch("select"), "enter"));
  dispatch("left");
  assert(!strcmp(dispatch("select"), "backspace"));
  assert(!strcmp(dispatch("flick-ne"), "delete"));
  board.selection = START;
}

static void grid_test(void) {
  assert(COLUMNS == 10 && sizeof(keys) / sizeof(*keys) == 39);
  int thumbs[] = {30, 31, 32, 33, 34, 35, 35, 36, 37, 38};
  for (int col = 0; col < COLUMNS; col++) {
    int x = 6 + 80 * col + 40;
    int thumb = thumbs[col];
    assert(hit(x, 219, 816, 288) == thumb);
    for (int row = 0; row < 3; row++) {
      int index = hit(x, 36 + 61 * row, 816, 288);
      assert(index == row * COLUMNS + col);
      const Key *key = &keys[index];
      assert(key->x == col && key->width == 1);
      assert(key->moves[3] == (row == 2 ? thumb : index + COLUMNS));
      assert(key->moves[2] == (row == 0 ? thumb : index - COLUMNS));
    }
  }
  assert(keys[SPACE_INDEX].x == 5 && keys[SPACE_INDEX].width == 2);
  assert(!strcmp(keys[keys[SPACE_INDEX].moves[2]].values[0], "n"));
  board.selection = SPACE_INDEX;
  dispatch("left");
  assert(!strcmp(keys[board.selection].values[0], "alt"));
  dispatch("left");
  assert(!strcmp(keys[board.selection].values[0], "meta"));
  dispatch("right");
  dispatch("right");
  dispatch("right");
  const char *outputs[] = {"home",     "pageUp",     "end",
                           "pageDown", "cursorLeft", "cursorRight",
                           "cursorUp", "cursorDown"};
  int dx[] = {-1, 1, -1, 1, -1, 1, 0, 0};
  int dy[] = {1, 1, -1, -1, 0, 0, 1, -1};
  for (int i = 0; i < 8; i++)
    assert(!strcmp(dispatch(flick(board.selection, dx[i], dy[i])), outputs[i]));
  dispatch("left");
  assert(board.selection == SPACE_INDEX);
  board.selection = START;
}

static void controller_mod_test(void) {
  board.selection = START;
  for (unsigned i = 0; i < 2; i++) {
    const char *name = i ? "alt" : "ctrl";
    const char *repeat = i ? "repeat-alt" : "repeat-ctrl";
    unsigned mod = i ? ALT : CTRL;
    assert(!strcmp(stick("select"), "g"));
    assert(!*stick(name) && modifiers() == mod);
    assert(!*stick(repeat) && modifiers() == mod);
    assert(!*stick("repeat-select") && modifiers() == mod);
    assert(!*stick("right") && modifiers() == mod);
    assert(!strcmp(stick("select"), "h") && board.output_mods == mod);
    assert(!modifiers());
    assert(!strcmp(stick("repeat-select"), "h") && !board.output_mods);
    assert(!*stick(name) && modifiers() == mod);
    assert(!*stick(name) && !modifiers());
    assert(!*stick(name) && modifiers() == mod);
    assert(!*stick("release") && !modifiers());
    board.selection = START;
  }
}

static void controller_escape_test(void) {
  board.selection = START;
  assert(!strcmp(stick("select"), "g"));
  assert(!strcmp(stick("escape"), "escape"));
  assert(board.selection == START && !board.closed);
  assert(!*stick("repeat-escape") && !*stick("repeat-select"));
  assert(!*stick("ctrl") && modifiers() == CTRL);
  assert(!strcmp(stick("escape"), "escape"));
  assert(board.output_mods == CTRL && !modifiers());
  assert(!*stick("repeat-escape"));
}

static void repeat_test(void) {
  board.selection = START;
  assert(!*stick("repeat-select"));
  assert(!strcmp(stick("select"), "g"));
  assert(!strcmp(stick("repeat-select"), "g"));
  assert(!*stick("right") && !*stick("repeat-right"));
  assert(!strcmp(dispatch("select"), "j") && !*stick("repeat-select"));
  const char *buttons[] = {"backspace", "space", "enter"};
  for (size_t i = 0; i < 3; i++) {
    char packet[32];
    snprintf(packet, sizeof(packet), "repeat-%s", buttons[i]);
    assert(!*stick(packet));
    assert(!strcmp(stick(buttons[i]), buttons[i]));
    assert(!strcmp(stick(packet), buttons[i]));
    dispatch("release");
    assert(!*stick(packet));
  }
  stick("left");
  stick("reset");
  stick("repeat-left");
  assert(board.selection == START + 1);
  stick("right");
  assert(!*stick("repeat-cycle") && board.selection == START + 2);
  board.selection = SPACE_INDEX - 5;
  assert(!*stick("select") && !*stick("repeat-select") && board.mods == CTRL);
  assert(!repeatable(board.selection, "flick-se"));
  assert(!repeatable(SPACE_INDEX - 4, "flick-sw"));
  assert(!repeatable(SPACE_INDEX - 2, "select"));
  assert(!repeatable(SPACE_INDEX - 2, "flick-se"));
  assert(!repeatable(SPACE_INDEX - 2, "flick-sw"));
  board.selection = SPACE_INDEX - 2;
  set_combing(true);
  assert(!*dispatch("flick-sw") && !board.combing && !board.closed);
  assert(!*dispatch("flick-sw") && board.combing);
  set_combing(false);
  assert(!strcmp(flick(2, 0, 20), "flick-ne"));
  assert(!strcmp(flick(2, -3, 20), "flick-ne"));
  assert(!strcmp(flick(2, 20, -3), "flick-ne"));
  assert(!strcmp(flick(2, 3, -20), "flick-sw"));
  assert(!strcmp(flick(2, -20, 3), "flick-sw"));
  assert(!strcmp(flick(2, -20, 20), "flick-nw"));
  assert(!strcmp(flick(0, -3, 20), "flick-nw"));
  assert(!strcmp(flick(0, 3, 20), "flick-ne"));
  board.selection = SPACE_INDEX - 5;
  assert(!repeatable(START, "flick-n"));
  dispatch("release");
  board.selection = SPACE_INDEX + 1;
  assert(!*stick("select") && !*stick("repeat-select") && board.nav);
  assert(!strcmp(stick("down"), "cursorDown"));
  assert(!strcmp(stick("repeat-down"), "cursorDown"));
  dispatch("release");
  board.selection = START;
  touch_start(1, "g", 1000);
  assert(repeat_timeout(1000) == 400 && !*repeat_due(1399));
  assert(!strcmp(repeat_due(1400), "g"));
  assert(repeat_timeout(1400) == 72 && !*repeat_due(1471));
  assert(!strcmp(repeat_due(1472), "g"));
  assert(!strcmp(repeat_due(2500), "g") && !*repeat_due(2500));
  dispatch("release");
  assert(repeat_timeout(2500) == -1);
  board.selection = 0;
  assert(!*stick("23000 23000"));
  int64_t due = board.stick_repeat.due;
  assert(due && !*repeat_due(due - 1));
  assert(!strcmp(repeat_due(due), "1"));
  assert(!strcmp(repeat_due(due + 72), "1"));
  assert(!*stick("0 0") && repeat_timeout(due + 144) == -1);
  assert(!*stick("28000 28000"));
  assert(!*stick("-19000 -19000"));
  assert(!strcmp(repeat_due(board.stick_repeat.due), "!"));
  assert(!*stick("19000 19000"));
  assert(!strcmp(repeat_due(board.stick_repeat.due), "1"));
  stick("cycle");
  assert(!*stick("0 0") && repeat_timeout(now_ms()) == -1);
  assert(!strcmp(stick("32767 0"), "cursorRight") && !board.stick_repeat.due);
  stick("0 0");
  stick("cycle");
  board.selection = START;
}

static void feedback_test(void) {
  board.selection = START;
  take_feedback();
  dispatch("select");
  assert(take_feedback() == TICK && take_feedback() == SILENT);
  dispatch("right");
  assert(take_feedback() == SILENT);
  dispatch("ctrl");
  assert(take_feedback() == TICK);
  dispatch("lock-ctrl");
  assert(take_feedback() == THUMP);
  dispatch("ctrl");
  assert(take_feedback() == TICK && !board.mods);
  stick("space");
  assert(take_feedback() == TICK);
  stick("repeat-space");
  assert(take_feedback() == SILENT);
  dispatch("release");
  board.selection = START;
}

static void navigation_test(void) {
  board.selection = START;
  // The D-pad sends arrows without Nav mode or moving the highlight.
  assert(!strcmp(stick("cursorUp"), "cursorUp"));
  assert(!strcmp(stick("repeat-cursorUp"), "cursorUp"));
  assert(board.selection == START && !board.nav);
  dispatch("release");
  int saved = board.saved;
  assert(!*left_stick("32767 0") && !caret_steps());
  stick("right");
  dispatch("jump-nav");
  assert(board.selection == NAV_INDEX && board.nav && board.jumping);
  assert(!*stick("repeat-right"));
  assert(!strcmp(stick("right"), "cursorRight"));
  dispatch("jump-nav");
  assert(!board.nav && board.selection == START + 1 && board.saved == saved);
  dispatch("nav");
  dispatch("jump-nav");
  dispatch("jump-nav");
  assert(board.nav && board.selection == START + 1);
  dispatch("nav");
  dispatch("comb");
  const char *rim[] = {"-32766 0", "32766 0", "0 32766", "0 -32766"};
  const char *dirs[] = {"left", "right", "up", "down"};
  for (int i = 0; i < 4; i++) {
    assert(!strcmp(left_stick(rim[i]), dirs[i]) && caret_steps() == 2);
    assert(!*left_stick(rim[i]) && !caret_steps());
    assert(!*left_stick("0 0"));
  }
  assert(!strcmp(left_stick("0 29489"), "up") && caret_steps() == 1);
  assert(!strcmp(left_stick("0 29490"), "up") && caret_steps() == 1);
  assert(!*left_stick("0 29000") && !*left_stick("0 32000"));
  assert(!*left_stick("0 28000"));
  assert(!*left_stick("0 30000") && !caret_steps());
  assert(!*left_stick("0 0"));
  assert(!*left_stick("10921 0"));
  assert(!strcmp(left_stick("10922 0"), "right") && caret_steps() == 1);
  assert(!*left_stick("4000 0") && !*left_stick("17000 0"));
  assert(!*left_stick("16000 30000"));
  assert(!strcmp(left_stick("32767 0"), "right") && caret_steps() == 1);
  assert(!*left_stick("32767 0") && !caret_steps());
  assert(!*left_stick("14000 0") && !*left_stick("32767 0"));
  assert(!*left_stick("-1000 32000") && !*left_stick("32767 0"));
  assert(!*left_stick("3000 0") && !*left_stick("32767 0"));
  assert(!*left_stick("2999 0"));
  assert(!strcmp(left_stick("32767 0"), "right") && caret_steps() == 2);
  assert(!strcmp(left_stick("-32767 0"), "left") && caret_steps() == 2);
  assert(!*left_stick("0 0"));
  dispatch("jump-nav");
  assert(!*left_stick("0 10921"));
  assert(!strcmp(dispatch(left_stick("0 32767")), "cursorUp") &&
         caret_steps() == 2);
  assert(!*left_stick("0 4000") && !*left_stick("0 32767"));
  assert(!strcmp(dispatch(left_stick("0 -32767")), "cursorDown") &&
         caret_steps() == 2);
  assert(!*left_stick("0 -32768") && !caret_steps());
  assert(!*left_stick("0 0"));
  assert(!strcmp(left_stick("17000 0"), "right") && caret_steps() == 1);
  dispatch("cycle");
  assert(!*left_stick("32767 0") && !caret_steps());
  assert(!*left_stick("0 0"));
  assert(!strcmp(left_stick("0 32767"), "up") && caret_steps() == 2);
  assert(board.selection == saved && board.saved == START + 1 && !board.nav);
  dispatch("cycle");
  dispatch("jump-nav");
  stick("reset");
  assert(!board.combing && !board.nav && !board.jumping &&
         board.selection == START + 1);
  board.selection = START;
}

int main(void) {
  palette_test();
  grid_test();
  corner_test();
  controller_mod_test();
  controller_escape_test();
  repeat_test();
  touch_hold_test();
  space_swipe_test();
  slide_test();
  feedback_test();
  navigation_test();
  assert(!*stick("shift-down") && modifiers() == SHIFT);
  assert(!*stick("probe") && modifiers() == SHIFT);
  assert(!strcmp(stick("select"), "G"));
  assert(!strcmp(stick("select"), "G"));
  assert(!strcmp(stick("enter"), "enter") && board.output_mods == SHIFT);
  assert(!*stick("shift-up") && !modifiers());
  assert(!strcmp(stick("select"), "g"));
  dispatch("lock-shift");
  stick("shift-down");
  stick("shift-up");
  assert(modifiers() == SHIFT && board.locks == SHIFT);
  dispatch("shift");
  stick("shift-down");
  stick("release");
  assert(!modifiers() && !board.locks);
  stick("shift-down");
  stick("reset");
  assert(!modifiers() && !board.locks);
  assert(!dispatch("unknown"));
  assert(board.selection == START && board.saved == SPACE_INDEX);
  dispatch("right");
  dispatch("cycle");
  assert(!strcmp(dispatch("select"), "space"));
  assert(!strcmp(stick("32767 0"), "cursorRight") && caret_steps() == 5);
  assert(!*stick("32767 0") && !caret_steps());
  assert(!*stick("32200 0") && !*stick("32767 0"));
  assert(!*stick("19660 0"));
  assert(!strcmp(stick("32767 0"), "cursorRight") && caret_steps() == 2);
  assert(!strcmp(stick("-32767 0"), "cursorLeft") && caret_steps() == 5);
  assert(!*stick("0 0") && !caret_steps());
  assert(!*stick("0 10921"));
  assert(!strcmp(stick("0 10922"), "cursorUp") && caret_steps() == 1);
  assert(!*stick("0 10800") && !*stick("0 10922"));
  assert(!strcmp(stick("2000 32767"), "cursorUp") && caret_steps() == 2);
  assert(!*stick("32767 18000") && !*stick("32767 18000"));
  assert(!strcmp(stick("32767 32767"), "cursorUp") && caret_steps() == 2);
  assert(!strcmp(stick("0 -32767"), "cursorDown") && caret_steps() == 3);
  assert(!*stick("0 0"));
  assert(!strcmp(stick("32767 18000"), "cursorRight") && caret_steps() == 5);
  assert(!*stick("32767 -32767") && !*stick("0 0"));
  assert(!*stick("cycle"));
  assert(!strcmp(dispatch("select"), "h"));
  dispatch("left");
  stick("24000 24000");
  stick("cycle");
  assert(!*stick("26000 26000") && !*stick("0 0"));
  assert(!strcmp(stick("6600 0"), "cursorRight") && caret_steps() == 1);
  assert(!*stick("6500 0") && !*stick("6600 0"));
  stick("0 0");
  dispatch("cycle");
  assert(!strcmp(dispatch("select"), "g"));
  assert(!strcmp(dispatch("shift"), ""));
  assert(!strcmp(dispatch("select"), "G"));
  assert(!strcmp(dispatch("select"), "g"));
  assert(!strcmp(dispatch("flick-ne"), "F5"));
  assert(!strcmp(dispatch("flick-sw"), "F5"));
  assert(!strcmp(stick("10000 0"), ""));
  assert(!strcmp(stick("0 0"), ""));
  assert(!strcmp(stick("32767 0"), ""));
  assert(!strcmp(stick("24000 24000"), ""));
  assert(!strcmp(stick("12000 0"), ""));
  assert(!strcmp(stick("0 0"), "F5"));
  assert(!strcmp(stick("0 0"), ""));
  stick("-28000 -29000");
  stick("reset");
  assert(!strcmp(stick("0 0"), ""));
  for (int i = 0; i < 5000; i++) {
    char buf[32];
    for (int j = 0; j < 31; j++)
      buf[j] = (char)(rand() % 128);
    buf[31] = 0;
    assert(stick(buf));
  }
  int ctrl = keys[0].moves[2];
  assert(!strcmp(keys[ctrl].values[0], "ctrl"));
  board.selection = ctrl + 1;
  stick("-25000 -25000");
  stick("reset");
  stick("-25000 -25000");
  stick("0 0");
  assert(!board.caps);
  stick("-25000 -25000");
  stick("0 0");
  assert(board.caps);
  dispatch("caps");
  board.selection = SPACE_INDEX - 2;
  dispatch("select");
  assert(board.mods == META);
  board.selection = START;
  assert(!strcmp(dispatch("select"), "g"));
  assert(board.output_mods == META && !board.mods && !board.locks);
  board.selection = SPACE_INDEX - 2;
  dispatch("select");
  dispatch("select");
  assert(!board.mods);
  activate("select", true);
  assert(board.locks == META);
  board.selection = START;
  assert(!strcmp(stick("space"), "space") && board.output_mods == META &&
         board.mods == META);
  assert(!strcmp(stick("backspace"), "backspace") && board.mods == META);
  board.selection = SPACE_INDEX - 2;
  stick("select");
  assert(!board.mods && !board.locks);
  board.selection = START;
  dispatch("ctrl");
  dispatch("alt");
  assert(board.mods == (CTRL | ALT));
  dispatch("select");
  assert(board.output_mods == (CTRL | ALT) && !board.mods);
  dispatch("alt");
  dispatch("alt");
  assert(!board.mods);
  dispatch("shift");
  dispatch("shift");
  assert(!board.mods);
  activate("shift", true);
  assert(!strcmp(dispatch("select"), "G") && board.mods == SHIFT);
  dispatch("shift");
  assert(!board.mods);
  dispatch("lock-ctrl");
  activate("alt", true);
  dispatch("lock-meta");
  assert(!strcmp(stick("space"), "space") && board.mods == (CTRL | ALT | META));
  stick("release");
  assert(!board.mods && !board.locks && !board.output_mods);
  dispatch("meta");
  stick("reset");
  assert(!board.mods);
  board.selection = START + 1;
  dispatch("meta");
  dispatch("ctrl");
  stick("shift-down");
  dispatch("jump-nav");
  dispatch("toggle");
  assert(board.closed && !board.nav && board.selection == START + 1);
  assert(modifiers() == (META | CTRL) && !board.locks);
  board.closed = false;
  dispatch("release");
  restore_board(~0u, SHIFT, SHIFT);
  restore_board(START, 1u << 5, 0);
  restore_board(START, SHIFT, META);
  assert(board.selection == START + 1 && !board.mods && !board.locks);
  restore_board(START, SHIFT | CTRL, SHIFT);
  assert(board.selection == START && board.mods == (SHIFT | CTRL) &&
         board.locks == SHIFT);
  dispatch("release");
  assert(hit(1, 1, 816, 288) == -1);
  assert(hit(86, 20, 816, 288) == -1);
  assert(hit(0, 0, 816, 288) == -1);
  for (int width = 320; width <= 816; width += 8) {
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
      Key k = keys[i];
      double x = 6 + (width - 12) * (k.x + k.width / 2.) / COLUMNS;
      double y = 6 + (288 - 44) * (k.y + 0.5) / 4.;
      assert(hit(x, y, width, 288) == (int)i);
      for (int j = 0; j < 4; j++)
        assert((size_t)k.moves[j] < sizeof(keys) / sizeof(*keys));
    }
  }
  const char *actions[] = {"left",   "right", "up",      "down",
                           "select", "shift", "flick-ne"};
  srand(23);
  for (int i = 0; i < 10000; i++) {
    assert(dispatch(actions[rand() % 7]));
    assert((size_t)board.selection < sizeof(keys) / sizeof(*keys));
  }
  board = (Board){.selection = START, .saved = SPACE_INDEX, .hover = -1};
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 816, 288);
  unsigned char *data = cairo_image_surface_get_data(surface);
  draw(data, 816, 288, 1);
  assert(data[3] == 0);
  assert(data[(4 * 816 + 32) * 4 + 3] == 204);    // Panel
  assert(data[(12 * 816 + 32) * 4 + 3] == 204);   // Key
  assert(data[(75 * 816 + 350) * 4 + 3] == 204);  // Highlight
  assert(data[(200 * 816 + 190) * 4 + 3] == 204); // Parked key
  bool opaque_label = false;
  for (int y = 24; y < 50; y++)
    for (int x = 32; x < 60; x++)
      if (data[(y * 816 + x) * 4 + 3] == 255)
        opaque_label = true;
  assert(opaque_label);
  cairo_surface_mark_dirty(surface);
  assert(cairo_surface_write_to_png(surface, "build/preview.png") ==
         CAIRO_STATUS_SUCCESS);
  cairo_surface_destroy(surface);
  surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 360, 288);
  draw(cairo_image_surface_get_data(surface), 360, 288, 1);
  cairo_surface_mark_dirty(surface);
  assert(cairo_surface_write_to_png(surface, "build/compact.png") ==
         CAIRO_STATUS_SUCCESS);
  cairo_surface_destroy(surface);
  puts("Desktop render, hit regions and navigation passed");
}
