// Runs a database's own programs, like `pg_dump`: directly, never through a shell. What goes in and what
// comes out are files, so the app can say how far it is, and stopping one stops everything it started.
#include <errno.h>
#include <glob.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <zlib.h>
#include "proc.h"

extern char **environ;

#define LOG 65536

typedef struct { pid_t pid; int in, err; bool done; int code; char log[LOG]; size_t log_n; uint64_t said; } Tool;

static char *words_of(const uint8_t *from, size_t n, char **list, int most) {
    char *copy = malloc(n + 1);
    memcpy(copy, from, n);
    copy[n] = 0;
    int c = 0;
    for (size_t i = 0; i < n && c < most - 1; i += strlen(copy + i) + 1) list[c++] = copy + i;
    list[c] = NULL;
    return copy;
}

static size_t add_path(char *all, size_t n, size_t cap, const char *path) {
    char real[PATH_MAX], other[PATH_MAX];
    if (!runs(path) || !realpath(path, real)) return n;
    // The same program often has several names.
    char *copy = strndup(all, n), *rest = copy, *one;
    bool there = false;
    while ((one = strsep(&rest, "\n"))) if (one[0] && realpath(one, other) && strcmp(real, other) == 0) there = true;
    free(copy);
    size_t l = strlen(path);
    if (there || n + l + 1 > cap) return n;
    memcpy(all + n, path, l);
    all[n + l] = '\n';
    return n + l + 1;
}

/// Every copy of a program here, one to a line, the one a terminal would take first. Homebrew and
/// Debian keep some out of the way on purpose, and people keep several versions, so those places are looked in too.
size_t snom_tool_find(const uint8_t *name, size_t n, uint8_t *out, size_t cap) {
    char word[128], list[16384], path[PATH_MAX];
    if (n == 0 || n >= sizeof word || memchr(name, '/', n)) return 0;
    memcpy(word, name, n);
    word[n] = 0;
    // For trying out what happens when a program is missing or old.
    const char *only = getenv("SNOM_TOOLS_ONLY");
    if (only) snprintf(list, sizeof list, "%s", only); else search_path(list, sizeof list);
    size_t got = 0;
    char *rest = list, *dir;
    while ((dir = strsep(&rest, ":"))) { snprintf(path, sizeof path, "%s/%s", dir, word); got = add_path((char *)out, got, cap, path); }
    if (only) return got;
    static const char *more[] = {
#ifdef __APPLE__
        "/opt/homebrew/opt/*/bin", "/usr/local/opt/*/bin", "/usr/local/mysql/bin", "/Applications/Postgres.app/Contents/Versions/*/bin", "/Library/PostgreSQL/*/bin",
        "/Library/Frameworks/Firebird.framework/Versions/*/Resources/bin", "~/.dotnet/tools", "/usr/local/share/dotnet", "/opt/sqlpackage",
#else
        "/usr/lib/postgresql/*/bin", "/usr/pgsql-*/bin", "/usr/lib/postgresql*/bin", "/usr/local/pgsql/bin", "/home/linuxbrew/.linuxbrew/opt/*/bin", "/usr/local/mysql/bin",
        "/opt/firebird/bin", "/usr/lib/firebird/*/bin", "/opt/mssql-tools*/bin", "/opt/cassandra/bin", "~/.dotnet/tools", "/usr/share/dotnet", "/usr/lib/dotnet", "/opt/sqlpackage",
#endif
    };
    for (size_t i = 0; i < sizeof more / sizeof *more; i++) {
        const char *home = getenv("HOME");
        if (more[i][0] == '~') snprintf(path, sizeof path, "%s%s/%s", home ? home : "", more[i] + 1, word);
        else snprintf(path, sizeof path, "%s/%s", more[i], word);
        glob_t g;
        if (glob(path, 0, NULL, &g) == 0) for (size_t k = 0; k < g.gl_pathc; k++) got = add_path((char *)out, got, cap, g.gl_pathv[k]);
        globfree(&g);
    }
    return got;
}

/// Where programs come from here: 1 Homebrew, 2 apt, 3 dnf, 4 pacman, 5 zypper, 0 none that is known.
uint64_t snom_tool_packs(void) {
#ifdef __APPLE__
    return 1;
#else
    static const char *each[] = { "/usr/bin/apt", "/usr/bin/dnf", "/usr/bin/pacman", "/usr/bin/zypper" };
    for (uint64_t i = 0; i < 4; i++) if (runs(each[i])) return i + 2;
    return 0;
#endif
}

/// Starts a program. `words` are its name and arguments, `env` is `KEY=value`, each ended by a zero byte.
/// It reads `in` and writes `out`, or nothing and the log when they are empty. `out` must not exist yet.
uint64_t snom_tool_start(const uint8_t *words, size_t words_n, const uint8_t *env, size_t env_n, const uint8_t *cwd, size_t cwd_n, const uint8_t *in, size_t in_n, const uint8_t *out, size_t out_n) {
    char *argv[8192], *vars[128];
    char where[PATH_MAX], from[PATH_MAX], to[PATH_MAX];
    if (cwd_n >= PATH_MAX || in_n >= PATH_MAX || out_n >= PATH_MAX) return 0;
    memcpy(where, cwd, cwd_n); where[cwd_n] = 0;
    memcpy(from, in, in_n); from[in_n] = 0;
    memcpy(to, out, out_n); to[out_n] = 0;
    char *a = words_of(words, words_n, argv, 8192), *b = words_of(env, env_n, vars, 100);
    Tool *t = calloc(1, sizeof *t);
    int e[2] = { -1, -1 }, fin = -1, fout = -1;
    t->in = -1;
    if (!argv[0] || argv[0][0] != '/' || pipe(e)) goto no;
    fcntl(e[0], F_SETFD, FD_CLOEXEC); fcntl(e[1], F_SETFD, FD_CLOEXEC);
    fcntl(e[0], F_SETFL, O_NONBLOCK);
    fin = open(from[0] ? from : "/dev/null", O_RDONLY | O_CLOEXEC);
    if (fin < 0) goto no;
    if (to[0]) { fout = open(to, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600); if (fout < 0) goto no; }
    int k = 0;
    while (vars[k]) k++;
    char dirs[16500] = "PATH=";
    search_path(dirs + 5, sizeof dirs - 5);
    vars[k++] = dirs;
    // Nothing else this app was started with goes along: a stray PGOPTIONS or MYSQL_HOST would change what happens.
    static const char *kept[] = { "HOME", "USER", "LOGNAME", "TMPDIR", "LANG", "LC_ALL", "LC_CTYPE", "DOTNET_ROOT" };
    for (size_t i = 0; i < sizeof kept / sizeof *kept; i++) {
        size_t l = strlen(kept[i]);
        for (char **v = environ; *v; v++) if (strncmp(*v, kept[i], l) == 0 && (*v)[l] == '=') vars[k++] = *v;
    }
    vars[k] = NULL;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fin, 0);
    posix_spawn_file_actions_adddup2(&fa, fout >= 0 ? fout : e[1], 1);
    posix_spawn_file_actions_adddup2(&fa, e[1], 2);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    posix_spawn_file_actions_addchdir_np(&fa, where);
#pragma clang diagnostic pop
    posix_spawnattr_t at;
    posix_spawnattr_init(&at);
    sigset_t none, all;
    sigemptyset(&none);
    sigfillset(&all);
    posix_spawnattr_setsigmask(&at, &none);
    posix_spawnattr_setsigdefault(&at, &all);
    // A session of its own has no terminal, so a tool that wants to ask for a password fails instead of waiting.
    short how = POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
    only_those(&fa, &how);
    posix_spawnattr_setflags(&at, how);
    int bad = posix_spawn(&t->pid, argv[0], &fa, &at, argv, vars);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    if (bad) { errno = bad; goto no; }
    close(e[1]);
    if (fout >= 0) close(fout);
    t->err = e[0];
    // Its input is one open file for both, so where it has read to can be seen from here.
    if (from[0]) t->in = fin; else close(fin);
    free(a); free(b);
    return (uint64_t)t;
no:
    if (e[0] >= 0) { close(e[0]); close(e[1]); }
    if (fin >= 0) close(fin);
    if (fout >= 0) { close(fout); unlink(to); }
    free(a); free(b); free(t);
    return 0;
}

static void hear(Tool *t) {
    char b[4096];
    ssize_t n;
    for (int i = 0; i < 256 && t->err >= 0 && (n = read(t->err, b, sizeof b)) >= 0; i++) {
        if (n == 0) { close(t->err); t->err = -1; return; }
        size_t keep = t->log_n + (size_t)n > LOG ? LOG - (size_t)n : t->log_n;
        memmove(t->log, t->log + t->log_n - keep, keep);
        memcpy(t->log + keep, b, (size_t)n);
        t->log_n = keep + (size_t)n;
        t->said += (uint64_t)n;
    }
}

/// 0 while it runs. Then 256 and the code it ended with, or 512 and the signal that ended it.
uint64_t snom_tool_poll(uint64_t h) {
    Tool *t = (Tool *)h;
    hear(t);
    if (!t->done) {
        int code;
        if (waitpid(t->pid, &code, WNOHANG) != t->pid) return 0;
        t->done = true;
        t->code = WIFEXITED(code) ? 256 + WEXITSTATUS(code) : 512 + WTERMSIG(code);
        hear(t);
    }
    return (uint64_t)t->code;
}

/// How many bytes of its input it has read.
uint64_t snom_tool_at(uint64_t h) {
    Tool *t = (Tool *)h;
    off_t at = t->in >= 0 ? lseek(t->in, 0, SEEK_CUR) : 0;
    return at > 0 ? (uint64_t)at : 0;
}

/// How many bytes it has said in all.
uint64_t snom_tool_said(uint64_t h) { return ((Tool *)h)->said; }

/// The end of what it said.
size_t snom_tool_log(uint64_t h, uint8_t *out, size_t cap) {
    Tool *t = (Tool *)h;
    size_t n = t->log_n < cap ? t->log_n : cap;
    memcpy(out, t->log + t->log_n - n, n);
    return n;
}

/// Asks it to end if it still runs, then makes it, and forgets it.
void snom_tool_end(uint64_t h) {
    Tool *t = (Tool *)h;
    if (!t->done) {
        Kin kin[512];
        int code, n = family(t->pid, kin, 0, 512);
        kill(-t->pid, SIGTERM);
        // A tool may still tell the server to give up, which takes a moment.
        for (int i = 0; i < 300 && !t->done; i++) { hear(t); if (waitpid(t->pid, &code, WNOHANG) == t->pid) t->done = true; else usleep(10000); }
        if (!t->done) n = family(t->pid, kin, n, 512);
        kill(-t->pid, SIGKILL);
        for (int i = 0; i < n; i++) if (kin[i].pid > 1 && kin[i].began && began(kin[i].pid) == kin[i].began) kill(kin[i].pid, SIGKILL);
        if (!t->done) waitpid(t->pid, &code, 0);
    }
    if (t->err >= 0) close(t->err);
    if (t->in >= 0) close(t->in);
    free(t);
}

/// The first bytes of a file, unpacked when it is packed with gzip. The first byte out says which.
size_t snom_tool_peek(const uint8_t *path, size_t n, uint8_t *out, size_t cap) {
    char p[PATH_MAX];
    if (n >= sizeof p || cap < 2) return 0;
    memcpy(p, path, n);
    p[n] = 0;
    int fd = open(p, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    struct stat s;
    if (fd < 0) return 0;
    if (fstat(fd, &s) || !S_ISREG(s.st_mode)) { close(fd); return 0; }
    gzFile z = gzdopen(fd, "rb");
    if (!z) { close(fd); return 0; }
    int got = gzread(z, out + 1, (unsigned)(cap - 1));
    out[0] = gzdirect(z) ? 0 : 1;
    gzclose(z);
    return got > 0 ? (size_t)got + 1 : 0;
}

// ---- A private folder for the files that hold passwords

static bool ours(const char *path) { const char *name = strrchr(path, '/'); return name && strncmp(name, "/snom-copy-", 11) == 0; }

static size_t temp_dir(char *out, size_t cap) {
#ifdef __APPLE__
    size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, out, cap);
    if (n > 0 && n <= cap) return n - 1;
#else
    // Its own folder of this person, in memory. Without one, the folder that is made in /tmp is just as closed.
    const char *run = getenv("XDG_RUNTIME_DIR");
    if (run && run[0] == '/' && access(run, W_OK) == 0 && strlen(run) + 2 < cap) return (size_t)snprintf(out, cap, "%s/", run);
#endif
    return (size_t)snprintf(out, cap, "/tmp/");
}

/// Removes a private folder. Links in it are removed, not followed.
void snom_tool_clear(const uint8_t *path, size_t n) {
    char p[PATH_MAX];
    if (n == 0 || n >= sizeof p) return;
    memcpy(p, path, n);
    p[n] = 0;
    if (ours(p)) nftw(p, drop, 16, FTW_DEPTH | FTW_PHYS);
}

/// Makes a folder that only this person can look into, and clears away those that a crash left behind.
size_t snom_tool_room(uint8_t *out, size_t cap) {
    char p[PATH_MAX], all[PATH_MAX];
    size_t n = temp_dir(p, sizeof p - 64);
    snprintf(all, sizeof all, "%ssnom-copy-*", p);
    glob_t g;
    if (glob(all, 0, NULL, &g) == 0) for (size_t i = 0; i < g.gl_pathc; i++) {
        int pid = atoi(strrchr(g.gl_pathv[i], '/') + 11);
        struct stat s;
        if (pid > 1 && kill(pid, 0) != 0 && errno == ESRCH && lstat(g.gl_pathv[i], &s) == 0 && S_ISDIR(s.st_mode) && s.st_uid == getuid()) nftw(g.gl_pathv[i], drop, 16, FTW_DEPTH | FTW_PHYS);
    }
    globfree(&g);
    snprintf(p + n, sizeof p - n, "snom-copy-%d-XXXXXX", getpid());
    if (!mkdtemp(p)) return 0;
    n = strlen(p);
    if (n > cap) return 0;
    memcpy(out, p, n);
    return n;
}
