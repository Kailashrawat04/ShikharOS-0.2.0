#include "fs.h"
#include "devices.h"

enum { WHITE = 0xd5e4ee, MINT = 0x72e6c5, BLUE = 0x8abde9, ORANGE = 0xff9876 };
enum { HISTORY = 8 };
static char cwd[PATH_CAP] = "/";
static char history[HISTORY][LINE_MAX_BYTES + 1];
static unsigned n_history;

static void error(const char *s) {
    display_color(ORANGE);
    line(s);
    display_color(WHITE);
}
static void help(void) {
    display_color(MINT);
    line("Built-in commands");
    display_color(WHITE);
    line("  help           Show this guide");
    line("  uname [-a|-m]  Kernel or CPU architecture");
    line("  info, mem      System details and physical memory");
    line("  selftest       Allocate, check and release two RAM pages");
    line("  ls [path]      List a directory or file");
    line("  pwd, cd [dir]  Print or change the working directory");
    line("  cat file       Read a text file");
    line("  mkdir, touch   Create a directory or empty file");
    line("  echo text      Print text. Use > file to write, >> file to append");
    line("  rm path        Remove a scratch file or empty directory");
    line("  history        Show the last eight commands");
#ifdef __x86_64__
    line("  run demo       Run hello and counter as separate user programs");
    line("  run preempt    Let the timer switch between two tasks");
    line("  run isolation  Stop a faulting user program while counter continues");
#endif
    line("  clear, halt    Clear the screen or stop the CPU");
    line("  Up/Down: history   Ctrl+U: erase line   Ctrl+L: clear");
    line("  disk, sync     Inspect home storage or retry a failed save");
    line("  desktop        Open the graphical file browser and notes");
    line("  net [test]     Inspect or test the virtual network");
}
static void meminfo(void) {
    say("MemTotal: ");
    number(usable_pages() * 4);
    line(" KiB");
    say("MemFree:  ");
    number(free_pages() * 4);
    line(" KiB");
}
static void info(void) {
    display_color(MINT);
    line("ShikharOS " VERSION "  /  " ARCH_NAME);
    display_color(WHITE);
    say("Firmware: ");
    say(firmware);
    line("    Bootloader: Limine");
    line("Kernel:   C17 + assembly, single active CPU");
    say("Home:     ");
    line(home_status());
    meminfo();
}
static char *ltrim(char *s) {
    while (*s == ' ')
        ++s;
    return s;
}
static char *trim(char *s) {
    s = ltrim(s);
    size_t n = length(s);
    while (n && s[n - 1] == ' ')
        s[--n] = 0;
    return s;
}
static void list_dir(const struct file *f) {
    if (!f->dir) {
        line(f->path);
        return;
    }
    unsigned names = 0;
    for (unsigned i = 0; fs_index(i); i++) {
        const struct file *entry = fs_index(i);
        if (!child_of(f->path, entry->path))
            continue;
        if (entry->dir)
            display_color(BLUE);
        const char *base = entry->path + length(f->path);
        if (*base == '/')
            base++;
        say(base);
        if (entry->dir)
            put('/');
        display_color(WHITE);
        names++;
        if (names % 6)
            say("  ");
        else
            put('\n');
    }
    if (!names)
        line("(empty)");
    else if (names % 6)
        put('\n');
}
static void show_file(const struct file *f) {
    if (f->dir) {
        error("Is a directory");
        return;
    }
    if (f->text) {
        say(f->text);
        return;
    }
    if (child_of("/usr/bin", f->path)) {
        say("Embedded ELF64 application. Start with: run ");
        line(f->path);
        return;
    }
    if (equal(f->path, "/proc/meminfo")) {
        meminfo();
        return;
    }
    if (equal(f->path, "/var/log/boot.log")) {
        say("stage=boot event=entry result=ok arch=" ARCH_NAME " firmware=");
        line(firmware);
        say("stage=mm event=selftest result=ok free_kib=");
        number(usable_pages() * 4);
        put('\n');
    }
}
static void echo(char *args) {
    char *gt = args;
    while (*gt && *gt != '>')
        ++gt;
    if (!*gt) {
        line(args);
        return;
    }
    *gt++ = 0;
    bool append = (*gt == '>');
    if (append)
        ++gt;
    char *name = trim(gt);
    for (char *s = name; *s; s++) {
        if (*s == '>' || *s == ' ') {
            error("Expected one output path");
            return;
        }
    }
    char path[PATH_CAP], content[LINE_MAX_BYTES + 2];
    if (!resolve(cwd, name, path)) {
        error("Invalid path");
        return;
    }
    copy_str(content, sizeof content, trim(args));
    size_t k = length(content);
    content[k] = '\n';
    content[k + 1] = 0;
    const char *msg = fs_create(path, false, content, append);
    if (msg)
        error(msg);
}
static void execute(char *buf) {
    char *cmd = trim(buf), *arg = cmd;
    if (!*cmd)
        return;
    while (*arg && *arg != ' ')
        ++arg;
    if (*arg)
        *arg++ = 0;
    arg = ltrim(arg);
    if (equal(cmd, "help"))
        help();
    else if (equal(cmd, "echo"))
        echo(arg);
#ifdef __x86_64__
    else if (equal(cmd, "run"))
        run_users(arg);
#endif
    else if (equal(cmd, "desktop"))
        desktop();
    else if (equal(cmd, "net"))
        net_command(arg);
    else if (equal(cmd, "disk")) {
        say(HOME_ROOT "  ");
        line(home_status());
        if (home_generation()) {
            say("Generation: ");
            number(home_generation());
            put('\n');
        }
        line("/tmp         RAM only");
    } else if (equal(cmd, "sync")) {
        const char *why = home_sync();
        if (why)
            error(why);
        else
            line("Home is synced.");
    } else if (equal(cmd, "info"))
        info();
    else if (equal(cmd, "uname")) {
        if (equal(arg, "-m"))
            line(ARCH_NAME);
        else if (equal(arg, "-a"))
            line("ShikharOS shikhar " VERSION " " ARCH_NAME);
        else if (!*arg)
            line("ShikharOS");
        else
            error("Usage: uname [-a|-m]");
    } else if (equal(cmd, "mem"))
        meminfo();
    else if (equal(cmd, "pwd"))
        line(cwd);
    else if (equal(cmd, "selftest")) {
        if (memory_test())
            line("PASS: two distinct frames, contents and free count verified");
        else
            error("Frame self-test failed");
    } else if (equal(cmd, "clear"))
        console_clear();
    else if (equal(cmd, "history")) {
        for (unsigned i = 0; i < n_history; i++) {
            number(i + 1);
            say("  ");
            line(history[i]);
        }
    } else if (equal(cmd, "halt")) {
        line("CPU halted. You can close the virtual machine.");
        halt();
    } else {
        bool ls = equal(cmd, "ls"), cd = equal(cmd, "cd"), cat = equal(cmd, "cat");
        bool mkdir = equal(cmd, "mkdir"), touch = equal(cmd, "touch"), rm = equal(cmd, "rm");
        if (!(ls || cd || cat || mkdir || touch || rm)) {
            error("Unknown command. Type help.");
            return;
        }
        char path[PATH_CAP];
        if (!*arg && ls)
            arg = ".";
        if (!*arg && cd)
            arg = "/home/guest";
        if (!resolve(cwd, arg, path)) {
            error("Invalid path");
            return;
        }
        const struct file *f = find_file(path);
        if (touch || mkdir || rm) {
            const char *msg = rm ? fs_unlink(path, cwd) : fs_create(path, mkdir, NULL, false);
            if (msg)
                error(msg);
        } else if (!f)
            error("File not found");
        else if (ls)
            list_dir(f);
        else if (cat)
            show_file(f);
        else if (f->dir)
            copy_str(cwd, sizeof cwd, path);
        else
            error("Not a directory");
    }
}
static void prompt(void) {
    display_color(MINT);
    say("shikhar> ");
    display_color(WHITE);
    display_cursor(true);
}
static void erase(void) {
    display_put('\b');
    serial_send('\b');
    serial_send(' ');
    serial_send('\b');
}
_Noreturn void monitor(void) {
    line("");
    display_color(MINT);
    line("Welcome to ShikharOS " VERSION);
    display_color(WHITE);
    line("Type help for commands or cat /usr/share/doc/start.txt for a tour.");
#ifdef __x86_64__
    line("Type run demo to start two ring 3 applications.");
#endif
    say("Home: ");
    line(home_status());
    line("Type desktop for Files and Notes, or cd to enter /home/guest.");
    line("");
    char buf[LINE_MAX_BYTES + 1] = {0};
    unsigned pos = 0, recall = 0, esc = 0;
    bool discard = false, cr = false;
    prompt();
    for (;;) {
        int c = platform_read();
        if (c < 0) {
            idle_once();
            continue;
        }
        if (cr && c == '\n') {
            cr = false;
            continue;
        }
        cr = (c == '\r');
        if (c == '\r' || c == '\n') {
            display_cursor(false);
            put('\n');
            buf[pos] = 0;
            if (discard)
                error("Line too long (maximum 127 bytes)");
            else if (pos) {
                if (n_history == HISTORY) {
                    memmove(history, history + 1, sizeof history - sizeof history[0]);
                    n_history--;
                }
                copy_str(history[n_history++], sizeof history[0], buf);
                execute(buf);
            }
            discard = false;
            pos = 0;
            esc = 0;
            recall = n_history;
            prompt();
            continue;
        }
        if (discard)
            continue;
        if (c == 27) {
            esc = 1;
            continue;
        }
        if (esc == 1 && c == '[') {
            esc = 2;
            continue;
        }
        if (esc == 2) {
            c = (c == 'A') ? 16 : (c == 'B' ? 14 : 0);
        }
        esc = 0;
        display_cursor(false);
        if (c == 16 || c == 14 || c == 21 || c == 3) {
            if (c == 16 && recall)
                --recall;
            if (c == 14 && recall < n_history)
                ++recall;
            if (c == 21 || c == 3)
                recall = n_history;
            while (pos) {
                erase();
                pos--;
            }
            if (recall < n_history) {
                copy_str(buf, sizeof buf, history[recall]);
                pos = (unsigned)length(buf);
                say(buf);
            }
        } else if (c == 12) {
            console_clear();
            prompt();
            buf[pos] = 0;
            say(buf);
        } else if (c == 8 || c == 127) {
            if (pos) {
                pos--;
                erase();
            }
        } else if (c >= 32 && c <= 126) {
            if (pos == LINE_MAX_BYTES)
                discard = true;
            else {
                buf[pos++] = (char)c;
                put((char)c);
            }
        }
        display_cursor(true);
    }
}
