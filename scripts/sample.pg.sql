-- A made-up shop for PostgreSQL.
CREATE SCHEMA IF NOT EXISTS shop;
SET search_path = shop;
CREATE TYPE order_state AS ENUM ('open', 'paid', 'shipped', 'returned');
CREATE TABLE customers (id serial PRIMARY KEY, name text NOT NULL, email text UNIQUE, city text, vip boolean NOT NULL DEFAULT false, joined timestamptz NOT NULL DEFAULT now());
CREATE TABLE products (id serial PRIMARY KEY, name text NOT NULL, price numeric(10,2) NOT NULL CHECK (price > 0), stock int NOT NULL DEFAULT 0, details jsonb, photo bytea);
CREATE TABLE orders (id bigserial PRIMARY KEY, customer_id int NOT NULL REFERENCES customers(id), state order_state NOT NULL DEFAULT 'open', total numeric(10,2), placed timestamptz NOT NULL DEFAULT now(), note text);
CREATE TABLE order_items (order_id bigint REFERENCES orders(id) ON DELETE CASCADE, product_id int REFERENCES products(id), count int NOT NULL DEFAULT 1, PRIMARY KEY (order_id, product_id));
COMMENT ON TABLE orders IS 'One row per basket paid for';
COMMENT ON COLUMN orders.note IS 'What the buyer wrote';
INSERT INTO customers (name, email, city, vip, joined) SELECT (ARRAY['Ada','Björn','Chidi','Dalisay','Emi','Farah','Gustavo','Hana'])[1+i%8] || ' ' || (ARRAY['Okafor','Lindqvist','Reyes','Sato','Haddad','Moreau','Novak'])[1+i%7], 'person' || i || '@example.com', (ARRAY['Lagos','Oslo','Manila',NULL,'東京','Lyon'])[1+i%6], i%11=0, timestamptz '2025-01-01 08:00+00' + i * interval '21 hours' FROM generate_series(1, 400) i;
INSERT INTO products (name, price, stock, details) SELECT (ARRAY['Enamel mug','Field notebook','Canvas tote','Brass pen','Wool blanket','Desk lamp'])[1+i%6] || ' ' || i, 4.5 + (i*37%190), i*13%80, jsonb_build_object('color', (ARRAY['moss','ink','sand'])[1+i%3], 'weight', i*20, 'tags', jsonb_build_array('shop','new')) FROM generate_series(1, 60) i;
INSERT INTO orders (customer_id, state, total, placed, note) SELECT 1 + i*7919%400, (ARRAY['open','paid','shipped','shipped','returned']::order_state[])[1+i%5], round((8 + (i*7907%31000)/100.0)::numeric, 2), timestamptz '2025-02-01 09:00+00' + i * interval '97 minutes', CASE WHEN i%9=0 THEN 'Leave it with the neighbour, please' END FROM generate_series(1, 5000) i;
INSERT INTO order_items SELECT id, 1 + id*31%60, 1 + id%4 FROM orders ON CONFLICT DO NOTHING;
INSERT INTO order_items SELECT id, 1 + id*17%60, 1 + id%3 FROM orders WHERE id%2=0 ON CONFLICT DO NOTHING;
CREATE INDEX orders_by_customer ON orders (customer_id, placed DESC);
CREATE VIEW big_orders AS SELECT o.id, c.name, o.total FROM orders o JOIN customers c ON c.id = o.customer_id WHERE o.total > 200;
CREATE MATERIALIZED VIEW sales_by_city AS SELECT coalesce(c.city, 'unknown') AS city, sum(o.total) AS total FROM orders o JOIN customers c ON c.id = o.customer_id GROUP BY 1;
