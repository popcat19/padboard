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
  const char *functions[] = {"F1", "F2", "F3", "F4", "F5",
                             "F6", "F7", "F8", "F9", "F10"};
  for (int mode = 0; mode < 2; mode++) {
    for (int col = 0; col < 10; col++) {
      board.selection = col;
      assert(!strcmp(dispatch("flick-nw"), functions[col]));
      assert(*dispatch("flick-ne") == "1234567890"[col]);
      if (col == 1 || col == 2)
        assert(!strcmp(dispatch("flick-se"), col == 1 ? "~" : "!"));
      if (!mode) {
        dispatch("fn");
        assert(!strcmp(dispatch("select"), functions[col]));
      }
      assert(*dispatch("select") == (mode ? "1234567890" : "qwertyuiop")[col]);
    }
    dispatch("symbols");
  }
  board.selection = keys[0].moves[2];
  dispatch("flick-nw");
  assert(!board.mods);
  dispatch("right");
  dispatch("select");
  assert(board.mods == SHIFT && !board.locks);
  dispatch("space");
  assert(board.output_mods == SHIFT && !board.mods);
  activate("select", true);
  dispatch("space");
  assert(board.mods == SHIFT && board.locks == SHIFT);
  dispatch("select");
  assert(!board.mods && !board.locks);
  board.selection = 9;
  for (int i = 0; i < 2; i++) {
    dispatch("down");
    assert(*dispatch("select") == "'/"[i]);
    dispatch("shift");
    assert(*dispatch("select") == "\"?"[i]);
    assert(*dispatch("flick-ne") == "\"?"[i]);
  }
  dispatch("down");
  assert(!strcmp(dispatch("select"), "enter"));
  dispatch("left");
  assert(!strcmp(dispatch("select"), "backspace"));
  assert(!strcmp(dispatch("flick-ne"), "delete"));
  board.selection = START;
}

static void grid_test(void) {
  const char *rows[] = {"qwertyuiop", "asdfghjkl'", "zxcvbnm,./"};
  for (int col = 0; col < 10; col++) {
    int x = 6 + 80 * col + 40;
    for (int row = 0; row < 3; row++) {
      int index = hit(x, 36 + 61 * row, 812, 288);
      assert(index >= 0);
      const Key *key = &keys[index];
      assert(key->x == col * 10 && key->width == 10);
      assert(key->values[0][0] == rows[row][col]);
      assert(key->moves[3] == hit(x, 36 + 61 * (row + 1), 812, 288));
      if (row > 0)
        assert(key->moves[2] == hit(x, 36 + 61 * (row - 1), 812, 288));
    }
  }
  assert(keys[SPACE_INDEX].x == 30 && keys[SPACE_INDEX].width == 40);
  assert(!strcmp(keys[keys[SPACE_INDEX].moves[2]].values[0], "b"));
}

int main(void) {
  palette_test();
  grid_test();
  corner_test();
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
  assert(!strcmp(dispatch("flick-ne"), "-"));
  assert(!strcmp(dispatch("flick-sw"), "_"));
  assert(!strcmp(stick("10000 0"), ""));
  assert(!strcmp(stick("0 0"), ""));
  assert(!strcmp(stick("32767 0"), ""));
  assert(!strcmp(stick("27000 26000"), ""));
  assert(!strcmp(stick("12000 0"), ""));
  assert(!strcmp(stick("0 0"), "-"));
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
  board.selection = ctrl;
  stick("25000 25000");
  stick("reset");
  stick("25000 25000");
  stick("0 0");
  assert(!board.mods && !board.locks);
  dispatch("flick-ne");
  assert(board.mods == META);
  board.selection = START;
  assert(!strcmp(dispatch("select"), "g"));
  assert(board.output_mods == META && board.mods == META &&
         board.locks == META);
  assert(!strcmp(stick("space"), "space") && board.output_mods == META &&
         board.mods == META);
  assert(!strcmp(stick("backspace"), "backspace") && board.mods == META);
  board.selection = ctrl;
  stick("25000 25000");
  stick("0 0");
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
  dispatch("meta");
  assert(!strcmp(stick("space"), "space") && board.mods == (CTRL | ALT | META));
  stick("release");
  assert(!board.mods && !board.locks && !board.output_mods);
  dispatch("meta");
  stick("reset");
  assert(!board.mods);
  dispatch("meta");
  dispatch("toggle");
  assert(!board.mods && board.closed);
  board.closed = false;
  assert(hit(1, 1, 816, 288) == -1);
  assert(hit(86, 20, 816, 288) == -1);
  assert(hit(0, 0, 816, 288) == -1);
  for (int width = 320; width <= 816; width += 8) {
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
      Key k = keys[i];
      double x = 6 + (width - 12) * (k.x + k.width / 2.) / 100.;
      double y = 6 + (288 - 44) * (k.y + 0.5) / 4.;
      assert(hit(x, y, width, 288) == (int)i);
      for (int j = 0; j < 4; j++)
        assert((size_t)k.moves[j] < sizeof(keys) / sizeof(*keys));
    }
  }
  const char *actions[] = {"left",   "right", "up",     "down",
                           "select", "shift", "symbols"};
  srand(23);
  for (int i = 0; i < 10000; i++) {
    assert(dispatch(actions[rand() % 7]));
    assert((size_t)board.selection < sizeof(keys) / sizeof(*keys));
  }
  board = (Board){
      .selection = START, .saved = SPACE_INDEX, .hover = -1, .pressed = -1};
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 816, 288);
  unsigned char *data = cairo_image_surface_get_data(surface);
  draw(data, 816, 288);
  assert(data[3] == 0 && data[(12 * 816 + 32) * 4 + 3] == 255);
  cairo_surface_mark_dirty(surface);
  assert(cairo_surface_write_to_png(surface, "build/preview.png") ==
         CAIRO_STATUS_SUCCESS);
  cairo_surface_destroy(surface);
  puts("Desktop render, hit regions and navigation passed");
}
