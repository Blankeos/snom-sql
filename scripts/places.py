#!/usr/bin/env python3
"""Makes a GeoPackage of invented places around Iloilo, and a table of unusual values: scripts/places.py FILE

Nothing in it is real: names, borders, routes and numbers are all made up.
"""
import json
import math
import os
import random
import sqlite3
import struct
import sys
import zlib

path = sys.argv[1]
if os.path.exists(path):
    os.remove(path)
rnd = random.Random(7)
db = sqlite3.connect(path)
db.executescript("""
PRAGMA application_id = 1196444487;
PRAGMA user_version = 10300;
CREATE TABLE gpkg_spatial_ref_sys (srs_name TEXT NOT NULL, srs_id INTEGER PRIMARY KEY, organization TEXT NOT NULL, organization_coordsys_id INTEGER NOT NULL, definition TEXT NOT NULL, description TEXT);
INSERT INTO gpkg_spatial_ref_sys VALUES ('Undefined cartesian', -1, 'NONE', -1, 'undefined', NULL), ('Undefined geographic', 0, 'NONE', 0, 'undefined', NULL),
  ('WGS 84', 4326, 'EPSG', 4326, 'GEOGCS["WGS 84",DATUM["WGS_1984",SPHEROID["WGS 84",6378137,298.257223563]],PRIMEM["Greenwich",0],UNIT["degree",0.0174532925199433]]', NULL);
CREATE TABLE gpkg_contents (table_name TEXT PRIMARY KEY, data_type TEXT NOT NULL, identifier TEXT UNIQUE, description TEXT DEFAULT '', last_change DATETIME DEFAULT CURRENT_TIMESTAMP, min_x DOUBLE, min_y DOUBLE, max_x DOUBLE, max_y DOUBLE, srs_id INTEGER);
CREATE TABLE gpkg_geometry_columns (table_name TEXT NOT NULL, column_name TEXT NOT NULL, geometry_type_name TEXT NOT NULL, srs_id INTEGER NOT NULL, z TINYINT NOT NULL, m TINYINT NOT NULL, PRIMARY KEY (table_name, column_name));
CREATE TABLE places (id INTEGER PRIMARY KEY, name TEXT NOT NULL, kind TEXT, visitors INTEGER, opened DATE, geom POINT);
CREATE TABLE routes (id INTEGER PRIMARY KEY, name TEXT NOT NULL, kind TEXT, minutes INTEGER, geom LINESTRING);
CREATE TABLE districts (id INTEGER PRIMARY KEY, name TEXT NOT NULL, people INTEGER, geom POLYGON);
CREATE TABLE buildings (id INTEGER PRIMARY KEY, use TEXT, floors INTEGER, geom POLYGON);
CREATE TABLE oddities (id INTEGER PRIMARY KEY, what TEXT NOT NULL, value BLOB);
""")


def head(box=None):
    if box is None:
        return b"GP\0\1" + struct.pack("<i", 4326)
    return b"GP\0\3" + struct.pack("<i4d", 4326, *box)


def box(points):
    xs, ys = [p[0] for p in points], [p[1] for p in points]
    return min(xs), max(xs), min(ys), max(ys)


def run(points):
    return struct.pack("<I", len(points)) + b"".join(struct.pack("<2d", *p) for p in points)


def point(x, y):
    return head() + struct.pack("<BI2d", 1, 1, x, y)


def line(points):
    return head(box(points)) + struct.pack("<BI", 1, 2) + run(points)


def polygon(*rings):
    return head(box(rings[0])) + struct.pack("<BII", 1, 3, len(rings)) + b"".join(run(r) for r in rings)


def near(x, y, by=0.004):
    return round(x + rnd.uniform(-by, by), 6), round(y + rnd.uniform(-by, by), 6)


# Districts: a crooked grid, so that neighbours share their corners.
cols, rows = 5, 4
x0, y0, dx, dy = 122.412, 10.712, 0.034, 0.032
corner = {(i, j): near(x0 + i * dx + j * 0.004, y0 + j * dy, 0.008) for i in range(cols + 1) for j in range(rows + 1)}


def edge(a, b, seen={}):
    """A crooked side, the same for both districts that share it."""
    key = tuple(sorted((a, b)))
    if key not in seen:
        (px, py), (qx, qy) = corner[key[0]], corner[key[1]]
        seen[key] = [corner[key[0]]] + [near(px + (qx - px) * k / 7, py + (qy - py) * k / 7, 0.0011) for k in range(1, 7)] + [corner[key[1]]]
    return seen[key] if key[0] == a else seen[key][::-1]


names = ["Baybay", "Lunhaw", "Sidlangan", "Kahoyan", "Dalan Nuevo", "Suba Norte", "Balas", "Kawayan", "Paraiso", "Tabuk", "Burol", "Hangin", "Tiangge", "Pasil", "Banglid", "Ilawod", "Ilaya", "Sapa", "Talamnan", "Lapuz Bago"]
n = 0
for j in range(rows):
    for i in range(cols):
        ring = []
        for a, b in (((i, j), (i + 1, j)), ((i + 1, j), (i + 1, j + 1)), ((i + 1, j + 1), (i, j + 1)), ((i, j + 1), (i, j))):
            ring += edge(a, b)[:-1]
        ring.append(ring[0])
        rings = [ring]
        if n == 7:
            cx, cy = x0 + (i + 0.55) * dx, y0 + (j + 0.5) * dy
            hole = [(round(cx + 0.006 * math.cos(-k * math.pi / 6), 6), round(cy + 0.005 * math.sin(-k * math.pi / 6), 6)) for k in range(12)]
            rings.append(hole + hole[:1])
        db.execute("INSERT INTO districts VALUES (?, ?, ?, ?)", (n + 1, names[n], rnd.randint(4, 62) * 1000 + rnd.randint(0, 999), polygon(*rings)))
        n += 1

kinds = ["Café", "Church", "Market", "School", "Park", "Museum", "Clinic"]
first = ["Old", "New", "Little", "Golden", "Quiet", "Blue", "Upper", "Lower", "Happy", "Corner"]
last = {"Café": "Beans", "Church": "Chapel", "Market": "Tiangge", "School": "Academy", "Park": "Plaza", "Museum": "House", "Clinic": "Clinic"}
for i in range(160):
    k = rnd.choices(kinds, [9, 4, 5, 6, 5, 2, 3])[0]
    x, y = x0 + rnd.random() * cols * dx + 0.01, y0 + 0.008 + rnd.random() * rows * dy
    db.execute("INSERT INTO places VALUES (?, ?, ?, ?, ?, ?)", (i + 1, f"{rnd.choice(first)} {rnd.choice(names)} {last[k]}", k, int(rnd.lognormvariate(5, 1)), f"{rnd.randint(1950, 2025)}-{rnd.randint(1, 12):02}-{rnd.randint(1, 28):02}", point(round(x, 6), round(y, 6)) if i != 11 else None))


def way(points, steps=9, wobble=0.0012):
    out = [points[0]]
    for a, b in zip(points, points[1:]):
        out += [near(a[0] + (b[0] - a[0]) * k / steps, a[1] + (b[1] - a[1]) * k / steps, wobble) for k in range(1, steps)] + [b]
    return out


routes = [
    ("Morning ferry", "Ferry", 25, [(122.582, 10.692), (122.6, 10.676), (122.618, 10.66)]),
    ("Long ferry", "Ferry", 95, [(122.586, 10.702), (122.64, 10.752), (122.74, 10.77), (122.84, 10.735), (122.91, 10.69)]),
    ("Coast jeepney", "Jeepney", 50, [(122.42, 10.72), (122.47, 10.726), (122.52, 10.724), (122.566, 10.704)]),
    ("Hill jeepney", "Jeepney", 40, [(122.566, 10.704), (122.55, 10.76), (122.522, 10.81), (122.5, 10.842)]),
    ("Ring bus", "Bus", 70, [(122.47, 10.726), (122.46, 10.78), (122.5, 10.82), (122.56, 10.8), (122.57, 10.75), (122.52, 10.724), (122.47, 10.726)]),
]
for i, (name, kind, minutes, pts) in enumerate(routes):
    db.execute("INSERT INTO routes VALUES (?, ?, ?, ?, ?)", (i + 1, name, kind, minutes, line(way(pts))))

uses = ["Home", "Shop", "Office", "Storage"]
for i in range(int(os.environ.get("SNOM_BUILDINGS", 40000))):
    x, y = x0 + 0.01 + rnd.random() * cols * dx, y0 + 0.008 + rnd.random() * rows * dy
    w, h, t = rnd.uniform(4e-5, 2.2e-4), rnd.uniform(4e-5, 1.6e-4), rnd.random() * 1.6
    c, s = math.cos(t), math.sin(t)
    ring = [(x + a * w * c - b * h * s, y + a * w * s + b * h * c) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1), (-1, -1))]
    db.execute("INSERT INTO buildings VALUES (?, ?, ?, ?)", (i + 1, rnd.choices(uses, [12, 4, 2, 1])[0], min(24, 1 + int(rnd.expovariate(0.6))), polygon(ring)))

for table, kind in (("places", "POINT"), ("routes", "LINESTRING"), ("districts", "POLYGON"), ("buildings", "POLYGON")):
    db.execute("INSERT INTO gpkg_contents (table_name, data_type, identifier, srs_id) VALUES (?, 'features', ?, 4326)", (table, table))
    db.execute("INSERT INTO gpkg_geometry_columns VALUES (?, 'geom', ?, 4326, 0, 0)", (table, kind))


def png(w, h, pixel):
    raw = b"".join(b"\0" + b"".join(bytes(pixel(x, y)) for x in range(w)) for y in range(h))
    part = lambda t, b: struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    return b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(raw, 9)) + part(b"IEND", b"")


def sunset(x, y):
    u, v = x / 480, y / 300
    sun = math.hypot((u - 0.62) * 1.6, v - 0.52)
    if v > 0.62:
        k = 0.5 + 0.5 * math.sin(v * 190 + math.sin(u * 22) * 2)
        glow = max(0, 1 - abs(u - 0.62) * 5) * k
        return int(28 + 190 * glow), int(52 + 90 * glow), int(84 + 30 * glow)
    if sun < 0.12:
        return 255, 226, 158
    f = max(0, 1 - sun)
    return int(70 + 180 * f), int(64 + 92 * f), int(112 - 22 * f)


order = {"id": 1042, "placed": "2026-11-03T09:24:00+08:00", "customer": {"name": "Mara Villa", "email": "mara@example.com", "tags": ["regular", "wholesale"]}, "lines": [{"sku": "MNG-01", "name": "Dried mango", "qty": 12, "price": "185.00"}, {"sku": "PNT-07", "name": "Pinya tea", "qty": 3, "price": "240.50"}], "paid": True, "note": None, "ship": {"to": {"type": "Point", "coordinates": [122.5621, 10.7202]}, "by": "ferry"}}
vector = [round(math.sin(i / 5.3) * 0.4 * math.exp(-i / 180) + rnd.gauss(0, 0.05), 6) for i in range(384)]
odd = [
    ("A picture", png(480, 300, sunset)),
    ("JSON", json.dumps(order)),
    ("A vector", json.dumps(vector)),
    ("GeoJSON in plain text", json.dumps({"type": "Polygon", "coordinates": [[[122.52, 10.73], [122.56, 10.735], [122.55, 10.77], [122.515, 10.76], [122.52, 10.73]]]})),
    ("WKT in plain text", "SRID=32651;POINT(451887.47156 1185054.348503)"),
    ("A colour", "#1B6E8C"),
    ("Another colour", "#E8590C"),
    ("Bytes", bytes(range(256)) * 3),
    ("XML", '<order id="1042"><customer>Mara Villa</customer><lines><line sku="MNG-01" qty="12"/><line sku="PNT-07" qty="3"/></lines></order>'),
    ("Far too many digits", "123456789012345678901234567890.123456789012345678901234567890"),
]
for i, (what, value) in enumerate(odd):
    db.execute("INSERT INTO oddities VALUES (?, ?, ?)", (i + 1, what, value))
db.commit()
db.close()
