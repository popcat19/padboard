// Purpose: Follow Stylix Base16 updates without replacing a good palette with a
// partial one.
#include "palette.h"
#include "board.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

unsigned colors[7] = DEFAULT_COLORS;

static bool read_slot(const char *source, const char *slot, unsigned *out) {
  const char *p = strstr(source, slot);
  if (!p)
    return false;
  p += strlen(slot);
  while (isspace((unsigned char)*p))
    p++;
  if (*p++ != ':')
    return false;
  while (isspace((unsigned char)*p))
    p++;
  if (*p++ != '"')
    return false;
  for (int i = 0; i < 6; i++)
    if (!isxdigit((unsigned char)p[i]))
      return false;
  if (p[6] != '"')
    return false;
  *out = (unsigned)strtoul(p, NULL, 16);
  return true;
}

bool refresh_palette(void) {
  static struct stat loaded;
  const char *root = getenv("XDG_CONFIG_HOME");
  bool custom = root && *root == '/';
  if (!custom)
    root = getenv("HOME");
  if (!root || !*root)
    return false;
  char path[PATH_MAX];
  int n = snprintf(path, sizeof(path), "%s%s/stylix/palette.json", root,
                   custom ? "" : "/.config");
  if (n < 0 || (size_t)n >= sizeof(path))
    return false;
  struct stat st;
  if (stat(path, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size > 16384)
    return false;
  if (st.st_ino == loaded.st_ino && st.st_dev == loaded.st_dev &&
      st.st_mtim.tv_sec == loaded.st_mtim.tv_sec &&
      st.st_mtim.tv_nsec == loaded.st_mtim.tv_nsec)
    return false;
  FILE *file = fopen(path, "r");
  if (!file)
    return false;
  char source[16385];
  size_t length = fread(source, 1, sizeof(source) - 1, file);
  fclose(file);
  if (length != (size_t)st.st_size)
    return false;
  source[length] = 0;
  const char *slots[] = {"\"base00\"", "\"base01\"", "\"base02\"", "\"base04\"",
                         "\"base05\"", "\"base06\"", "\"base07\""};
  unsigned next[7];
  for (int i = 0; i < 7; i++)
    if (!read_slot(source, slots[i], &next[i]))
      return false;
  loaded = st;
  memcpy(colors, next, sizeof(next));
  board.dirty = true;
  return true;
}
