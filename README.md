# Sys-progCW

Учебная СУБД на C++17 с индексами на основе B*-дерева. Курсовая работа по системному программированию.

## Возможности

- Двухуровневая иерархия: базы данных → таблицы
- Типы данных: `INT` и `STRING`
- Модификаторы колонок: `NOT_NULL`, `INDEXED`, `DEFAULT`
- Индексы на основе B*-дерева, автоматически создаются для INDEXED-колонок
- SQL-подобный язык запросов
- Фильтрация WHERE: `==`, `!=`, `<`, `>`, `<=`, `>=`, `BETWEEN`, `LIKE`, `AND`, `OR`, скобки
- Оптимизация WHERE через индекс (`col == const`, `col BETWEEN low AND high`)
- Агрегатные функции: `SUM`, `COUNT`, `AVG`
- Результаты `SELECT` в формате JSON
- Два режима работы: интерактивный (REPL) и пакетный (из файла)
- Персистентность: автоматическое сохранение и загрузка данных с диска
- Журнал доступа: каждый запрос пишется в `access.log` с временем и статусом
- Темпоральная персистентность: команда `REVERT` для отката таблицы к произвольному моменту времени
- Полная отказоустойчивость: программа не падает при ошибках валидации

## Сборка

Требуется компилятор с поддержкой C++17 и CMake 3.15+.

```bash
mkdir build && cd build
cmake ..
cmake --build .
```
### Серверный режим
 
```bash
./dbms_server --port 5439 --data-dir ./data --journal ./logs/journal.bin
```
 ### Клиентский режим
 
```bash
./dbms_client --host localhost --port 5439
```
 

## Запуск

### Интерактивный режим

```bash
./dbms
```

Появляется приглашение `dbms> `. Вводите SQL-команды, каждую завершайте `;`. Команды могут быть многострочными. Выход — Ctrl+D.

### Пакетный режим

```bash
./dbms script.sql
```

Выполняет команды из указанного файла.

## Примеры

```sql
CREATE DATABASE shop;
USE shop;

CREATE TABLE users (
    id INT INDEXED,
    name STRING NOT_NULL,
    age INT,
    status STRING DEFAULT "active"
);

INSERT INTO users (id, name, age) VALUE
    (1, "Anya", 25),
    (2, "Petya", 30),
    (3, "Alex", 40);

SELECT * FROM users;
SELECT (name, age) FROM users WHERE age > 25;
SELECT (name AS who, age AS years) FROM users WHERE name LIKE "A.*";
SELECT (SUM(age), COUNT(id), AVG(age)) FROM users;

UPDATE users SET age == 99 WHERE id == 2;
DELETE FROM users WHERE age > 50;

REVERT users 2026.05.25-14:30:00.000;
```

## Структура проекта

```
Sys-progCW/
├── include/
│   ├── index/
│   │   ├── bstar_tree.hpp          # B*-дерево (шаблонный класс)
│   │   └── bstar_tree_index.hpp    # Реализация IIndex
│   ├── network/
│   │   ├── client.hpp
│   │   └── server.hpp
│   ├── ast.hpp                     # Узлы AST
│   ├── lexer.hpp
│   ├── parser.hpp
│   ├── executor.hpp
│   ├── iindex.hpp                  # Абстрактный интерфейс индекса
│   ├── journal.hpp                 # Интерфейс IJournal
│   ├── journal_storage.hpp         # WAL-журнал для REVERT
│   ├── revert.hpp
│   ├── storage.hpp
│   ├── table.hpp
│   ├── async_queue.hpp
│   ├── telemetry.hpp
│   └── string_pool.hpp
├── src/                            # Реализации (.cpp)
├── tests/
│   ├── test_bstar.cpp
│   ├── test_index_io.cpp
│   ├── test_storage.cpp
│   └── test_revert.cpp
├── CMakeLists.txt
└── .clang-format
```

## Команда и роли

| Роль | Зона ответственности |
|---|---|
| Человек А | Лексер, парсер, AST, доп. 11 (AND/OR/скобки), доп. 2 (string interning), доп. 5 (heartbeat) |
| Человек Б | Модель данных, executor, фильтрация WHERE, JSON, REPL, доп. 10 (DEFAULT), доп. 12 (агрегаты), доп. 7 (access logs) |
| Человек В | B*-дерево, storage, доп. 1 (REVERT через журнал), часть доп. 3 (серверная), доп. 8 (метрики), доп. 6 (асинхронность) |

## Дополнительные задания

- **№1.** REVERT — откат состояния таблицы к указанному моменту через журнал операций
- **№2.** String Interning — дедупликация строк через общий пул
- **№3.** Клиент-серверная архитектура через сокеты
- **№4.** Кластер из storage-узлов с шардированием
- **№5.** Heartbeat — мониторинг доступности серверов
- **№6.** Асинхронная очередь запросов с GUID-идентификаторами
- **№7.** Access Logs — журналирование всех запросов
- **№8.** Метрики и телеметрия (RPS, время ответа, ошибки)
- **№9.** RBAC + JWT-аутентификация с хэшированием паролей
- **№10.** DEFAULT — значения по умолчанию для колонок
- **№11.** AND / OR / скобки в WHERE
- **№12.** Агрегатные функции SUM, COUNT, AVG

## Тестирование

```bash
cd build
ctest --output-on-failure
```

Покрытие включает все классы модели данных, JSON-сериализатор, executor со всеми обработчиками, оптимизацию WHERE через индекс, обработку ошибок и валидацию.

## Технические особенности

- Стандарт C++17, никаких сторонних библиотек
- JSON-сериализация написана вручную
- Регулярные выражения через `std::regex`
- `std::variant` для типизированных значений
- `std::optional` для опциональных полей и DEFAULT
- `std::unique_ptr` для управления временем жизни таблиц и индексов
- `std::chrono` для timestamp в журнале и REVERT
- Семантика NULL по SQL-стандарту: любое сравнение с NULL даёт false
- Многоуровневая обработка исключений: программа не падает при ошибках

## Лицензия

Учебный проект, использование в академических целях.