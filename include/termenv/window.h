#ifndef TE_WINDOW_H
#define TE_WINDOW_H

#include <ncurses.h>
#include <pty.h>
#include <sys/types.h>
#include <vterm.h>

typedef struct TermWindow {
  struct TermWindow *next;
  WINDOW *frame;
  WINDOW *content;
  int master_fd;
  pid_t pid;
  VTerm *vt;
  VTermScreen *vtscreen;
  int rows, columns;
  int z_index;
  int index;
  int tabx;
  int tablength;
} TermWindow;

TermWindow *create_window(int x, int y, int w, int h);
void destroy_window(TermWindow *window, TermWindow **active_ref);
void destroy_windows(void);

void taskbar_render(TermWindow *active);
TermWindow *taskbar_hit_test(int click_x);
TermWindow *window_hit_test(int cx, int cy);

void window_render(TermWindow *window);
void window_compose(TermWindow *active);
void window_focus(TermWindow *window);

void window_move(TermWindow *window, int nx, int ny);
void window_resize(TermWindow *window, int nw, int nh);

#endif /* ifndef TE_WINDOW_H */
