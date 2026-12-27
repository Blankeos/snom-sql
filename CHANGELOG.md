# Changelog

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
