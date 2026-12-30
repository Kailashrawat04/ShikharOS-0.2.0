#include "devices.h"
#include "fs.h"
#include "gfx.h"

/* Keyboard-driven graphical workspace. Both interfaces share a home tree. */
enum {
    PANEL = 0x162941,
    BODY = 0x101f34,
    BAR = 0x0c192b,
    DIM = 0x9fb6ce,
    WHITE = 0xf2f7fc,
    TEAL = 0x7aead7,
    BLUE = 0x86baff,
    AMBER = 0xffbd85,
    FOCUS = 0x224560,
    RULE = 0x29425a
};
enum mode { FILES, NAME, EDIT, SYSTEM };
static struct {
    int w, h, left, top, width, height;
    char dir[PATH_CAP], name[PATH_CAP], file[PATH_CAP], buffer[PAGE_SIZE];
    const char *notice;
    const struct file *items[HOME_LIMIT];
    unsigned count, selected, len;
    enum mode mode;
    bool dirty, confirm;
} ui;

static int min(int a, int b) {
    return a < b ? a : b;
}
static int max(int a, int b) {
    return a > b ? a : b;
}
static int dist(int a) {
    return a < 0 ? -a : a;
}
static uint32_t mix(uint32_t a, uint32_t b, int pos, int total) {
    unsigned c = 0;
    for (int i = 0; i < 24; i += 8)
        c |= ((((a >> i) & 255) * (total - pos) + ((b >> i) & 255) * pos) / total) << i;
    return c;
}
static void roundbox(int x, int y, int w, int h, int r, unsigned color) {
    for (int i = 0; i < r; i++) {
        int d = r;
        while (d > 0 && (r - i) * (r - i) + (r - d + 1) * (r - d + 1) <= r * r)
            d--;
        box(x + d, y + i, w - 2 * d, 1, color);
        box(x + d, y + h - i - 1, w - 2 * d, 1, color);
    }
    box(x, y + r, w, h - r * 2, color);
}
static void label(int x, int y, const char *s, unsigned ink, unsigned paper) {
    caption(x, y, s, 100, ink, paper);
}
static void peak(int x, int y) {
    for (int i = 0; i < 14; i++) {
        box(x + i, y + 14 - i, 3, 2, TEAL);
        box(x + 14 + i, y + i + 1, 3, 2, TEAL);
        if (i < 9)
            box(x + 13 + i, y + 14 - i, 3, 2, TEAL);
    }
    box(x + 24, y, 4, 4, AMBER);
}
static void icon(int x, int y, int kind, unsigned color, unsigned bg) {
    if (!kind) {
        roundbox(x, y + 2, 10, 6, 2, color);
        roundbox(x, y + 5, 22, 14, 2, color);
        box(x, y + 7, 22, 1, bg);
    } else if (kind == 1) {
        roundbox(x + 2, y, 17, 21, 2, color);
        for (int i = 0; i < 3; i++)
            box(x + 5, y + 5 + 4 * i, 10 - 2 * i, 2, bg);
    } else if (kind == 2) {
        for (int i = 0; i < 3; i++) {
            box(x, y + 3 + 7 * i, 22, 2, color);
            box(x + (i == 1 ? 5 : 13), y + 1 + 7 * i, 5, 6, color);
        }
    } else {
        for (int i = 0; i < 8; i++) {
            box(x + i, y + 2 + i, 3, 2, color);
            box(x + 7 - i, y + 10 + i, 3, 2, color);
        }
        box(x + 12, y + 16, 10, 2, color);
    }
}
static uint32_t hash(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    return x ^ (x >> 16);
}
static int noise(int x, int size, int amp) {
    int i = x / size;
    int a = hash(i) % amp, b = hash(i + 1) % amp;
    return a + (b - a) * (x % size) / size;
}
/* The alpine wallpaper is rasterized from ridges, snow lines and trees. */
static void wallpaper(void) {
    int w = ui.w, h = ui.h;
    int horizon = h * 59 / 100;
    for (int y = 0; y < horizon; y++) {
        int mid = horizon * 5 / 9;
        unsigned c = y < mid ? mix(0x26385f, 0x947eab, y, mid)
                             : mix(0x947eab, 0xffb58b, y - mid, horizon - mid);
        box(0, y, w, 1, c);
    }
    box(0, horizon, w, h - horizon, 0xe9a891);
    int sun = w * 86 / 100, sy = h * 28 / 100, r = min(w, h) / 12;
    for (int y = -r; y <= r; y++) {
        int a = r;
        while (a * a + y * y > r * r)
            a--;
        box(sun - a, sy + y, 2 * a, 1, mix(0xfff1cd, 0xffbe8d, r + y, 2 * r));
    }
    for (int i = 0; i < 100; i++) {
        unsigned z = hash(i + 7);
        box(z % w, 44 + ((z >> 12) % (h / 6)), 1 + (i % 3 == 0), 1, 0xd7c8d8);
    }
    for (int x = 0; x < w; x++) {
        int d = x - w * 81 / 100;
        int jag = noise(x, 28, 12) + noise(x, 8, 6) + noise(x, 3, 4);
        int far = h * 46 / 100 + noise(x + 17, 95, 60) + jag;
        int high = h * 33 / 100 + dist(d) * 82 / 100 + jag;
        box(x, far, 1, h - far, 0x886a92);
        int slope = min(high, h * 53 / 100 + noise(x, 78, 40) + jag);
        box(x, slope, 1, h - slope, 0x4b5077);
        if (high == slope) {
            int snow = max(0, h * 12 / 100 - dist(d) * 47 / 100 + noise(x, 16, 20) - jag);
            int ridge = d < 0 ? -d / 2 : 0;
            box(x, slope, 1, snow, d < 0 ? 0xffcbad : 0xafa3c4);
            if (d < 0)
                box(x, slope + snow, 1, ridge, 0x8c7799);
            if (d > 0 && d % 27 < 18)
                box(x, slope + snow, 1, noise(x, 10, 28), 0x69648a);
        }
        int middle = h * 64 / 100 - (x - w * 3 / 4) / 3 + noise(x + 105, 70, 34) + jag;
        int foreground = h * 81 / 100 - (x - w * 3 / 4) / 2 + noise(x, 88, 39) + jag;
        box(x, middle, 1, h - middle, 0x313f65);
        box(x, foreground, 1, h - foreground, 0x182d49);
        int near = h * 84 / 100 + (w - x) / 5 + noise(x, 80, 18);
        box(x, near, 1, h - near, 0x102337);
    }
    for (int x = 0; x < w; x += 11) {
        int near = h * 84 / 100 + (w - x) / 5 + noise(x, 80, 18), height = 22 + hash(x) % 66;
        for (int k = 0; k < height; k++) {
            int a = k / 8 - (k % 13) / 4;
            box(x - a, near - height + k, 1 + 2 * a, 1, 0x102337);
        }
    }
    box(0, 0, w, 44, BAR);
    peak(24, 13);
    label(68, 12, "ShikharOS", WHITE, BAR);
    label(184, 12, "/  Workspace", DIM, BAR);
}
static void toolbar(void) {
    int w = ui.w, h = ui.h;
    box(w - 300, 0, 300, 44, BAR);
    unsigned tone = home_online() ? TEAL : AMBER;
    roundbox(w - 270, 17, 10, 10, 5, tone);
    label(w - 248, 12,
          home_online()       ? "Disk ready"
          : home_generation() ? "Save error"
                              : "RAM only",
          tone, BAR);
    label(w - 110, 12, ARCH_NAME, DIM, BAR);
    int x = (w - 584) / 2, y = h - 85;
    roundbox(x, y, 584, 62, 17, BAR);
    const char *names[] = {"1 Files", "2 Notes", "3 System", "Q Shell"};
    unsigned colors[] = {BLUE, AMBER, TEAL, WHITE};
    int tab = ui.mode == SYSTEM ? 2 : ui.mode == EDIT ? 1 : 0;
    for (int i = 0; i < 4; i++) {
        int a = x + 9 + i * 142;
        unsigned bg = i == tab ? FOCUS : BAR;
        roundbox(a, y + 8, 140, 46, 11, bg);
        icon(a + 13, y + 20, i, colors[i], bg);
        label(a + 47, y + 21, names[i], WHITE, bg);
    }
}
static const char *tail(const char *s, unsigned n) {
    size_t k = length(s);
    return k > n ? s + k - n : s;
}
static void digits(char *str, uint64_t n) {
    char rev[22];
    unsigned i = 0;
    do {
        rev[i++] = '0' + n % 10;
        n /= 10;
    } while (n);
    while (i)
        *str++ = rev[--i];
    *str = 0;
}
static void collect(void) {
    ui.count = 0;
    for (int dir = 1; dir >= 0; dir--)
        for (unsigned i = 0; fs_index(i); i++) {
            const struct file *f = fs_index(i);
            if (f->dir == dir && child_of(ui.dir, f->path) && ui.count < HOME_LIMIT)
                ui.items[ui.count++] = f;
        }
    if (ui.selected >= ui.count)
        ui.selected = 0;
}
static void draw_files(int x, int y, int w, int h) {
    unsigned per = (h - 50) / 40;
    unsigned first = ui.selected / per * per;
    char value[24];
    label(x, y, "NAME", DIM, BODY);
    label(x + w - 110, y, "SIZE", DIM, BODY);
    box(x, y + 30, w, 1, RULE);
    for (unsigned i = first; i < ui.count && i < first + per; i++) {
        const struct file *f = ui.items[i];
        int row = y + 39 + (i - first) * 40;
        unsigned bg = i == ui.selected ? FOCUS : BODY;
        if (i == ui.selected)
            roundbox(x - 10, row, w + 20, 36, 7, bg);
        icon(x + 2, row + 7, !f->dir, f->dir ? BLUE : AMBER, bg);
        caption(x + 42, row + 8, f->path + length(ui.dir) + 1, (w - 178) / 10, WHITE, bg);
        if (f->dir)
            label(x + w - 110, row + 8, "Folder", DIM, bg);
        else {
            digits(value, length(f->text));
            label(x + w - 110, row + 8, value, DIM, bg);
            label(x + w - 58, row + 8, "bytes", DIM, bg);
        }
    }
    if (!ui.count) {
        int mid = x + w / 2;
        icon(mid - 11, y + h / 2 - 30, 0, BLUE, BODY);
        label(mid - 65, y + h / 2 + 4, "No files here", WHITE, BODY);
        label(mid - 150, y + h / 2 + 34, "Press N to create a text file.", DIM, BODY);
    }
}
static void draw_text(int x, int y, int w, int h) {
    unsigned cols = w / 10, rows = h / 23, row = 0, col = 0;
    for (unsigned i = 0; i < ui.len; i++) {
        if (ui.buffer[i] == '\n' || ++col == cols) {
            row++;
            col = 0;
        }
    }
    unsigned first = row >= rows ? row - rows + 1 : 0;
    row = col = 0;
    for (unsigned i = 0; i < ui.len; i++) {
        char c = ui.buffer[i];
        if (c != '\n' && row >= first)
            caption(x + col * 10, y + (row - first) * 23, &ui.buffer[i], 1, WHITE, BODY);
        if (c == '\n' || ++col == cols) {
            row++;
            col = 0;
        }
    }
    box(x + col * 10, y + (row - first) * 23 + 1, 2, 19, TEAL);
}
static void draw_system(int x, int y, int w) {
    char a[24], b[24];
    digits(a, free_pages() * 4);
    digits(b, home_generation());
    const char *keys[] = {"Kernel", "Firmware", "Free KiB", "Home", "Generation", "Network"};
    const char *values[] = {
        "ShikharOS " VERSION "   " ARCH_NAME, firmware, a, home_status(), b, net_status()};
    for (int i = 0; i < 6; i++) {
        label(x, y + i * 31, keys[i], DIM, BODY);
        caption(x + 140, y + i * 31, values[i], (w - 140) / 10, i >= 3 ? TEAL : WHITE, BODY);
    }
}
static void draw(void) {
    int x = ui.left, y = ui.top, w = ui.width, h = ui.height;
    toolbar();
    roundbox(x, y, w, h, 16, PANEL);
    box(x, y + 60, w, h - 110, BODY);
    int tab = ui.mode == SYSTEM ? 2 : ui.mode == EDIT ? 1 : 0;
    icon(x + 23, y + 19, tab, tab == 2 ? TEAL : tab ? AMBER : BLUE, PANEL);
    label(x + 60, y + 20,
          tab == 2 ? "System"
          : tab    ? ui.dirty ? "Notes *" : "Notes"
                   : "Files",
          WHITE, PANEL);
    const char *path = ui.mode == EDIT ? ui.file : ui.mode == SYSTEM ? "Device overview" : ui.dir;
    unsigned pathwidth = min((w - 215) / 10, length(path));
    label(x + w - 26 - 10 * pathwidth, y + 20, tail(path, pathwidth), DIM, PANEL);
    int lx = x + 26, ly = y + 78, lw = w - 52, lh = h - 144;
    const char *help = "N New   Enter Open   Up/Down Select   Esc Back";
    if (ui.mode == FILES)
        draw_files(lx, ly, lw, lh);
    else if (ui.mode == NAME) {
        label(lx, ly + 18, "New file name", WHITE, BODY);
        roundbox(lx, ly + 55, lw, 48, 7, FOCUS);
        const char *s = tail(ui.name, (lw - 38) / 10);
        label(lx + 14, ly + 69, s, WHITE, FOCUS);
        box(lx + 16 + length(s) * 10, ly + 69, 2, 20, TEAL);
        help = "Enter Start writing   Esc Cancel";
    } else if (ui.mode == EDIT) {
        draw_text(lx, ly, lw, lh);
        help = "Ctrl+S Save   Backspace Erase   Esc Back";
    } else {
        draw_system(lx, ly, lw);
        help = "T Test network   Esc Files   Q Shell";
    }
    caption(lx, y + h - 35, ui.notice ? ui.notice : help, lw / 10, ui.notice ? AMBER : TEAL, PANEL);
}
static void to_files(void) {
    ui.mode = FILES;
    ui.notice = NULL;
    ui.confirm = false;
    ui.dirty = false;
    collect();
}
static void open_note(const char *path) {
    const struct file *f = find_file(path);
    if (f && (f->dir || !f->text)) {
        ui.notice = "That name belongs to a directory.";
        return;
    }
    copy_str(ui.file, PATH_CAP, path);
    copy_str(ui.buffer, PAGE_SIZE, f ? f->text : "");
    ui.len = length(ui.buffer);
    ui.dirty = !f;
    ui.confirm = false;
    ui.mode = EDIT;
}
static void name_key(int key) {
    unsigned n = length(ui.name);
    if (key == 27)
        to_files();
    else if (key == '\r' || key == '\n') {
        char path[PATH_CAP];
        if (!n || equal(ui.name, ".") || equal(ui.name, "..") || !resolve(ui.dir, ui.name, path) ||
            !is_home(path))
            ui.notice = "Use a short name inside your home folder.";
        else if (find_file(path))
            ui.notice = "Name in use. Choose another.";
        else
            open_note(path);
    } else if ((key == 8 || key == 127) && n)
        ui.name[n - 1] = 0;
    else if (key > 32 && key <= 126 && key != '/' && key != '>' && n + 1 < PATH_CAP) {
        ui.name[n] = key;
        ui.name[n + 1] = 0;
    }
}
static void edit_key(int key) {
    if (key == 27) {
        if (ui.dirty && !ui.confirm) {
            ui.confirm = true;
            ui.notice = "Esc again discards edits. Ctrl+S saves.";
        } else
            to_files();
        return;
    }
    ui.confirm = false;
    if (key == 19) {
        const char *why = fs_create(ui.file, false, ui.buffer, false);
        if (why)
            ui.notice = why;
        else {
            ui.dirty = false;
            ui.notice = home_online() ? "Saved to disk. Esc returns to Files."
                                      : "RAM only. This file will disappear at shutdown.";
        }
    } else if ((key == 8 || key == 127) && ui.len) {
        ui.buffer[--ui.len] = 0;
        ui.dirty = true;
    } else if (key == '\r' || key == '\n' || (key >= 32 && key <= 126)) {
        if (ui.len >= PAGE_SIZE - 1) {
            ui.notice = "File full (4095 bytes).";
            return;
        }
        ui.buffer[ui.len++] = key == '\r' ? '\n' : key;
        ui.buffer[ui.len] = 0;
        ui.dirty = true;
    }
}
static bool handle(int k) {
    ui.notice = NULL;
    if (ui.mode == EDIT)
        edit_key(k);
    else if (ui.mode == NAME)
        name_key(k);
    else if (k == 'q' || k == 'Q')
        return false;
    else if (k == '1')
        to_files();
    else if (k == '2')
        open_note(HOME_ROOT "/notes.txt");
    else if (k == '3')
        ui.mode = SYSTEM;
    else if (ui.mode == SYSTEM) {
        if (k == 27)
            to_files();
        else if (k == 't' || k == 'T') {
            ui.notice = "Checking virtual LAN...";
            draw();
            net_probe();
            ui.notice = net_status();
        }
    } else if (k == 'n' || k == 'N') {
        ui.mode = NAME;
        ui.name[0] = 0;
    } else if (k == 27 || k == 8 || k == 127) {
        if (equal(ui.dir, HOME_ROOT)) {
            if (k == 27)
                return false;
        } else {
            char up[PATH_CAP];
            if (resolve(ui.dir, "..", up))
                copy_str(ui.dir, PATH_CAP, up);
            ui.selected = 0;
            collect();
        }
    } else if ((k == 14 || k == 'j') && ui.selected + 1 < ui.count)
        ui.selected++;
    else if ((k == 16 || k == 'k') && ui.selected)
        ui.selected--;
    else if ((k == '\r' || k == '\n') && ui.count) {
        const struct file *f = ui.items[ui.selected];
        if (f->dir) {
            copy_str(ui.dir, PATH_CAP, f->path);
            ui.selected = 0;
            collect();
        } else
            open_note(f->path);
    }
    return true;
}
void desktop(void) {
    int w = gfx_width(), h = gfx_height();
    if (w < 640 || h < 480) {
        line("Desktop needs a 640x480 or larger 32-bit framebuffer.");
        return;
    }
    memset(&ui, 0, sizeof ui);
    ui.w = w;
    ui.h = h;
    ui.width = min(820, max(576, w * 68 / 100));
    ui.height = min(700, max(336, h - 214));
    ui.left = min((w - ui.width) / 2, w / 16);
    ui.top = (h - ui.height - 48) / 2;
    copy_str(ui.dir, PATH_CAP, HOME_ROOT);
    to_files();
    wallpaper();
    roundbox(ui.left + 5, ui.top + 8, ui.width, ui.height, 16, 0x17243c);
    draw();
    for (;;) {
        int key = platform_read();
        if (key < 1) {
            idle_once();
            continue;
        }
        if (!handle(key))
            break;
        draw();
    }
    console_clear();
    line("Back in the shell. Type desktop to reopen Files.");
}
