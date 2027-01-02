#include <asm-generic/ioctls.h>
#include <string.h>
#include <sys/ioctl.h>
#define _XOPEN_SOURCE_EXTENDED 1
#include <fcntl.h>
#include <limits.h>
#include <ncurses.h>
#include <ncursesw/ncurses.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <vterm.h>
#include <wchar.h>

#include "colors.h"
#include "termenv/terminal.h"
#include "termenv/window.h"
#include "window.h"

static TermWindow *windows = NULL;
static int windowcount = 0;

void vterm_output_cb(const char *s, size_t len, void *user) {
  TermWindow *w = (TermWindow *)user;
  write(w->master_fd, s, len);
}
static int find_free_index(void) {
  int id = 1;
  while (true) {
    bool in_use = false;
    for (TermWindow *w = windows; w != NULL; w = w->next) {
      if (w->index == id) {
        in_use = true;
        break;
      }
    }
    if (!in_use)
      return id;
    id++;
  }
  return -1;
}
TermWindow *create_window(int x, int y, int w, int h) {
  TermWindow *window = calloc(1, sizeof(TermWindow));
  window->rows = h - 2;
  window->columns = w - 2;
  window->frame = newwin(h, w, y, x);
  box(window->frame, 0, 0);
  window->content = derwin(window->frame, window->rows, window->columns, 1, 1);
  window->vt = vterm_new(window->rows, window->columns);
  vterm_output_set_callback(window->vt, vterm_output_cb, window);
  vterm_set_utf8(window->vt, 1);
  window->vtscreen = vterm_obtain_screen(window->vt);
  vterm_screen_reset(window->vtscreen, 1);

  window->master_fd =
      spawn_terminal(window->rows, window->columns, &window->pid);
  window->next = windows;
  windows = window;
  windowcount++;

  window->index = find_free_index();

  return window;
}

void destroy_window(TermWindow *target, TermWindow **active_ref) {
  if (!target || !windows)
    return;

  if (windows == target)
    windows = target->next;
  else {
    TermWindow *prev = windows;
    while (prev && prev->next != target) {
      prev = prev->next;
    }
    if (prev) {
      prev->next = target->next;
    }
  }
  windowcount--;

  if (active_ref && *active_ref == target) {
    *active_ref = target->next ? target->next : windows;
    if (*active_ref)
      window_focus(*active_ref);
  }
  if (target->content)
    delwin(target->content);
  if (target->frame)
    delwin(target->frame);

  if (target->master_fd >= 0)
    close(target->master_fd);
  if (target->vt)
    vterm_free(target->vt);

  if (target->pid > 0) {
    int status;
    if (waitpid(target->pid, &status, WNOHANG) == 0) {
      kill(target->pid, SIGHUP);
      waitpid(target->pid, &status, 0);
    }
  }
  free(target);
}

void destroy_windows(void) {
  while (windows != NULL) {
    destroy_window(windows, NULL);
  }
}

void window_get_title(TermWindow *w, char *buffer, size_t size) {
  if (!w || w->master_fd < 0) {
    snprintf(buffer, size, "term");
    return;
  }
  pid_t fg_pid = tcgetpgrp(w->master_fd);
  if (fg_pid <= 0) {
    fg_pid = w->pid;
  }
  char path[64];
  snprintf(path, sizeof(path), "/proc/%d/comm", fg_pid);

  FILE *f = fopen(path, "r");
  if (f) {
    if (fgets(buffer, size, f)) {
      buffer[strcspn(buffer, "\r\n")] = '\0';
      fclose(f);
      return;
    }
    fclose(f);
  }
  snprintf(buffer, size, "term");
}

void window_move(TermWindow *window, int nx, int ny) {
  if (!window)
    return;
  int mx, my;
  getmaxyx(stdscr, my, mx);

  int ww, wh;
  getmaxyx(window->frame, wh, ww);

  if (nx < 0)
    nx = 0;
  if (ny < 0)
    ny = 0;
  if (nx + ww > mx)
    nx = mx - ww;
  if (ny + wh > my - 1)
    ny = (my - 1) - wh;

  if (nx < 0)
    nx = 0;
  if (ny < 0)
    ny = 0;
  mvwin(window->frame, ny, nx);
  mvderwin(window->content, 1, 1);

  window_render(window);
}

void window_resize(TermWindow *window, int nw, int nh) {
  if (!window)
    return;

  int mx, my;
  getmaxyx(stdscr, my, mx);

  int wx, wy;
  getbegyx(window->frame, wy, wx);

  if (nw < 4)
    nw = 4;
  if (nh < 3)
    nh = 3;

  if (wx + nw > mx)
    nw = mx + wx;
  if (wy + nh > my - 1)
    nh = (my - 1) - wy;
  int newrows = nh - 2;
  int newcols = nw - 2;
  if (newrows == window->rows && newcols == window->columns)
    return;
  window->rows = newrows;
  window->columns = newcols;
  wresize(window->frame, nh, nw);
  werase(window->frame);
  wresize(window->content, newrows, newcols);
  mvderwin(window->content, 1, 1);

  vterm_set_size(window->vt, newrows, newcols);
  struct winsize ws = {
      .ws_row = newrows,
      .ws_col = newcols,

      .ws_xpixel = 0,
      .ws_ypixel = 0,
  };
  ioctl(window->master_fd, TIOCSWINSZ, &ws);
  if (window->pid > 0) {
    kill(window->pid, SIGWINCH);
  }
  window_render(window);
}

void taskbar_render(TermWindow *active) {
  int max_x, max_y;
  getmaxyx(stdscr, max_y, max_x);
  int bar_y = max_y - 1;

  attron(A_REVERSE);
  mvhline(bar_y, 0, ' ', max_x);

  int cur_x = 1;
  int max_id = 0;
  for (TermWindow *w = windows; w != NULL; w = w->next) {
    if (w->index > max_id)
      max_id = w->index;
  }
  for (int id = 1; id <= max_id; id++) {
    TermWindow *w = NULL;
    for (TermWindow *curr = windows; curr != NULL; curr = curr->next) {
      if (curr->index == id) {
        w = curr;
        break;
      }
    }
    if (!w)
      continue;
    char title[32];
    window_get_title(w, title, sizeof(title));

    char label[48];
    int len = snprintf(label, sizeof(label), " %d:%.12s ", w->index, title);

    if (cur_x + len >= max_x - 8) {
      w->tabx = -1;
      w->tablength = 0;
      continue;
    }
    w->tabx = cur_x;
    w->tablength = len;

    if (w == active) {
      attroff(A_REVERSE);
      attron(A_BOLD);
      mvprintw(bar_y, cur_x, "[%d:term]", w->index);
      attroff(A_BOLD);
      attron(A_REVERSE);
    } else {
      mvprintw(bar_y, cur_x, "%s", label);
    }

    cur_x += len + 1;
  }
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  char time_buf[16];

  strftime(time_buf, sizeof(time_buf), " %H:%M ", t);
  mvprintw(bar_y, max_x - 7, "%s", time_buf);

  attroff(A_REVERSE);
}

TermWindow *taskbar_hit_test(int click_x) {
  for (TermWindow *w = windows; w != NULL; w = w->next) {
    if (w->tabx >= 0 && w->tablength > 0 && click_x >= w->tabx &&
        click_x < w->tabx + w->tablength) {
      return w;
    }
  }
  return NULL;
}

TermWindow *window_hit_test(int click_x, int click_y) {
  TermWindow *hit = NULL;
  int max_z = INT_MIN;

  for (TermWindow *w = windows; w != NULL; w = w->next) {
    int wx, wy, ww, wh;
    getbegyx(w->frame, wy, wx);
    getmaxyx(w->frame, wh, ww);

    if (click_x >= wx && click_x < wx + ww && click_y >= wy &&
        click_y < wy + wh) {
      if (!hit || w->z_index >= max_z) {
        hit = w;
        max_z = hit->z_index;
      }
    }
  }
  return hit;
}

void window_render(TermWindow *window) {
  VTermPos pos;
  VTermScreenCell cell;

  for (pos.row = 0; pos.row < window->rows; pos.row++) {
    for (pos.col = 0; pos.col < window->columns; pos.col++) {
      vterm_screen_get_cell(window->vtscreen, pos, &cell);

      attr_t attrs = A_NORMAL;

      if (cell.attrs.bold)
        attrs |= A_BOLD;
      if (cell.attrs.underline)
        attrs |= A_UNDERLINE;
      if (cell.attrs.reverse)
        attrs |= A_REVERSE;

      short fg = get_curses_cursor(window->vtscreen, cell.fg);
      short bg = get_curses_cursor(window->vtscreen, cell.bg);
      short pair = get_color_pair(fg, bg);
      wattron(window->content, attrs | COLOR_PAIR(pair));

      wchar_t wstr[VTERM_MAX_CHARS_PER_CELL + 1] = {0};

      if (cell.chars[0] == 0) {
        wstr[0] = L' ';
      } else {
        for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell.chars[i]; i++) {
          wstr[i] = (wchar_t)cell.chars[i];
        }
      }
      mvwaddnwstr(window->content, pos.row, pos.col, wstr, 1);

      wattroff(window->content, attrs | COLOR_PAIR(pair));
    }
  }
  wnoutrefresh(window->frame);
  wnoutrefresh(window->content);
}
static TermWindow *merge_sorted_lists(TermWindow *a, TermWindow *b) {
  if (!a)
    return b;
  if (!b)
    return a;

  TermWindow *result = NULL;

  if (a->z_index <= b->z_index) {
    result = a;
    result->next = merge_sorted_lists(a->next, b);
  } else {
    result = b;
    result->next = merge_sorted_lists(a, b->next);
  }
  return result;
}
static void split_list(TermWindow *source, TermWindow **front_ref,
                       TermWindow **back_ref) {
  TermWindow *slow = source;
  TermWindow *fast = source->next;

  while (fast != NULL) {
    fast = fast->next;
    if (fast != NULL) {
      slow = slow->next;
      fast = fast->next;
    }
  }

  *front_ref = source;
  *back_ref = slow->next;
  slow->next = NULL;
}

int get_window_count() { return windowcount; }
TermWindow *get_windows(void) { return windows; }

void arrange(TermWindow **head_ref) {
  TermWindow *head = *head_ref;
  if (!head || !head->next) {
    return;
  }

  TermWindow *a;
  TermWindow *b;

  split_list(head, &a, &b);

  arrange(&a);
  arrange(&b);

  // 3. Сливаем обратно в правильном порядке
  *head_ref = merge_sorted_lists(a, b);
}

void window_compose(TermWindow *active) {
  arrange(&windows);

  erase();
  taskbar_render(active);
  wnoutrefresh(stdscr);

  for (TermWindow *curr = windows; curr; curr = curr->next) {
    int fw, fh;
    getmaxyx(curr->frame, fh, fw);

    attr_t borderattr = (curr == active) ? A_BOLD : A_DIM;
    wattron(curr->frame, borderattr);
    box(curr->frame, 0, 0);

    char title[32];
    window_get_title(curr, title, sizeof(title));

    if (fw > 10) {
      mvwprintw(curr->frame, 0, 2, "[ %d:%.*s ]", curr->index, fw - 8, title);
    }

    wattroff(curr->frame, borderattr);
    wchar_t resize_grip = L'\u25E2';

    wattron(curr->frame, A_REVERSE);
    mvwaddnwstr(curr->frame, fh - 1, fw - 1, &resize_grip, 1);
    wattroff(curr->frame, A_REVERSE);

    touchwin(curr->frame);
    wnoutrefresh(curr->frame);
    wnoutrefresh(curr->content);
  }
}

void window_focus(TermWindow *target) {
  if (!target || !windows)
    return;
  int max_z = 0;
  for (TermWindow *curr = windows; curr; curr = curr->next) {
    if (curr->z_index > max_z) {
      max_z = curr->z_index;
    }
  }
  target->z_index = max_z + 1;
}
