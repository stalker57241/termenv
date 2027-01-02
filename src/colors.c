#include <ncurses.h>
#include <ncursesw/ncurses.h>
#include <string.h>
#include <vterm.h>
static short pair_cache[16][16];
static short next_pair_id = 1;

void init_color_system(void) {
  start_color();
  use_default_colors();
  memset(pair_cache, 0, sizeof(pair_cache));
}
short rgb_to_xterm256(uint8_t r, uint8_t g, uint8_t b) {
  if (r == g && g == b) {
    if (r < 8)
      return 16;
    if (r > 248)
      return 231;
    return (short)(((r - 8) / 10) + 232);
  }
  int ri = (r * 6) / 256;
  int gi = (g * 6) / 256;
  int bi = (b * 6) / 256;
  return (short)(16 + (36 * ri) + (6 * gi) + bi);
}

short get_curses_cursor(VTermScreen *vts, VTermColor color) {
  if (VTERM_COLOR_IS_DEFAULT_FG(&color) || VTERM_COLOR_IS_DEFAULT_BG(&color))
    return -1;

  vterm_screen_convert_color_to_rgb(vts, &color);
  if (COLORS >= 256)
    return rgb_to_xterm256(color.rgb.red, color.rgb.green, color.rgb.blue);
  else
    return ((color.rgb.red > 100) ? 1 : 0) | ((color.rgb.green > 100) ? 2 : 0) |
           ((color.rgb.blue > 100) ? 4 : 0);
  if (VTERM_COLOR_IS_INDEXED(&color))
    return color.indexed.idx % COLORS;
  return -1;
}

short get_color_pair(short fg, short bg) {
  if (fg < 0 && bg < 0)
    return 0;
  int f_idx = (fg < 0) ? 0 : (fg % 15) + 1;
  int b_idx = (bg < 0) ? 0 : (bg % 15) + 1;

  if (pair_cache[f_idx][b_idx] == 0 && next_pair_id < COLOR_PAIRS) {
    init_extended_pair(next_pair_id, fg, bg);
    pair_cache[f_idx][b_idx] = next_pair_id++;
  }
  return pair_cache[f_idx][b_idx];
}
