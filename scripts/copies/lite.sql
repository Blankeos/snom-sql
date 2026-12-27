PRAGMA user_version = 7;
CREATE TABLE people(id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT UNIQUE, big NUMERIC, b BLOB, f REAL, any, n INT GENERATED ALWAYS AS (length(name)) STORED);
INSERT INTO people(name,big,b,f,any) VALUES ('Ünïcödé 🐘 '' "q"', 9223372036854775807, x'00ff270a', 1e-300, '007'), (NULL, -9223372036854775808, x'', 0.1, x'41'), ('tab	nl
\N .quit', '12345678901234567890.5', NULL, 9e999, NULL);
INSERT INTO people(name, big) WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i < 1500) SELECT 'n'||i, i FROM n;
DELETE FROM people WHERE id = 1503;
CREATE TABLE kids(a TEXT, "se lect" INT REFERENCES people(id), PRIMARY KEY(a, "se lect")) WITHOUT ROWID;
INSERT INTO kids SELECT 'k'||id, id FROM people WHERE id < 700;
CREATE TABLE "odd_%""ta"("a b", x);
INSERT INTO "odd_%""ta" VALUES (1, NULL), ('line
.shell x', 2);
CREATE TABLE empty_one(x);
CREATE INDEX low ON people(lower(name)) WHERE big > 0;
CREATE VIEW v AS SELECT p.name, k.a FROM people p JOIN kids k ON k."se lect" = p.id;
CREATE TRIGGER t AFTER INSERT ON kids BEGIN UPDATE people SET f = 1; DELETE FROM empty_one; END;
