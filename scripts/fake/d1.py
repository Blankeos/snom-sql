#!/usr/bin/env python3
"""A stand-in for Cloudflare's D1 API, written from its documentation: d1.py [PORT]

It keeps each database in SQLite and answers like the real one: a batch is one transaction, numbers pass through a
double, blobs are lists, and what D1 forbids is forbidden. `calls` holds every request, for tests to look at."""
import hashlib, json, math, re, sqlite3, sys, threading, time, uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

ACCOUNT = "0123456789abcdef0123456789abcdef"
SHOP, LOGS = "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee", "bbbbbbbb-bbbb-4ccc-8ddd-eeeeeeeeeeee"
WHOLE, READER = "pretend-token", "pretend-reader"
NO_BEGIN = ("To execute a transaction, please use the state.storage.transaction() or state.storage.transactionSync() APIs instead of the SQL "
            "BEGIN TRANSACTION or SAVEPOINT statements.")
DENIED = {sqlite3.SQLITE_ATTACH, sqlite3.SQLITE_DETACH, sqlite3.SQLITE_CREATE_TEMP_TABLE, sqlite3.SQLITE_CREATE_TEMP_VIEW, sqlite3.SQLITE_CREATE_TEMP_TRIGGER}
PRAGMAS = {"table_info", "table_xinfo", "table_list", "index_list", "index_info", "index_xinfo", "foreign_key_list", "foreign_key_check", "foreign_keys",
           "defer_foreign_keys", "quick_check", "optimize", "case_sensitive_like", "ignore_check_constraints", "legacy_alter_table", "recursive_triggers"}


class Refused(Exception):
    def __init__(self, status, code, message, **more):
        self.status, self.code, self.message, self.more = status, code, message, more


def through_double(v):
    """What JSON.stringify makes of a value that SQLite gave to JavaScript."""
    if isinstance(v, bytes):
        return list(v)
    if isinstance(v, (int, float)):
        f = float(v)
        if not math.isfinite(f):
            return None
        return shortest(f)
    return v


def shortest(f):
    if f != int(f) or abs(f) >= 1e21:
        return f
    # JavaScript writes the fewest digits that name the double, then zeros.
    digits, _, power = repr(f).partition("e")
    if not power:
        return int(f)
    whole, _, rest = digits.lstrip("-").partition(".")
    return int(("-" if f < 0 else "") + (whole + rest).ljust(len(whole) + int(power), "0"))


class Base:
    def __init__(self, name):
        self.name = name
        self.db = sqlite3.connect(":memory:", check_same_thread=False, isolation_level=None)
        self.db.text_factory = lambda b: b.decode("utf-8", "replace")
        self.db.execute("PRAGMA foreign_keys = ON")
        self.db.executescript("CREATE TABLE _cf_KV (key TEXT PRIMARY KEY, value BLOB) WITHOUT ROWID")
        # Older Pythons cannot take an authorizer away again, so it is told when to look.
        self.strict = False
        self.db.set_authorizer(self.allow)
        self.lock = threading.Lock()
        self.uploads, self.job = {}, None

    def allow(self, what, a, b, base, by):
        if not self.strict:
            return sqlite3.SQLITE_OK
        if what in DENIED:
            return sqlite3.SQLITE_DENY
        if what == sqlite3.SQLITE_PRAGMA and a not in PRAGMAS:
            return sqlite3.SQLITE_DENY
        if what == sqlite3.SQLITE_FUNCTION and b in ("sqlite_version", "load_extension", "sqlite_source_id"):
            return sqlite3.SQLITE_DENY
        if what in (sqlite3.SQLITE_READ, sqlite3.SQLITE_UPDATE, sqlite3.SQLITE_INSERT, sqlite3.SQLITE_DELETE) and str(a).startswith("_cf_"):
            return sqlite3.SQLITE_DENY
        return sqlite3.SQLITE_OK

    def one(self, sql, params):
        bare = re.sub(r"--[^\n]*|/\*.*?\*/", " ", sql, flags=re.S).strip()
        if not bare:
            raise Refused(400, 7500, "SQL code did not contain a statement.")
        if re.match(r"(?i)(begin|commit|end|rollback|savepoint|release)\b", bare):
            raise Refused(400, 7500, NO_BEGIN)
        if len(sql.encode()) > 100_000:
            raise Refused(400, 7500, "statement too long: SQLITE_TOOBIG")
        if len(params) > 100:
            raise Refused(400, 7500, "too many SQL variables: SQLITE_ERROR")
        if re.search(r"(?i)\blike\b", bare) and any(len(str(p).encode()) > 50 for p in [*params, *re.findall(r"(?i)like\s+'([^']*)'", bare)]):
            raise Refused(400, 7500, "LIKE or GLOB pattern too complex: SQLITE_ERROR")
        before = self.db.total_changes
        try:
            cursor = self.db.execute(sql, params)
            rows = cursor.fetchall()
        except (sqlite3.Error, sqlite3.Warning) as e:
            text = str(e)
            near = re.match(r'near "(.*?)": syntax error', text)
            place = f" at offset {len(sql[:sql.find(near[1])].encode())}" if near and near[1] in sql else ""
            if text.startswith("not authorized") or text.startswith("access to"):
                raise Refused(400, 7500, "not authorized: SQLITE_AUTH")
            kind = "SQLITE_CONSTRAINT" if "constraint failed" in text else "SQLITE_ERROR"
            raise Refused(400, 7500, f"{text}{place}: {kind}")
        if len(cursor.description or []) > 100:
            raise Refused(400, 7500, "too many columns in result set: SQLITE_ERROR")
        changes = self.db.total_changes - before
        return {"results": {"columns": [c[0] for c in cursor.description or []], "rows": [[through_double(v) for v in r] for r in rows]}, "success": True,
                "meta": {"served_by": "stand-in", "duration": 0.1, "changes": changes, "last_row_id": 0, "changed_db": changes > 0, "size_after": 4096, "rows_read": len(rows), "rows_written": changes}}

    def batch(self, queries):
        with self.lock:
            if self.job:
                raise Refused(400, 7500, "D1 DB is overloaded. Requests queued for too long.")
            self.db.execute("BEGIN")
            self.strict = True
            done = False
            try:
                out = [self.one(q["sql"], q.get("params") or []) for q in queries]
                done = True
            finally:
                self.strict = False
                if not done and self.db.in_transaction:
                    self.db.execute("ROLLBACK")
            try:
                self.db.execute("COMMIT")
            except sqlite3.Error as e:
                self.db.execute("ROLLBACK")
                raise Refused(400, 7500, f"{e}: SQLITE_CONSTRAINT")
            return out

    def load(self, sql):
        """What an import does with a file: everything, or nothing."""
        self.db.execute("BEGIN")
        count, part = 0, ""
        try:
            for piece in re.split(r"(?<=;)", sql):
                part += piece
                if not sqlite3.complete_statement(part):
                    continue
                if re.match(r"(?is)\s*(begin|commit)\b", part):
                    raise sqlite3.OperationalError(NO_BEGIN)
                if len(part.encode()) > 100_000:
                    raise sqlite3.OperationalError("statement too long: SQLITE_TOOBIG")
                self.db.execute(part)
                count, part = count + 1, ""
            if part.strip():
                self.db.execute(part)
            self.db.execute("COMMIT")
        except sqlite3.Error as e:
            if self.db.in_transaction:
                self.db.execute("ROLLBACK")
            return {"status": "error", "success": False, "error": str(e), "errors": [str(e)], "messages": [], "type": "import"}
        return {"status": "complete", "success": True, "messages": [f"Processed {count} queries."], "type": "import",
                "result": {"num_queries": count, "final_bookmark": "b2", "meta": {"duration": 1, "rows_read": 0, "rows_written": 0}}}


class Api(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def give(self, status, body, **head):
        text = body if isinstance(body, bytes) else json.dumps(body, ensure_ascii=False, separators=(",", ":")).encode()
        self.send_response(status)
        for k, v in {"Content-Type": "application/json", "Content-Length": str(len(text)), **head}.items():
            self.send_header(k.replace("_", "-"), v)
        self.end_headers()
        self.wfile.write(text)

    def handle_all(self):
        size = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(size)
        s = self.server
        s.calls.append((self.command, self.path, raw))
        try:
            if s.mood == "slow" and self.path.endswith("/raw"):
                time.sleep(3)
            if s.busy_at and len(s.calls) >= s.busy_at:
                s.busy_at = 0
                raise Refused(429, 10429, "Rate limited. Please wait and consider throttling your request speed", retry_after="1")
            if s.mood == "busy":
                raise Refused(429, 10429, "Rate limited. Please wait and consider throttling your request speed", retry_after="42")
            if s.mood == "down":
                return self.give(502, b"<html>Bad gateway</html>", Content_Type="text/html")
            if s.mood == "big" and self.path.endswith("/raw"):
                raise Refused(413, 7500, "")
            self.answer(raw)
        except Refused as e:
            self.give(e.status, {"errors": [{"code": e.code, "message": e.message}], "messages": [], "success": False, "result": None}, **e.more)

    do_GET = do_POST = do_PUT = do_DELETE = handle_all

    def fine(self, result, status=200, **more):
        self.give(status, {"errors": [], "messages": [], "success": True, "result": result, **more})

    def answer(self, raw):
        s, url = self.server, urlsplit(self.path)
        parts = url.path.strip("/").split("/")
        if parts[0] == "upload":
            # The place a file is sent to is not the API, and must never see the token.
            assert "Authorization" not in self.headers, "the token went to the file store"
            etag = hashlib.md5(raw).hexdigest()
            s.files[parts[1]] = raw
            return self.give(200, b"", ETag=f'"{etag}"')
        if parts[:3] != ["client", "v4", "accounts"] or parts[4:6] != ["d1", "database"]:
            raise Refused(404, 7003, "No route for the URI")
        token = (self.headers.get("Authorization") or "").removeprefix("Bearer ")
        if token not in (WHOLE, READER) or parts[3] != ACCOUNT:
            raise Refused(401 if token not in (WHOLE, READER) else 403, 10000, "Authentication error")
        if len(parts) == 6 and self.command == "POST":
            if token == READER:
                raise Refused(403, 10000, "Authentication error")
            name, new = json.loads(raw)["name"], str(uuid.uuid4())
            s.bases[new] = Base(name)
            return self.fine({"uuid": new, "name": name, "version": "production"})
        if len(parts) == 6:
            q = {k: v[0] for k, v in parse_qs(url.query).items()}
            page, per = int(q.get("page", 1)), min(int(q.get("per_page", 1000)), s.page)
            all_ = [{"uuid": k, "name": b.name, "version": "production", "created_at": "2026-01-01T00:00:00Z"} for k, b in s.bases.items() if q.get("name", "") in b.name]
            some = all_[(page - 1) * per:page * per]
            return self.fine(some, result_info={"count": len(some), "page": page, "per_page": per, "total_count": len(all_)})
        base = s.bases.get(parts[6])
        if not base:
            raise Refused(404, 7404, f"The database {parts[6]} could not be found")
        if len(parts) == 7 and self.command == "DELETE":
            del s.bases[parts[6]]
            return self.fine(None)
        if len(parts) == 7:
            return self.fine({"uuid": parts[6], "name": base.name, "version": "production", "num_tables": 1, "file_size": 4096})
        body = json.loads(raw)
        if parts[7] == "raw":
            queries = body["batch"] if "batch" in body else [body]
            if token == READER and any(re.match(r"(?i)\s*(insert|update|delete|replace|create|drop|alter)\b", q["sql"]) for q in queries):
                raise Refused(403, 10000, "Authentication error")
            return self.fine(base.batch(queries))
        if parts[7] == "import":
            if token == READER:
                raise Refused(403, 10000, "Authentication error")
            return self.load(base, body)
        raise Refused(404, 7003, "No route for the URI")

    def load(self, base, body):
        s = self.server
        if body["action"] == "init":
            name = f"{body['etag']}.sql"
            return self.fine({"filename": name, "upload_url": f"http://127.0.0.1:{s.server_port}/upload/{name}?X-Amz-Signature=pretend", "success": True, "type": "import", "messages": []})
        if body["action"] == "ingest":
            text = s.files[body["filename"]]
            assert hashlib.md5(text).hexdigest() == body["etag"]
            base.job = {"text": text.decode(), "polls": 0}
            return self.fine({"at_bookmark": "b0", "status": "active", "success": True, "type": "import", "messages": ["Started"]}, status=202)
        if not base.job:
            return self.fine({"success": False, "error": "Not currently importing anything.", "type": "import", "messages": []})
        base.job["polls"] += 1
        if base.job["polls"] < 2:
            return self.fine({"at_bookmark": "b1", "status": "active", "success": True, "type": "import", "messages": ["Processing"]}, status=202)
        end = base.load(base.job["text"])
        base.job = None
        self.fine(end)


def d1(port=0, more=0):
    """Starts one on a thread. `more` adds databases that hold nothing, so that lists have pages."""
    s = ThreadingHTTPServer(("127.0.0.1", port), Api)
    s.daemon_threads = True
    s.calls, s.files, s.mood, s.page, s.busy_at = [], {}, "", 1000, 0
    s.bases = {SHOP: Base("shop"), LOGS: Base("logs")}
    for i in range(more):
        s.bases[f"cccccccc-bbbb-4ccc-8ddd-{i:012d}"] = Base(f"more-{i:03d}")
    threading.Thread(target=s.serve_forever, daemon=True).start()
    s.url = lambda base=SHOP, token=WHOLE, account=ACCOUNT: f"d1://{account}:{token}@127.0.0.1:{s.server_port}/{base}?sslmode=disable"
    return s


if __name__ == "__main__":
    server = d1(int(sys.argv[1]) if len(sys.argv) > 1 else 0)
    print(server.url(), flush=True)
    threading.Event().wait()
