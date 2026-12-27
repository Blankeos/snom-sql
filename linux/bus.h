// What the desktop is asked over D-Bus: see bus.c. Everything here belongs to the main thread.
#pragma once
#include <dbus/dbus.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

DBusConnection *bus(void);
/// Asks and waits. NULL when there is no answer.
DBusMessage *bus_ask(DBusMessage *m, int ms);
void put_entry(DBusMessageIter *dict, const char *key, int type, const void *value);
bool bus_show(const char *path);
