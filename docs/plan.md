# Plan

A database app for the Mac, written in Blood: window, controls and wire protocols. Small, quick, and usable without a mouse.

## What the first spikes showed

| Question | Answer |
| --- | --- |
| Can `ui` scroll a million rows? | Yes. A frame takes about 0.5 ms when only the visible cells are declared. |
| Can it do a code editor? | The built-in one has one colour. Ours draws runs of text on a character grid and handles keys itself. |
| TLS? | Blood's TLS is 1.3 only and unaudited. It is tried first when certificates are checked. The Mac's own TLS does the rest. |
| Postgres? | Yes: SCRAM and MD5 logins, TLS, parameters, stopping a query without losing the connection. |
| SQLite in Blood (`bsqlite`)? | Not yet: no recursive queries, no `EXPLAIN`, and it refuses to write to many real files. The app uses the copy that comes with macOS. |

## How it fits together

- `core/` knows nothing about windows or networks: rows, engines, the SQL lexer, URLs, staged edits, the text buffer, vim keys, completion, files.
- `net/` is one connection: bytes, TLS, time limits, a way to stop.
- `db/` is one file for each protocol, behind `Db`: `open`, `run`, `things`, `shape`, `page`, `count`, `apply`. `Traits` says what an engine can do, and the window only offers that.
- `work/` runs each connection on its own thread and talks to the window through channels.
- `face/` is the window.
- `mac/` is the thin part of macOS that Blood has no door for.

Each connection has two lanes, so a slow query never blocks browsing.

## Order

1. PostgreSQL and SQLite, then the window, then the other engines in the order of the brief.
2. An engine counts as done when `snom-sql --probe URL` passes on a real server. What could not be tried on a real server is marked so.

## Safety

- Passwords are in the Keychain. Nothing that is saved or logged holds one.
- Changes in the grid wait until they are reviewed, then run in one transaction. Each must touch exactly one row.
- `DROP`, `TRUNCATE`, and `DELETE` or `UPDATE` without `WHERE` ask first. In production, every write does.
- Tables open one page at a time.
