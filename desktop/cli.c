// Purpose: Serialize local actions, dispatch analog input and acknowledge
// startup.
#include "board.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static struct sockaddr_un address = {.sun_family = AF_UNIX},
                          analog = {.sun_family = AF_UNIX},
                          left = {.sun_family = AF_UNIX};
static char state_path[sizeof(address.sun_path) + 6];
static bool headless;
static volatile sig_atomic_t stopping;
static void stop(int sig) { stopping = 1; }
static const char *display;
static int listener = -1, receiver = -1, comb_fd = -1;
typedef struct {
  char name[108], action[32];
} Request;

static void drop_comb(void) {
  if (comb_fd >= 0) {
    unlink(left.sun_path);
    close(comb_fd);
    comb_fd = -1;
  }
}
static void cleanup(void) {
  drop_comb();
  if (receiver >= 0) {
    unlink(analog.sun_path);
    close(receiver);
    receiver = -1;
  }
  if (listener >= 0) {
    unlink(address.sun_path);
    close(listener);
    listener = -1;
  }
}
static void restore(void) {
  int fd = open(state_path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0)
    return;
  struct stat st;
  unsigned char state[5];
  if (!fstat(fd, &st) && S_ISREG(st.st_mode) &&
      read(fd, state, sizeof(state)) == 4 && state[0] == 1)
    restore_board(state[1], state[2], state[3]);
  close(fd);
}
static void retire(bool save) {
  if (listener >= 0 && save) {
    char temp[sizeof(state_path) + 8];
    snprintf(temp, sizeof(temp), "%s.XXXXXX", state_path);
    int fd = mkstemp(temp);
    if (fd >= 0) {
      int key = board.jumping ? board.previous_key : board.selection;
      unsigned char state[] = {1, key, board.mods, board.locks};
      bool ok = write(fd, state, sizeof(state)) == sizeof(state);
      if (close(fd) < 0 || !ok || rename(temp, state_path) < 0)
        unlink(temp);
    }
  }
  cleanup();
}
static int bind_local(struct sockaddr_un *path, int type) {
  int fd = socket(AF_UNIX, type, 0);
  if (fd < 0)
    return -1;
  unlink(path->sun_path);
  if (bind(fd, (struct sockaddr *)path, sizeof(*path)) < 0) {
    close(fd);
    return -1;
  }
  return fd;
}
static bool emit(const char *output) {
  play_haptic(take_feedback());
  // Socket lifetime is the capture signal. Closing it restores mouse routing
  // even when the overlay exits without a final controller event.
  if (!board.combing || board.closed)
    drop_comb();
  else if (comb_fd < 0 && (comb_fd = bind_local(&left, SOCK_DGRAM)) < 0)
    return false;
  return headless ||
         ((!*output || type_key(output)) && update_overlay(false) >= 0);
}
static bool handle(int client) {
  Request request = {0};
  struct pollfd ready = {client, POLLIN, 0};
  if (poll(&ready, 1, 500) <= 0 ||
      recv(client, &request, sizeof(request), MSG_TRUNC) != sizeof(request))
    return true;
  request.name[sizeof(request.name) - 1] = 0;
  request.action[sizeof(request.action) - 1] = 0;
  if (strcmp(display, request.name)) {
    send(client, "busy", 4, MSG_NOSIGNAL);
    return true;
  }
  const char *output = dispatch(request.action);
  if (!output)
    return true;
  if (!emit(output))
    return false;
  if (board.closed)
    retire(true);
  const char *reply = headless && *output ? output : "ok";
  send(client, reply, strlen(reply), MSG_NOSIGNAL);
  return true;
}
static bool read_stick(int fd) {
  char packet[32] = {0};
  ssize_t length = recv(fd, packet, sizeof(packet), MSG_TRUNC);
  if (length <= 0 || length >= (ssize_t)sizeof(packet) ||
      memchr(packet, 0, length))
    return true;
  const char *action = fd == comb_fd ? left_stick(packet) : stick(packet);
  int count = caret_steps();
  if (!count)
    return emit(action);
  for (int i = 0; i < count; i++)
    if (!emit(dispatch(action)))
      return false;
  return true;
}
// The controller mapper owns mouse mode, so its command arrives from outside.
static void toggle_mouse(void) {
  const char *command = getenv("PADBOARD_MOUSE_COMMAND");
  if (!command || !*command)
    return;
  pid_t child = fork();
  if (child < 0)
    return;
  if (!child) {
    // Orphan the command so the keyboard never has to reap it.
    if (fork())
      _exit(0);
    // An inherited socket would make a closed keyboard look visible.
    close_range(3, ~0U, 0);
    execl("/bin/sh", "sh", "-c", command, (char *)NULL);
    _exit(127);
  }
  while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {
  }
}
static int serve(int ready_fd) {
  if (setsid() < 0)
    return 2;
  int null = open("/dev/null", O_RDWR);
  if (null < 0)
    return 2;
  for (int i = 0; i < 3; i++)
    if (dup2(null, i) < 0)
      return 2;
  close(null);
  restore();
  set_combing(true);
  if (!headless) {
    refresh_palette();
    open_haptic();
  }
  int wayland = headless ? -1 : open_overlay();
  if (!headless && wayland < 0)
    return 2;
  struct sigaction sa = {.sa_handler = stop};
  sigemptyset(&sa.sa_mask);
  sigaction(SIGTERM, &sa, NULL);
  sigaction(SIGHUP, &sa, NULL);
  sigaction(SIGINT, &sa, NULL);
  receiver = bind_local(&analog, SOCK_DGRAM);
  if (receiver < 0 || !emit("") || write(ready_fd, "1", 1) != 1)
    return 2;
  close(ready_fd);
  struct pollfd fds[] = {{listener, POLLIN, 0},
                         {wayland, POLLIN, 0},
                         {receiver, POLLIN, 0},
                         {-1, POLLIN, 0}};
  struct timespec last;
  clock_gettime(CLOCK_MONOTONIC, &last);
  while (!board.closed && !stopping) {
    if (board.toggle_mouse) {
      board.toggle_mouse = false;
      toggle_mouse();
    }
    int timeout = stick_timeout();
    int repeat = repeat_timeout(now_ms());
    if (repeat >= 0 && (timeout < 0 || repeat < timeout))
      timeout = repeat;
    if (!headless && (timeout < 0 || timeout > 1000))
      timeout = 1000;
    fds[3].fd = comb_fd;
    if (poll(fds, 4, timeout) < 0) {
      if (errno == EINTR)
        continue;
      return 2;
    }
    if (!headless) {
      struct timespec tick;
      clock_gettime(CLOCK_MONOTONIC, &tick);
      if (tick.tv_sec != last.tv_sec) {
        last = tick;
        if (refresh_palette() && update_overlay(false) < 0)
          return 2;
      }
    }
    if (stopping)
      break;
    if (stick_timeout() == 0) {
      cancel_stick();
      if (!emit(""))
        return 2;
    }
    if (fds[1].revents && update_overlay(true) < 0)
      return 2;
    if (board.closed)
      break;
    if (fds[2].revents && !read_stick(receiver))
      return 2;
    if (fds[3].revents && comb_fd >= 0 && !read_stick(comb_fd))
      return 2;
    if (board.closed)
      break;
    if (fds[0].revents) {
      int client = accept(listener, NULL, NULL);
      if (client < 0)
        return 2;
      bool ok = handle(client);
      close(client);
      if (!ok)
        return 2;
    }
    // Process release and cancellation events before servicing a due repeat.
    int64_t time = now_ms();
    if (!board.closed && repeat_timeout(time) == 0 && !emit(repeat_due(time)))
      return 2;
  }
  return 0;
}
static int start(int lock) {
  int sync[2];
  listener = bind_local(&address, SOCK_SEQPACKET);
  if (listener < 0 || listen(listener, 8) < 0 || pipe(sync) < 0) {
    perror("padboard startup");
    cleanup();
    return 2;
  }
  pid_t pid = fork();
  if (pid < 0) {
    perror("fork");
    cleanup();
    return 2;
  }
  if (!pid) {
    close(lock);
    close(sync[0]);
    int result = serve(sync[1]);
    if (!headless)
      close_overlay();
    close_haptic();
    retire(result == 0);
    _exit(result);
  }
  close(listener);
  close(sync[1]);
  struct pollfd p = {sync[0], POLLIN, 0};
  char ack;
  if (poll(&p, 1, 5000) <= 0 || read(sync[0], &ack, 1) != 1) {
    // Reap under the lock so the failed child cannot unlink a retry.
    kill(pid, SIGKILL);
    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {
    }
    unlink(address.sun_path);
    unlink(analog.sun_path);
    unlink(left.sun_path);
    fputs("padboard: overlay startup failed; check Wayland, layer-shell, "
          "virtual-keyboard and XKB config\n",
          stderr);
    return 2;
  }
  return 0;
}
int main(int argc, char **argv) {
  if (argc != 2 || !valid(argv[1])) {
    fputs("usage: padboard "
          "toggle|show|hide|release|lock-{shift,ctrl,alt,meta}|status|up|down|"
          "left|"
          "right|cycle|select|flick-{nw,ne,sw,se,n,s,w,e}|shift|ctrl|alt|"
          "meta|nav|jump-nav|comb|mouse|caps|backspace|space|"
          "enter|tab|escape|delete|home|end|pageUp|pageDown|cursor{Left,Right,"
          "Up,Down}\n",
          stderr);
    return 2;
  }
  const char *action = argv[1], *dir = getenv("XDG_RUNTIME_DIR"),
             *mode = getenv("PADBOARD_HEADLESS");
  headless = mode && !strcmp(mode, "1");
  display = getenv("WAYLAND_DISPLAY");
  if (!display || !*display)
    display = "wayland-0";
  struct stat st;
  if (!dir || *dir != '/' || stat(dir, &st) < 0 || !S_ISDIR(st.st_mode) ||
      st.st_uid != getuid() || (st.st_mode & 077)) {
    fputs("padboard: XDG_RUNTIME_DIR must be a private directory\n", stderr);
    return 2;
  }
  umask(077);
  const char *suffix = headless ? "test" : display;
  if (strchr(suffix, '/') || (!headless && !strcmp(suffix, "test"))) {
    fputs("padboard: use a simple Wayland display name (test is reserved)\n",
          stderr);
    return 2;
  }
  int n = snprintf(analog.sun_path, sizeof(analog.sun_path),
                   "%s/padboard-%s-stick.sock", dir, suffix);
  if (n < 0 || (size_t)n >= sizeof(analog.sun_path))
    return 2;
  snprintf(left.sun_path, sizeof(left.sun_path), "%s/padboard-%s-stick.ls", dir,
           suffix);
  snprintf(address.sun_path, sizeof(address.sun_path), "%s/padboard-%s.sock",
           dir, suffix);
  snprintf(state_path, sizeof(state_path), "%s.state", address.sun_path);
  char path[sizeof(address.sun_path) + 6];
  snprintf(path, sizeof(path), "%s.lock", address.sun_path);
  int lock = open(path, O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
  if (lock < 0 || flock(lock, LOCK_EX) < 0) {
    perror("padboard lock");
    return 2;
  }
  int fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
  if (fd < 0)
    return 2;
  Request request = {0};
  if (strlen(display) >= sizeof(request.name) ||
      strlen(action) >= sizeof(request.action))
    return 2;
  strcpy(request.name, display);
  strcpy(request.action, action);
  if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
    if (errno != ENOENT && errno != ECONNREFUSED) {
      perror("padboard socket");
      return 2;
    }
    if (!strcmp(action, "toggle") || !strcmp(action, "show")) {
      close(fd);
      return start(lock);
    }
    if (!strcmp(action, "status"))
      puts("hidden");
    return !strcmp(action, "hide") || !strcmp(action, "release") ? 0 : 1;
  }
  if (send(fd, &request, sizeof(request), MSG_NOSIGNAL) < 0)
    return 2;
  struct pollfd p = {fd, POLLIN, 0};
  char reply[32] = {0};
  if (poll(&p, 1, 2000) <= 0 || recv(fd, reply, sizeof(reply) - 1, 0) <= 0)
    return 2;
  if (!strcmp(reply, "busy")) {
    if (!strcmp(action, "status")) {
      puts("hidden");
      return 1;
    }
    fputs("padboard: active on another Wayland display\n", stderr);
    return 2;
  }
  if (!strcmp(action, "status"))
    puts("shown");
  else if (headless && strcmp(reply, "ok"))
    puts(reply);
  return 0;
}
