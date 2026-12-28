// Purpose: Play key ticks on an evdev rumble device.
#include "board.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static const struct {
  uint16_t milliseconds, magnitude;
} pulses[] = {[TICK] = {12, 0x9400}, [THUMP] = {24, 0xffff}};
static int device = -1;
// Some motors hold a single effect, so both pulses share one slot.
static struct ff_effect effect;
static Feedback loaded;

static bool load(Feedback feedback) {
  if (loaded == feedback)
    return true;
  effect.type = FF_RUMBLE;
  effect.replay.length = pulses[feedback].milliseconds;
  effect.u.rumble.strong_magnitude = pulses[feedback].magnitude;
  effect.u.rumble.weak_magnitude = pulses[feedback].magnitude;
  if (ioctl(device, EVIOCSFF, &effect) < 0)
    return false;
  loaded = feedback;
  return true;
}

static bool rumbles(int fd, const char *want) {
  unsigned char bits[FF_MAX / 8 + 1] = {0};
  char name[256] = "";
  if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof(bits)), bits) < 0 ||
      !(bits[FF_RUMBLE / 8] & (1 << FF_RUMBLE % 8)))
    return false;
  return !strcmp(want, "auto") ||
         (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 &&
          !strcmp(want, name));
}

void close_haptic(void) {
  if (device >= 0)
    close(device);
  device = -1;
}

void open_haptic(void) {
  const char *want = getenv("PADBOARD_HAPTIC");
  if (!want || !*want)
    return;
  DIR *dir = opendir("/dev/input");
  if (!dir)
    return;
  for (struct dirent *entry; device < 0 && (entry = readdir(dir));) {
    if (strncmp(entry->d_name, "event", 5))
      continue;
    device = openat(dirfd(dir), entry->d_name, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (device >= 0 && !rumbles(device, want))
      close_haptic();
  }
  closedir(dir);
  effect = (struct ff_effect){.id = -1};
  loaded = SILENT;
  if (device >= 0 && !load(TICK))
    close_haptic();
}

void play_haptic(Feedback feedback) {
  if (device < 0 || feedback == SILENT)
    return;
  // An unplugged controller must not stop typing.
  if (!load(feedback)) {
    if (errno == ENODEV)
      close_haptic();
    return;
  }
  struct input_event event = {
      .type = EV_FF, .code = (uint16_t)effect.id, .value = 1};
  if (write(device, &event, sizeof(event)) < 0 && errno == ENODEV)
    close_haptic();
}

Feedback take_feedback(void) {
  Feedback feedback = board.feedback;
  board.feedback = SILENT;
  return feedback;
}
