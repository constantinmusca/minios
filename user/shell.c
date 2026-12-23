#include "lib.h"
#include <stdbool.h>
#include <stddef.h>

static bool equal(const char *a, const char *b)
{
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static unsigned decimal(uint64_t n)
{
    unsigned width = n >= 10 ? decimal(n / 10) : 0;
    putchar('0' + n % 10);
    return width + 1;
}

static void show_processes(void)
{
    struct process_info info;
    print("PID  STATE    NAME\n");
    for (unsigned i = 0; ps(i, &info) == 1; ++i) {
        unsigned width = decimal(info.pid);
        while (width++ < 4)
            putchar(' ');
        putchar(' ');
        width = 0;
        while (info.state[width])
            putchar(info.state[width++]);
        while (width++ < 9)
            putchar(' ');
        print(info.name);
        putchar('\n');
    }
}

static void terminate(const char *arg)
{
    long pid = 0;
    while (*arg >= '0' && *arg <= '9') {
        int digit = *arg++ - '0';
        if (pid > (INT64_MAX - digit) / 10) {
            print("invalid pid\n");
            return;
        }
        pid = pid * 10 + digit;
    }
    if (*arg || !pid)
        print("invalid pid\n");
    else if (kill(pid) < 0)
        print("no such background process\n");
    else {
        print("Process ");
        decimal(pid);
        print(" terminated\n");
    }
}

static void directory(const char *path)
{
    char name[NAME_CAP];
    unsigned i = 0;
    long result;
    while ((result = list(path, i, name)) == 1) {
        if (i++)
            print("  ");
        print(name);
    }
    if (result < 0)
        print("directory not found");
    putchar('\n');
}

static void page(bool allocate)
{
    static volatile unsigned char *held;
    if (allocate && held) {
        print("page already held\n");
        return;
    }
    long address = allocate ? alloc_page() : free_page();
    if (address < 0) {
        print(allocate ? "no free pages\n" : "no page held\n");
        return;
    }
    held = allocate ? (volatile unsigned char *)address : NULL;
    if (held) {
        // Exercise both ends of the user mapping.
        held[0] = 1;
        held[4095] = 2;
    }
    print(allocate ? "allocated 0x" : "released 0x");
    for (int shift = 60; shift >= 0; shift -= 4)
        putchar("0123456789abcdef"[(address >> shift) & 15]);
    putchar('\n');
}

static void run(const char *cmd, bool background)
{
    char path[PATH_CAP];
    unsigned n = 0;
    if (*cmd != '/')
        for (; n < 5; ++n)
            path[n] = "/bin/"[n];
    const char *s = cmd;
    while (*s && n < sizeof path - 1)
        path[n++] = *s++;
    path[n] = 0;
    if (*s) {
        print("unknown command\n");
        return;
    }
    if (!background && equal(path, "/bin/counter")) {
        print("use counter & to start a background worker\n");
        return;
    }
    if (equal(path, "/bin/shell")) {
        print("shell already running\n");
        return;
    }
    long pid = spawn(path, background);
    if (pid == SPAWN_FAILED) {
        print("cannot create process\n");
        return;
    }
    bool demo = pid < 0 && !background && *cmd != '/';
    if (demo)
        pid = user_call(SYS_DEMO, (long)cmd);
    if (pid < 0) {
        print(*cmd == '/' ? "executable not found\n" : "unknown command\n");
    } else if (background) {
        print("Started process ");
        decimal(pid);
        putchar('\n');
    } else {
        long status = wait(pid);
        if (equal(cmd, "cat")) {
            if (status == 1)
                print("/home/note not found\n");
        } else if (status > 0 || (demo && status == 0)) {
            print("exit status = ");
            decimal(status);
            putchar('\n');
        }
    }
}

static void execute(char *line)
{
    while (*line == ' ')
        ++line;
    unsigned n = 0;
    while (line[n])
        ++n;
    while (n && line[n - 1] == ' ')
        line[--n] = 0;
    if (!n)
        return;
    bool background = line[n - 1] == '&';
    if (background) {
        line[--n] = 0;
        while (n && line[n - 1] == ' ')
            line[--n] = 0;
    }
    char *arg = line;
    while (*arg && *arg != ' ')
        ++arg;
    while (*arg == ' ')
        *arg++ = 0;
    if (!*line || (background && *arg)) {
        print("invalid command\n");
    } else if (background) {
        run(line, true);
    } else if (equal(line, "ls")) {
        directory(*arg ? arg : "/");
    } else if (equal(line, "kill")) {
        terminate(arg);
    } else if (*arg) {
        print("invalid command\n");
    } else if (equal(line, "help")) {
        print("help  ls  ps  kill  ticks  mem  alloc  free  hello  counter &  user  fault  data  writecode  kernel  unmapped  save  cat  fscheck\n");
    } else if (equal(line, "ps")) {
        show_processes();
    } else if (equal(line, "ticks")) {
        decimal(ticks());
        putchar('\n');
    } else if (equal(line, "mem")) {
        decimal(mem());
        print(" pages free\n");
    } else if (equal(line, "alloc") || equal(line, "free")) {
        page(equal(line, "alloc"));
    } else {
        run(line, false);
    }
}

int main(void)
{
    char line[64];
    bool after_cr = false;
    print("MiniOS ready\n");
    for (;;) {
        print("mini> ");
        size_t length = 0;
        bool overflow = false;
        for (;;) {
            char c = getchar();
            bool skip_lf = after_cr && c == '\n';
            after_cr = c == '\r';
            if (skip_lf)
                continue;
            if (c == '\r' || c == '\n')
                break;
            // Once full, discard the entire command through its terminator.
            if (overflow)
                continue;
            if (c == '\b' || c == 127) {
                if (length) {
                    --length;
                    print("\b \b");
                }
            } else if (c >= ' ' && c <= '~') {
                if (length == sizeof line - 1) {
                    overflow = true;
                    continue;
                }
                line[length++] = c;
                putchar(c);
            }
        }
        print("\n");
        if (overflow) {
            print("line too long\n");
        } else {
            line[length] = '\0';
            execute(line);
        }
    }
}
