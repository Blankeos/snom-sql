// The one header of D-Bus that every system keeps in another place. It only says how wide numbers are.
#pragma once
#include <dbus/dbus-macros.h>

#define DBUS_HAVE_INT64 1
typedef long dbus_int64_t;
typedef unsigned long dbus_uint64_t;
typedef int dbus_int32_t;
typedef unsigned int dbus_uint32_t;
typedef short dbus_int16_t;
typedef unsigned short dbus_uint16_t;
#define DBUS_INT64_MODIFIER "l"
#define DBUS_INT64_CONSTANT(val) (val##L)
#define DBUS_UINT64_CONSTANT(val) (val##UL)
#define DBUS_SIZEOF_VOID_P 8
