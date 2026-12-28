// Turns the logos of simple-icons (CC0) into triangles the app can paint: node scripts/logos.mjs ICONS_FOLDER EARCUT.js > face/marks.blood
import { readFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
import { triangles } from "./triangles.mjs";
const [folder, cutter] = process.argv.slice(2);
const { default: earcut } = await import(pathToFileURL(cutter));

const LOGOS = [["Postgres", "postgresql"], ["Cockroach", "cockroachlabs"], ["MariaDb", "mariadb"], ["TiDb", "tidb"], ["Sqlite", "sqlite"], ["LibSql", "turso"], ["DuckDb", "duckdb"], ["ClickHouse", "clickhouse"], ["Mongo", "mongodb"], ["Redis", "redis"], ["Cassandra", "apachecassandra"], ["Scylla", "scylladb"], ["Trino", "trino"], ["Surreal", "surrealdb"], ["Snowflake", "snowflake"], ["BigQuery", "googlebigquery"]];
let out = `/// The logos of the databases, as triangles. Made by scripts/logos.mjs from simple-icons, which is in the public domain (CC0).
/// The logos themselves belong to their owners; see docs/credits.md.
namespace snom

/// Thirteen letters to a triangle: two for each of its six numbers, and which of its sides are inside the shape.
pub fn logo_of(e: Engine) -> str {
    match e {
`;
for (const [engine, file] of LOGOS) {
  const d = /<path d="([^"]+)"/.exec(readFileSync(`${folder}/${file}.svg`, "utf8"))[1];
  const [text, count] = triangles(d, earcut);
  console.error(engine, count);
  out += `        .${engine} => "${text}"\n`;
}
process.stdout.write(out + `        _ => ""\n    }\n}\n`);
