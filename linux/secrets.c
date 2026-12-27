// Passwords, in the keyring of the desktop: GNOME Keyring, KWallet, KeePassXC or whatever answers as the Secret
// Service. One item for each connection and kind of secret. Without a keyring nothing is kept, and the app says so.
#include "bus.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SERVICE "org.freedesktop.secrets"
#define AT "/org/freedesktop/secrets"
#define FACE "org.freedesktop.Secret."

// Settings kept in another folder have passwords of their own. The name is in the environment for the copy that `ssh` starts.
void snom_secret_room(const uint8_t *s, size_t n) {
    char *room = strndup((const char *)s, n);
    setenv("SNOM_ROOM", room, 1);
    free(room);
}

static char *text(const uint8_t *s, size_t n) {
    char *t = strndup((const char *)s, n);
    if (t && !dbus_validate_utf8(t, NULL)) { free(t); return NULL; }
    return t;
}

// Which item: all of these have to match.
static void put_marks(DBusMessageIter *i, const char *name) {
    const char *room = getenv("SNOM_ROOM");
    const char *pairs[][2] = { { "application", "snom-sql" }, { "account", name }, { "room", room ? room : "" } };
    DBusMessageIter d, e;
    dbus_message_iter_open_container(i, DBUS_TYPE_ARRAY, "{ss}", &d);
    for (int k = 0; k < 3; k++) {
        dbus_message_iter_open_container(&d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
        dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &pairs[k][0]);
        dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &pairs[k][1]);
        dbus_message_iter_close_container(&d, &e);
    }
    dbus_message_iter_close_container(i, &d);
}

static DBusMessage *call(const char *path, const char *face, const char *what) { return dbus_message_new_method_call(SERVICE, path, face, what); }

// The bus itself keeps others out, so nothing is encrypted once more on it.
static bool session(char *out, size_t cap) {
    DBusMessage *m = call(AT, FACE "Service", "OpenSession");
    DBusMessageIter i, v;
    const char *how = "plain", *none = "", *path = NULL;
    dbus_message_iter_init_append(m, &i);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &how);
    dbus_message_iter_open_container(&i, DBUS_TYPE_VARIANT, "s", &v);
    dbus_message_iter_append_basic(&v, DBUS_TYPE_STRING, &none);
    dbus_message_iter_close_container(&i, &v);
    DBusMessage *got = bus_ask(m, 5000);
    if (!got) return false;
    if (dbus_message_iter_init(got, &i) && dbus_message_iter_next(&i) && dbus_message_iter_get_arg_type(&i) == DBUS_TYPE_OBJECT_PATH) dbus_message_iter_get_basic(&i, &path);
    bool ok = path && strlen(path) < cap;
    if (ok) strcpy(out, path);
    dbus_message_unref(got);
    return ok;
}

static void close_session(const char *path) {
    DBusMessage *got = bus_ask(call(path, FACE "Session", "Close"), 1000);
    if (got) dbus_message_unref(got);
}

// The keyring may ask the person something first, in a window of its own. True when they went along.
static bool prompt(const char *path) {
    if (strcmp(path, "/") == 0) return true;
    char match[512];
    snprintf(match, sizeof match, "type='signal',interface='" FACE "Prompt',member='Completed',path='%s'", path);
    dbus_bus_add_match(bus(), match, NULL);
    DBusMessage *m = call(path, FACE "Prompt", "Prompt");
    const char *none = "";
    dbus_message_append_args(m, DBUS_TYPE_STRING, &none, DBUS_TYPE_INVALID);
    DBusMessage *got = bus_ask(m, 5000);
    bool ok = false, done = !got;
    if (got) dbus_message_unref(got);
    for (int i = 0; i < 1200 && !done; i++) {
        if (!dbus_connection_read_write(bus(), 50)) break;
        while ((m = dbus_connection_pop_message(bus()))) {
            dbus_bool_t no = TRUE;
            DBusMessageIter a;
            if (dbus_message_is_signal(m, FACE "Prompt", "Completed") && dbus_message_has_path(m, path)) {
                if (dbus_message_iter_init(m, &a) && dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_BOOLEAN) dbus_message_iter_get_basic(&a, &no);
                ok = !no;
                done = true;
            }
            dbus_message_unref(m);
        }
    }
    dbus_bus_remove_match(bus(), match, NULL);
    return ok;
}

static bool unlock(const char *path) {
    DBusMessage *m = call(AT, FACE "Service", "Unlock");
    const char **all = &path, *ask = NULL;
    char **open = NULL;
    int n = 0;
    dbus_message_append_args(m, DBUS_TYPE_ARRAY, DBUS_TYPE_OBJECT_PATH, &all, 1, DBUS_TYPE_INVALID);
    DBusMessage *got = bus_ask(m, 5000);
    if (!got) return false;
    bool ok = dbus_message_get_args(got, NULL, DBUS_TYPE_ARRAY, DBUS_TYPE_OBJECT_PATH, &open, &n, DBUS_TYPE_OBJECT_PATH, &ask, DBUS_TYPE_INVALID) && (n > 0 || (strcmp(ask, "/") != 0 && prompt(ask)));
    if (open) dbus_free_string_array(open);
    dbus_message_unref(got);
    return ok;
}

// The item with this name, opened. Empty when there is none.
static bool item(const char *name, char *out, size_t cap) {
    DBusMessage *m = call(AT, FACE "Service", "SearchItems");
    DBusMessageIter i;
    char **open = NULL, **shut = NULL;
    int n = 0, k = 0;
    dbus_message_iter_init_append(m, &i);
    put_marks(&i, name);
    DBusMessage *got = bus_ask(m, 10000);
    if (!got) return false;
    bool ok = false;
    if (dbus_message_get_args(got, NULL, DBUS_TYPE_ARRAY, DBUS_TYPE_OBJECT_PATH, &open, &n, DBUS_TYPE_ARRAY, DBUS_TYPE_OBJECT_PATH, &shut, &k, DBUS_TYPE_INVALID)) {
        const char *path = n > 0 ? open[0] : k > 0 ? shut[0] : NULL;
        ok = path && strlen(path) < cap && (n > 0 || unlock(path));
        if (ok) strcpy(out, path);
    }
    if (open) dbus_free_string_array(open);
    if (shut) dbus_free_string_array(shut);
    dbus_message_unref(got);
    return ok;
}

// Where new items go: the keyring the person made the usual one, or the first there is.
static bool place(char *out, size_t cap) {
    DBusMessage *m = call(AT, FACE "Service", "ReadAlias");
    const char *usual = "default", *path = NULL;
    dbus_message_append_args(m, DBUS_TYPE_STRING, &usual, DBUS_TYPE_INVALID);
    DBusMessage *got = bus_ask(m, 5000);
    bool ok = got && dbus_message_get_args(got, NULL, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID) && strcmp(path, "/") != 0 && strlen(path) < cap;
    if (ok) strcpy(out, path);
    if (got) dbus_message_unref(got);
    return ok && unlock(out);
}

// 1 when saved. An empty secret removes the item.
uint64_t snom_secret_set(const uint8_t *name, size_t n, const uint8_t *secret, size_t len) {
    char *who = text(name, n), at[512], where[512];
    if (!who) return 0;
    DBusMessage *got = NULL;
    const char *ask = NULL, *made = NULL;
    bool ok = false;
    if (len == 0) {
        ok = true;
        if (item(who, where, sizeof where)) {
            got = bus_ask(call(where, FACE "Item", "Delete"), 5000);
            ok = got && dbus_message_get_args(got, NULL, DBUS_TYPE_OBJECT_PATH, &ask, DBUS_TYPE_INVALID) && prompt(ask);
        }
    } else if (len <= DBUS_MAXIMUM_ARRAY_LENGTH && place(where, sizeof where) && session(at, sizeof at)) {
        DBusMessage *m = call(where, FACE "Collection", "CreateItem");
        DBusMessageIter i, d, e, v, s, b;
        const char *label = "snom-sql connection", *label_key = FACE "Item.Label", *marks_key = FACE "Item.Attributes", *kind = "text/plain", *me = at;
        dbus_bool_t replace = TRUE;
        dbus_message_iter_init_append(m, &i);
        dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d);
        put_entry(&d, label_key, DBUS_TYPE_STRING, &label);
        dbus_message_iter_open_container(&d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
        dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &marks_key);
        dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "a{ss}", &v);
        put_marks(&v, who);
        dbus_message_iter_close_container(&e, &v);
        dbus_message_iter_close_container(&d, &e);
        dbus_message_iter_close_container(&i, &d);
        dbus_message_iter_open_container(&i, DBUS_TYPE_STRUCT, NULL, &s);
        dbus_message_iter_append_basic(&s, DBUS_TYPE_OBJECT_PATH, &me);
        dbus_message_iter_open_container(&s, DBUS_TYPE_ARRAY, "y", &b);
        dbus_message_iter_close_container(&s, &b);
        dbus_message_iter_open_container(&s, DBUS_TYPE_ARRAY, "y", &b);
        dbus_message_iter_append_fixed_array(&b, DBUS_TYPE_BYTE, &secret, (int)len);
        dbus_message_iter_close_container(&s, &b);
        dbus_message_iter_append_basic(&s, DBUS_TYPE_STRING, &kind);
        dbus_message_iter_close_container(&i, &s);
        dbus_message_iter_append_basic(&i, DBUS_TYPE_BOOLEAN, &replace);
        got = bus_ask(m, 10000);
        ok = got && dbus_message_get_args(got, NULL, DBUS_TYPE_OBJECT_PATH, &made, DBUS_TYPE_OBJECT_PATH, &ask, DBUS_TYPE_INVALID) && prompt(ask);
        close_session(at);
    }
    if (got) dbus_message_unref(got);
    free(who);
    return ok;
}

size_t snom_secret_get(const uint8_t *name, size_t n, uint8_t *out, size_t cap) {
    char *who = text(name, n), at[512], where[512];
    size_t len = 0;
    if (who && item(who, where, sizeof where) && session(at, sizeof at)) {
        DBusMessage *m = call(where, FACE "Item", "GetSecret");
        const char *me = at;
        dbus_message_append_args(m, DBUS_TYPE_OBJECT_PATH, &me, DBUS_TYPE_INVALID);
        DBusMessage *got = bus_ask(m, 10000);
        DBusMessageIter i, s, b;
        if (got && dbus_message_iter_init(got, &i) && dbus_message_iter_get_arg_type(&i) == DBUS_TYPE_STRUCT) {
            dbus_message_iter_recurse(&i, &s);
            // The session, how it is encrypted, and then the secret itself.
            if (dbus_message_iter_next(&s) && dbus_message_iter_next(&s) && dbus_message_iter_get_arg_type(&s) == DBUS_TYPE_ARRAY) {
                const uint8_t *raw = NULL;
                int k = 0;
                dbus_message_iter_recurse(&s, &b);
                dbus_message_iter_get_fixed_array(&b, &raw, &k);
                if (k > 0 && (size_t)k <= cap) { memcpy(out, raw, (size_t)k); len = (size_t)k; }
            }
        }
        if (got) dbus_message_unref(got);
        close_session(at);
    }
    free(who);
    return len;
}
