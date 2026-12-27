CREATE TABLE people(id int AUTO_INCREMENT PRIMARY KEY, name varchar(200) CHARACTER SET utf8mb4, big decimal(60,20), b longblob, j json, m enum('sad','ok','it''s'), ts timestamp(6) NULL, u bigint unsigned, f double, bits bit(10), d int GENERATED ALWAYS AS (char_length(name) * 2) STORED, KEY low (name(20))) DEFAULT CHARSET=utf8mb4;
INSERT INTO people(name,big,b,j,m,ts,u,f,bits) VALUES ('Ünïcödé 🐘 \\! ls', 1234567890123456789012345678901234567890.01234567890123456789, 0x00FF270A5C, '{"a":[1,null,"é"]}', 'it''s', '2026-01-01 00:00:00.123456', 18446744073709551615, 1e-300, b'1010101010'), ('tab\tnl\n\\N \'q\' "d" \0 end', NULL, '', NULL, NULL, NULL, NULL, -0.1, NULL), (NULL,0,NULL,'null',NULL,NULL,0,1.7976931348623157e308,0);
INSERT INTO people(name,big) WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i < 900) SELECT concat('n',i), i FROM n;
INSERT INTO people(name,big) SELECT a.name, a.big FROM people a, (SELECT id FROM people LIMIT 20) b;
CREATE TABLE kids(id bigint PRIMARY KEY, `select` text, who int, CONSTRAINT k FOREIGN KEY (who) REFERENCES people(id));
INSERT INTO kids SELECT id, concat('v',id), id FROM people LIMIT 100;
CREATE TABLE `odd.``ta ble`(`a b` int, x varbinary(10));
INSERT INTO `odd.``ta ble` VALUES (1,0x00),(NULL,NULL);
CREATE TABLE empty_one(x int);
CREATE VIEW v AS SELECT p.name, k.`select` FROM people p JOIN kids k ON k.who = p.id;
CREATE TRIGGER t BEFORE INSERT ON kids FOR EACH ROW SET NEW.`select` = coalesce(NEW.`select`, 'none');
DELIMITER //
CREATE PROCEDURE twice(IN i int) BEGIN SELECT i * 2; END//
CREATE FUNCTION three() RETURNS int DETERMINISTIC RETURN 3//
CREATE EVENT later ON SCHEDULE EVERY 1 DAY DO DELETE FROM empty_one//
DELIMITER ;
