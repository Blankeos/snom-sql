# Changelog

## 0.3.0

Your whole schema in one picture, Cloudflare D1, and big results that stay smooth.

- **Diagram.** Every table and the keys between them, laid out for you. Drag cards, show only what is near a table, export PNG, SVG or Mermaid. 2,000 tables stay smooth. It is in `⌘K`, and in the menu of a table
- **Cloudflare D1.** Database number 24. Paste an account and token, or drop a Wrangler project to open its local database
- **Find columns.** `⌘K` finds any column, says which tables have it, and takes you there
- **Large results.** 1,000,000 rows by 100 columns scroll in under 4 ms a frame on an Apple M6
- **Linux, in beta.** For x86_64 and arm64. Passwords go to your keyring, dialogs and dark mode follow your desktop

Fixed:

- `⌃Tab` changes tabs from the rows of a table too

Good to know:

- Linux was tried in containers that draw in software, not yet on a real desktop. [What it needs](https://github.com/Blankeos/snom-sql/blob/main/docs/platforms.md)
- D1 was tried with Cloudflare's own local engine and a stand-in for its API, not yet with the hosted service
- Memory is the limit for large results: from about 200 million cells, or 3 GB, scrolling can stutter. [All the numbers](https://github.com/Blankeos/snom-sql/blob/main/docs/design.md#speed)
- [What was tried, database by database](https://github.com/Blankeos/snom-sql/blob/main/docs/databases.md)

Update with `brew upgrade --cask snom-sql`. It is still not notarized by Apple, so macOS asks once more after an update: open **System Settings > Privacy & Security** and click **Open Anyway**.

## 0.2.0

Your data on a map, whole databases in a file, and suggestions that finish the join for you.

- **Maps.** Shapes from PostGIS, MySQL, GeoPackage, MongoDB and more, drawn offline. Colour them by a column, edit them as WKT or GeoJSON
- **Backups.** Back up and restore 18 of the 23 databases, with their own tools where there are any. A restore goes into a new database unless you say otherwise
- **Suggestions.** Tables after `from`, columns after `where`, whole joins from your foreign keys, enum values, and the database's own functions, `ST_…` included. The list opens by itself and stays out of the way
- **Excel.** Export to `.xlsx` with real numbers and dates
- **Values.** JSON folds open, vectors draw, pictures show
- **Updates.** The app says when there is a newer version. It asks GitHub once a day and sends nothing else, and Settings turns it off

Good to know:

- Redshift, Greengage, Trino, Snowflake and BigQuery cannot be backed up from a Mac. The app says what to run instead
- SQL Server shapes were only tried on sample data, and Excel files not yet in Microsoft Excel itself
- [What was tried, database by database](https://github.com/Blankeos/snom-sql/blob/main/docs/databases.md)

Update with `brew upgrade --cask snom-sql`. It is still not notarized by Apple, so macOS asks once more after an update: open **System Settings > Privacy & Security** and click **Open Anyway**.

## 0.1.0

First release.

- 23 databases in one window. [How well each was tried](https://github.com/Blankeos/snom-sql/blob/main/docs/databases.md)
- Sort, filter, follow foreign keys and edit rows in place, with the SQL shown before anything is saved
- A query editor with highlighting, completion, history and saved queries
- Ask in plain words, using a coding agent you already have or any OpenAI-compatible API. It never runs anything
- Production connections are marked, and ask first
- Six themes, each light and dark, or your own
- Free and offline: no account, no telemetry, no paid tier

Needs an Apple silicon Mac with macOS 15 or later. It is not notarized by Apple, so macOS blocks the first launch: open **System Settings > Privacy & Security** and click **Open Anyway**.
