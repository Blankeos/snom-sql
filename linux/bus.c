// The desktop, over D-Bus: whether it is dark, its file dialogs, and the keyring that holds passwords. Desktops
// answer the same questions in the same way through `xdg-desktop-portal` and the Secret Service.
#include "bus.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define PORTAL "org.freedesktop.portal.Desktop"
#define PORTAL_AT "/org/freedesktop/portal/desktop"

static bool dark, calm;

// A setting comes as a value inside a value, once more in the older of the two ways to ask.
static uint32_t number_in(DBusMessageIter *i) {
    DBusMessageIter v = *i;
    while (dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_VARIANT) { DBusMessageIter in; dbus_message_iter_recurse(&v, &in); v = in; }
    uint32_t n = 0;
    int t = dbus_message_iter_get_arg_type(&v);
    if (t == DBUS_TYPE_UINT32 || t == DBUS_TYPE_INT32 || t == DBUS_TYPE_BOOLEAN) dbus_message_iter_get_basic(&v, &n);
    return n;
}

static void setting(const char *space, const char *key, DBusMessageIter *value) {
    if (strcmp(space, "org.freedesktop.appearance") == 0 && strcmp(key, "color-scheme") == 0) dark = number_in(value) == 1;
    if (strcmp(space, "org.gnome.desktop.interface") == 0 && strcmp(key, "enable-animations") == 0) calm = number_in(value) == 0;
}

// ---- What a file dialog said

static char waiting[256];       // the request that is open, empty when none is
static char picked[PATH_MAX];
static bool answered, refused;

static int hex(char c) { return isdigit((unsigned char)c) ? c - '0' : tolower((unsigned char)c) - 'a' + 10; }

// `file:///a%20b` to `/a b`. Nothing for anything that is not a file here.
static bool path_of(const char *uri, char *out, size_t cap) {
    if (strncmp(uri, "file://", 7) != 0) return false;
    const char *s = strchr(uri + 7, '/');
    size_t n = 0;
    for (; s && *s; s++) {
        if (n + 1 >= cap) return false;
        if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) { out[n++] = (char)(hex(s[1]) << 4 | hex(s[2])); s += 2; } else out[n++] = *s;
        if (!out[n - 1]) return false;
    }
    out[n] = 0;
    return n > 0;
}

static void response(DBusMessage *m) {
    DBusMessageIter i, d;
    uint32_t code = 2;
    waiting[0] = 0;
    answered = true;
    picked[0] = 0;
    if (!dbus_message_iter_init(m, &i) || dbus_message_iter_get_arg_type(&i) != DBUS_TYPE_UINT32) return;
    dbus_message_iter_get_basic(&i, &code);
    if (code != 0 || !dbus_message_iter_next(&i) || dbus_message_iter_get_arg_type(&i) != DBUS_TYPE_ARRAY) return;
    for (dbus_message_iter_recurse(&i, &d); dbus_message_iter_get_arg_type(&d) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&d)) {
        DBusMessageIter e, v, a;
        const char *key, *uri;
        dbus_message_iter_recurse(&d, &e);
        dbus_message_iter_get_basic(&e, &key);
        if (strcmp(key, "uris") != 0 || !dbus_message_iter_next(&e)) continue;
        dbus_message_iter_recurse(&e, &v);
        if (dbus_message_iter_get_arg_type(&v) != DBUS_TYPE_ARRAY) continue;
        dbus_message_iter_recurse(&v, &a);
        if (dbus_message_iter_get_arg_type(&a) != DBUS_TYPE_STRING) continue;
        dbus_message_iter_get_basic(&a, &uri);
        if (!path_of(uri, picked, sizeof picked)) picked[0] = 0;
    }
}

static DBusHandlerResult heard(DBusConnection *c, DBusMessage *m, void *with) {
    (void)c; (void)with;
    if (dbus_message_is_signal(m, "org.freedesktop.portal.Settings", "SettingChanged")) {
        DBusMessageIter i;
        const char *space, *key;
        if (dbus_message_iter_init(m, &i) && dbus_message_iter_get_arg_type(&i) == DBUS_TYPE_STRING) {
            dbus_message_iter_get_basic(&i, &space);
            if (dbus_message_iter_next(&i) && dbus_message_iter_get_arg_type(&i) == DBUS_TYPE_STRING) {
                dbus_message_iter_get_basic(&i, &key);
                if (dbus_message_iter_next(&i)) setting(space, key, &i);
            }
        }
    }
    if (waiting[0] && dbus_message_is_signal(m, "org.freedesktop.portal.Request", "Response") && dbus_message_has_path(m, waiting)) response(m);
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

DBusConnection *bus(void) {
    static DBusConnection *c;
    static bool tried;
    if (tried) return c;
    tried = true;
    c = dbus_bus_get_private(DBUS_BUS_SESSION, NULL);
    if (!c) return NULL;
    dbus_connection_set_exit_on_disconnect(c, FALSE);
    dbus_connection_add_filter(c, heard, NULL, NULL);
    dbus_bus_add_match(c, "type='signal',sender='" PORTAL "',interface='org.freedesktop.portal.Settings'", NULL);
    dbus_bus_add_match(c, "type='signal',sender='" PORTAL "',interface='org.freedesktop.portal.Request'", NULL);
    return c;
}

// Takes in what has come, waiting up to `ms` for something.
static void turn(int ms) {
    DBusConnection *c = bus();
    if (!c) return;
    dbus_connection_read_write(c, ms);
    while (dbus_connection_dispatch(c) == DBUS_DISPATCH_DATA_REMAINS) {}
}

DBusMessage *bus_ask(DBusMessage *m, int ms) {
    DBusConnection *c = bus();
    DBusMessage *got = c && m ? dbus_connection_send_with_reply_and_block(c, m, ms, NULL) : NULL;
    if (m) dbus_message_unref(m);
    return got;
}

void put_entry(DBusMessageIter *dict, const char *key, int type, const void *value) {
    DBusMessageIter e, v;
    char sign[2] = { (char)type, 0 };
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, sign, &v);
    dbus_message_iter_append_basic(&v, type, value);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(dict, &e);
}

// ---- How the desktop looks

static DBusPendingCall *asked[2];
static const char *spaces[] = { "org.freedesktop.appearance", "org.gnome.desktop.interface" }, *keys[] = { "color-scheme", "enable-animations" };

static void take(int k) {
    if (!asked[k] || !dbus_pending_call_get_completed(asked[k])) return;
    DBusMessage *m = dbus_pending_call_steal_reply(asked[k]);
    DBusMessageIter i;
    if (m && dbus_message_get_type(m) == DBUS_MESSAGE_TYPE_METHOD_RETURN && dbus_message_iter_init(m, &i)) setting(spaces[k], keys[k], &i);
    if (m) dbus_message_unref(m);
    dbus_pending_call_unref(asked[k]);
    asked[k] = NULL;
}

// Asked once, and waited for only a moment: a desktop without a portal is light and moves. Later changes come by themselves.
static void look(void) {
    static bool did;
    if (!did) {
        did = true;
        for (int k = 0; k < 2 && bus(); k++) {
            DBusMessage *m = dbus_message_new_method_call(PORTAL, PORTAL_AT, "org.freedesktop.portal.Settings", "Read");
            dbus_message_append_args(m, DBUS_TYPE_STRING, &spaces[k], DBUS_TYPE_STRING, &keys[k], DBUS_TYPE_INVALID);
            dbus_connection_send_with_reply(bus(), m, &asked[k], 10000);
            dbus_message_unref(m);
        }
        for (int i = 0; i < 30 && (asked[0] || asked[1]); i++) { turn(10); take(0); take(1); }
    }
    turn(0);
    take(0);
    take(1);
}

uint64_t snom_system_dark(void) { look(); return dark; }
uint64_t snom_reduce_motion(void) { return calm; }

// ---- File dialogs. They are another program's windows, so the answer comes later.

static void dialog(const char *what, const char *title, const uint8_t *name, size_t n, bool folder) {
    refused = answered = false;
    DBusMessage *m = dbus_message_new_method_call(PORTAL, PORTAL_AT, "org.freedesktop.portal.FileChooser", what);
    DBusMessageIter i, d;
    const char *none = "";
    char word[NAME_MAX + 1], token[64], unique[128];
    static unsigned count;
    dbus_message_iter_init_append(m, &i);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &none);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &title);
    dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &d);
    snprintf(token, sizeof token, "snom%d_%u", getpid(), ++count);
    const char *t = token, *w = word;
    put_entry(&d, "handle_token", DBUS_TYPE_STRING, &t);
    if (n && n < sizeof word) { memcpy(word, name, n); word[n] = 0; if (dbus_validate_utf8(word, NULL)) put_entry(&d, "current_name", DBUS_TYPE_STRING, &w); }
    dbus_bool_t yes = TRUE;
    if (folder) put_entry(&d, "directory", DBUS_TYPE_BOOLEAN, &yes);
    dbus_message_iter_close_container(&i, &d);
    // The name of the answer is known beforehand, so one that comes at once is not missed.
    const char *me = bus() ? dbus_bus_get_unique_name(bus()) : NULL;
    snprintf(unique, sizeof unique, "%s", me ? me + 1 : "");
    for (char *c = unique; *c; c++) if (*c == '.') *c = '_';
    snprintf(waiting, sizeof waiting, PORTAL_AT "/request/%s/%s", unique, token);
    DBusMessage *got = bus_ask(m, 10000);
    const char *path = NULL;
    if (got && dbus_message_get_args(got, NULL, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID)) { if (waiting[0]) snprintf(waiting, sizeof waiting, "%s", path); }
    else { waiting[0] = 0; answered = refused = true; }
    if (got) dbus_message_unref(got);
}

void snom_pick_file(void) { dialog("OpenFile", "Open", NULL, 0, false); }
void snom_pick_folder(void) { dialog("OpenFile", "Open", NULL, 0, true); }
void snom_save_file(const uint8_t *name, size_t n) { dialog("SaveFile", "Save", name, n, false); }

/// What a dialog said: UINT64_MAX while it is open, UINT64_MAX - 1 when there is none to open, and otherwise how long
/// the path is, 0 when nothing was chosen.
uint64_t snom_picked(uint8_t *out, size_t cap) {
    if (!answered) turn(0);
    if (!answered) return UINT64_MAX;
    if (refused) return UINT64_MAX - 1;
    size_t n = strlen(picked);
    if (n > cap) return 0;
    memcpy(out, picked, n);
    return n;
}

/// Shows a file in the file manager. False when none answers.
bool bus_show(const char *path) {
    DBusMessage *m = dbus_message_new_method_call("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1", "ShowItems");
    char uri[PATH_MAX * 3 + 8] = "file://";
    size_t n = 7;
    for (const char *s = path; *s && n + 4 < sizeof uri; s++) {
        if (isalnum((unsigned char)*s) || strchr("/-_.~", *s)) uri[n++] = *s;
        else n += (size_t)snprintf(uri + n, 4, "%%%02X", (unsigned char)*s);
    }
    uri[n] = 0;
    const char *one = uri, **all = &one, *none = "";
    dbus_message_append_args(m, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &all, 1, DBUS_TYPE_STRING, &none, DBUS_TYPE_INVALID);
    DBusMessage *got = bus_ask(m, 5000);
    if (got) dbus_message_unref(got);
    return got != NULL;
}
