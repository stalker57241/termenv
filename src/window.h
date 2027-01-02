#ifndef WINDOW_H
#define WINDOW_H

#include "termenv/window.h"

int get_window_count(void);
TermWindow *get_windows(void);

void arrange(TermWindow **headref);

#endif /* WINDOW_H */
