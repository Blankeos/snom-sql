#!/usr/bin/env python3
"""Draws the icon: three slabs of ice, a snow crystal on the top one. scripts/icon.py > art/icon.svg"""
from math import cos, sin, pi

FLAT = 0.56  # how much the slabs are seen from the side


def corners(cx, cy, r):
    return [(cx + r * cos(pi / 3 * k), cy + r * FLAT * sin(pi / 3 * k)) for k in range(6)]


def shape(points, fill, r=26, extra=""):
    path = "M" + "L".join(f"{x:.1f} {y:.1f}" for x, y in points) + "Z"
    return f'<path d="{path}" fill="{fill}" stroke="{fill}" stroke-width="{r}" stroke-linejoin="round"{extra}/>'


def slab(cx, cy, r, tall, top, left, front, right):
    p = corners(cx, cy, r)
    down = [(x, y + tall) for x, y in p]
    # Seen from the front: left, front and right faces, then the top.
    out = [shape([p[2], p[3], down[3], down[2]], left), shape([p[0], p[1], down[1], down[0]], right), shape([p[1], p[2], down[2], down[1]], front)]
    return "".join(out + [shape(p, top)])


def crystal(cx, cy, r, color, w):
    d = []
    at = lambda a, b, t: (cx + b * cos(a) * 1.0 + 0 * t, cy + b * sin(a) * FLAT)
    for k in range(6):
        a = pi / 3 * k + pi / 6
        x, y = at(a, r, 0)
        d.append(f"M{cx} {cy}L{x:.1f} {y:.1f}")
        fx, fy = cx + r * 0.56 * cos(a), cy + r * 0.56 * sin(a) * FLAT
        for side in (-1, 1):
            b = a + side * pi / 3.4
            d.append(f"M{fx:.1f} {fy:.1f}l{r * .34 * cos(b):.1f} {r * .34 * sin(b) * FLAT:.1f}")
    return f'<path d="{"".join(d)}" fill="none" stroke="{color}" stroke-width="{w}" stroke-linecap="round"/>'


def squircle(x, y, s, n=5.0):
    pts = []
    for i in range(240):
        t = 2 * pi * i / 240
        c, q = cos(t), sin(t)
        pts.append((x + s / 2 + s / 2 * abs(c) ** (2 / n) * (1 if c >= 0 else -1), y + s / 2 + s / 2 * abs(q) ** (2 / n) * (1 if q >= 0 else -1)))
    return "M" + "L".join(f"{a:.1f} {b:.1f}" for a, b in pts) + "Z"


body = squircle(100, 100, 824)
print(f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
<defs>
<linearGradient id="sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#1F6F8E"/><stop offset="1" stop-color="#0B2C3D"/></linearGradient>
<linearGradient id="top" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#FFFFFF"/><stop offset="1" stop-color="#DDF1F8"/></linearGradient>
<filter id="soft" x="-20%" y="-20%" width="140%" height="150%"><feGaussianBlur stdDeviation="14"/></filter>
<clipPath id="in"><path d="{body}"/></clipPath>
</defs>
<path d="{body}" transform="translate(0 12)" fill="#04141c" opacity=".35" filter="url(#soft)"/>
<path d="{body}" fill="url(#sky)"/>
<g clip-path="url(#in)">
<ellipse cx="512" cy="752" rx="300" ry="96" fill="#04141c" opacity=".45" filter="url(#soft)"/>
{slab(512, 622, 240, 66, "#93CBDF", "#2A7F9F", "#3790B0", "#246F8D")}
{slab(512, 490, 240, 66, "#BFE4F0", "#4C9FBC", "#5DB0CC", "#3F8CA9")}
{slab(512, 358, 240, 66, "url(#top)", "#86C3D8", "#97D0E3", "#6FB0C8")}
{crystal(512, 358, 168, "#2B86A6", 19)}
</g></svg>''')
