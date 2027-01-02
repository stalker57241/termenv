#include <errno.h>
#define _XOPEN_SOURCE 700

#include <locale.h>
#include <ncurses.h>
#include <ncursesw/ncurses.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/poll.h>
#include <unistd.h>
#include <vterm.h>

#include "colors.h"
#include "termenv/common.h"
#include "termenv/window.h"
#include "window.h"

static volatile sig_atomic_t got_sigwinch = 0;

void handle_sigwinch(int sig) {
  (void)sig;
  got_sigwinch = 1;
}

void forward_special_key(int master_fd, int ch) {
  const char *seq = NULL;
  switch (ch) {
  case KEY_UP:
    seq = "\033[A";
    break;
  case KEY_DOWN:
    seq = "\033[B";
    break;
  case KEY_RIGHT:
    seq = "\033[C";
    break;
  case KEY_LEFT:
    seq = "\033[D";
    break;

  case KEY_HOME:
    seq = "\033[H";
    break;
  case KEY_END:
    seq = "\033[F";
    break;
  case KEY_PPAGE:
    seq = "\033[5~";
    break; // Page Up
  case KEY_NPAGE:
    seq = "\033[6~";
    break; // Page Down
  case KEY_IC:
    seq = "\033[2~";
    break; // Insert
  case KEY_DC:
    seq = "\033[3~";
    break; // Delete

  case KEY_BACKSPACE:
    seq = "\x7f";
    break; // Стандартный DEL/Backspace в Linux PTY
  case KEY_BTAB:
    seq = "\033[Z";
    break; // Shift + Tab

  case KEY_F(1):
    seq = "\033OP";
    break;
  case KEY_F(2):
    seq = "\033OQ";
    break;
  case KEY_F(3):
    seq = "\033OR";
    break;
  case KEY_F(4):
    seq = "\033OS";
    break;
  case KEY_F(5):
    seq = "\033[15~";
    break;
  case KEY_F(6):
    seq = "\033[17~";
    break;
  case KEY_F(7):
    seq = "\033[18~";
    break;
  case KEY_F(8):
    seq = "\033[19~";
    break;
  case KEY_F(9):
    seq = "\033[20~";
    break;
  case KEY_F(10):
    seq = "\033[21~";
    break;
  case KEY_F(11):
    seq = "\033[23~";
    break;
  case KEY_F(12):
    seq = "\033[24~";
    break;

  case KEY_ENTER:
    seq = "\r";
    break;

  default:
    break;
  }
  if (seq) {
    write(master_fd, seq, strlen(seq));
  }
}

int main(int argc, const char *const argv[]) {
  setlocale(LC_ALL, "");

  initscr();
  raw();
  noecho();
  curs_set(0);

  keypad(stdscr, TRUE);
  nodelay(stdscr, TRUE);
  mousemask(BUTTON1_CLICKED | BUTTON1_PRESSED, NULL);
  mouseinterval(0);
  set_escdelay(25);

  init_color_system();
  refresh();

  struct sigaction sa = {0};
  sa.sa_handler = handle_sigwinch;
  sigaction(SIGWINCH, &sa, NULL);

  int max_x, max_y;
  getmaxyx(stdscr, max_y, max_x);

  TermWindow *active = create_window(0, 0, max_x / 2, max_y);
  create_window(max_x / 4, 2, max_x / 2, max_y - 4);
  window_focus(active);

  int active_pane = 0;
  bool running = true;
  while (running) {
    if (got_sigwinch) {
      got_sigwinch = 0;
      endwin();
      refresh();
      getmaxyx(stdscr, max_y, max_x);

      // resize windows
    }

    int wcount = get_window_count();
    struct pollfd *fds = calloc(1 + wcount, sizeof(struct pollfd));
    fds[0].fd = STDIN_FILENO;
    fds[0].events = POLLIN;
    int idx = 1;
    for (TermWindow *w = get_windows(); w != NULL; w = w->next) {
      fds[idx].fd = w->master_fd;
      fds[idx].events = POLLIN;
      idx++;
    }
    int ret = poll(fds, 1 + wcount, 1000);
    if (ret < 0) {
      free(fds);
      continue;
    }
    idx = 1;
    bool need_redraw = (ret == 0);

    if (fds[0].revents & POLLIN) {
      int ch;
      while ((ch = getch()) != ERR) {
        if (ch == KEY_MOUSE) {
          MEVENT event;
          if (getmouse(&event) == OK) {
            int cur_max_x, cur_max_y;
            getmaxyx(stdscr, cur_max_y, cur_max_x);

            if ((event.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED)) &&
                event.y == cur_max_y - 1) {
              TermWindow *clicked = taskbar_hit_test(event.x);
              if (clicked) {
                active = clicked;
                window_focus(clicked);
                need_redraw = true;
              }
            }
          }
        } else if (ch == 17) { /* Ctrl+Q */
          running = false;
        } else if (ch == 14) {
          int cur_max_x, cur_max_y;
          getmaxyx(stdscr, cur_max_y, cur_max_x);
          int offset = (get_window_count() % 5) * 2;
          TermWindow *nw =
              create_window(offset, offset, cur_max_x / 2, cur_max_y - 3);
          if (nw) {
            active = nw;
            window_focus(active);
            window_render(active);
            need_redraw = true;
          }
        } else if (ch == 23) { /* Ctrl+W */
          if (active) {
            active = active->next ? active->next : get_windows();
            window_focus(active);
            need_redraw = true;
          }
        } else if (active) {
          if (ch < 256) {
            char c = (char)ch;
            write(active->master_fd, &c, 1);
          } else {
            forward_special_key(active->master_fd, ch);
          }
        }
      }
    }
    idx = 1;
    TermWindow *w = get_windows();
    while (w != NULL) {
      TermWindow *next_w = w->next;
      bool should_close = false;
      if (fds[idx].revents & POLLIN) {
        char out_buf[4096];
        ssize_t n = read(w->master_fd, out_buf, sizeof(out_buf));
        if (n > 0) {
          vterm_input_write(w->vt, out_buf, n);
          window_render(w);
          need_redraw = true;
        } else if (n == 0 ||
                   (n < 0 && errno != EWOULDBLOCK && errno != EINTR)) {
          should_close = true;
        }
      }
      if (fds[idx].revents & (POLLHUP | POLLERR | POLLNVAL)) {
        should_close = true;
      }
      if (should_close) {
        destroy_window(w, &active);
        need_redraw = true;
      }
      w = next_w;
      idx++;
    }

    free(fds);

    if (need_redraw) {
      window_compose(active);
      doupdate();
    }
  }
  destroy_windows();
  endwin();
  return 0;
}
