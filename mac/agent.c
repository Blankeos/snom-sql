// Runs a coding agent as a program of its own: in an empty folder, with a small environment, talking over
// its standard input and output. Stopping it stops everything it started.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#endif

extern char **environ;

typedef struct { pid_t pid; int in, out, err; bool done; char room[PATH_MAX]; char log[4096]; size_t log_n; } Agent;

static bool runs(const char *path) { struct stat s; return stat(path, &s) == 0 && S_ISREG(s.st_mode) && access(path, X_OK) == 0; }

static size_t add_dir(char *list, size_t n, size_t cap, const char *dir) {
    size_t l = strlen(dir);
    if (dir[0] != '/' || n + l + 2 > cap) return n;
    if (n) list[n++] = ':';
    memcpy(list + n, dir, l + 1);
    return n + l;
}

// The person's own PATH, then where tools usually live: an app opened from the Dock is not told about those.
static void search_path(char *list, size_t cap) {
    size_t n = 0;
    list[0] = 0;
    const char *own = getenv("PATH"), *home = getenv("HOME");
    char *copy = strdup(own ? own : ""), *rest = copy, *one;
    while ((one = strsep(&rest, ":"))) n = add_dir(list, n, cap, one);
    free(copy);
    static const char *mine[] = { ".local/bin", ".bun/bin", ".opencode/bin", ".cargo/bin", ".volta/bin", ".npm-global/bin", "Library/pnpm", ".local/share/pnpm", ".deno/bin", "go/bin", ".local/share/mise/shims", ".asdf/shims" };
    char dir[PATH_MAX];
    n = add_dir(list, n, cap, "/opt/homebrew/bin");
    n = add_dir(list, n, cap, "/usr/local/bin");
    if (home) {
        for (size_t i = 0; i < sizeof mine / sizeof *mine; i++) { snprintf(dir, sizeof dir, "%s/%s", home, mine[i]); n = add_dir(list, n, cap, dir); }
        // nvm keeps one folder for each version of node. The newest is the best guess.
        snprintf(dir, sizeof dir, "%s/.nvm/versions/node", home);
        DIR *d = opendir(dir);
        if (d) {
            int best[3] = { -1, 0, 0 };
            struct dirent *e;
            while ((e = readdir(d))) {
                int v[3] = { 0, 0, 0 };
                if (sscanf(e->d_name, "v%d.%d.%d", &v[0], &v[1], &v[2]) == 3 && (v[0] > best[0] || (v[0] == best[0] && (v[1] > best[1] || (v[1] == best[1] && v[2] > best[2]))))) memcpy(best, v, sizeof v);
            }
            closedir(d);
            if (best[0] >= 0) { snprintf(dir, sizeof dir, "%s/.nvm/versions/node/v%d.%d.%d/bin", home, best[0], best[1], best[2]); n = add_dir(list, n, cap, dir); }
        }
    }
    static const char *base[] = { "/usr/bin", "/bin", "/usr/sbin", "/sbin" };
    for (int i = 0; i < 4; i++) n = add_dir(list, n, cap, base[i]);
}

static bool find(const char *name, char *out, size_t cap) {
    if (strchr(name, '/')) {
        if (name[0] == '~' && name[1] == '/' && getenv("HOME")) snprintf(out, cap, "%s%s", getenv("HOME"), name + 1);
        else snprintf(out, cap, "%s", name);
        return out[0] == '/' && runs(out);
    }
    char list[16384];
    search_path(list, sizeof list);
    char *rest = list, *dir;
    while ((dir = strsep(&rest, ":"))) { snprintf(out, cap, "%s/%s", dir, name); if (runs(out)) return true; }
    return false;
}

/// Where a program is. 0 when it is not on this computer.
size_t snom_agent_find(const uint8_t *name, size_t n, uint8_t *out, size_t cap) {
    char word[1024], path[PATH_MAX];
    if (n == 0 || n >= sizeof word) return 0;
    memcpy(word, name, n);
    word[n] = 0;
    if (!find(word, path, sizeof path)) return 0;
    size_t l = strlen(path);
    if (l > cap) return 0;
    memcpy(out, path, l);
    return l;
}

static int drop(const char *path, const struct stat *s, int kind, struct FTW *f) { (void)s; (void)kind; (void)f; remove(path); return 0; }

static bool make_room(Agent *a) {
    char want[PATH_MAX];
    const char *tmp = getenv("TMPDIR");
    snprintf(want, sizeof want, "%s/snom-ask-XXXXXX", tmp && tmp[0] == '/' ? tmp : "/tmp");
    return mkdtemp(want) && realpath(want, a->room);
}

// Only ever the folder made above. Links in it are removed, not followed.
static void clear_room(Agent *a) { if (strstr(a->room, "/snom-ask-")) nftw(a->room, drop, 16, FTW_DEPTH | FTW_PHYS); }

static int far(int fd) { fcntl(fd, F_SETFD, FD_CLOEXEC); return fd; }

// Only these reach the agent. Whatever else this app was started with stays here.
static const char *kept[] = { "HOME", "USER", "LOGNAME", "SHELL", "TMPDIR", "LANG", "LC_ALL", "LC_CTYPE", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR", "CLAUDE_CONFIG_DIR", "CODEX_HOME", "SSL_CERT_FILE", "NODE_EXTRA_CA_CERTS", "SystemRoot" };

/// Starts a program. Each word ends in a zero byte. 0 when it cannot be started.
uint64_t snom_agent_start(const uint8_t *words, size_t n) {
    char *copy = malloc(n + 1), *argv[64];
    memcpy(copy, words, n);
    copy[n] = 0;
    int c = 0;
    for (size_t i = 0; i < n && c < 63; i += strlen(copy + i) + 1) argv[c++] = copy + i;
    argv[c] = NULL;
    char path[PATH_MAX];
    Agent *a = calloc(1, sizeof *a);
    int in[2] = { -1, -1 }, out[2] = { -1, -1 }, err[2] = { -1, -1 };
    if (c == 0 || !find(argv[0], path, sizeof path) || !make_room(a) || pipe(in) || pipe(out) || pipe(err)) goto no;
    for (int i = 0; i < 2; i++) { far(in[i]); far(out[i]); far(err[i]); }
    fcntl(in[1], F_SETFL, O_NONBLOCK);
    fcntl(out[0], F_SETFL, O_NONBLOCK);
    fcntl(err[0], F_SETFL, O_NONBLOCK);
#ifdef F_SETNOSIGPIPE
    fcntl(in[1], F_SETNOSIGPIPE, 1);
#endif
    char *env[32];
    int e = 0;
    size_t cap = 16500;
    char *dirs = malloc(cap);
    memcpy(dirs, "PATH=", 6);
    search_path(dirs + 5, cap - 5);
    env[e++] = dirs;
    env[e++] = "TERM=dumb";
    env[e++] = "NO_COLOR=1";
    for (size_t i = 0; i < sizeof kept / sizeof *kept; i++) {
        size_t l = strlen(kept[i]);
        for (char **v = environ; *v; v++) if (strncmp(*v, kept[i], l) == 0 && (*v)[l] == '=') env[e++] = *v;
    }
    env[e] = NULL;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, in[0], 0);
    posix_spawn_file_actions_adddup2(&fa, out[1], 1);
    posix_spawn_file_actions_adddup2(&fa, err[1], 2);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    // Its new name only exists since macOS 26.
    posix_spawn_file_actions_addchdir_np(&fa, a->room);
#pragma clang diagnostic pop
    posix_spawnattr_t at;
    posix_spawnattr_init(&at);
    sigset_t none, all;
    sigemptyset(&none);
    sigfillset(&all);
    posix_spawnattr_setsigmask(&at, &none);
    posix_spawnattr_setsigdefault(&at, &all);
    short how = POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    how |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#endif
    posix_spawnattr_setflags(&at, how);
    int bad = posix_spawn(&a->pid, path, &fa, &at, argv, env);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    free(dirs);
    if (bad) goto no;
    close(in[0]); close(out[1]); close(err[1]);
    a->in = in[1]; a->out = out[0]; a->err = err[0];
    free(copy);
    return (uint64_t)a;
no:
    for (int i = 0; i < 2; i++) { if (in[i] >= 0) close(in[i]); if (out[i] >= 0) close(out[i]); if (err[i] >= 0) close(err[i]); }
    clear_room(a);
    free(copy);
    free(a);
    return 0;
}

/// The empty folder it runs in.
size_t snom_agent_room(uint64_t h, uint8_t *out, size_t cap) {
    Agent *a = (Agent *)h;
    size_t l = strlen(a->room);
    if (l > cap) return 0;
    memcpy(out, a->room, l);
    return l;
}

// Keeps the end of what it prints for people, so that it never fills its pipe and blocks.
static void hear(Agent *a) {
    char b[4096];
    ssize_t n;
    for (int i = 0; i < 64 && a->err >= 0 && (n = read(a->err, b, sizeof b)) >= 0; i++) {
        if (n == 0) { close(a->err); a->err = -1; return; }
        size_t keep = a->log_n + (size_t)n > sizeof a->log ? sizeof a->log - (size_t)n : a->log_n;
        memmove(a->log, a->log + a->log_n - keep, keep);
        memcpy(a->log + keep, b, (size_t)n);
        a->log_n = keep + (size_t)n;
    }
}

/// Bytes read, 0 at the end, -1 when nothing came within `ms`.
int64_t snom_agent_read(uint64_t h, uint8_t *out, size_t cap, uint64_t ms) {
    Agent *a = (Agent *)h;
    struct pollfd p[2] = { { a->out, POLLIN, 0 }, { a->err, POLLIN, 0 } };
    poll(p, 2, (int)ms);
    hear(a);
    ssize_t n = read(a->out, out, cap);
    return n >= 0 ? n : errno == EAGAIN || errno == EINTR ? -1 : 0;
}

/// Bytes taken, -1 when it is not listening, -2 when it is gone.
int64_t snom_agent_write(uint64_t h, const uint8_t *from, size_t n) {
    Agent *a = (Agent *)h;
    struct pollfd p = { a->in, POLLOUT, 0 };
    poll(&p, 1, 50);
    hear(a);
    ssize_t w = write(a->in, from, n);
    return w >= 0 ? w : errno == EAGAIN || errno == EINTR ? -1 : -2;
}

size_t snom_agent_log(uint64_t h, uint8_t *out, size_t cap) {
    Agent *a = (Agent *)h;
    hear(a);
    size_t n = a->log_n < cap ? a->log_n : cap;
    memcpy(out, a->log + a->log_n - n, n);
    return n;
}

// A process and when it began, because a number alone may be given to somebody else's program.
typedef struct { pid_t pid; uint64_t began; } Kin;

static uint64_t began(pid_t pid) {
#ifdef __APPLE__
    struct proc_bsdinfo i;
    if (proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &i, sizeof i) == sizeof i) return i.pbi_start_tvsec * 1000000 + i.pbi_start_tvusec;
#else
    (void)pid;
#endif
    return 0;
}

// Everything below a process, also what moved itself to another group.
static int family(pid_t pid, Kin *out, int n, int cap) {
#ifdef __APPLE__
    pid_t kids[256];
    int got = proc_listchildpids(pid, kids, sizeof kids);
    for (int i = 0; i < got && n < cap; i++) { out[n++] = (Kin){ kids[i], began(kids[i]) }; n = family(kids[i], out, n, cap); }
#else
    (void)pid; (void)out; (void)cap;
#endif
    return n;
}

/// Asks it to end, then makes it. Its folder goes too.
void snom_agent_stop(uint64_t h) {
    Agent *a = (Agent *)h;
    Kin kin[512];
    int code, n = family(a->pid, kin, 0, 512);
    close(a->in);
    for (int i = 0; i < 400 && !a->done; i++) {
        // Closing its input is the polite way. After a moment it is told, and after four seconds it has no choice.
        // That is long enough for a download to be undone, which would otherwise leave half a program behind.
        if (i == 15) kill(-a->pid, SIGTERM);
        hear(a);
        if (waitpid(a->pid, &code, WNOHANG) == a->pid) a->done = true;
        else usleep(10000);
    }
    if (!a->done) n = family(a->pid, kin, n, 512);
    kill(-a->pid, SIGKILL);
    for (int i = 0; i < n; i++) if (kin[i].pid > 1 && kin[i].began && began(kin[i].pid) == kin[i].began) kill(kin[i].pid, SIGKILL);
    if (!a->done) waitpid(a->pid, &code, 0);
    close(a->out);
    if (a->err >= 0) close(a->err);
    clear_room(a);
    free(a);
}
