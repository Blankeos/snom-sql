// The same API as d1.py, in front of the engine D1 really runs on: a SQLite object in Cloudflare's workerd.
//
//     npm install --prefix DIR miniflare
//     MINIFLARE=DIR node scripts/fake/d1_real.mjs PORT
import { createRequire } from "node:module";
import { createHash } from "node:crypto";
import http from "node:http";
import path from "node:path";
const { Miniflare, convertV4MiniflareOptions: v4 = (x) => x } = createRequire(path.resolve(process.env.MINIFLARE, "x.js"))("miniflare");

// Miniflare leaves a folder where it runs.
process.chdir(process.env.MINIFLARE);
const ACCOUNT = "0123456789abcdef0123456789abcdef", TOKEN = "pretend-token";
const bases = { "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee": "shop", "bbbbbbbb-bbbb-4ccc-8ddd-eeeeeeeeeeee": "logs" };
// Runs statements the way Miniflare's own D1 does: a batch is one storage transaction.
const script = `
import { DurableObject } from "cloudflare:workers";
export class Base extends DurableObject {
  async fetch(r) {
    const { queries, file } = await r.json(), sql = this.ctx.storage.sql;
    const count = () => [...sql.exec("SELECT total_changes()").raw()][0][0];
    try {
      return Response.json(await this.ctx.storage.transaction(async () => {
        // The app writes one statement to a line, or ends it with one.
        if (file !== undefined) { for (const one of file.split(";\\n")) if (one.trim()) sql.exec(one); return []; }
        return queries.map(q => {
          const before = count(), c = sql.exec(q.sql, ...(q.params ?? [])), columns = c.columnNames;
          const rows = [...c.raw()].map(x => x.map(v => v instanceof ArrayBuffer ? [...new Uint8Array(v)] : v));
          const changes = count() - before;
          return { results: { columns, rows }, success: true, meta: { served_by: "workerd", duration: 0.1, changes, last_row_id: 0, changed_db: changes > 0, size_after: sql.databaseSize, rows_read: c.rowsRead, rows_written: c.rowsWritten } };
        });
      }));
    } catch (e) { return Response.json({ error: String(e?.message ?? e) }); }
  }
}
export default { fetch(r, env) { return env.D.get(env.D.idFromName(new URL(r.url).pathname)).fetch(r); } }`;
const mf = new Miniflare(v4({ name: "d1", modules: true, script, durableObjects: { D: { className: "Base", useSQLite: true } }, compatibilityDate: "2026-01-01" }));
await mf.ready;
const inside = async (base, what) => (await mf.dispatchFetch(`http://d1/${base}`, { method: "POST", body: JSON.stringify(what) })).text();

const files = {}, jobs = {};
http.createServer(async (q, s) => {
  const parts = [];
  for await (const c of q) parts.push(c);
  const raw = Buffer.concat(parts), url = new URL(q.url, "http://x"), at = url.pathname.split("/").filter(Boolean);
  const give = (code, text, head = {}) => { s.writeHead(code, { "content-type": "application/json", ...head }); s.end(text); };
  const bad = (code, n, message) => give(code, JSON.stringify({ errors: [{ code: n, message }], messages: [], success: false, result: null }));
  const fine = (result, more = {}) => give(200, JSON.stringify({ errors: [], messages: [], success: true, result, ...more }));
  if (at[0] === "upload") { files[at[1]] = raw.toString(); return give(200, "", { etag: `"${createHash("md5").update(raw).digest("hex")}"` }); }
  if (q.headers.authorization !== `Bearer ${TOKEN}` || at[3] !== ACCOUNT) return bad(401, 10000, "Authentication error");
  if (at.length === 6) {
    const all = Object.entries(bases).filter(b => b[1].includes(url.searchParams.get("name") ?? "")).map(([uuid, name]) => ({ uuid, name }));
    return fine(all, { result_info: { count: all.length, page: 1, per_page: 1000, total_count: all.length } });
  }
  const base = at[6];
  if (!bases[base]) return bad(404, 7404, `The database ${base} could not be found`);
  if (at.length === 7) return fine({ uuid: base, name: bases[base] });
  const body = JSON.parse(raw);
  if (at[7] === "import") {
    if (body.action === "init") return fine({ filename: `${body.etag}.sql`, upload_url: `http://127.0.0.1:${port}/upload/${body.etag}.sql`, success: true, type: "import", messages: [] });
    if (body.action === "ingest") { jobs[base] = files[body.filename]; return fine({ at_bookmark: "b0", status: "active", success: true, type: "import", messages: [] }); }
    const said = JSON.parse(await inside(base, { file: jobs[base] }));
    return fine(said.error ? { status: "error", success: false, error: said.error, type: "import" } : { status: "complete", success: true, type: "import", messages: [] });
  }
  const text = await inside(base, { queries: body.batch ?? [body] });
  if (text[0] !== "[") return bad(400, 7500, text[0] === "{" ? JSON.parse(text).error : text);
  // As it came from the engine, so that no number is written twice.
  give(200, `{"errors":[],"messages":[],"success":true,"result":${text}}`);
}).listen(Number(process.argv[2] ?? 0), "127.0.0.1", function () { globalThis.port = this.address().port; console.log(`d1://${ACCOUNT}:${TOKEN}@127.0.0.1:${port}/${Object.keys(bases)[0]}?sslmode=disable`); });
