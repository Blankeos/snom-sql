// The parts of a Linux desktop that `ui` has no door for. What is asked over D-Bus is in bus.c and secrets.c.
// Everything runs on the main thread.
#include "bus.h"
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

extern char **environ;
void snom_fonts(void);

static char *text(const uint8_t *s, size_t n) { return strndup((const char *)s, n); }

uint64_t snom_zone(void) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    return (uint64_t)(t.tm_gmtoff + 86400);
}

// ---- The window

static void offered(void *found, struct wl_registry *r, uint32_t name, const char *what, uint32_t version) {
    (void)r; (void)name; (void)version;
    if (strcmp(what, "zxdg_decoration_manager_v1") == 0) *(bool *)found = true;
}
static void gone(void *found, struct wl_registry *r, uint32_t name) { (void)found; (void)r; (void)name; }

// Before the window opens. GNOME leaves it to each app to draw its frame on Wayland, and `ui` draws none, so the
// window could not be moved or resized there. Through X11 the desktop draws one.
void snom_early(void) {
    signal(SIGPIPE, SIG_IGN);
    snom_fonts();
    const char *x = getenv("DISPLAY");
    if (!getenv("WAYLAND_DISPLAY") || !x || !*x || getenv("SNOM_WAYLAND")) return;
    struct wl_display *d = wl_display_connect(NULL);
    if (!d) return;
    bool found = false;
    static const struct wl_registry_listener ears = { offered, gone };
    wl_registry_add_listener(wl_display_get_registry(d), &ears, &found);
    wl_display_roundtrip(d);
    wl_display_disconnect(d);
    if (!found) unsetenv("WAYLAND_DISPLAY");
}

// What only the Mac has: a title bar that is part of the app, a menu bar, and files dropped on the window.
void snom_window_setup(double wide, double tall) { (void)wide; (void)tall; }
void snom_hot(double a, double b, double c, double d) { (void)a; (void)b; (void)c; (void)d; }
void snom_try_click(double x, double y) { (void)x; (void)y; }
void snom_drop_setup(void) {}
size_t snom_drop_take(uint8_t *out, size_t cap) { (void)out; (void)cap; return 0; }
void snom_menu_setup(void) {}
uint64_t snom_menu_take(void) { return 0; }
uint64_t snom_quitting(uint64_t unsaved) { (void)unsaved; return 0; }
uint64_t snom_visible(void) { return 1; }
// Two fingers that spread are not told apart from scrolling here.
double snom_pinch(uint64_t what) { return what ? 0 : 1; }

// Pictures from a database are read by Blood here: see `photo` in work/painter.blood.
uint64_t snom_picture(const uint8_t *raw, size_t n, uint64_t most, uint8_t *out, size_t cap, uint8_t *size, size_t size_cap) {
    (void)raw; (void)n; (void)most; (void)out; (void)cap; (void)size; (void)size_cap;
    return 0;
}

// ---- Files and links

// Makes a folder and those above it, for nobody else to look into.
static bool make(char *path) {
    for (char *c = path + 1; *c; c++) if (*c == '/') { *c = 0; mkdir(path, 0700); *c = '/'; }
    return mkdir(path, 0700) == 0 || errno == EEXIST;
}

// The app's own folder, made when missing.
size_t snom_folder(uint8_t *out, size_t cap) {
    const char *own = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    char path[PATH_MAX];
    if (own && own[0] == '/') snprintf(path, sizeof path, "%s/snom-sql", own);
    else snprintf(path, sizeof path, "%s/.config/snom-sql", home ? home : "");
    size_t n = strlen(path);
    if (n > cap) return 0;
    make(path);
    memcpy(out, path, n);
    return n;
}

// Hands something to the desktop. Never through a shell, and never waited for.
static void hand(const char *what) {
    static pid_t last[8];
    static unsigned at;
    // Those from before are done by now.
    for (int i = 0; i < 8; i++) if (last[i] > 0 && waitpid(last[i], NULL, WNOHANG) != 0) last[i] = 0;
    char *argv[] = { "xdg-open", (char *)what, NULL };
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", 0, 0);
    posix_spawn_file_actions_addclosefrom_np(&fa, 3);
    posix_spawnattr_t at_start;
    posix_spawnattr_init(&at_start);
    sigset_t pipes;
    sigemptyset(&pipes);
    sigaddset(&pipes, SIGPIPE);
    posix_spawnattr_setsigdefault(&at_start, &pipes);
    posix_spawnattr_setflags(&at_start, POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSID);
    pid_t pid;
    if (posix_spawnp(&pid, argv[0], &fa, &at_start, argv, environ) == 0) last[at++ % 8] = pid;
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at_start);
}

void snom_open_url(const uint8_t *s, size_t n) {
    char *u = text(s, n);
    if (strncmp(u, "https://", 8) == 0 || strncmp(u, "http://", 7) == 0) hand(u);
    free(u);
}

/// Opens a text file in whatever this person edits text with.
void snom_open_text(const uint8_t *s, size_t n) {
    char *p = text(s, n);
    if (p[0] == '/') hand(p);
    free(p);
}

void snom_reveal(const uint8_t *s, size_t n) {
    char *p = text(s, n), *slash = strrchr(p, '/');
    if (p[0] == '/' && !bus_show(p)) { slash[slash == p] = 0; hand(p); }
    free(p);
}
