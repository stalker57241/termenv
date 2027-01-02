#include "termenv/terminal.h"
#include <fcntl.h>
#include <pty.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <unistd.h>

int spawn_terminal(int rows, int columns, pid_t *child) {
  int master_fd;

  struct winsize ws = {
      .ws_row = rows,
      .ws_col = columns,
      .ws_xpixel = 0,
      .ws_ypixel = 0,
  };
  *child = forkpty(&master_fd, NULL, NULL, &ws);
  if (*child < 0) {
    return -1;
  }
  if (*child == 0) {
    setenv("TERM", "xterm-256color", 1);
    setenv("COLORTERM", "truecolor", 1);
    execlp("/bin/bash", "bash", NULL);
    exit(1);
  }

  int flags = fcntl(master_fd, F_GETFL, 0);
  fcntl(master_fd, F_SETFL, flags | O_NONBLOCK);

  return master_fd;
}
