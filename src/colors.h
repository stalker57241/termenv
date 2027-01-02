#ifndef COLORS_H
#define COLORS_H

#include <vterm.h>

void init_color_system(void);
short get_curses_cursor(VTermScreen *vts, VTermColor color);
short get_color_pair(short fg, short bg);

#endif /* COLORS_H */
