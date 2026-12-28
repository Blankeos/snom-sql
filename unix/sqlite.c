// SQLite, the copy that comes with macOS.
#include "embed.h"
#include <sqlite3.h>
#include <stdio.h>

// Newer than some systems: 3.38.
extern int sqlite3_error_offset(sqlite3 *db) __attribute__((weak));

static void fail(Embed *e) {
    snprintf(e->error, sizeof e->error, "%s", sqlite3_errmsg(e->db));
    e->error_at = sqlite3_error_offset ? sqlite3_error_offset(e->db) : -1;
}

// Digits of `n`, written so that they end at `end`. Gives where they begin.
static char *digits(uint64_t n, char *end) {
    do { *--end = (char)('0' + n % 10); n /= 10; } while (n);
    return end;
}

// The shortest text that reads back as the same number, always with a point or an exponent.
static int put_double(double v, char *out, size_t cap) {
    // Most have a few decimals. A whole number below 2^53 divided by a power of ten this small is rounded once, so when
    // that gives `v`, the decimal text does too.
    static const double tens[] = { 1, 10, 100, 1000, 10000 };
    for (int d = 0; d < 5 && v != 0; d++) {
        double k = v * tens[d];
        if (!(k > -1e15 && k < 1e15)) break;
        int64_t whole = (int64_t)(k < 0 ? k - 0.5 : k + 0.5);
        if (whole == 0 || (double)whole / tens[d] != v) continue;
        char text[40], *end = text + sizeof text, *at;
        uint64_t n = whole < 0 ? (uint64_t)-whole : (uint64_t)whole, ten = (uint64_t)tens[d];
        if (d == 0) { *--end = '0'; *--end = '.'; at = digits(n, end); end = text + sizeof text; } else {
            at = digits(n % ten + ten, end);
            *at = '.';
            at = digits(n / ten, at);
        }
        if (whole < 0) *--at = '-';
        memcpy(out, at, (size_t)(end - at));
        return (int)(end - at);
    }
    int k = 0;
    for (int n = 15; n <= 17; n++) {
        k = snprintf(out, cap, "%.*g", n, v);
        if (strtod(out, NULL) == v) break;
    }
    if (!strpbrk(out, ".einEIN")) { strcat(out, ".0"); k += 2; }
    return k;
}

static int batch(Embed *e) {
    sqlite3_stmt *s = e->stmt;
    int n = sqlite3_column_count(s);
    while (true) {
        int rc = sqlite3_step(s);
        if (rc == SQLITE_DONE) {
            e->changes = sqlite3_stmt_readonly(s) ? 0 : (uint64_t)sqlite3_changes64(e->db);
            return 2;
        }
        if (rc != SQLITE_ROW) { fail(e); return 3; }
        if (e->limit && e->given == e->limit) { e->more = true; return 2; }
        e->given++;
        for (int i = 0; i < n; i++) {
            char number[40];
            switch (sqlite3_column_type(s, i)) {
                case SQLITE_NULL: pack_cell(&e->rows, 0, NULL, 0); break;
                case SQLITE_INTEGER: {
                    int64_t v = sqlite3_column_int64(s, i);
                    char *end = number + sizeof number, *at = digits(v < 0 ? 0 - (uint64_t)v : (uint64_t)v, end);
                    if (v < 0) *--at = '-';
                    pack_cell(&e->rows, 2, at, (uint32_t)(end - at));
                    break;
                }
                case SQLITE_FLOAT: {
                    int k = put_double(sqlite3_column_double(s, i), number, sizeof number);
                    pack_cell(&e->rows, 2, number, (uint32_t)k);
                    break;
                }
                case SQLITE_BLOB: pack_cell(&e->rows, 6, sqlite3_column_blob(s, i), (uint32_t)sqlite3_column_bytes(s, i)); break;
                default: {
                    const void *t = sqlite3_column_text(s, i);
                    pack_cell(&e->rows, 1, t, (uint32_t)sqlite3_column_bytes(s, i));
                }
            }
        }
        if (e->rows.len > BATCH_BYTES) return 1;
    }
}

static void interrupt(Embed *e) { sqlite3_interrupt(e->db); }

// ---- GeoPackage
// Files from map programs keep an index of their shapes up to date with triggers, and those call functions that every
// program has to bring itself. Without them no row of such a table could be added or its shape changed.

typedef struct { const uint8_t *at; size_t n; bool bad; double box[4]; bool any; } Shape;

static uint32_t shape_u32(Shape *s, bool little) {
    if (s->n < 4) { s->bad = true; return 0; }
    uint32_t x = little ? (uint32_t)s->at[0] | (uint32_t)s->at[1] << 8 | (uint32_t)s->at[2] << 16 | (uint32_t)s->at[3] << 24
                        : (uint32_t)s->at[3] | (uint32_t)s->at[2] << 8 | (uint32_t)s->at[1] << 16 | (uint32_t)s->at[0] << 24;
    s->at += 4; s->n -= 4;
    return x;
}

static double shape_f64(Shape *s, bool little) {
    if (s->n < 8) { s->bad = true; return 0; }
    uint64_t x = 0;
    for (int i = 0; i < 8; i++) x |= (uint64_t)s->at[little ? i : 7 - i] << (8 * i);
    s->at += 8; s->n -= 8;
    double d;
    memcpy(&d, &x, 8);
    return d;
}

static void shape_points(Shape *s, bool little, uint32_t n, uint32_t wide) {
    if (n > s->n / (wide * 8)) { s->bad = true; return; }
    for (uint32_t i = 0; i < n; i++) {
        double p[4];
        for (uint32_t k = 0; k < wide; k++) p[k] = shape_f64(s, little);
        if (p[0] != p[0] || p[1] != p[1]) continue; // an empty point
        if (!s->any || p[0] < s->box[0]) s->box[0] = p[0];
        if (!s->any || p[0] > s->box[1]) s->box[1] = p[0];
        if (!s->any || p[1] < s->box[2]) s->box[2] = p[1];
        if (!s->any || p[1] > s->box[3]) s->box[3] = p[1];
        s->any = true;
    }
}

static void shape_walk(Shape *s, int deep) {
    if (s->n < 5 || deep > 24) { s->bad = true; return; }
    bool little = s->at[0] == 1;
    s->at++; s->n--;
    uint32_t type = shape_u32(s, little), kind = type % 1000, more = type / 1000;
    uint32_t wide = more == 0 ? 2 : more == 3 ? 4 : 3;
    if (more > 3) { s->bad = true; return; }
    if (kind == 1) { shape_points(s, little, 1, wide); return; }
    uint32_t n = shape_u32(s, little);
    if (kind == 2 || kind == 8) { shape_points(s, little, n, wide); return; }
    if (kind != 3 && kind != 17 && !(kind >= 4 && kind <= 16)) { s->bad = true; return; }
    for (uint32_t i = 0; i < n && !s->bad; i++) {
        if (kind == 3 || kind == 17) shape_points(s, little, shape_u32(s, little), wide); else shape_walk(s, deep + 1);
    }
}

// The box around a GeoPackage shape, from its head when it is there. False when it is no such shape.
static bool shape_box(const uint8_t *b, size_t n, Shape *s) {
    memset(s, 0, sizeof *s);
    if (!b || n < 8 || b[0] != 'G' || b[1] != 'P') return false;
    static const int heads[] = { 0, 32, 48, 48, 64 };
    int form = b[3] >> 1 & 7;
    if (form > 4 || n < 8 + (size_t)heads[form]) return false;
    s->at = b + 8; s->n = n - 8;
    if (form > 0 && !(b[3] & 0x10)) {
        for (int i = 0; i < 4; i++) s->box[i] = shape_f64(s, b[3] & 1);
        s->any = s->box[0] == s->box[0];
        return true;
    }
    s->at += heads[form]; s->n -= (size_t)heads[form];
    shape_walk(s, 0);
    return !s->bad;
}

static void shape_fact(sqlite3_context *c, int n, sqlite3_value **v) {
    (void)n;
    int which = (int)(intptr_t)sqlite3_user_data(c);
    if (sqlite3_value_type(v[0]) != SQLITE_BLOB) return; // NULL
    Shape s;
    if (!shape_box(sqlite3_value_blob(v[0]), (size_t)sqlite3_value_bytes(v[0]), &s)) return;
    if (which == 4) sqlite3_result_int(c, !s.any); else if (s.any) sqlite3_result_double(c, s.box[which]);
}

// SpatiaLite keeps its shapes in a form of its own, with the box in the head, and has two such functions.

static bool lite_shape(sqlite3_value *v, Shape *s, int32_t *srid, int32_t *type) {
    const uint8_t *b = sqlite3_value_type(v) == SQLITE_BLOB ? sqlite3_value_blob(v) : NULL;
    size_t n = b ? (size_t)sqlite3_value_bytes(v) : 0;
    if (n < 45 || b[0] != 0 || b[1] > 1 || b[38] != 0x7C || b[n - 1] != 0xFE) return false;
    memset(s, 0, sizeof *s);
    s->at = b + 2; s->n = n - 2;
    bool little = b[1] == 1;
    *srid = (int32_t)shape_u32(s, little);
    s->box[0] = shape_f64(s, little); s->box[2] = shape_f64(s, little); s->box[1] = shape_f64(s, little); s->box[3] = shape_f64(s, little);
    s->at++; s->n--;
    *type = (int32_t)shape_u32(s, little) % 1000000; // those above are the same kinds, with their points squeezed
    return s->box[0] == s->box[0];
}

// GeometryConstraints(shape, type, srid): 1 when the shape may go into such a column.
static void shape_fits(sqlite3_context *c, int n, sqlite3_value **v) {
    (void)n;
    Shape s;
    int32_t srid, type, want = sqlite3_value_int(v[1]);
    if (sqlite3_value_type(v[0]) == SQLITE_NULL) sqlite3_result_int(c, 1);
    else if (!lite_shape(v[0], &s, &srid, &type)) sqlite3_result_int(c, -1);
    else sqlite3_result_int(c, srid == sqlite3_value_int(v[2]) && (type == want || (want % 1000 == 0 && type / 1000 == want / 1000)));
}

// RTreeAlign(index, row, shape): puts the shape's box into the index.
static void shape_align(sqlite3_context *c, int n, sqlite3_value **v) {
    (void)n;
    Shape s;
    int32_t srid, type;
    const char *table = (const char *)sqlite3_value_text(v[0]);
    if (!table || sqlite3_value_type(v[1]) != SQLITE_INTEGER || !lite_shape(v[2], &s, &srid, &type)) { sqlite3_result_int(c, sqlite3_value_type(v[2]) == SQLITE_NULL ? 1 : -1); return; }
    sqlite3 *db = sqlite3_context_db_handle(c);
    char *sql = sqlite3_mprintf("INSERT INTO \"%w\" (pkid, xmin, xmax, ymin, ymax) VALUES (?, ?, ?, ?, ?)", table);
    sqlite3_stmt *st = NULL;
    int rc = sql ? sqlite3_prepare_v2(db, sql, -1, &st, NULL) : SQLITE_NOMEM;
    sqlite3_free(sql);
    if (rc == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, sqlite3_value_int64(v[1]));
        for (int i = 0; i < 4; i++) sqlite3_bind_double(st, i + 2, s.box[i]);
        rc = sqlite3_step(st);
    }
    if (sqlite3_finalize(st) != SQLITE_OK || rc != SQLITE_DONE) sqlite3_result_error(c, "The index of the shapes could not be kept up to date", -1); else sqlite3_result_int(c, 1);
}

// unhex(text), for SQLite before 3.41, which has none. NULL when it is not hex.
static void unhex(sqlite3_context *c, int n, sqlite3_value **v) {
    (void)n;
    const uint8_t *s = sqlite3_value_text(v[0]);
    int len = sqlite3_value_bytes(v[0]);
    if (!s || len % 2) return;
    uint8_t *to = sqlite3_malloc(len / 2 + 1);
    if (!to) { sqlite3_result_error_nomem(c); return; }
    for (int i = 0; i < len; i++) {
        uint8_t low = s[i] | 32;
        int half = s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : low >= 'a' && low <= 'f' ? low - 'a' + 10 : -1;
        if (half < 0) { sqlite3_free(to); return; }
        to[i / 2] = i % 2 ? to[i / 2] | half : half << 4;
    }
    sqlite3_result_blob(c, to, len / 2, sqlite3_free);
}

static void add_functions(sqlite3 *db) {
    sqlite3_create_function_v2(db, "GeometryConstraints", 3, SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_INNOCUOUS, NULL, shape_fits, NULL, NULL, NULL);
    sqlite3_create_function_v2(db, "RTreeAlign", 3, SQLITE_UTF8, NULL, shape_align, NULL, NULL, NULL);
    if (sqlite3_libversion_number() < 3041000) sqlite3_create_function_v2(db, "unhex", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_INNOCUOUS, NULL, unhex, NULL, NULL, NULL);
    static const char *names[] = { "ST_MinX", "ST_MaxX", "ST_MinY", "ST_MaxY", "ST_IsEmpty" };
    for (intptr_t i = 0; i < 5; i++) sqlite3_create_function_v2(db, names[i], 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC | SQLITE_INNOCUOUS, (void *)i, shape_fact, NULL, NULL, NULL);
}

/// Opens a file. `how` 1 only reads, 2 makes the file when it is missing. 0 and a reason when it fails.
uint64_t snom_lite_open(const uint8_t *path, size_t n, uint64_t how, uint8_t *why, size_t cap) {
    char name[4096];
    snprintf(name, sizeof name, "%.*s", (int)n, path);
    sqlite3 *db = NULL;
    int flags = how == 1 ? SQLITE_OPEN_READONLY : how == 2 ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : SQLITE_OPEN_READWRITE;
    int rc = sqlite3_open_v2(name, &db, flags | SQLITE_OPEN_FULLMUTEX, NULL);
    // Opening alone does not read the file. This does.
    if (rc == SQLITE_OK) rc = sqlite3_exec(db, "PRAGMA schema_version; PRAGMA foreign_keys = ON", NULL, NULL, NULL);
    if (rc != SQLITE_OK) {
        snprintf((char *)why, cap, "%s", db ? sqlite3_errmsg(db) : "out of memory");
        sqlite3_close(db);
        return 0;
    }
    sqlite3_busy_timeout(db, 4000);
    add_functions(db);
    Embed *e = calloc(1, sizeof *e);
    e->db = db;
    e->batch = batch;
    e->interrupt = interrupt;
    pthread_mutex_init(&e->lock, NULL);
    pthread_cond_init(&e->done, NULL);
    return (uint64_t)e;
}

void snom_lite_end(uint64_t h) {
    Embed *e = (Embed *)h;
    sqlite3_finalize(e->stmt);
    e->stmt = NULL;
}

/// Reads one statement. 1 when it can run.
uint64_t snom_lite_prepare(uint64_t h, const uint8_t *sql, size_t n, uint64_t limit) {
    Embed *e = (Embed *)h;
    snom_lite_end(h);
    e->error[0] = 0;
    e->error_at = -1;
    e->limit = limit;
    e->given = e->changes = 0;
    e->more = false;
    e->heads.len = e->rows.len = 0;
    e->width = 0;
    sqlite3_stmt *s = NULL;
    if (sqlite3_prepare_v2(e->db, (const char *)sql, (int)n, &s, NULL) != SQLITE_OK) { fail(e); return 0; }
    if (!s) return 2; // only a comment
    e->stmt = s;
    e->width = (uint64_t)sqlite3_column_count(s);
    for (int i = 0; i < (int)e->width; i++) {
        const char *name = sqlite3_column_name(s, i), *type = sqlite3_column_decltype(s, i);
        if (!name) name = "";
        if (!type) type = "";
        pack_put(&e->heads, name, strlen(name) + 1);
        pack_put(&e->heads, type, strlen(type) + 1);
    }
    return 1;
}

void snom_lite_bind(uint64_t h, uint64_t at, uint64_t null, const uint8_t *text, size_t n) {
    Embed *e = (Embed *)h;
    if (null) sqlite3_bind_null(e->stmt, (int)at);
    else sqlite3_bind_text(e->stmt, (int)at, n ? (const char *)text : "", (int)n, SQLITE_TRANSIENT);
}

void snom_lite_close(uint64_t h) {
    Embed *e = (Embed *)h;
    snom_lite_end(h);
    sqlite3_close_v2(e->db);
    pthread_mutex_destroy(&e->lock);
    pthread_cond_destroy(&e->done);
    free(e->rows.at);
    free(e->heads.at);
    free(e);
}
