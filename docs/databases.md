# Databases

"Tried" means the driver ran its whole probe (log in, list, describe, page, sort, filter, edit, undo, stop) against that server, on this Mac, with made-up data.

| Database | Tried against | Good to know |
| --- | --- | --- |
| PostgreSQL | 17.12, with and without TLS | |
| MySQL | 8.4.13 | Results with packets over 16 MB are untested. `LOCAL INFILE` is refused. |
| MariaDB | 11.8.10 | As MySQL. |
| TiDB | 8.5.4 | As MySQL. |
| SQLite | the copy in macOS | |
| SQL Server | 2022, emulated | No Windows or Entra login, no strict encryption (TDS 8). |
| CockroachDB | 25.4.24, insecure mode | Its TLS is untested. |
| MongoDB | 8.3.18 | The editor takes a part of `mongosh`, not JavaScript. Failover and `mongodb+srv` are untested. |
| Redis | 8.12.2, with and without TLS | Lists 5,000 keys. Cluster redirects are explained, not followed. |
| ClickHouse | 25.8.33 | Cannot undo, so edits run one by one, each counted first. Its TLS is untested. |
| DuckDB | 2.0.1 | Needs `brew install duckdb`. |
| libSQL, Turso | sqld 0.24.33 | Turso's own service is untested. |
| Oracle | 23ai and 18c XE | No native network encryption or Kerberos. Tables without a key are read-only. |
| Cassandra | 5.0.9 | No "contains", no free sorting, no stopping on the server. TLS is untested. |
| ScyllaDB | 6.2.3 | As Cassandra. |
| Firebird | 5.0.4 and 3.0.14 | No legacy login. |
| Trino | 484 | Rows are read-only. |
| SurrealDB | 4.1.5 | |

## Not tried against the real thing

The connection form says so too.

| Database | Tried against | Good to know |
| --- | --- | --- |
| Cloudflare D1 | Cloudflare's own local engine (Wrangler 4.177) and a stand-in for its API | An account and a token, or a project on this Mac. Never the hosted service. [More](#cloudflare-d1) |
| DynamoDB | DynamoDB Local | Access key, secret and region. Never AWS itself. |
| BigQuery | an emulator and a stand-in | A token, or the path of a service account's key file. Never Google's service. |
| Snowflake | a stand-in only | A token or a private key. Never a real account. |
| Amazon Redshift | nothing | Speaks PostgreSQL's protocol, with its own catalog queries. |
| Greengage | PostgreSQL 9.4, which version 6 is built on | |

## Cloudflare D1

**At Cloudflare.** The account ID, an [API token](https://dash.cloudflare.com/?to=/:account/api-tokens) and a database, which can be chosen from a list. The token needs the account permission **D1: Read**, or **D1: Edit** to change things and to restore. It is kept in the Keychain. `d1://ACCOUNT/DATABASE` and the address of a database in the dashboard can be pasted.

**On this Mac.** Choose a project's folder, or drop it on the window. The app reads its `wrangler.toml`, `wrangler.json` or `wrangler.jsonc` and opens the SQLite file that `wrangler dev` keeps in `.wrangler/state`. That is plain SQLite, with nothing below to mind.

| | |
| --- | --- |
| Edits | One batch: all of them are saved, or none |
| Several statements typed at once | One request each. The ones before a failure stay. There is no `BEGIN` |
| Whole numbers past 2^53 | D1 rounds them on the way. Tables and `SELECT`s ask for them as text, so every digit is right. What a `RETURNING` gives cannot be asked again, and is marked `≈` |
| Infinity in a typed statement | NULL, as D1 sends it |
| Stop | Stops waiting. D1 has no way to be told, and may finish |
| Too much for D1 | 100 columns in an answer, 100 KB in a statement, 2 MB in a value, 30 seconds. The app says which it was |
| Too many requests | 1,200 in five minutes for a person. The app says how long to wait. A backup waits by itself |
| `_cf_` tables | Cloudflare's own, not shown and not backed up |

A backup is read a page at a time, so the database goes on answering. Cloudflare's own export blocks it and rounds large numbers. A restore does block it until it is done, and leaves it as it was when it fails. Virtual tables, like those of full-text search, cannot be backed up.

`scripts/try-d1` tries the hosted service, with a token of yours and databases it makes and deletes.

## Shapes

![Made-up districts, coloured by how many live there](pictures/map.png)

| Kept as | Read and edited on | Good to know |
| --- | --- | --- |
| PostGIS `geometry`, `geography` | PostGIS on 17.12 | Also in CockroachDB, not tried there. |
| MySQL spatial types | 8.4.13 | Its latitude first order is handled. |
| MariaDB spatial types | 11.8 | |
| GeoPackage | a file made here, with an index | Its index stays right after an edit. |
| SpatiaLite | a file made by SpatiaLite | Checked by SpatiaLite after an edit. |
| DuckDB `GEOMETRY` | 2.0.1 | The older `spatial` type, from before 1.5, is not read. Cast it with `ST_AsWKB`. |
| ClickHouse `Point` to `MultiPolygon` | 26.12 | They name no system, so they are drawn on a plain grid. |
| MongoDB GeoJSON | 8 | |
| SurrealDB `geometry` | 3 | |
| GeoJSON or WKT in text and JSON | all of the above | |
| SQL Server `geometry`, `geography` | **sample bytes only** | Curves included. |

Redis positions, Oracle's `SDO_GEOMETRY` and Snowflake's `GEOGRAPHY` are not drawn, except where a query returns them as GeoJSON or WKT.

WGS 84 (4326), Web Mercator (3857) and the UTM zones (32601 to 32660, 32701 to 32760) are put on the map. Every other system is drawn on a plain grid that says which one it is. A map holds up to 3,000,000 points, and says how many rows it drew and what became of the others.

## Other values

| | |
| --- | --- |
| JSON, arrays, rows, `hstore` | A tree that folds |
| Vectors | How many, their length and range, and a line |
| PNG, JPEG, GIF, WebP | The picture. Up to 64 megapixels |
| Other bytes | Hex. Both can be saved to a file |
| Enums | A list to pick from |
| Ranges, `tsvector`, XML, version 7 UUIDs, colours | In words, one to a line, or with a sample |

Fields of a PostgreSQL row have numbers instead of names. Times with a zone are shown as the server sends them.

## Backing up and restoring

"Tried" means a database with odd types, NULLs, big numbers, blobs, views, indexes and keys was backed up, restored into an empty one and compared, along with a wrong password, a full disk and a file cut short: `scripts/try-copies NAME`. The programs are the databases' own. The app finds them and never installs them.

| Database | Back up | Restore | Tried |
| --- | --- | --- | --- |
| PostgreSQL | `pg_dump` | `pg_restore`, `psql` | 17 with 18.7 |
| MySQL | `mysqldump` | `mysql` | 8.4 with 8.4.13. Client 9 cannot log in to old accounts. |
| MariaDB | `mariadb-dump` | `mariadb` | 11.8 with 13.1.2 |
| TiDB | `mysqldump`, from one snapshot | `mysql` | 8.5.4 |
| SQLite | `sqlite3` | `sqlite3` | 3.54 |
| SQL Server | `sqlpackage`, a .bacpac | `sqlpackage` | 2022, emulated |
| MongoDB | `mongodump` | `mongorestore` | 8 with 100.14.0 |
| Redis | the app, or `redis-cli` for a snapshot | the app. A snapshot (.rdb) only goes back on the server. | 7 with 8.10.3 |
| Firebird | `gbak` | `gbak`, as a new database | 5 with 5.0.5 |
| DuckDB | the app, with DuckDB's own copy | the app | 2.0.1 |
| Oracle | Data Pump, on the server, fetched by the app | Data Pump | 23ai Free. The user needs a directory it may write to. |
| CockroachDB | the app | the app | 25.4 |
| ClickHouse | the app | the app | 26.12 |
| Cassandra | the app, one keyspace | the app | 5.0 |
| ScyllaDB | the app, one keyspace | the app | 6.2.3. Decimals keep their value, not their trailing zeros. |
| libSQL, Turso | the app | the app, into an empty one | sqld. Turso's own service is untested. |
| Cloudflare D1 | the app | the app, into an empty one, with D1's own import | The local engine and a stand-in, never the hosted service. |
| SurrealDB | the app, with its export | the app | 3 |
| DynamoDB | the app | the app, into an account without those tables | DynamoDB Local, never AWS |
| Amazon Redshift, Greengage, Trino, Snowflake, BigQuery | no | no | They only copy on their own servers or to a bucket, or keep no data. The app says what to run instead. |

"The app" means there is no program for a Mac that does it right, so it reads and writes everything over the connection it has. Oracle is copied as of one moment. With the others, rows written while the copy runs may or may not be in it.

Through SSH it was tried with Redis, and with TLS with PostgreSQL.

## Excel

A value in the file is always the value in the database, or its text.

| | |
| --- | --- |
| Numbers | Numbers, up to the 15 digits Excel keeps. Longer ones are text |
| Dates and times | Real ones, down to a millionth of a second. Text with a zone, before 1900, or past 24 hours |
| NULL | An empty cell |
| JSON, arrays, bytes | Text. Shapes are WKT |
| Text that starts with `=` | Stays text, never a formula |
| More than 1,048,575 rows | Go on in another sheet |

What Excel has no room for is said when the export is done: letters after the 32,767th of a cell, columns after the 16,384th, and control characters. Checked with openpyxl, calamine, Quick Look and the published schema of the format, not yet in Microsoft Excel itself.

## URLs

`postgres://`, `mysql://`, `mongodb://` and the like work as other tools write them. `?sslmode=` and its relatives set the encryption. A path opens a file.
