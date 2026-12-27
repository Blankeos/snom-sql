// Turns the logos of simple-icons (CC0) into triangles the app can paint: node scripts/logos.mjs ICONS_FOLDER EARCUT.js > face/marks.blood
import { readFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
const [folder, cutter] = process.argv.slice(2);
const { default: earcut } = await import(pathToFileURL(cutter));

const LOGOS = [["Postgres", "postgresql"], ["Cockroach", "cockroachlabs"], ["MariaDb", "mariadb"], ["TiDb", "tidb"], ["Sqlite", "sqlite"], ["LibSql", "turso"], ["DuckDb", "duckdb"], ["ClickHouse", "clickhouse"], ["Mongo", "mongodb"], ["Redis", "redis"], ["Cassandra", "apachecassandra"], ["Scylla", "scylladb"], ["Trino", "trino"], ["Surreal", "surrealdb"], ["Snowflake", "snowflake"], ["BigQuery", "googlebigquery"]];
const FAR = 0.035; // How far a straight line may stray from the curve, of 24.

function numbers(s, arc) {
  const out = [];
  let i = 0;
  while (i < s.length) {
    if (/[\s,]/.test(s[i])) { i++; continue; }
    if (arc && (out.length % 7 === 3 || out.length % 7 === 4)) { out.push(+s[i++]); continue; }
    const m = /^[-+]?(\d*\.\d+|\d+\.?)(e[-+]?\d+)?/i.exec(s.slice(i));
    out.push(+m[0]);
    i += m[0].length;
  }
  return out;
}

function rings(d) {
  const all = [];
  let ring = [], x = 0, y = 0, sx = 0, sy = 0, cx = 0, cy = 0, last = "";
  const to = (a, b) => { ring.push([a, b]); x = a; y = b; };
  const cubic = (x1, y1, x2, y2, x3, y3) => {
    const [x0, y0] = [x, y];
    const bend = Math.max(Math.hypot(x0 - 2 * x1 + x2, y0 - 2 * y1 + y2), Math.hypot(x1 - 2 * x2 + x3, y1 - 2 * y2 + y3));
    const n = Math.max(1, Math.ceil(Math.sqrt((0.75 * bend) / FAR)));
    for (let k = 1; k <= n; k++) {
      const t = k / n, u = 1 - t;
      to(u * u * u * x0 + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t * x3, u * u * u * y0 + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y3);
    }
    [cx, cy] = [x2, y2];
  };
  const arc = (rx, ry, turn, large, sweep, ex, ey) => {
    const [x0, y0] = [x, y];
    if (!rx || !ry || (x0 === ex && y0 === ey)) return to(ex, ey);
    const f = (turn * Math.PI) / 180, c = Math.cos(f), s = Math.sin(f);
    const px = (c * (x0 - ex) + s * (y0 - ey)) / 2, py = (-s * (x0 - ex) + c * (y0 - ey)) / 2;
    rx = Math.abs(rx); ry = Math.abs(ry);
    const over = (px / rx) ** 2 + (py / ry) ** 2;
    if (over > 1) { rx *= Math.sqrt(over); ry *= Math.sqrt(over); }
    const q = Math.sqrt(Math.max(0, (rx * rx * ry * ry - rx * rx * py * py - ry * ry * px * px) / (rx * rx * py * py + ry * ry * px * px))) * (large === sweep ? -1 : 1);
    const mx = (q * rx * py) / ry, my = (-q * ry * px) / rx;
    const ox = c * mx - s * my + (x0 + ex) / 2, oy = s * mx + c * my + (y0 + ey) / 2;
    const a0 = Math.atan2((py - my) / ry, (px - mx) / rx);
    let da = Math.atan2((-py - my) / ry, (-px - mx) / rx) - a0;
    if (sweep && da < 0) da += 2 * Math.PI;
    if (!sweep && da > 0) da -= 2 * Math.PI;
    const r = Math.max(rx, ry), n = Math.max(1, Math.ceil(Math.abs(da) / (2 * Math.acos(Math.max(0, 1 - FAR / r)))));
    for (let k = 1; k <= n; k++) { const t = a0 + (da * k) / n; to(ox + rx * Math.cos(t) * c - ry * Math.sin(t) * s, oy + rx * Math.cos(t) * s + ry * Math.sin(t) * c); }
    [x, y] = [ex, ey];
  };
  for (const m of d.matchAll(/([MmLlHhVvCcSsQqTtAaZz])([^MmLlHhVvCcSsQqTtAaZz]*)/g)) {
    let k = m[1];
    const rel = k === k.toLowerCase(), n = numbers(m[2], k === "a" || k === "A");
    const K = k.toUpperCase();
    if (K === "Z") { if (ring.length > 2) all.push(ring); ring = []; x = sx; y = sy; last = K; continue; }
    const size = { M: 2, L: 2, H: 1, V: 1, C: 6, S: 4, Q: 4, T: 2, A: 7 }[K];
    for (let i = 0; i < n.length; i += size) {
      const a = n.slice(i, i + size), dx = rel ? x : 0, dy = rel ? y : 0;
      if (K === "M" && i === 0) { if (ring.length > 2) all.push(ring); ring = []; sx = a[0] + dx; sy = a[1] + dy; to(sx, sy); }
      else if (K === "M" || K === "L") to(a[0] + dx, a[1] + dy);
      else if (K === "H") to(a[0] + dx, y);
      else if (K === "V") to(x, a[0] + dy);
      else if (K === "C") cubic(a[0] + dx, a[1] + dy, a[2] + dx, a[3] + dy, a[4] + dx, a[5] + dy);
      else if (K === "S") { const [rx, ry] = "CS".includes(last) ? [2 * x - cx, 2 * y - cy] : [x, y]; cubic(rx, ry, a[0] + dx, a[1] + dy, a[2] + dx, a[3] + dy); }
      else if (K === "A") arc(a[0], a[1], a[2], a[3], a[4], a[5] + dx, a[6] + dy);
      else throw new Error("no " + K);
      last = K;
    }
  }
  if (ring.length > 2) all.push(ring);
  return all;
}

const area = (r) => r.reduce((s, [x, y], i) => { const [a, b] = r[(i + 1) % r.length]; return s + x * b - a * y; }, 0) / 2;
const inside = ([x, y], r) => { let on = false; for (let i = 0, j = r.length - 1; i < r.length; j = i++) if (r[i][1] > y !== r[j][1] > y && x < ((r[j][0] - r[i][0]) * (y - r[i][1])) / (r[j][1] - r[i][1]) + r[i][0]) on = !on; return on; };

// Points that say nothing are left out.
function thin(r) {
  let out = r.map(([x, y]) => [Math.round(x * 300) / 300, Math.round(y * 300) / 300]).filter((p, i, a) => { const q = a[(i + 1) % a.length]; return Math.hypot(p[0] - q[0], p[1] - q[1]) > 0.02; });
  for (let again = true; again && out.length > 3; ) {
    again = false;
    for (let i = 0; i < out.length && out.length > 3; i++) {
      const [a, b, c] = [out[(i + out.length - 1) % out.length], out[i], out[(i + 1) % out.length]];
      const long = Math.hypot(c[0] - a[0], c[1] - a[1]);
      if (Math.abs((c[0] - a[0]) * (b[1] - a[1]) - (c[1] - a[1]) * (b[0] - a[0])) / (long || 1) < 0.02) { out.splice(i, 1); again = true; }
    }
  }
  return out;
}

// Two letters for a number up to 7224, none of which mean anything in a string.
const LETTERS = [...Array(94).keys()].map((i) => String.fromCharCode(33 + i)).filter((c) => !'"\\$'.includes(c)).slice(0, 85);
const pair = (n) => { const k = Math.max(0, Math.min(7224, Math.round(n * 300))); return LETTERS[Math.floor(k / 85)] + LETTERS[k % 85]; };

let out = `/// The logos of the databases, as triangles. Made by scripts/logos.mjs from simple-icons, which is in the public domain (CC0).
/// The logos themselves belong to their owners; see docs/credits.md.
namespace snom

/// Thirteen letters to a triangle: two for each of its six numbers, and which of its sides are inside the shape.
pub fn logo_of(e: Engine) -> str {
    match e {
`;
for (const [engine, file] of LOGOS) {
  const d = /<path d="([^"]+)"/.exec(readFileSync(`${folder}/${file}.svg`, "utf8"))[1];
  const all = rings(d).map(thin).filter((r) => r.length > 2 && Math.abs(area(r)) > 0.004);
  const deep = all.map((r, i) => all.filter((o, j) => j !== i && Math.abs(area(o)) > Math.abs(area(r)) && inside(r[0], o) && inside(r[Math.floor(r.length / 2)], o)).length);
  let text = "", count = 0;
  all.forEach((r, i) => {
    if (deep[i] % 2) return;
    const holes = all.filter((h, j) => deep[j] === deep[i] + 1 && inside(h[0], r) && Math.abs(area(h)) < Math.abs(area(r)));
    const parts = [r, ...holes], flat = parts.flat(2), starts = [];
    let n = r.length;
    for (const h of holes) { starts.push(n); n += h.length; }
    const edges = new Set();
    let from = 0;
    for (const p of parts) { for (let k = 0; k < p.length; k++) { const a = from + k, b = from + ((k + 1) % p.length); edges.add(`${a},${b}`); edges.add(`${b},${a}`); } from += p.length; }
    const cut = earcut(flat, starts);
    for (let t = 0; t < cut.length; t += 3) {
      const v = [cut[t], cut[t + 1], cut[t + 2]];
      const sharp = [0, 1, 2].reduce((f, k) => f | (edges.has(`${v[k]},${v[(k + 1) % 3]}`) ? 0 : 1 << k), 0);
      text += v.map((k) => pair(flat[2 * k]) + pair(flat[2 * k + 1])).join("") + sharp;
      count++;
    }
  });
  console.error(engine, count);
  out += `        .${engine} => "${text}"\n`;
}
process.stdout.write(out + `        _ => ""\n    }\n}\n`);
