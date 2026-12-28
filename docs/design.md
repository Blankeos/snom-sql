# Design

## Why it is built this way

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
- `mac/` is the thin part of macOS that Blood has no door for. Linux or Windows would need their own copy of it. Neither has been built yet.

Shapes from every database become one type, `Geo` in `core/geo.blood`. `core/earth.blood` knows the systems of coordinates, `core/atlas.blood` gathers the shapes of a result, and `core/paint.blood` draws them into a picture on a thread of its own. The window moves that picture while the next one is made, and nothing is ever fetched. `core/closer.blood` does the same for the other values: it reads the beginning, with limits, away from drawing.

Suggestions start with `core/scope.blood`, which reads a half-written statement into queries and what each of them reads from. `core/suggest.blood` then offers what the place of the caret can name. A list that opened by itself is `quiet`: nothing in it is chosen, so Return, Tab and Escape mean what they always do. Columns are fetched when a table is first named, and the functions of a database once, after the first columns.

A diagram starts with three questions to the catalogue (`db/plan.blood`) instead of a few for each table. `core/arrange.blood` gathers linked tables into groups and decides who stands beside whom, `core/route.blood` leads every link through the gutters between cards and never under one, and `core/board_note.blood` remembers the outcome by the names of tables, so a diagram looks the same the next time. The window draws each card once and then moves it. From far away only names are drawn, and from farther only blocks.

The palette finds columns too. The first time it opens, `db/columns.blood` asks for the columns of all tables with one question, and `core/columns.blood` keeps each name once with the tables that have it. Snowflake and BigQuery would bill for that question, and DynamoDB, SurrealDB, MongoDB and Redis have no list to ask for, so there it knows the columns of the tables you opened. The list is asked for again after a reload or a change of structure.

Each connection has two lanes, so a slow query never blocks browsing.

## How it looks

- Data comes first. Two flat tones, no boxes, and no lines between rows. A line only where something scrolls under something else.
- Tabs share the line with the window's buttons, so rows start 72 points from the top. What a table can do is in one line below it. The rest is behind `…`, in the palette and on a key.
- What moves is on a spring that leaves from wherever it is, so nothing has to finish first. A list has one highlight and it travels. `face/moving.blood` has the speeds, and with less motion asked for, things arrive at once.
- `face/look.blood` is the only place with colours, corners, spacing and text sizes. A theme is a background, a text colour and an accent for each side. Everything else is mixed from those until it is readable, and `face/theme_tests.blood` measures the contrast of every theme.
- [Themes from a file](themes.md) go the same way.

## Trying things

- `scripts/demo 1280x800 [Light|Dark|System] [theme]` opens a window of that size on a made-up shop and made-up places, with its own settings.

- `--probe URL` runs one driver through everything it claims. An engine counts as done when that passes on a real server. What was not tried on one is marked in the connection form and in [databases.md](databases.md).
- `scripts/play STEPS SHOTS [URL or file]` plays keys and clicks off screen and saves pictures. It uses a settings folder of its own and never touches the Keychain. Between `film on` and `film off` it saves sixty pictures for every second, one for each step.
- `scripts/collage` makes the picture at the top of the README from the app itself. Run it again after each release.
- `scripts/e2e` does that for the things that must not go wrong, then looks at the data.

## Speed

A release build on an Apple M6, December 2026:

| | |
| --- | --- |
| Launch to a window with a database open | about 0.1 s |
| Memory with a table open | about 110 MB |
| Idle | about 0.1 % of one core |
| Scrolling a result of 1,000,000 rows | 1.6 ms a picture, 3.7 ms at the 99th percentile |
| Memory with those rows held | 320 MB |
| Suggestions for one key, with 5,000 tables of up to 1,000 columns | up to 1 ms, 1.4 ms at the end of a long script |
| Finding a column for one key, with 200,000 of them in 5,000 tables | under 1 ms, 6 ms at worst when no two names are alike |
| Fetching those columns | 0.2 s from PostgreSQL, 0.3 s from MySQL, 40 MB of memory |
| Exporting 1,000,000 rows of 10 columns to Excel | 5 s, 71 MB, 550 MB of memory at its peak |
| The app on disk | 9.4 MB, 0.5 MB of it coast. The download is 5.5 MB |

A diagram, with the time of a whole picture from input to the screen buffer, in a window of 1180×760. The database is a SQLite file from `scripts/made_up_schema`, and `scripts/play` times it with its steps `opening`, `glide`, `swell` and `haul`:

| | 20 tables | 640 tables | 2,000 tables |
| --- | --- | --- | --- |
| Open, once the tables are known | 2.9 ms | 8.3 ms | 12.1 ms |
| Open, with reading every column and key | 17 ms | 22 ms | 41 ms |
| Pan, 99th percentile | 2.2 ms | 4.3 ms | 5.5 ms |
| Zoom, 99th percentile | 2.3 ms | 1.7 ms | 2.4 ms |
| Pan and zoom with a table picked, 99th percentile | 2.7 ms | 3.4 ms | 4.4 ms |
| Drag the table with the most links, 99th percentile | | 4.1 ms, 11 links | 4.5 to 8.4 ms, 55 links |

In a window of 1720×1080 with 2,000 tables the slowest of these is 7.7 ms.

## Safety

- Passwords are in the Keychain. Nothing that is saved or logged holds one.
- Changes in the grid wait until they are reviewed, then run in one transaction. Each must touch exactly one row.
- `DROP`, `TRUNCATE`, and `DELETE` or `UPDATE` without `WHERE` ask first. In production, every write does.
- Tables open one page at a time.
- Passwords for SSH go to `ssh` through this same program, which reads them from the Keychain. A host key that is not known is never accepted for you.
- Quitting with unsaved rows asks first.
- The app contacts the databases and helpers you set up, and once a day GitHub, for the number of the latest version. `work/newer.blood` is all of that, and it can be turned off.
