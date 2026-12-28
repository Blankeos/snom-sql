// DuckDB, from a libduckdb found here when it is first needed. Values are read straight from its
// vectors and written as text, so nothing depends on how a query casts them.
#include "embed.h"
#include <dlfcn.h>
#include <inttypes.h>
#include <stdio.h>

// Only what is used here, as duckdb.h declares it. The layouts are part of its stable C interface.
typedef struct { uint64_t old[3]; void *old_columns, *old_error, *inside; } Result;
typedef void *Ptr;
enum { T_BOOL = 1, T_I8, T_I16, T_I32, T_I64, T_U8, T_U16, T_U32, T_U64, T_FLOAT, T_DOUBLE, T_STAMP, T_DATE, T_TIME, T_INTERVAL, T_I128, T_TEXT, T_BLOB, T_DECIMAL,
       T_STAMP_S, T_STAMP_MS, T_STAMP_NS, T_ENUM, T_LIST, T_STRUCT, T_MAP, T_UUID, T_UNION, T_BIT, T_TIME_TZ, T_STAMP_TZ, T_U128, T_ARRAY, T_NULL = 36, T_TIME_NS = 39, T_SHAPE = 40 };

#define CALLS(X) \
    X(const char *, library_version, (void)) X(int, create_config, (Ptr *)) X(int, set_config, (Ptr, const char *, const char *)) X(void, destroy_config, (Ptr *)) \
    X(int, open_ext, (const char *, Ptr *, Ptr, char **)) X(void, close, (Ptr *)) X(int, connect, (Ptr, Ptr *)) X(void, disconnect, (Ptr *)) X(void, interrupt, (Ptr)) X(void, free, (void *)) \
    X(int, prepare, (Ptr, const char *, Ptr *)) X(const char *, prepare_error, (Ptr)) X(void, destroy_prepare, (Ptr *)) X(int, bind_varchar_length, (Ptr, uint64_t, const char *, uint64_t)) X(int, bind_null, (Ptr, uint64_t)) \
    X(int, execute_prepared_streaming, (Ptr, Result *)) X(int, result_return_type, (Result)) X(const char *, result_error, (Result *)) X(void, destroy_result, (Result *)) X(uint64_t, rows_changed, (Result *)) \
    X(uint64_t, column_count, (Result *)) X(const char *, column_name, (Result *, uint64_t)) X(Ptr, column_logical_type, (Result *, uint64_t)) X(Ptr, fetch_chunk, (Result)) \
    X(uint64_t, data_chunk_get_size, (Ptr)) X(Ptr, data_chunk_get_vector, (Ptr, uint64_t)) X(void, destroy_data_chunk, (Ptr *)) \
    X(Ptr, vector_get_column_type, (Ptr)) X(void *, vector_get_data, (Ptr)) X(uint64_t *, vector_get_validity, (Ptr)) X(Ptr, list_vector_get_child, (Ptr)) X(Ptr, struct_vector_get_child, (Ptr, uint64_t)) X(Ptr, array_vector_get_child, (Ptr)) \
    X(int, get_type_id, (Ptr)) X(uint8_t, decimal_width, (Ptr)) X(uint8_t, decimal_scale, (Ptr)) X(int, decimal_internal_type, (Ptr)) X(int, enum_internal_type, (Ptr)) X(char *, enum_dictionary_value, (Ptr, uint64_t)) \
    X(Ptr, list_type_child_type, (Ptr)) X(Ptr, array_type_child_type, (Ptr)) X(uint64_t, array_type_array_size, (Ptr)) X(Ptr, map_type_key_type, (Ptr)) X(Ptr, map_type_value_type, (Ptr)) \
    X(uint64_t, struct_type_child_count, (Ptr)) X(char *, struct_type_child_name, (Ptr, uint64_t)) X(Ptr, struct_type_child_type, (Ptr, uint64_t)) X(void, destroy_logical_type, (Ptr *))

#define DECLARE(ret, name, args) ret (*name) args;
static struct { bool ready; char *(*crs)(Ptr); CALLS(DECLARE) } dk; // crs: from DuckDB 1.5.6 on

typedef struct { Result result; bool live; Ptr chunk; uint64_t row, size; Ptr *types; } Work;

/// 0 when it is there, 1 when no library was found, 2 when it is too old.
static int load_duck(void) {
    if (dk.ready) return 0;
    const char *home = getenv("HOME"), *own = getenv("SNOM_DUCKDB");
    char mine[1100];
#ifdef __APPLE__
    snprintf(mine, sizeof mine, "%s/Library/Application Support/snom-sql/libduckdb.dylib", home ? home : "");
    const char *places[] = { own ? own : "", "@executable_path/../Frameworks/libduckdb.dylib", mine, "/opt/homebrew/lib/libduckdb.dylib", "/usr/local/lib/libduckdb.dylib", "libduckdb.so" };
#else
    // The last one is looked for beside the app and wherever the system keeps libraries.
    snprintf(mine, sizeof mine, "%s/.local/share/snom-sql/libduckdb.so", home ? home : "");
    const char *places[] = { own ? own : "", mine, "/usr/local/lib/libduckdb.so", "/home/linuxbrew/.linuxbrew/lib/libduckdb.so", "libduckdb.so" };
#endif
    void *lib = NULL;
    for (size_t i = 0; i < sizeof places / sizeof *places && !lib; i++) if (*places[i]) lib = dlopen(places[i], RTLD_NOW | RTLD_LOCAL);
    if (!lib) return 1;
#define FIND(ret, name, args) *(void **)&dk.name = dlsym(lib, "duckdb_" #name); if (!dk.name) return 2;
    CALLS(FIND)
    *(void **)&dk.crs = dlsym(lib, "duckdb_geometry_type_get_crs");
    dk.ready = true;
    return 0;
}

static void put(Pack *p, const char *s) { pack_put(p, s, strlen(s)); }

static void put_json_text(Pack *p, const char *s, size_t n) {
    put(p, "\"");
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        char hex[8];
        if (c == '"' || c == '\\') { char two[2] = { '\\', (char)c }; pack_put(p, two, 2); }
        else if (c == '\n') put(p, "\\n");
        else if (c < 32) { snprintf(hex, sizeof hex, "\\u%04x", c); put(p, hex); }
        else pack_put(p, &s[i], 1);
    }
    put(p, "\"");
}

static void put_whole(Pack *p, unsigned __int128 v, bool minus, int scale) {
    char digits[64];
    int at = sizeof digits;
    int n = 0;
    do {
        if (scale && n == scale) digits[--at] = '.';
        digits[--at] = (char)('0' + (int)(v % 10));
        v /= 10;
        n++;
    } while (v || n <= scale);
    if (minus) digits[--at] = '-';
    pack_put(p, digits + at, sizeof digits - (size_t)at);
}

static void put_signed(Pack *p, __int128 v, int scale) { put_whole(p, v < 0 ? (unsigned __int128)0 - (unsigned __int128)v : (unsigned __int128)v, v < 0, scale); }

static void put_double(Pack *p, double v, int least, int most) {
    char s[40];
    if (v != v) { put(p, "nan"); return; }
    for (int d = least; d <= most; d++) {
        snprintf(s, sizeof s, "%.*g", d, v);
        if (most == 9 ? strtof(s, NULL) == (float)v : strtod(s, NULL) == v) break;
    }
    if (!strpbrk(s, ".einf")) strcat(s, ".0");
    put(p, s);
}

static int64_t floor_div(int64_t a, int64_t b) { int64_t q = a / b; return a % b < 0 ? q - 1 : q; }

static void put_date(Pack *p, int64_t days) {
    // Days since 1970 to a calendar date, for any year.
    int64_t z = days + 719468, era = floor_div(z, 146097), doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    int64_t d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9, y = yoe + era * 400 + (m <= 2);
    char s[48];
    if (y > 0) snprintf(s, sizeof s, "%04" PRId64 "-%02" PRId64 "-%02" PRId64, y, m, d);
    else snprintf(s, sizeof s, "%04" PRId64 "-%02" PRId64 "-%02" PRId64 " (BC)", 1 - y, m, d);
    put(p, s);
}

static void put_clock(Pack *p, int64_t ns) {
    char s[40];
    int64_t sec = ns / 1000000000, rest = ns % 1000000000;
    int n = snprintf(s, sizeof s, "%02" PRId64 ":%02" PRId64 ":%02" PRId64, sec / 3600, sec / 60 % 60, sec % 60);
    if (rest) {
        n += snprintf(s + n, sizeof s - (size_t)n, ".%09" PRId64, rest);
        while (s[n - 1] == '0') s[--n] = 0;
    }
    put(p, s);
}

static void put_stamp(Pack *p, int64_t v, int64_t per_second) {
    if (v == INT64_MAX || v == -INT64_MAX) { put(p, v > 0 ? "infinity" : "-infinity"); return; }
    int64_t per_day = per_second * 86400, day = floor_div(v, per_day);
    put_date(p, day);
    put(p, " ");
    put_clock(p, (v - day * per_day) * (1000000000 / per_second));
}

static void put_interval(Pack *p, const uint8_t *at) {
    int32_t months, days;
    int64_t us;
    memcpy(&months, at, 4); memcpy(&days, at + 4, 4); memcpy(&us, at + 8, 8);
    char s[96];
    int n = 0;
    if (months / 12) n += snprintf(s + n, sizeof s - (size_t)n, "%d year%s ", months / 12, months / 12 == 1 ? "" : "s");
    if (months % 12) n += snprintf(s + n, sizeof s - (size_t)n, "%d month%s ", months % 12, months % 12 == 1 ? "" : "s");
    if (days) n += snprintf(s + n, sizeof s - (size_t)n, "%d day%s ", days, days == 1 ? "" : "s");
    if (us || !n) { pack_put(p, s, (size_t)n); if (us < 0) { put(p, "-"); us = -us; } put_clock(p, us * 1000); }
    else pack_put(p, s, (size_t)n - 1);
}

static bool is_there(Ptr v, uint64_t row) { uint64_t *m = dk.vector_get_validity(v); return !m || (m[row / 64] >> (row % 64)) & 1; }

/// Writes one value. Inside lists and structs it is JSON, so texts get quotes there. Gives the cell's kind.
static uint8_t put_value(Pack *p, Ptr v, Ptr type, uint64_t row, bool json) {
    if (!is_there(v, row)) { if (json) put(p, "null"); return 0; }
    int t = dk.get_type_id(type);
    const uint8_t *data = dk.vector_get_data(v);
    #define AT(T) (((const T *)data)[row])
    switch (t) {
        case T_BOOL: put(p, AT(uint8_t) ? "true" : "false"); return 3;
        case T_I8: put_signed(p, AT(int8_t), 0); return 2;
        case T_I16: put_signed(p, AT(int16_t), 0); return 2;
        case T_I32: put_signed(p, AT(int32_t), 0); return 2;
        case T_I64: put_signed(p, AT(int64_t), 0); return 2;
        case T_U8: put_signed(p, AT(uint8_t), 0); return 2;
        case T_U16: put_signed(p, AT(uint16_t), 0); return 2;
        case T_U32: put_signed(p, AT(uint32_t), 0); return 2;
        case T_U64: put_signed(p, AT(uint64_t), 0); return 2;
        case T_FLOAT: put_double(p, (double)AT(float), 6, 9); return 2;
        case T_DOUBLE: put_double(p, AT(double), 15, 17); return 2;
        case T_I128: case T_U128: {
            __int128 n;
            memcpy(&n, data + row * 16, 16);
            if (t == T_I128) put_signed(p, n, 0); else put_whole(p, (unsigned __int128)n, false, 0);
            return 2;
        }
        case T_DECIMAL: {
            int scale = dk.decimal_scale(type), in = dk.decimal_internal_type(type);
            __int128 n = 0;
            if (in == T_I16) n = AT(int16_t); else if (in == T_I32) n = AT(int32_t); else if (in == T_I64) n = AT(int64_t); else memcpy(&n, data + row * 16, 16);
            put_signed(p, n, scale);
            return 2;
        }
        case T_LIST: case T_MAP: {
            const uint64_t *span = (const uint64_t *)data + row * 2;
            Ptr child = dk.list_vector_get_child(v), inner = dk.vector_get_column_type(child);
            put(p, t == T_MAP ? "{" : "[");
            for (uint64_t i = 0; i < span[1]; i++) {
                if (i) put(p, ",");
                if (t == T_LIST) { put_value(p, child, inner, span[0] + i, true); continue; }
                Ptr k = dk.struct_vector_get_child(child, 0), x = dk.struct_vector_get_child(child, 1), kt = dk.vector_get_column_type(k), xt = dk.vector_get_column_type(x);
                // JSON's names are always texts.
                Pack name = { 0 };
                put_value(&name, k, kt, span[0] + i, false);
                put_json_text(p, (const char *)name.at, name.len);
                free(name.at);
                put(p, ":");
                put_value(p, x, xt, span[0] + i, true);
                dk.destroy_logical_type(&kt);
                dk.destroy_logical_type(&xt);
            }
            put(p, t == T_MAP ? "}" : "]");
            dk.destroy_logical_type(&inner);
            return 5;
        }
        case T_ARRAY: {
            uint64_t n = dk.array_type_array_size(type);
            Ptr child = dk.array_vector_get_child(v), inner = dk.vector_get_column_type(child);
            put(p, "[");
            for (uint64_t i = 0; i < n; i++) { if (i) put(p, ","); put_value(p, child, inner, row * n + i, true); }
            put(p, "]");
            dk.destroy_logical_type(&inner);
            return 5;
        }
        case T_STRUCT: {
            uint64_t n = dk.struct_type_child_count(type);
            put(p, "{");
            for (uint64_t i = 0; i < n; i++) {
                if (i) put(p, ",");
                char *name = dk.struct_type_child_name(type, i);
                Ptr child = dk.struct_vector_get_child(v, i), inner = dk.vector_get_column_type(child);
                put_json_text(p, name, strlen(name));
                put(p, ":");
                put_value(p, child, inner, row, true);
                dk.destroy_logical_type(&inner);
                dk.free(name);
            }
            put(p, "}");
            return 5;
        }
        default: break;
    }
    // The rest are texts, which need quotes inside JSON.
    Pack s = { 0 };
    uint8_t kind = 1;
    switch (t) {
        case T_TEXT: case T_BLOB: case T_BIT: case T_SHAPE: {
            const uint8_t *at = data + row * 16;
            uint32_t n;
            memcpy(&n, at, 4);
            const char *from = (const char *)at + 4;
            if (n > 12) memcpy(&from, at + 8, sizeof from);
            if (t == T_BIT) {
                for (uint32_t i = (uint8_t)from[0]; i < (n - 1) * 8; i++) put(&s, (from[1 + i / 8] >> (7 - i % 8)) & 1 ? "1" : "0");
            } else if ((t == T_BLOB || t == T_SHAPE) && json) {
                for (uint32_t i = 0; i < n; i++) { char h[3]; snprintf(h, 3, "%02x", (uint8_t)from[i]); put(&s, h); }
            } else pack_put(&s, from, n);
            if (t == T_BLOB || t == T_SHAPE) kind = 6; // a shape is in the bytes every map program knows
            break;
        }
        case T_DATE: { int32_t d = AT(int32_t); if (d == INT32_MAX || d == -INT32_MAX) put(&s, d > 0 ? "infinity" : "-infinity"); else put_date(&s, d); kind = 4; break; }
        case T_TIME: put_clock(&s, AT(int64_t) * 1000); kind = 4; break;
        case T_TIME_NS: put_clock(&s, AT(int64_t)); kind = 4; break;
        case T_TIME_TZ: {
            uint64_t bits = AT(uint64_t);
            int offset = 57599 - (int)(bits & 0xFFFFFF);
            char z[16];
            put_clock(&s, (int64_t)(bits >> 24) * 1000);
            snprintf(z, sizeof z, "%c%02d:%02d", offset < 0 ? '-' : '+', abs(offset) / 3600, abs(offset) / 60 % 60);
            put(&s, z);
            kind = 4;
            break;
        }
        case T_STAMP: put_stamp(&s, AT(int64_t), 1000000); kind = 4; break;
        case T_STAMP_TZ: put_stamp(&s, AT(int64_t), 1000000); put(&s, "+00"); kind = 4; break;
        case T_STAMP_S: put_stamp(&s, AT(int64_t), 1); kind = 4; break;
        case T_STAMP_MS: put_stamp(&s, AT(int64_t), 1000); kind = 4; break;
        case T_STAMP_NS: put_stamp(&s, AT(int64_t), 1000000000); kind = 4; break;
        case T_INTERVAL: put_interval(&s, data + row * 16); break;
        case T_UUID: {
            unsigned __int128 n;
            memcpy(&n, data + row * 16, 16);
            n ^= (unsigned __int128)1 << 127; // stored so that it sorts as a signed number
            for (int i = 31; i >= 0; i--) { char h[3]; snprintf(h, 3, "%x", (unsigned)(n >> (i * 4)) & 15); put(&s, h); if (i == 24 || i == 20 || i == 16 || i == 12) put(&s, "-"); }
            break;
        }
        case T_ENUM: {
            int in = dk.enum_internal_type(type);
            char *w = dk.enum_dictionary_value(type, in == T_U8 ? AT(uint8_t) : in == T_U16 ? AT(uint16_t) : AT(uint32_t));
            put(&s, w ? w : "");
            dk.free(w);
            break;
        }
        default: put(&s, "(cast this to VARCHAR to see it)");
    }
    if (json) put_json_text(p, (const char *)s.at, s.len); else pack_put(p, s.at, s.len);
    free(s.at);
    return kind;
}

static const char *type_words[] = { "", "BOOLEAN", "TINYINT", "SMALLINT", "INTEGER", "BIGINT", "UTINYINT", "USMALLINT", "UINTEGER", "UBIGINT", "FLOAT", "DOUBLE", "TIMESTAMP", "DATE", "TIME", "INTERVAL", "HUGEINT", "VARCHAR", "BLOB", "DECIMAL",
    "TIMESTAMP_S", "TIMESTAMP_MS", "TIMESTAMP_NS", "ENUM", "LIST", "STRUCT", "MAP", "UUID", "UNION", "BIT", "TIME WITH TIME ZONE", "TIMESTAMP WITH TIME ZONE", "UHUGEINT", "ARRAY", "ANY", "BIGNUM", "NULL", "VARCHAR", "INTEGER", "TIME_NS", "GEOMETRY", "VARIANT", "TIMESTAMP_TZ_NS" };

static void put_type(Pack *p, Ptr type) {
    int t = dk.get_type_id(type);
    char s[64];
    Ptr inner = NULL;
    if (t == T_DECIMAL) { snprintf(s, sizeof s, "DECIMAL(%d,%d)", dk.decimal_width(type), dk.decimal_scale(type)); put(p, s); }
    else if (t == T_LIST) { inner = dk.list_type_child_type(type); put_type(p, inner); put(p, "[]"); }
    else if (t == T_ARRAY) { inner = dk.array_type_child_type(type); put_type(p, inner); snprintf(s, sizeof s, "[%" PRIu64 "]", dk.array_type_array_size(type)); put(p, s); }
    else if (t == T_MAP) { inner = dk.map_type_key_type(type); put(p, "MAP("); put_type(p, inner); dk.destroy_logical_type(&inner); inner = dk.map_type_value_type(type); put(p, ", "); put_type(p, inner); put(p, ")"); }
    else if (t == T_SHAPE) {
        char *crs = dk.crs ? dk.crs(type) : NULL;
        put(p, "GEOMETRY");
        if (crs && *crs && strlen(crs) < 40) { put(p, "('"); put(p, crs); put(p, "')"); }
        if (crs) dk.free(crs);
    }
    else if (t == T_STRUCT) {
        put(p, "STRUCT(");
        for (uint64_t i = 0; i < dk.struct_type_child_count(type); i++) {
            char *name = dk.struct_type_child_name(type, i);
            if (i) put(p, ", ");
            put(p, "\""); put(p, name); put(p, "\" ");
            dk.free(name);
            Ptr one = dk.struct_type_child_type(type, i);
            put_type(p, one);
            dk.destroy_logical_type(&one);
        }
        put(p, ")");
    }
    else put(p, t >= 0 && t < (int)(sizeof type_words / sizeof *type_words) ? type_words[t] : "UNKNOWN");
    if (inner) dk.destroy_logical_type(&inner);
}

static void why(Embed *e, const char *text) {
    snprintf(e->error, sizeof e->error, "%s", text ? text : "DuckDB gave no reason");
    // `LINE 2: SELECT nope` and a caret under it say where.
    e->error_at = -1;
}

static int batch(Embed *e) {
    Work *w = e->extra;
    if (!w->live) {
        w->live = true;
        if (dk.execute_prepared_streaming(e->stmt, &w->result)) { why(e, dk.result_error(&w->result)); return 3; }
        // Statements that change things answer with a count, or with nothing.
        int kind = dk.result_return_type(w->result);
        if (kind != 3) {
            if (kind == 1) {
                Ptr c = dk.fetch_chunk(w->result);
                if (c) { if (dk.data_chunk_get_size(c)) e->changes = (uint64_t)*(int64_t *)dk.vector_get_data(dk.data_chunk_get_vector(c, 0)); dk.destroy_data_chunk(&c); }
                else e->changes = dk.rows_changed(&w->result);
            }
            const char *failed = dk.result_error(&w->result);
            if (failed && *failed) { why(e, failed); return 3; }
            e->width = 0;
            return 2;
        }
        e->width = dk.column_count(&w->result);
        w->types = calloc(e->width, sizeof(Ptr));
        for (uint64_t i = 0; i < e->width; i++) {
            const char *name = dk.column_name(&w->result, i);
            w->types[i] = dk.column_logical_type(&w->result, i);
            pack_put(&e->heads, name ? name : "", strlen(name ? name : "") + 1);
            put_type(&e->heads, w->types[i]);
            pack_put(&e->heads, "", 1);
        }
    }
    while (true) {
        if (!w->chunk || w->row == w->size) {
            if (w->chunk) dk.destroy_data_chunk(&w->chunk);
            w->chunk = dk.fetch_chunk(w->result);
            w->row = 0;
            w->size = w->chunk ? dk.data_chunk_get_size(w->chunk) : 0;
            if (!w->size) {
                const char *failed = dk.result_error(&w->result);
                if (failed && *failed) { why(e, failed); return 3; }
                return 2;
            }
        }
        for (; w->row < w->size; w->row++) {
            if (e->limit && e->given == e->limit) { e->more = true; return 2; }
            e->given++;
            for (uint64_t i = 0; i < e->width; i++) {
                size_t head = e->rows.len;
                pack_cell(&e->rows, 0, "", 0);
                uint8_t kind = put_value(&e->rows, dk.data_chunk_get_vector(w->chunk, i), w->types[i], w->row, false);
                uint32_t n = (uint32_t)(e->rows.len - head - 5);
                e->rows.at[head] = kind;
                for (int k = 0; k < 4; k++) e->rows.at[head + 1 + k] = (uint8_t)(n >> (8 * k));
            }
        }
        if (e->rows.len > BATCH_BYTES) return 1;
    }
}

static void interrupt(Embed *e) { dk.interrupt(e->stmt ? ((Ptr *)e->db)[1] : NULL); }

uint64_t snom_duck_open(const uint8_t *path, size_t n, uint64_t how, uint8_t *out, size_t cap) {
    int found = load_duck();
    if (found) { snprintf((char *)out, cap, "%s", found == 1 ? "missing" : "old"); return 0; }
    char name[4096];
    snprintf(name, sizeof name, "%.*s", (int)n, path);
    Ptr config = NULL, *pair = calloc(2, sizeof(Ptr));
    dk.create_config(&config);
    if (how == 1) dk.set_config(config, "access_mode", "READ_ONLY");
    char *failed = NULL;
    int bad = dk.open_ext(name, &pair[0], config, &failed) || dk.connect(pair[0], &pair[1]);
    dk.destroy_config(&config);
    if (bad) {
        snprintf((char *)out, cap, "%s", failed ? failed : "DuckDB could not open it");
        if (failed) dk.free(failed);
        if (pair[0]) dk.close(&pair[0]);
        free(pair);
        return 0;
    }
    Embed *e = calloc(1, sizeof *e);
    e->db = pair;
    e->extra = calloc(1, sizeof(Work));
    e->batch = batch;
    e->interrupt = interrupt;
    pthread_mutex_init(&e->lock, NULL);
    pthread_cond_init(&e->done, NULL);
    return (uint64_t)e;
}

void snom_duck_end(uint64_t h) {
    Embed *e = (Embed *)h;
    Work *w = e->extra;
    if (w->chunk) dk.destroy_data_chunk(&w->chunk);
    if (w->types) { for (uint64_t i = 0; i < e->width; i++) dk.destroy_logical_type(&w->types[i]); free(w->types); }
    if (w->live) dk.destroy_result(&w->result);
    memset(w, 0, sizeof *w);
    if (e->stmt) dk.destroy_prepare(&e->stmt);
    e->stmt = NULL;
}

uint64_t snom_duck_prepare(uint64_t h, const uint8_t *sql, size_t n, uint64_t limit) {
    Embed *e = (Embed *)h;
    snom_duck_end(h);
    e->error[0] = 0;
    e->error_at = -1;
    e->limit = limit;
    e->given = e->changes = e->width = 0;
    e->more = false;
    e->heads.len = e->rows.len = 0;
    char *text = malloc(n + 1);
    memcpy(text, sql, n);
    text[n] = 0;
    int bad = dk.prepare(((Ptr *)e->db)[1], text, &e->stmt);
    free(text);
    if (bad) { why(e, e->stmt ? dk.prepare_error(e->stmt) : NULL); return 0; }
    return 1;
}

void snom_duck_bind(uint64_t h, uint64_t at, uint64_t null, const uint8_t *text, size_t n) {
    Embed *e = (Embed *)h;
    if (null) dk.bind_null(e->stmt, at);
    else dk.bind_varchar_length(e->stmt, at, n ? (const char *)text : "", n);
}

void snom_duck_close(uint64_t h) {
    Embed *e = (Embed *)h;
    snom_duck_end(h);
    Ptr *pair = e->db;
    dk.disconnect(&pair[1]);
    dk.close(&pair[0]);
    free(pair);
    pthread_mutex_destroy(&e->lock);
    pthread_cond_destroy(&e->done);
    free(e->extra);
    free(e->rows.at);
    free(e->heads.at);
    free(e);
}
