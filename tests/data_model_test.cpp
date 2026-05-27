#include "column.hpp"
#include "database.hpp"
#include "dbms.hpp"
#include "row.hpp"
#include "table.hpp"
#include "value.hpp"
#include "json_writer.hpp"
#include "ast.hpp"
#include "executor.hpp"
#include "string_pool.hpp"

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

            CreateDatabaseNode cdb; cdb.name = "shop";
            EXPECT_EQ(exec.execute(cdb), std::string("OK"), "CREATE DATABASE shop");
            EXPECT_EQ(dbms2.hasDatabase("shop"), true, "database exists after CREATE");

            UseDatabaseNode udb; udb.name = "shop";
            EXPECT_EQ(exec.execute(udb), std::string("OK"), "USE shop");
            EXPECT_EQ(dbms2.currentDatabaseName(), std::string("shop"), "current is shop");

            DropDatabaseNode ddb; ddb.name = "shop";
            EXPECT_EQ(exec.execute(ddb), std::string("OK"), "DROP DATABASE shop");
            EXPECT_EQ(dbms2.hasDatabase("shop"), false, "database gone after DROP");
        }

        SECTION("Executor: CREATE TABLE / INSERT / SELECT *");
        {
            DBMS dbms2;
            Executor exec(dbms2);

            CreateDatabaseNode cdb; cdb.name = "test_db";
            exec.execute(cdb);
            UseDatabaseNode udb; udb.name = "test_db";
            exec.execute(udb);

            // CREATE TABLE users (id int NOT_NULL, name string NOT_NULL, age int)
            CreateTableNode ct;
            ct.table = {"", "users"};
            ct.columns.push_back({"id",   ColType::INT,    true,  false, std::nullopt});
            ct.columns.push_back({"name", ColType::STRING, true,  false, std::nullopt});
            ct.columns.push_back({"age",  ColType::INT,    false, false, std::nullopt});
            exec.execute(ct);

            // INSERT INTO users VALUE (1, "Anya", 25), (2, "Petya", 30)
            InsertNode ins;
            ins.table = {"", "users"};
            ins.rows = {
                {Value::makeInt(1), Value::makeString("Anya"),  Value::makeInt(25)},
                {Value::makeInt(2), Value::makeString("Petya"), Value::makeInt(30)},
            };
            exec.execute(ins);

            // SELECT * FROM users
            SelectNode sel;
            sel.table = {"", "users"};
            sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});
            std::string json = exec.execute(sel);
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
            CreateDatabaseNode cdb; cdb.name = "d";
            exec.execute(cdb);
            UseDatabaseNode udb; udb.name = "d";
            exec.execute(udb);

            CreateTableNode ct;
            ct.table = {"", "t"};
            ct.columns.push_back({"id",   ColType::INT,    true,  false, std::nullopt});
            ct.columns.push_back({"name", ColType::STRING, false, false, std::nullopt});
            ct.columns.push_back({"age",  ColType::INT,    false, false, std::nullopt});
            exec.execute(ct);

            InsertNode ins;
            ins.table = {"", "t"};
            ins.columns = {"id", "age"};
            ins.rows = {{Value::makeInt(1), Value::makeInt(25)}};
            exec.execute(ins);

            SelectNode sel;
            sel.table = {"", "t"};
            sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});
            std::string json = exec.execute(sel);
            EXPECT_EQ(json,
                    std::string("[{\"id\": 1, \"name\": null, \"age\": 25}]"),
                    "INSERT with omitted column → NULL");
        }

        SECTION("Executor: ошибки");
        {
            DBMS dbms2;
            Executor exec(dbms2);

            UseDatabaseNode udb; udb.name = "nope";
            EXPECT_THROW(exec.execute(udb), "USE on missing database");

            SelectNode sel;
            sel.table = {"", "x"};
            sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});
            EXPECT_THROW(exec.execute(sel), "SELECT without current database");
        }

        SECTION("Executor: SELECT с WHERE");
        {
            DBMS dbms2;
            Executor exec(dbms2);
            CreateDatabaseNode cdb; cdb.name = "d";
            exec.execute(cdb);
            UseDatabaseNode udb; udb.name = "d";
            exec.execute(udb);

            CreateTableNode ct;
            ct.table = {"", "users"};
            ct.columns.push_back({"id",   ColType::INT,    true,  false, std::nullopt});
            ct.columns.push_back({"name", ColType::STRING, true,  false, std::nullopt});
            ct.columns.push_back({"age",  ColType::INT,    false, false, std::nullopt});
            exec.execute(ct);

            InsertNode ins;
            ins.table = {"", "users"};
            ins.rows = {
                {Value::makeInt(1), Value::makeString("Anya"),  Value::makeInt(25)},
                {Value::makeInt(2), Value::makeString("Petya"), Value::makeInt(30)},
                {Value::makeInt(3), Value::makeString("Alex"),  Value::makeInt(40)},
                {Value::makeInt(4), Value::makeString("Bob"),   Value::makeNull()},
            };
            exec.execute(ins);

            auto makeColRef = [](const std::string& col) {
                auto n = std::make_unique<ColumnRefNode>();
                n->column = col;
                return n;
            };
            auto makeIntLit = [](int v) {
                auto n = std::make_unique<IntLiteralNode>();
                n->value = v;
                return n;
            };

            auto runSelect = [&](NodePtr where) {
                SelectNode sel;
                sel.table = {"", "users"};
                sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});
                sel.where = std::move(where);
                return exec.execute(sel);
            };

            // age > 28
            {
                auto where = std::make_unique<BinaryOpNode>();
                where->op = BinaryOpNode::Op::GT;
                where->left = makeColRef("age");
                where->right = makeIntLit(28);
                std::cout << "  age > 28 → " << runSelect(std::move(where)) << "\n";
            }

            // age BETWEEN 20 AND 35
            {
                auto where = std::make_unique<BetweenNode>();
                where->expr  = makeColRef("age");
                where->lower = makeIntLit(20);
                where->upper = makeIntLit(35);
                std::cout << "  age BETWEEN 20 AND 35 → " << runSelect(std::move(where)) << "\n";
            }

            // name LIKE "A.*"
            {
                auto where = std::make_unique<LikeNode>();
                where->expr = makeColRef("name");
                where->pattern = "A.*";
                std::cout << "  name LIKE \"A.*\" → " << runSelect(std::move(where)) << "\n";
            }

            // age > 28 AND name LIKE "A.*"
            {
                auto leftCmp = std::make_unique<BinaryOpNode>();
                leftCmp->op = BinaryOpNode::Op::GT;
                leftCmp->left = makeColRef("age");
                leftCmp->right = makeIntLit(28);

                auto rightLike = std::make_unique<LikeNode>();
                rightLike->expr = makeColRef("name");
                rightLike->pattern = "A.*";

                auto where = std::make_unique<LogicalNode>();
                where->op = LogicalNode::Op::AND;
                where->left = std::move(leftCmp);
                where->right = std::move(rightLike);
                std::cout << "  age > 28 AND name LIKE \"A.*\" → "
                        << runSelect(std::move(where)) << "\n";
            }
        }

        SECTION("Executor: DELETE");
        {
            DBMS dbms2;
            Executor exec(dbms2);
            CreateDatabaseNode cdb; cdb.name = "d";
            exec.execute(cdb);
            UseDatabaseNode udb; udb.name = "d";
            exec.execute(udb);

            CreateTableNode ct;
            ct.table = {"", "users"};
            ct.columns.push_back({"id",   ColType::INT,    true,  false, std::nullopt});
            ct.columns.push_back({"name", ColType::STRING, true,  false, std::nullopt});
            ct.columns.push_back({"age",  ColType::INT,    false, false, std::nullopt});
            exec.execute(ct);

            InsertNode ins;
            ins.table = {"", "users"};
            ins.rows = {
                {Value::makeInt(1), Value::makeString("Anya"),  Value::makeInt(25)},
                {Value::makeInt(2), Value::makeString("Petya"), Value::makeInt(30)},
                {Value::makeInt(3), Value::makeString("Alex"),  Value::makeInt(40)},
            };
            exec.execute(ins);

            // DELETE FROM users WHERE age > 28 — должны остаться только Anya.
            DeleteNode del;
            del.table = {"", "users"};
            auto colRef = std::make_unique<ColumnRefNode>();
            colRef->column = "age";
            auto lit = std::make_unique<IntLiteralNode>();
            lit->value = 28;
            auto where = std::make_unique<BinaryOpNode>();
            where->op = BinaryOpNode::Op::GT;
            where->left = std::move(colRef);
            where->right = std::move(lit);
            del.where = std::move(where);
            EXPECT_EQ(exec.execute(del), std::string("OK"), "DELETE age > 28");

            // Проверим что осталась только Anya.
            SelectNode sel;
            sel.table = {"", "users"};
            sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});
            std::string json = exec.execute(sel);
            EXPECT_EQ(json,
                    std::string("[{\"id\": 1, \"name\": \"Anya\", \"age\": 25}]"),
                    "after DELETE only Anya remains");

            // DELETE FROM users (без WHERE) — таблица должна стать пустой.
            DeleteNode delAll;
            delAll.table = {"", "users"};
            delAll.where = nullptr;
            EXPECT_EQ(exec.execute(delAll), std::string("OK"), "DELETE all");

            SelectNode selEmpty;
            selEmpty.table = {"", "users"};
            selEmpty.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});
            EXPECT_EQ(exec.execute(selEmpty), std::string("[]"), "table empty after DELETE all");
        }

        SECTION("Executor: UPDATE");
        {
            DBMS dbms2;
            Executor exec(dbms2);
            CreateDatabaseNode cdb; cdb.name = "d";
            exec.execute(cdb);
            UseDatabaseNode udb; udb.name = "d";
            exec.execute(udb);

            CreateTableNode ct;
            ct.table = {"", "users"};
            ct.columns.push_back({"id",   ColType::INT,    true,  false, std::nullopt});
            ct.columns.push_back({"name", ColType::STRING, true,  false, std::nullopt});
            ct.columns.push_back({"age",  ColType::INT,    false, false, std::nullopt});
            exec.execute(ct);

            InsertNode ins;
            ins.table = {"", "users"};
            ins.rows = {
                {Value::makeInt(1), Value::makeString("Anya"),  Value::makeInt(25)},
                {Value::makeInt(2), Value::makeString("Petya"), Value::makeInt(30)},
                {Value::makeInt(3), Value::makeString("Alex"),  Value::makeInt(40)},
            };
            exec.execute(ins);

            // UPDATE users SET age = 99 WHERE name LIKE "A.*"
            // Должны измениться Anya и Alex, Petya остаётся как есть.
            {
                UpdateNode upd;
                upd.table = {"", "users"};

                auto valNode = std::make_unique<IntLiteralNode>();
                valNode->value = 99;
                upd.assignments.emplace_back("age", std::move(valNode));

                auto colRef = std::make_unique<ColumnRefNode>();
                colRef->column = "name";
                auto like = std::make_unique<LikeNode>();
                like->expr = std::move(colRef);
                like->pattern = "A.*";
                upd.where = std::move(like);

                EXPECT_EQ(exec.execute(upd), std::string("OK"), "UPDATE age=99 WHERE name LIKE A.*");
            }

            SelectNode sel;
            sel.table = {"", "users"};
            sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});
            std::string json = exec.execute(sel);
            std::cout << "After UPDATE: " << json << "\n";
            EXPECT_EQ(json,
                    std::string("[{\"id\": 1, \"name\": \"Anya\", \"age\": 99}, "
                                "{\"id\": 2, \"name\": \"Petya\", \"age\": 30}, "
                                "{\"id\": 3, \"name\": \"Alex\", \"age\": 99}]"),
                    "Anya and Alex updated, Petya untouched");

            // UPDATE без WHERE — меняем всех.
            {
                UpdateNode upd;
                upd.table = {"", "users"};

                auto valNode = std::make_unique<StringLiteralNode>();
                valNode->value = StringPool::instance().intern("Unknown");
                upd.assignments.emplace_back("name", std::move(valNode));

                upd.where = nullptr;
                EXPECT_EQ(exec.execute(upd), std::string("OK"), "UPDATE name=Unknown без WHERE");
            }

            json = exec.execute(sel);
            EXPECT_EQ(json,
                    std::string("[{\"id\": 1, \"name\": \"Unknown\", \"age\": 99}, "
                                "{\"id\": 2, \"name\": \"Unknown\", \"age\": 30}, "
                                "{\"id\": 3, \"name\": \"Unknown\", \"age\": 99}]"),
                    "UPDATE without WHERE affects all rows");

            // UPDATE с несуществующей колонкой — должна быть ошибка.
            {
                UpdateNode upd;
                upd.table = {"", "users"};
                auto valNode = std::make_unique<IntLiteralNode>();
                valNode->value = 0;
                upd.assignments.emplace_back("nope", std::move(valNode));
                upd.where = nullptr;
                EXPECT_THROW(exec.execute(upd), "UPDATE: nonexistent column");
            }
        }

        SECTION("Executor: SELECT с конкретными колонками + алиасы");
        {
            DBMS dbms2;
            Executor exec(dbms2);
            CreateDatabaseNode cdb; cdb.name = "d";
            exec.execute(cdb);
            UseDatabaseNode udb; udb.name = "d";
            exec.execute(udb);

            CreateTableNode ct;
            ct.table = {"", "users"};
            ct.columns.push_back({"id",   ColType::INT,    true,  false, std::nullopt});
            ct.columns.push_back({"name", ColType::STRING, true,  false, std::nullopt});
            ct.columns.push_back({"age",  ColType::INT,    false, false, std::nullopt});
            exec.execute(ct);

            InsertNode ins;
            ins.table = {"", "users"};
            ins.rows = {
                {Value::makeInt(1), Value::makeString("Anya"),  Value::makeInt(25)},
                {Value::makeInt(2), Value::makeString("Petya"), Value::makeInt(30)},
            };
            exec.execute(ins);

            // SELECT id, name FROM users
            {
                SelectNode sel;
                sel.table = {"", "users"};
                sel.columns.push_back({false, "id",   std::nullopt, SelectColumnNode::Aggregate::NONE});
                sel.columns.push_back({false, "name", std::nullopt, SelectColumnNode::Aggregate::NONE});
                std::string json = exec.execute(sel);
                EXPECT_EQ(json,
                        std::string("[{\"id\": 1, \"name\": \"Anya\"}, "
                                    "{\"id\": 2, \"name\": \"Petya\"}]"),
                        "SELECT id, name FROM users");
            }

            // SELECT name AS person, age AS years FROM users
            {
                SelectNode sel;
                sel.table = {"", "users"};
                sel.columns.push_back({false, "name", std::optional<std::string>("person"),
                                    SelectColumnNode::Aggregate::NONE});
                sel.columns.push_back({false, "age",  std::optional<std::string>("years"),
                                    SelectColumnNode::Aggregate::NONE});
                std::string json = exec.execute(sel);
                EXPECT_EQ(json,
                        std::string("[{\"person\": \"Anya\", \"years\": 25}, "
                                    "{\"person\": \"Petya\", \"years\": 30}]"),
                        "SELECT с алиасами");
            }

            // SELECT name FROM users WHERE age > 26
            {
                SelectNode sel;
                sel.table = {"", "users"};
                sel.columns.push_back({false, "name", std::nullopt, SelectColumnNode::Aggregate::NONE});

                auto colRef = std::make_unique<ColumnRefNode>();
                colRef->column = "age";
                auto lit = std::make_unique<IntLiteralNode>();
                lit->value = 26;
                auto where = std::make_unique<BinaryOpNode>();
                where->op = BinaryOpNode::Op::GT;
                where->left = std::move(colRef);
                where->right = std::move(lit);
                sel.where = std::move(where);

                std::string json = exec.execute(sel);
                EXPECT_EQ(json,
                        std::string("[{\"name\": \"Petya\"}]"),
                        "SELECT name WHERE age > 26");
            }

            // SELECT nope FROM users — ошибка.
            {
                SelectNode sel;
                sel.table = {"", "users"};
                sel.columns.push_back({false, "nope", std::nullopt, SelectColumnNode::Aggregate::NONE});
                EXPECT_THROW(exec.execute(sel), "SELECT: nonexistent column");
            }
        }

        SECTION("Indexes: автоматическое создание для INDEXED-колонки");
        {
            std::vector<Column> schema;
            schema.emplace_back("id",   DataType::Int,    /*notNull=*/true, /*indexed=*/true);
            schema.emplace_back("name", DataType::String, /*notNull=*/true);

            Table products("products", std::move(schema));

            // Просто проверяем что вставка/удаление не падают и индекс реально есть.
            products.insertRow(Row({Value::makeInt(1), Value::makeString("apple")}));
            products.insertRow(Row({Value::makeInt(2), Value::makeString("banana")}));
            EXPECT_EQ(products.rows().size(), std::size_t(2), "2 rows inserted");

            // Дубль по INDEXED — должно бросить.
            EXPECT_THROW(
                products.insertRow(Row({Value::makeInt(1), Value::makeString("cherry")})),
                "INSERT duplicate INDEXED key");

            // После неудачной вставки таблица не испортилась.
            EXPECT_EQ(products.rows().size(), std::size_t(2), "rows unchanged after duplicate");

            // Индекс есть и работает: getIndex возвращает не-nullptr.
            EXPECT_EQ(products.getIndex("id") != nullptr, true, "getIndex(id) is not null");
            EXPECT_EQ(products.getIndex("name") == nullptr, true, "getIndex(name) is null (not indexed)");
        }

        SECTION("Indexes: DELETE и REPLACE поддерживают индекс");
        {
            std::vector<Column> schema;
            schema.emplace_back("id",   DataType::Int,    /*notNull=*/true, /*indexed=*/true);
            schema.emplace_back("name", DataType::String, /*notNull=*/true);

            Table t("t", std::move(schema));
            t.insertRow(Row({Value::makeInt(1), Value::makeString("a")}));
            t.insertRow(Row({Value::makeInt(2), Value::makeString("b")}));
            t.insertRow(Row({Value::makeInt(3), Value::makeString("c")}));

            // Удалили строку с id=2. Теперь id=2 должен быть свободен.
            t.deleteRows({1});  // строка с id=2 на позиции 1
            EXPECT_EQ(t.rows().size(), std::size_t(2), "2 rows after delete");

            // После удаления id=2 — можно снова вставить запись с id=2.
            t.insertRow(Row({Value::makeInt(2), Value::makeString("new")}));
            EXPECT_EQ(t.rows().size(), std::size_t(3), "3 rows after re-insert");

            // replaceRow: поменяли id у первой строки.
            t.replaceRow(0, Row({Value::makeInt(99), Value::makeString("a")}));
            // Теперь id=1 свободен, можно вставить.
            t.insertRow(Row({Value::makeInt(1), Value::makeString("brand new")}));
            EXPECT_EQ(t.rows().size(), std::size_t(4), "4 rows after replace+insert");

            // А вот id=99 теперь занят — дубль.
            EXPECT_THROW(
                t.insertRow(Row({Value::makeInt(99), Value::makeString("x")})),
                "INSERT id=99 (taken after replace)");
        }

        SECTION("Executor: WHERE использует индекс");
        {
            DBMS dbms2;
            Executor exec(dbms2);
            CreateDatabaseNode cdb; cdb.name = "d";
            exec.execute(cdb);
            UseDatabaseNode udb; udb.name = "d";
            exec.execute(udb);

            // Таблица с INDEXED колонкой id.
            CreateTableNode ct;
            ct.table = {"", "users"};
            ct.columns.push_back({"id",   ColType::INT,    true,  true,  std::nullopt});  // INDEXED
            ct.columns.push_back({"name", ColType::STRING, true,  false, std::nullopt});
            exec.execute(ct);

            InsertNode ins;
            ins.table = {"", "users"};
            ins.rows = {
                {Value::makeInt(1),  Value::makeString("Anya")},
                {Value::makeInt(5),  Value::makeString("Petya")},
                {Value::makeInt(10), Value::makeString("Alex")},
                {Value::makeInt(20), Value::makeString("Bob")},
            };
            exec.execute(ins);

            // WHERE id == 5 — должен использовать индекс, результат: Petya.
            {
                SelectNode sel;
                sel.table = {"", "users"};
                sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});

                auto colRef = std::make_unique<ColumnRefNode>();
                colRef->column = "id";
                auto lit = std::make_unique<IntLiteralNode>();
                lit->value = 5;
                auto where = std::make_unique<BinaryOpNode>();
                where->op = BinaryOpNode::Op::EQ;
                where->left = std::move(colRef);
                where->right = std::move(lit);
                sel.where = std::move(where);

                std::string json = exec.execute(sel);
                EXPECT_EQ(json,
                        std::string("[{\"id\": 5, \"name\": \"Petya\"}]"),
                        "WHERE id == 5 (через индекс)");
            }

            // WHERE id BETWEEN 5 AND 15 — индекс, полуинтервал.
            // Должны попасть id=5 и id=10 (15 не включительно).
            {
                SelectNode sel;
                sel.table = {"", "users"};
                sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});

                auto colRef = std::make_unique<ColumnRefNode>();
                colRef->column = "id";
                auto loLit = std::make_unique<IntLiteralNode>();
                loLit->value = 5;
                auto hiLit = std::make_unique<IntLiteralNode>();
                hiLit->value = 15;
                auto where = std::make_unique<BetweenNode>();
                where->expr = std::move(colRef);
                where->lower = std::move(loLit);
                where->upper = std::move(hiLit);
                sel.where = std::move(where);

                std::string json = exec.execute(sel);
                EXPECT_EQ(json,
                        std::string("[{\"id\": 5, \"name\": \"Petya\"}, "
                                    "{\"id\": 10, \"name\": \"Alex\"}]"),
                        "WHERE id BETWEEN 5 AND 15 (через индекс)");
            }

            // WHERE name == "Anya" — name НЕ индексирована, должен пройти полный скан.
            // Результат должен быть тот же, но логика другая.
            {
                SelectNode sel;
                sel.table = {"", "users"};
                sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});

                auto colRef = std::make_unique<ColumnRefNode>();
                colRef->column = "name";
                auto lit = std::make_unique<StringLiteralNode>();
                lit->value = StringPool::instance().intern("Anya");
                auto where = std::make_unique<BinaryOpNode>();
                where->op = BinaryOpNode::Op::EQ;
                where->left = std::move(colRef);
                where->right = std::move(lit);
                sel.where = std::move(where);

                std::string json = exec.execute(sel);
                EXPECT_EQ(json,
                        std::string("[{\"id\": 1, \"name\": \"Anya\"}]"),
                        "WHERE name == \"Anya\" (полный скан, не индексирована)");
            }
        }

        SECTION("Доп. 10: DEFAULT значения для колонок");
        {
            DBMS dbms2;
            Executor exec(dbms2);
            CreateDatabaseNode cdb; cdb.name = "d";
            exec.execute(cdb);
            UseDatabaseNode udb; udb.name = "d";
            exec.execute(udb);

            // CREATE TABLE t (id int NOT_NULL, status string DEFAULT "active", count int DEFAULT 0)
            CreateTableNode ct;
            ct.table = {"", "t"};
            ct.columns.push_back({"id", ColType::INT, true, false, std::nullopt});
            ct.columns.push_back({"status", ColType::STRING, false, false,
                                std::optional<std::string>("active")});
            ct.columns.push_back({"count", ColType::INT, false, false,
                                std::optional<std::string>("0")});
            exec.execute(ct);

            // INSERT с пропуском status и count — должны взять DEFAULT.
            {
                InsertNode ins;
                ins.table = {"", "t"};
                ins.columns = {"id"};
                ins.rows = {{Value::makeInt(1)}};
                exec.execute(ins);
            }

            SelectNode sel;
            sel.table = {"", "t"};
            sel.columns.push_back({true, "", std::nullopt, SelectColumnNode::Aggregate::NONE});
            std::string json = exec.execute(sel);
            EXPECT_EQ(json,
                    std::string("[{\"id\": 1, \"status\": \"active\", \"count\": 0}]"),
                    "INSERT с пропусками → DEFAULT значения");

            // INSERT с явным status — должен перебить DEFAULT.
            {
                InsertNode ins;
                ins.table = {"", "t"};
                ins.columns = {"id", "status"};
                ins.rows = {{Value::makeInt(2), Value::makeString("disabled")}};
                exec.execute(ins);
            }

            json = exec.execute(sel);
            EXPECT_EQ(json,
                    std::string("[{\"id\": 1, \"status\": \"active\", \"count\": 0}, "
                                "{\"id\": 2, \"status\": \"disabled\", \"count\": 0}]"),
                    "явное значение перебивает DEFAULT");

            // CREATE TABLE с DEFAULT "abc" для INT-колонки — должно бросить.
            {
                CreateTableNode bad;
                bad.table = {"", "bad"};
                bad.columns.push_back({"id", ColType::INT, false, false,
                                    std::optional<std::string>("abc")});
                EXPECT_THROW(exec.execute(bad), "DEFAULT \"abc\" для INT — ошибка");
            }
        }

        return failures;

    } catch (const std::exception& e) {
        std::cerr << "FATAL: unexpected exception: " << e.what() << "\n";
        return 1;
    }
}