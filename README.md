<img src="art/icon.svg" width="96" alt="">

# snom-sql

A small, quick database app for the Mac. One window for 23 databases, usable without a mouse, free and offline: no account, no telemetry, no paid tier. Written in [Blood](https://github.com/anomalyco/blood), window and wire protocols included.

![Rows of a table](docs/pictures/grid.png)

- **Connections.** Paste a URL. TLS, SSH tunnels through your own `ssh`, passwords in the Keychain.
- **Rows.** Sort, filter, follow foreign keys, edit in place. Changes wait until you have read the SQL, then run in one transaction where the database has them.
- **Large results.** 1,000,000 rows by 100 columns, or 1,000 rows by 10,000, scroll in under 4 ms a picture on an Apple M6 with 16 GB. Memory gives out first: from about 200 million cells, or 3 GB, scrolling can stutter. [How it was measured](docs/design.md#speed).
- **Queries.** Highlighting, completion, tabs that come back, history, saved queries, several results, stop.
- **Ask.** Say what you want and get a change to accept or discard, from a coding agent you already use or any OpenAI-compatible API. It never runs anything. [What is sent, and what is not](docs/asking.md).
- **Maps.** Shapes from PostGIS, MySQL, GeoPackage, MongoDB and [others](docs/databases.md#shapes) on a map that works offline. Colour them by a column, find a row by its shape, edit as WKT or GeoJSON, export `.geojson`.
- **Values.** JSON folds, vectors draw, pictures show, enums offer their words, and no number loses a digit.
- **Structure.** Columns, indexes, keys both ways, and changes with the SQL in view.
- **Files.** Import and export CSV, JSON and SQL.
- **Careful.** Read-only connections, production marked and confirmed, a question before anything is dropped or emptied.
- **Yours.** Six themes, each light and dark, following the Mac if you like, or [your own from a few colours](docs/themes.md). Vim keys, a command palette (`⌘K`), and every shortcut under `⌘/`.

![Made-up districts, coloured by how many live there](docs/pictures/map.png)

![Four of the themes](docs/pictures/themes.png)

[Which databases, and how well each was tried](docs/databases.md)

## Run it

Needs macOS 15 and Blood 0.0.25.

```sh
just build && build/snom-sql   # or: blood run
scripts/bundle.sh              # dist/snom-sql.app, signed for this Mac only
```

DuckDB files also need its library: `brew install duckdb`.

## Work on it

```sh
scripts/demo 1280x800 Dark fjord   # a made-up shop and map, away from your own settings
just test     # unit tests
just e2e      # drives the app with real keys and looks at the data afterwards
build/dev --probe postgres://user:pass@localhost/db   # one driver against a real server
```

[How it fits together](docs/design.md) · [Credits](docs/credits.md) · The [first snom-sql](https://github.com/Blankeos/snom-sql-old) was Tauri and SolidJS.
