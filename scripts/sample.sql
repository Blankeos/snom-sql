-- A small made-up shop, for trying things out: sqlite3 /tmp/shop.db < scripts/sample.sql
CREATE TABLE customers (id INTEGER PRIMARY KEY, name TEXT NOT NULL, email TEXT UNIQUE, city TEXT, vip BOOLEAN NOT NULL DEFAULT 0, joined TIMESTAMP DEFAULT CURRENT_TIMESTAMP);
CREATE TABLE products (id INTEGER PRIMARY KEY, name TEXT NOT NULL, price DECIMAL(10,2) NOT NULL, stock INTEGER NOT NULL DEFAULT 0, details JSON);
CREATE TABLE orders (id INTEGER PRIMARY KEY, customer_id INTEGER NOT NULL REFERENCES customers(id), status TEXT NOT NULL DEFAULT 'open', total DECIMAL(10,2), placed TIMESTAMP, note TEXT);
CREATE TABLE order_items (order_id INTEGER NOT NULL REFERENCES orders(id), product_id INTEGER NOT NULL REFERENCES products(id), quantity INTEGER NOT NULL, PRIMARY KEY (order_id, product_id));
CREATE INDEX orders_by_customer ON orders(customer_id, placed);
CREATE VIEW big_orders AS SELECT * FROM orders WHERE total > 200;
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i < 400)
INSERT INTO customers SELECT i, (CASE i%8 WHEN 0 THEN 'Ada' WHEN 1 THEN 'Björn' WHEN 2 THEN 'Chidi' WHEN 3 THEN 'Dalisay' WHEN 4 THEN 'Emi' WHEN 5 THEN 'Farah' WHEN 6 THEN 'Gustavo' ELSE 'Hana' END) || ' ' || (CASE i%7 WHEN 0 THEN 'Okafor' WHEN 1 THEN 'Lindqvist' WHEN 2 THEN 'Reyes' WHEN 3 THEN 'Sato' WHEN 4 THEN 'Haddad' WHEN 5 THEN 'Moreau' ELSE 'Novak' END), 'person' || i || '@example.com', (CASE i%6 WHEN 0 THEN 'Manila' WHEN 1 THEN 'Oslo' WHEN 2 THEN 'Lagos' WHEN 3 THEN '東京' WHEN 4 THEN 'Lyon' ELSE NULL END), i%11=0, datetime('2025-01-01', '+' || (i*21) || ' hours') FROM n;
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i < 60)
INSERT INTO products SELECT i, (CASE i%6 WHEN 0 THEN 'Enamel mug' WHEN 1 THEN 'Field notebook' WHEN 2 THEN 'Canvas tote' WHEN 3 THEN 'Brass pen' WHEN 4 THEN 'Wool blanket' ELSE 'Desk lamp' END) || ' ' || i, 4.5 + (i*37%190), i*13%80, json_object('color', CASE i%3 WHEN 0 THEN 'moss' WHEN 1 THEN 'ink' ELSE 'sand' END, 'weight', i*20, 'tags', json_array('shop','new')) FROM n;
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i < 5000)
INSERT INTO orders SELECT i, 1 + i*7919%400, CASE i%5 WHEN 0 THEN 'open' WHEN 1 THEN 'paid' WHEN 2 THEN 'shipped' WHEN 3 THEN 'shipped' ELSE 'returned' END, round(8 + (i*7907%31000)/100.0, 2), datetime('2025-02-01', '+' || (i*97) || ' minutes'), CASE WHEN i%9=0 THEN 'Leave it with the neighbour, please' END FROM n;
INSERT OR IGNORE INTO order_items SELECT id, 1 + id*31%60, 1 + id%4 FROM orders;
INSERT OR IGNORE INTO order_items SELECT id, 1 + id*17%60, 1 + id%3 FROM orders WHERE id%2=0;
