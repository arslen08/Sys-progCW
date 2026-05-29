CREATE DATABASE shop;
USE shop;

 
CREATE TABLE users (
    id INT INDEXED,
    name STRING NOT_NULL,
    age INT,
    status STRING DEFAULT "active"
);

CREATE TABLE orders (
    order_id INT INDEXED,
    user_id INT NOT_NULL,
    amount INT,
    note STRING
);


INSERT INTO users (id, name, age) VALUE
    (1, "Anya", 25),
    (2, "Petya", 30),
    (3, "Alex", 40),
    (4, "Maria", 22),
    (5, "Boris", 55);

INSERT INTO orders (order_id, user_id, amount, note) VALUE
    (101, 1, 150, "books"),
    (102, 1, 80, "coffee"),
    (103, 2, 500, "laptop accessory"),
    (104, 3, 30, "snacks"),
    (105, 4, 200, "clothes");


SELECT * FROM users;
SELECT * FROM orders;


SELECT (name AS who, age AS years) FROM users;


SELECT * FROM users WHERE id == 3;


SELECT * FROM users WHERE id BETWEEN 2 AND 5;


SELECT * FROM users WHERE age > 25;


SELECT * FROM users WHERE name LIKE "A.*";


SELECT * FROM users WHERE age > 25 AND name LIKE "A.*";
SELECT * FROM users WHERE age < 25 OR age > 50;


SELECT (COUNT(id)) FROM users;
SELECT (SUM(age)) FROM users;
SELECT (AVG(age)) FROM users;
SELECT (COUNT(order_id), SUM(amount), AVG(amount)) FROM orders;
SELECT (SUM(amount) AS total) FROM orders WHERE user_id == 1;


UPDATE users SET age == 99 WHERE id == 2;
SELECT * FROM users WHERE id == 2;

DELETE FROM users WHERE age > 50;
SELECT * FROM users;

SELECT * FROM shop.orders WHERE user_id == 1;

SELECT * FROM nonexistent_table;
INSERT INTO users (id, name) VALUE (1, "Duplicate");
SELECT (SUM(name)) FROM users;

SELECT * FROM users;