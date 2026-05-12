#include "column.hpp"
#include "database.hpp"
#include "dbms.hpp"
#include "row.hpp"
#include "table.hpp"
#include "value.hpp"
#include "json_writer.hpp"
#include "ast.hpp"
#include "executor.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

static int failures = 0;

#define EXPECT_THROW(code, label)                                              \
    do {                                                                       \
        try {                                                                  \
            code;                                                              \
            std::cout << "FAIL: " << label                                     \
                      << " — no exception was thrown\n";                       \
            ++failures;                                                        \
        } catch (const std::exception& e) {                                    \
            std::cout << "OK:   " << label << " — " << e.what() << "\n";       \
        }                                                                      \
    } while (0)

#define EXPECT_EQ(actual, expected, label)                                     \
    do {                                                                       \
        auto _actual = (actual);                                               \
        auto _expected = (expected);                                           \
        if (_actual != _expected) {                                            \
            std::cout << "FAIL: " << label                                     \
                      << " — got " << _actual                                  \
                      << ", expected " << _expected << "\n";                   \
            ++failures;                                                        \
        } else {                                                               \
            std::cout << "OK:   " << label << " = " << _actual << "\n";        \
        }                                                                      \
    } while (0)

#define SECTION(name) std::cout << "\n=== " << name << " ===\n"

int main() {
    try {
        SECTION("Value: фабрики и геттеры");
        Value v_null = Value::makeNull();
        Value v_int  = Value::makeInt(42);
        Value v_str  = Value::makeString("hello");

        EXPECT_EQ(v_null.isNull(), true,  "isNull(null)");
        EXPECT_EQ(v_int.isNull(),  false, "isNull(int)");
        EXPECT_EQ(v_int.asInt(),   42,    "asInt(42)");
        EXPECT_EQ(v_str.asString(), std::string("hello"), "asString(hello)");
        EXPECT_EQ(v_null.toString(), std::string("null"), "toString(null)");

        SECTION("Value: ошибки доступа");
        EXPECT_THROW(v_null.asInt(),    "asInt on NULL");
        EXPECT_THROW(v_str.asInt(),     "asInt on String");
        EXPECT_THROW(v_int.asString(),  "asString on Int");

        SECTION("Value: сравнения");
        EXPECT_EQ(Value::makeInt(5).equals(Value::makeInt(5)), true,  "5 == 5");
        EXPECT_EQ(Value::makeInt(5).equals(Value::makeInt(6)), false, "5 == 6");
        EXPECT_EQ(Value::makeInt(5).less(Value::makeInt(6)),   true,  "5 < 6");
        EXPECT_EQ(v_null.equals(v_int),  false, "null == 5");
        EXPECT_EQ(v_int.equals(v_null),  false, "5 == null");
        EXPECT_EQ(v_null.equals(v_null), false, "null == null (SQL semantics)");
        EXPECT_THROW(v_int.equals(v_str), "equals: int vs string");
        EXPECT_THROW(v_int.less(v_str),   "less: int vs string");

        SECTION("Column: INDEXED forces NOT_NULL");
        Column col_idx("id", DataType::Int, /*notNull=*/false, /*indexed=*/true);
        EXPECT_EQ(col_idx.isIndexed(), true, "isIndexed");
        EXPECT_EQ(col_idx.isNotNull(), true, "isNotNull (forced by INDEXED)");

        SECTION("Table: создание и валидная вставка");
        std::vector<Column> schema;
        schema.emplace_back("id",   DataType::Int,    /*notNull=*/true);
        schema.emplace_back("name", DataType::String, /*notNull=*/true);
        schema.emplace_back("age",  DataType::Int,    /*notNull=*/false);

        Table users("users", std::move(schema));
        EXPECT_EQ(users.name(), std::string("users"), "table name");
        EXPECT_EQ(users.columns().size(), std::size_t(3), "column count");
        EXPECT_EQ(users.columnIndex("name").has_value(), true, "columnIndex(name)");
        EXPECT_EQ(*users.columnIndex("name"), std::size_t(1), "columnIndex(name) value");
        EXPECT_EQ(users.columnIndex("nope").has_value(), false, "columnIndex(nope)");

        users.insertRow(Row({Value::makeInt(1), Value::makeString("Anya"), Value::makeInt(25)}));
        users.insertRow(Row({Value::makeInt(2), Value::makeString("Petya"), Value::makeNull()}));
        EXPECT_EQ(users.rows().size(), std::size_t(2), "rows after 2 inserts");

        SECTION("Table: ошибки валидации");
        EXPECT_THROW(
            users.insertRow(Row({Value::makeInt(3), Value::makeString("X")})),
            "INSERT: too few values");
        EXPECT_THROW(
            users.insertRow(Row({Value::makeInt(3), Value::makeString("X"),
                                 Value::makeInt(20), Value::makeInt(99)})),
            "INSERT: too many values");
        EXPECT_THROW(
            users.insertRow(Row({Value::makeString("not_int"),
                                 Value::makeString("X"), Value::makeInt(20)})),
            "INSERT: type mismatch");
        EXPECT_THROW(
            users.insertRow(Row({Value::makeNull(), Value::makeString("X"),
                                 Value::makeInt(20)})),
            "INSERT: NULL in NOT_NULL");
        EXPECT_EQ(users.rows().size(), std::size_t(2), "rows unchanged after failed inserts");

        SECTION("Database: создание/удаление таблиц");
        Database shop("shop");
        shop.createTable("users", {
            Column("id",   DataType::Int,    true),
            Column("name", DataType::String, true),
        });
        shop.createTable("orders", {
            Column("id",     DataType::Int, true),
            Column("amount", DataType::Int, false),
        });
        EXPECT_EQ(shop.hasTable("users"),   true,  "hasTable(users)");
        EXPECT_EQ(shop.hasTable("missing"), false, "hasTable(missing)");
        EXPECT_THROW(
            shop.createTable("users", {Column("x", DataType::Int)}),
            "Database: duplicate table");
        EXPECT_THROW(shop.getTable("missing"),  "Database: getTable on missing");
        EXPECT_THROW(shop.dropTable("missing"), "Database: dropTable on missing");
        shop.dropTable("orders");
        EXPECT_EQ(shop.hasTable("orders"), false, "hasTable(orders) after drop");

        SECTION("DBMS: createDatabase / use / current");
        DBMS dbms;
        EXPECT_THROW(dbms.currentDatabase(),     "DBMS: currentDatabase before USE");
        EXPECT_THROW(dbms.useDatabase("nope"),   "DBMS: USE on missing");
        dbms.createDatabase("shop");
        dbms.createDatabase("inventory");
        EXPECT_THROW(dbms.createDatabase("shop"), "DBMS: duplicate database");
        EXPECT_EQ(dbms.hasCurrentDatabase(), false, "hasCurrentDatabase before USE");
        dbms.useDatabase("shop");
        EXPECT_EQ(dbms.currentDatabaseName(), std::string("shop"), "currentDatabaseName");
        EXPECT_EQ(dbms.currentDatabase().name(), std::string("shop"), "currentDatabase().name()");

        SECTION("DBMS: dropDatabase сбрасывает текущую");
        dbms.dropDatabase("shop");
        EXPECT_EQ(dbms.hasCurrentDatabase(), false, "hasCurrentDatabase after DROP of current");
        EXPECT_THROW(dbms.currentDatabase(), "currentDatabase after DROP");
        dbms.useDatabase("inventory");
        dbms.createDatabase("temp_db");
        dbms.dropDatabase("temp_db");
        EXPECT_EQ(dbms.currentDatabaseName(), std::string("inventory"),
                  "currentDb unchanged after DROP non-current");

        std::cout << "\n=== Total failures: " << failures << " ===\n";

        SECTION("JSON: valueToJson");
        EXPECT_EQ(valueToJson(Value::makeNull()),       std::string("null"),    "null");
        EXPECT_EQ(valueToJson(Value::makeInt(42)),      std::string("42"),      "int 42");
        EXPECT_EQ(valueToJson(Value::makeInt(-7)),      std::string("-7"),      "int -7");
        EXPECT_EQ(valueToJson(Value::makeString("hi")), std::string("\"hi\""),  "simple string");

        // Экранирование
        EXPECT_EQ(valueToJson(Value::makeString("a\"b")),
                std::string("\"a\\\"b\""), "escape quote");
        EXPECT_EQ(valueToJson(Value::makeString("a\\b")),
                std::string("\"a\\\\b\""), "escape backslash");
        EXPECT_EQ(valueToJson(Value::makeString("a\nb")),
                std::string("\"a\\nb\""), "escape newline");

        SECTION("JSON: rowToJson и rowsToJson");
        std::vector<Column> json_schema;
        json_schema.emplace_back("id",   DataType::Int,    true);
        json_schema.emplace_back("name", DataType::String, true);
        json_schema.emplace_back("age",  DataType::Int,    false);

        Row r1({Value::makeInt(1), Value::makeString("Anya"), Value::makeInt(25)});
        Row r2({Value::makeInt(2), Value::makeString("Petya"), Value::makeNull()});

        EXPECT_EQ(rowToJson(r1, json_schema),
                std::string("{\"id\": 1, \"name\": \"Anya\", \"age\": 25}"),
                "rowToJson r1");
        EXPECT_EQ(rowToJson(r2, json_schema),
                std::string("{\"id\": 2, \"name\": \"Petya\", \"age\": null}"),
                "rowToJson r2");

        std::vector<Row> rows = {r1, r2};
        EXPECT_EQ(rowsToJson(rows, json_schema),
                std::string("[{\"id\": 1, \"name\": \"Anya\", \"age\": 25}, "
                            "{\"id\": 2, \"name\": \"Petya\", \"age\": null}]"),
                "rowsToJson");

        EXPECT_EQ(rowsToJson({}, json_schema), std::string("[]"), "empty array");

        EXPECT_THROW(rowToJson(Row({Value::makeInt(1)}), json_schema),
                    "rowToJson: row/schema size mismatch");
                
        SECTION("Executor: CREATE DATABASE / USE / DROP");
        {
            DBMS dbms2;
            Executor exec(dbms2);

            EXPECT_EQ(exec.execute(CreateDatabaseNode("shop")), std::string("OK"),
                    "CREATE DATABASE shop");
            EXPECT_EQ(dbms2.hasDatabase("shop"), true, "database exists after CREATE");

            EXPECT_EQ(exec.execute(UseDatabaseNode("shop")), std::string("OK"),
                    "USE shop");
            EXPECT_EQ(dbms2.currentDatabaseName(), std::string("shop"), "current is shop");

            EXPECT_EQ(exec.execute(DropDatabaseNode("shop")), std::string("OK"),
                    "DROP DATABASE shop");
            EXPECT_EQ(dbms2.hasDatabase("shop"), false, "database gone after DROP");
        }

        SECTION("Executor: CREATE TABLE / INSERT / SELECT *");
        {
            DBMS dbms2;
            Executor exec(dbms2);

            exec.execute(CreateDatabaseNode("test_db"));
            exec.execute(UseDatabaseNode("test_db"));

            // CREATE TABLE users (id int NOT_NULL, name string NOT_NULL, age int)
            std::vector<Column> schema;
            schema.emplace_back("id",   DataType::Int,    true);
            schema.emplace_back("name", DataType::String, true);
            schema.emplace_back("age",  DataType::Int,    false);

            TableRef tr{std::nullopt, "users"};
            exec.execute(CreateTableNode(tr, std::move(schema)));

            // INSERT INTO users VALUE (1, "Anya", 25), (2, "Petya", 30)
            std::vector<std::vector<Value>> rows = {
                {Value::makeInt(1), Value::makeString("Anya"),  Value::makeInt(25)},
                {Value::makeInt(2), Value::makeString("Petya"), Value::makeInt(30)},
            };
            exec.execute(InsertNode(tr, /*colNames=*/{}, std::move(rows)));

            // SELECT * FROM users
            std::string json = exec.execute(SelectNode(tr));
            std::cout << "SELECT result: " << json << "\n";
            EXPECT_EQ(json,
                    std::string("[{\"id\": 1, \"name\": \"Anya\", \"age\": 25}, "
                                "{\"id\": 2, \"name\": \"Petya\", \"age\": 30}]"),
                    "SELECT * returns expected JSON");
        }

        SECTION("Executor: INSERT с явными именами колонок и пропусками");
        {
            DBMS dbms2;
            Executor exec(dbms2);
            exec.execute(CreateDatabaseNode("d"));
            exec.execute(UseDatabaseNode("d"));

            std::vector<Column> schema;
            schema.emplace_back("id",   DataType::Int,    true);
            schema.emplace_back("name", DataType::String, false);  // nullable
            schema.emplace_back("age",  DataType::Int,    false);  // nullable

            TableRef tr{std::nullopt, "t"};
            exec.execute(CreateTableNode(tr, std::move(schema)));

            // INSERT INTO t (id, age) VALUE (1, 25)  — name пропущен, должен стать NULL
            exec.execute(InsertNode(tr,
                                    {"id", "age"},
                                    {{Value::makeInt(1), Value::makeInt(25)}}));

            std::string json = exec.execute(SelectNode(tr));
            EXPECT_EQ(json,
                    std::string("[{\"id\": 1, \"name\": null, \"age\": 25}]"),
                    "INSERT with omitted column → NULL");
        }

        SECTION("Executor: ошибки");
        {
            DBMS dbms2;
            Executor exec(dbms2);

            EXPECT_THROW(exec.execute(UseDatabaseNode("nope")),
                        "USE on missing database");
            EXPECT_THROW(exec.execute(SelectNode(TableRef{std::nullopt, "x"})),
                        "SELECT without current database");
        }

        SECTION("Executor: SELECT с WHERE");
        {
            DBMS dbms2;
            Executor exec(dbms2);
            exec.execute(CreateDatabaseNode("d"));
            exec.execute(UseDatabaseNode("d"));

            std::vector<Column> schema;
            schema.emplace_back("id",   DataType::Int,    true);
            schema.emplace_back("name", DataType::String, true);
            schema.emplace_back("age",  DataType::Int,    false);

            TableRef tr{std::nullopt, "users"};
            exec.execute(CreateTableNode(tr, std::move(schema)));

            exec.execute(InsertNode(tr, {}, {
                {Value::makeInt(1), Value::makeString("Anya"),  Value::makeInt(25)},
                {Value::makeInt(2), Value::makeString("Petya"), Value::makeInt(30)},
                {Value::makeInt(3), Value::makeString("Alex"),  Value::makeInt(40)},
                {Value::makeInt(4), Value::makeString("Bob"),   Value::makeNull()},
            }));

            // WHERE age > 28
            {
                auto where = std::make_unique<CompareNode>(
                    CompareOp::GT,
                    std::make_unique<ColumnRefNode>("age"),
                    std::make_unique<IntLiteralNode>(28));
                std::string json = exec.execute(SelectNode(tr, std::move(where)));
                std::cout << "  age > 28 → " << json << "\n";
                // Ожидаем Petya и Alex. Bob с NULL не попадает.
            }

            // WHERE age BETWEEN 20 AND 35  (полуинтервал [20, 35))
            {
                auto where = std::make_unique<BetweenNode>(
                    std::make_unique<ColumnRefNode>("age"),
                    std::make_unique<IntLiteralNode>(20),
                    std::make_unique<IntLiteralNode>(35));
                std::string json = exec.execute(SelectNode(tr, std::move(where)));
                std::cout << "  age BETWEEN 20 AND 35 → " << json << "\n";
                // Ожидаем Anya (25) и Petya (30). Alex (40) и Bob (NULL) — нет.
            }

            // WHERE name LIKE "A.*"
            {
                auto where = std::make_unique<LikeNode>(
                    std::make_unique<ColumnRefNode>("name"), "A.*");
                std::string json = exec.execute(SelectNode(tr, std::move(where)));
                std::cout << "  name LIKE \"A.*\" → " << json << "\n";
                // Ожидаем Anya и Alex.
            }

            // WHERE age > 28 AND name LIKE "A.*"
            {
                auto left = std::make_unique<CompareNode>(
                    CompareOp::GT,
                    std::make_unique<ColumnRefNode>("age"),
                    std::make_unique<IntLiteralNode>(28));
                auto right = std::make_unique<LikeNode>(
                    std::make_unique<ColumnRefNode>("name"), "A.*");
                auto where = std::make_unique<LogicalNode>(
                    LogicOp::AND, std::move(left), std::move(right));
                std::string json = exec.execute(SelectNode(tr, std::move(where)));
                std::cout << "  age > 28 AND name LIKE \"A.*\" → " << json << "\n";
                // Ожидаем только Alex (age=40, name=Alex).
            }

            // WHERE age == NULL (всегда даёт пустой результат)
            {
                auto where = std::make_unique<CompareNode>(
                    CompareOp::EQ,
                    std::make_unique<ColumnRefNode>("age"),
                    std::make_unique<NullLiteralNode>());
                std::string json = exec.execute(SelectNode(tr, std::move(where)));
                std::cout << "  age == NULL → " << json << "\n";
                EXPECT_EQ(json, std::string("[]"),
                        "WHERE age == NULL returns empty (SQL semantics)");
            }
        }
        return failures;

    } catch (const std::exception& e) {
        std::cerr << "FATAL: unexpected exception: " << e.what() << "\n";
        return 1;
    }
}