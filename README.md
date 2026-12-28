<img src="art/icon.svg" width="96" alt="">

# snom-sql

A small, quick database app for the Mac and Linux. One window for 24 databases, usable without a mouse, free and offline: no account, no telemetry, no paid tier. Written in [Blood](https://github.com/anomalyco/blood), window and wire protocols included.

![Logos of 24 databases, a diagram of a shop's tables with the links of one of them picked out, districts on a map coloured by a column, a JSON value folded open, a query rewritten by an AI for you to accept (Claude Code, Codex, OpenCode or any ACP agent), six themes, a 5.9 MB download, free](docs/pictures/features.webp)

**Works with 24 databases:** PostgreSQL, MySQL, SQLite, MongoDB, SQL Server, MariaDB, Redis, ClickHouse, DuckDB, Oracle, Snowflake, BigQuery, DynamoDB, Amazon Redshift, Cassandra, Turso (libSQL), Cloudflare D1, CockroachDB, ScyllaDB, Trino, TiDB, SurrealDB, Firebird, Greengage. [How well each was tried](docs/databases.md).

## Install

**On a Mac** with Apple silicon and macOS 15 or later:

```sh
brew install --cask blankeos/tap/snom-sql
```

Or [download the app](https://github.com/Blankeos/snom-sql/releases/latest/download/snom-sql-aarch64-apple-darwin.zip), or [build it yourself](#build-it-yourself). DuckDB files also need its library: `brew install duckdb`.

**On Linux (beta)**, download it for [x86_64](https://github.com/Blankeos/snom-sql/releases/latest/download/snom-sql-x86_64-linux.tar.gz) or [arm64](https://github.com/Blankeos/snom-sql/releases/latest/download/snom-sql-aarch64-linux.tar.gz), unpack it and run `snom-sql`, or `install.sh` to have it among your apps. It has not been tried on a real desktop yet: [what it needs and what was tried](docs/platforms.md).

**First launch on a Mac.** snom-sql is not notarized by Apple, so macOS blocks it. Open it once and close the warning, then go to **System Settings > Privacy & Security** and click **Open Anyway**. macOS asks again after each update.

**Updates.** Once a day the app asks GitHub which version is the latest, and sends nothing else. It only tells you. Settings turns that off.

**Removing it.** `brew uninstall --zap snom-sql`, or `install.sh --remove` on Linux. The first also removes its settings. Saved passwords stay in the Keychain or keyring, as "snom-sql connection".

## What it does

- **Connections.** Paste a URL. TLS, SSH tunnels through your own `ssh`, passwords in the Keychain or your keyring.
- **Rows.** Sort, filter, follow foreign keys, edit in place. Changes wait until you have read the SQL, then run in one transaction where the database has them.
- **Fast.** 1,000,000 rows by 100 columns, or 1,000 rows by 10,000, scroll in under 4 ms a frame on an Apple M6. Memory gives out first: from about 200 million cells, or 3 GB, scrolling can stutter. [Measured](docs/design.md#speed).
- **Queries.** Highlighting, completion that knows your keys, values and functions, tabs that come back, history, saved queries, several results, stop.
- **Ask.** Say what you want and get a change to accept or discard, from a coding agent you already use or any OpenAI-compatible API. It never runs anything. [What is sent, and what is not](docs/asking.md).
- **Maps.** Shapes from PostGIS, MySQL, GeoPackage, MongoDB and [others](docs/databases.md#shapes) on a map that works offline. Colour them by a column, find a row by its shape, edit as WKT or GeoJSON, export `.geojson`.
- **Values.** JSON folds, vectors draw, pictures show, enums offer their words, and no number loses a digit.
- **Structure.** Columns, indexes, keys both ways, and changes with the SQL in view.
- **Diagram.** Every table and the keys between them, laid out for you, for a database or one schema. Drag cards, show only what is near a table, export PNG, SVG or Mermaid. [2,000 tables stay smooth](docs/design.md#speed).
- **Files.** Import CSV, JSON and SQL. Export CSV, [Excel](docs/databases.md#excel), JSON and SQL.
- **Backups.** Back up and restore whole databases with their own tools, like `pg_dump` and `mongodump`. [Which, and how](docs/databases.md#backing-up-and-restoring).
- **Careful.** Read-only connections, production marked and confirmed, a question before anything is dropped or emptied.
- **Yours.** Six themes, each light and dark, following the system if you like, or [your own from a few colours](docs/themes.md). Vim keys, a command palette (`⌘K`) that also finds any table or column, and every shortcut under `⌘/`. On Linux, `⌘` is Ctrl.

## Build it yourself

Needs [Blood](https://github.com/anomalyco/blood) 0.0.25, and [a few more things on Linux](docs/platforms.md#building). An app you build on your own Mac opens without the warning.

```sh
blood pkg fetch                # once
just build && build/snom-sql   # or: blood run
scripts/bundle.sh              # dist/snom-sql.app
```

## Work on it

```sh
scripts/demo 1280x800 Dark fjord   # a made-up shop and map, away from your own settings
just test     # unit tests
just e2e      # drives the app with real keys and looks at the data afterwards
build/dev --probe postgres://user:pass@localhost/db   # one driver against a real server
```

[How it fits together](docs/design.md) · [Credits](docs/credits.md) · The [first snom-sql](https://github.com/Blankeos/snom-sql-old) was Tauri and SolidJS.

## License

[MIT](LICENSE). The database names and logos belong to their owners, who have no part in this app.
