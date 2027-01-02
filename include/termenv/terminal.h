#ifndef TE_TERMINAL_H
#define TE_TERMINAL_H

#include <pty.h>

int spawn_terminal(int rows, int columns, pid_t *child);

#endif /* ifndef TE_TERMINAL_H */
