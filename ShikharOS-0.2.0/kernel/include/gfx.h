#pragma once
#include "os.h"
unsigned gfx_width(void);
unsigned gfx_height(void);
void box(int x, int y, int width, int height, uint32_t color);
void caption(int x, int y, const char *s, unsigned limit, uint32_t ink, uint32_t paper);
