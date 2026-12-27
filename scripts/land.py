#!/usr/bin/env python3
"""Packs Natural Earth's land and big lakes (public domain) into core/land.blood: scripts/land.py LAND.geojson LAKES.geojson

Get ne_10m_land.geojson and ne_10m_lakes.geojson from https://www.naturalearthdata.com or its GitHub mirror.
Corners closer than TOLERANCE degrees (about 700 m) to a straight line are dropped, twice that near the poles. What is left is written as steps from corner to corner:
one letter for a short step, two or four for a longer one.
"""
import json
import math
import sys

UNIT = 0.0025
TOLERANCE = 0.0064
# Printable letters that need no escaping in a Blood string.
LETTERS = [chr(c) for c in range(33, 127) if chr(c) not in '"$\\`']
assert len(LETTERS) == 90


def number(n):
    z = n * 2 if n >= 0 else -n * 2 - 1
    if z < 62:
        return LETTERS[z]
    z -= 62
    if z < 24 * 90:
        return LETTERS[62 + z // 90] + LETTERS[z % 90]
    z -= 24 * 90
    assert z < 4 * 90 * 90 * 90
    return LETTERS[86 + z // 729000] + LETTERS[z // 8100 % 90] + LETTERS[z // 90 % 90] + LETTERS[z % 90]


def thin(ring, tolerance):
    # A degree along a parallel is shorter the farther it is from the equator.
    middle = sum(p[1] for p in ring) / len(ring)
    k = math.cos(math.radians(min(abs(middle), 80)))
    if abs(middle) > 58:
        tolerance *= 2
    flat = [(x * k, y) for x, y in ring]
    keep = [False] * len(ring)
    keep[0] = keep[-1] = True
    # A ring starts where it ends, so it is cut in two at its farthest corner first.
    far = max(range(len(ring)), key=lambda i: (flat[i][0] - flat[0][0]) ** 2 + (flat[i][1] - flat[0][1]) ** 2)
    keep[far] = True
    todo = [(0, far), (far, len(ring) - 1)]
    while todo:
        a, b = todo.pop()
        if b - a < 2:
            continue
        (x0, y0), (x1, y1) = flat[a], flat[b]
        dx, dy = x1 - x0, y1 - y0
        size = (dx * dx + dy * dy) ** 0.5
        best, at = 0, a
        for i in range(a + 1, b):
            x, y = flat[i]
            d = abs(dx * (y - y0) - dy * (x - x0)) / size if size else ((x - x0) ** 2 + (y - y0) ** 2) ** 0.5
            if d > best:
                best, at = d, i
        if best > tolerance:
            keep[at] = True
            todo += [(a, at), (at, b)]
    return [p for p, k in zip(ring, keep) if k]


def rings(path, least):
    for f in json.load(open(path))["features"]:
        g = f["geometry"]
        if not g:
            continue
        for polygon in g["coordinates"] if g["type"] == "MultiPolygon" else [g["coordinates"]]:
            for k, ring in enumerate(polygon):
                size = abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(ring, ring[1:]))) / 2
                if size >= least:
                    yield k, ring


def pack(path, least, inside_too):
    out, count, corners = [], 0, 0
    x = y = 0
    for k, ring in rings(path, least):
        if k and not inside_too:
            continue
        steps = []
        for px, py in thin([(p[0], p[1]) for p in ring], TOLERANCE):
            q = (round(px / UNIT), round(py / UNIT))
            if not steps or steps[-1] != q:
                steps.append(q)
        if len(steps) < 4:
            continue
        steps.pop()
        out.append(number(len(steps)))
        for qx, qy in steps:
            out.append(number(qx - x) + number(qy - y))
            x, y = qx, qy
        count += 1
        corners += len(steps)
    print(path.split("/")[-1], count, "rings", corners, "corners", len("".join(out)), "bytes", file=sys.stderr)
    return "".join(out)


land = pack(sys.argv[1], 0.00004, True)
lakes = pack(sys.argv[2], 0.05, False)
with open("core/land.blood", "w") as f:
    f.write(f"""/// Land and big lakes for the ground of a map, from Natural Earth (public domain). Made by scripts/land.py.
namespace snom

/// One step in these is this many degrees.
pub const LAND_UNIT: f64 = {UNIT}
pub const LAND: str = "{land}"
pub const LAKES: str = "{lakes}"
""")
