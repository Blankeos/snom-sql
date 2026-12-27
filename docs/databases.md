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
| DynamoDB | DynamoDB Local | Access key, secret and region. Never AWS itself. |
| BigQuery | an emulator and a stand-in | A token, or the path of a service account's key file. Never Google's service. |
| Snowflake | a stand-in only | A token or a private key. Never a real account. |
| Amazon Redshift | nothing | Speaks PostgreSQL's protocol, with its own catalog queries. |
| Greengage | PostgreSQL 9.4, which version 6 is built on | |

## Shapes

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
