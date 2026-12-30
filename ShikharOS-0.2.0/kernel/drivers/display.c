#include "os.h"
#include "glyphs.h"
/* 32-bit direct framebuffer with per-channel mask handling. */
#define BG 0x0b1722
#define FG 0xd5e4ee
enum { CW = 10, CH = 21, MARGIN = 20, TOP = 76 };
static struct limine_framebuffer *screen;
static unsigned cols, rows, cx, cy, scale;
static uint32_t fg = FG;
static uint32_t pixel(uint32_t rgb) {
    return ((rgb >> 16) << screen->red_mask_shift) |
           (((rgb >> 8) & 255) << screen->green_mask_shift) |
           ((rgb & 255) << screen->blue_mask_shift);
}
static uint32_t *scan(unsigned y) {
    return (uint32_t *)((uint8_t *)screen->address + screen->pitch * y);
}
static void rect(unsigned x, unsigned y, unsigned w, unsigned h, uint32_t rgb) {
    uint32_t value = pixel(rgb);
    for (unsigned j = 0; j < h; j++) {
        uint32_t *p = scan(y + j) + x;
        for (unsigned i = 0; i < w; i++)
            p[i] = value;
    }
}
static uint32_t blend(uint32_t a, uint32_t b, unsigned opacity) {
    unsigned v = 0;
    for (unsigned sh = 0; sh <= 16; sh += 8)
        v |= ((((a >> sh) & 255) * opacity + ((b >> sh) & 255) * (255 - opacity)) / 255) << sh;
    return v;
}
static void glyph_at(unsigned x, unsigned y, unsigned ch, uint32_t ink, uint32_t paper) {
    if (ch < 32 || ch > 126)
        ch = '?';
    for (unsigned j = 0; j < 20; j++)
        for (unsigned i = 0; i < CW; i++) {
            unsigned a = glyph[ch - 32][j][i];
            if (a)
                rect(x + i * scale, y + j * scale, scale, scale, blend(ink, paper, a));
        }
}
static void label(unsigned x, unsigned y, const char *s, uint32_t ink, uint32_t paper) {
    for (; *s && x + CW * scale <= screen->width; s++, x += CW * scale)
        glyph_at(x, y, *s, ink, paper);
}
void display_clear(void) {
    if (!screen)
        return;
    cx = cy = 0;
    unsigned w = screen->width, h = screen->height;
    rect(0, 0, w, h, BG);
    rect(0, 0, w, 56 * scale, 0x112936);
    rect(0, 56 * scale, w, scale, 0x255062);
    for (unsigned i = 0; i < 21; i++) {
        rect((20 + i) * scale, (37 - i) * scale, 4 * scale, 3 * scale, 0x72e6c5);
        rect((40 + i) * scale, (17 + i) * scale, 4 * scale, 3 * scale, 0x72e6c5);
        if (i < 14)
            rect((38 + i) * scale, (37 - i) * scale, 4 * scale, 3 * scale, 0x72e6c5);
    }
    rect(55 * scale, 15 * scale, 5 * scale, 5 * scale, 0xff9475);
    label(76 * scale, 18 * scale, "ShikharOS  /  " VERSION, 0xe7f9ff, 0x112936);
    label(w - ((unsigned)length(ARCH_NAME) + 2) * CW * scale, 18 * scale, ARCH_NAME, 0x72e6c5,
          0x112936);
    rect(0, h - 36 * scale, w, 36 * scale, 0x112936);
    label(20 * scale, h - 28 * scale, "SHELL   /   help   /   desktop", 0x80c3d7, 0x112936);
    label(w - ((unsigned)length(firmware) + 2) * CW * scale, h - 28 * scale, firmware, 0x72e6c5,
          0x112936);
}
void display_init(struct limine_framebuffer *fb) {
    if (!fb || !fb->address || fb->bpp != 32 || fb->memory_model != LIMINE_FRAMEBUFFER_RGB ||
        fb->width < 480 || fb->height < 300 || fb->width > 8192 || fb->height > 8192 ||
        fb->pitch < fb->width * 4 || fb->pitch > 65536 || fb->pitch % 4 ||
        fb->red_mask_shift > 24 || fb->green_mask_shift > 24 || fb->blue_mask_shift > 24 ||
        fb->red_mask_size != 8 || fb->green_mask_size != 8 || fb->blue_mask_size != 8)
        return;
    screen = fb;
    scale = (fb->width >= 1800 && fb->height >= 1000) ? 2 : 1;
    cols = (fb->width / scale - 2 * MARGIN) / CW;
    rows = (fb->height / scale - TOP - 44) / CH;
    display_clear();
}
void display_color(uint32_t c) {
    fg = c;
}
void display_cursor(bool on) {
    if (screen)
        rect((MARGIN + cx * CW) * scale, (TOP + cy * CH + 18) * scale, CW * scale, 2 * scale,
             on ? 0x72e6c5 : BG);
}
void display_put(char c) {
    if (!screen)
        return;
    if (c == '\n') {
        cx = 0;
        cy++;
    } else if (c == '\r')
        cx = 0;
    else if (c == '\b') {
        if (cx)
            cx--;
        else if (cy) {
            cy--;
            cx = cols - 1;
        }
        rect((MARGIN + cx * CW) * scale, (TOP + cy * CH) * scale, CW * scale, CH * scale, BG);
    } else {
        unsigned x = (MARGIN + cx * CW) * scale, y = (TOP + cy * CH) * scale;
        rect(x, y, CW * scale, CH * scale, BG);
        glyph_at(x, y, (unsigned char)c, fg, BG);
        if (++cx == cols) {
            cx = 0;
            cy++;
        }
    }
    if (cy >= rows) {
        cy = rows - 1;
        unsigned top = TOP * scale, n = cy * CH * scale;
        memmove(scan(top), scan(top + CH * scale), n * screen->pitch);
        rect(0, top + n, screen->width, CH * scale, BG);
    }
}

#include "gfx.h"
unsigned gfx_width(void) {
    return screen ? screen->width / scale : 0;
}
unsigned gfx_height(void) {
    return screen ? screen->height / scale : 0;
}
void box(int x, int y, int width, int height, uint32_t color) {
    if (!screen || width <= 0 || height <= 0)
        return;
    if (x < 0) {
        width += x;
        x = 0;
    }
    if (y < 0) {
        height += y;
        y = 0;
    }
    int w = gfx_width(), h = gfx_height();
    if (x >= w || y >= h || width <= 0 || height <= 0)
        return;
    if (width > w - x)
        width = w - x;
    if (height > h - y)
        height = h - y;
    rect(x * scale, y * scale, width * scale, height * scale, color);
}
void caption(int x, int y, const char *s, unsigned limit, uint32_t ink, uint32_t paper) {
    if (!screen || y < 0 || y + 20 > (int)gfx_height())
        return;
    for (; *s && limit && x + 10 <= (int)gfx_width(); s++, limit--, x += 10)
        if (x >= 0)
            glyph_at(x * scale, y * scale, (unsigned char)*s, ink, paper);
}
