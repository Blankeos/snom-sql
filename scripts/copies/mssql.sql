CREATE SCHEMA more;
GO
CREATE TABLE people(id int IDENTITY(1,1) PRIMARY KEY, name nvarchar(200), big decimal(38,10), b varbinary(max), x xml, m money, ts datetimeoffset(7), u uniqueidentifier, f float, d date, long nvarchar(max), twice AS (id * 2), v rowversion, s sql_variant);
CREATE INDEX low ON people(name) INCLUDE (big) WHERE name IS NOT NULL;
INSERT INTO people(name, big, b, x, m, ts, u, f, d, long, s) VALUES (N'Ünïcödé 🐘 ''"', 1234567890123456789012345678.0123456789, 0x00FF270A, N'<a b="é">1</a>', -1.2345, '2026-01-01 00:00:00.1234567 +08:00', '00000000-0000-0000-0000-000000000001', 1e-300, '0001-01-01', REPLICATE(CAST(N'é' AS nvarchar(max)), 9000), CAST(1.5 AS decimal(5,2))), (NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL,N'',NULL);
INSERT INTO people(name) SELECT TOP 1500 'n' + CAST(ROW_NUMBER() OVER (ORDER BY (SELECT 1)) AS varchar) FROM sys.all_columns;
CREATE TABLE kids(id bigint PRIMARY KEY, who int REFERENCES people(id) ON DELETE CASCADE, [select] nvarchar(9) DEFAULT 'none' CHECK (LEN([select]) > 1));
INSERT INTO kids(id, who) SELECT id, id FROM people WHERE id < 100;
CREATE TABLE [odd.ta]]ble]([a b] int);
INSERT INTO [odd.ta]]ble] VALUES (1), (NULL);
CREATE TABLE more.deep(x int);
INSERT INTO more.deep VALUES (7);
CREATE SEQUENCE ids AS int START WITH 5;
GO
CREATE VIEW v AS SELECT p.name, k.id FROM dbo.people p JOIN dbo.kids k ON k.who = p.id;
GO
CREATE PROCEDURE twice @i int AS SELECT @i * 2;
GO
CREATE TRIGGER tr ON kids AFTER INSERT AS SET NOCOUNT ON;
GO
