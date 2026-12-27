// SQLite, the copy that comes with macOS.
#include "embed.h"
#include <sqlite3.h>
#include <stdio.h>

static void fail(Embed *e) {
    snprintf(e->error, sizeof e->error, "%s", sqlite3_errmsg(e->db));
    e->error_at = sqlite3_error_offset(e->db);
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
                    int k = snprintf(number, sizeof number, "%lld", sqlite3_column_int64(s, i));
                    pack_cell(&e->rows, 2, number, (uint32_t)k);
                    break;
                }
                case SQLITE_FLOAT: {
                    // The shortest text that reads back as the same number.
                    double v = sqlite3_column_double(s, i);
                    int k = 0;
                    for (int digits = 15; digits <= 17; digits++) {
                        k = snprintf(number, sizeof number, "%.*g", digits, v);
                        if (strtod(number, NULL) == v) break;
                    }
                    if (!strpbrk(number, ".einEIN")) { strcat(number, ".0"); k += 2; }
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

static void add_shape_facts(sqlite3 *db) {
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
    add_shape_facts(db);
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
