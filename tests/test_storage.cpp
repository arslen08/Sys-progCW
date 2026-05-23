#include "storage.hpp"
#include "dbms.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

static int passed = 0;
static int failed = 0;
#define CHECK(e) do { if (e) ++passed; else { ++failed; \
    std::cerr << "FAIL: " << #e << " (" << __LINE__ << ")\n"; } } while (0)

void test_roundtrip_basic() {
    const std::string dir = "/tmp/storage_test";
    fs::remove_all(dir);

    {
        DBMS d;
        Database& shop = d.createDatabase("shop");
        std::vector<Column> cols;
        cols.emplace_back("id",   DataType::Int,    true, true);
        cols.emplace_back("name", DataType::String, true, false);
        cols.emplace_back("note", DataType::String, false, false);
        Table& t = shop.createTable("users", std::move(cols));

        t.insertRow(Row({Value::makeInt(1), Value::makeString("alice"), Value::makeString("hi")}));
        t.insertRow(Row({Value::makeInt(2), Value::makeString("bob"),   Value::makeNull()}));
        t.insertRow(Row({Value::makeInt(3), Value::makeString("carol"), Value::makeString("x")}));

        Storage s(dir);
        s.saveAll(d);
    }

    CHECK(fs::exists(dir + "/shop/users.tbl"));
    CHECK(fs::exists(dir + "/shop/users.id.idx"));

    {
        DBMS d;
        Storage s(dir);
        s.loadAll(d);

        CHECK(d.hasDatabase("shop"));
        Database& shop = d.getDatabase("shop");
        CHECK(shop.hasTable("users"));
        const Table& t = shop.getTable("users");

        CHECK(t.columns().size() == 3);
        CHECK(t.columns()[0].name() == "id");
        CHECK(t.columns()[0].isIndexed());
        CHECK(t.columns()[1].name() == "name");
        CHECK(t.columns()[1].isNotNull());

        CHECK(t.rows().size() == 3);
        CHECK(t.rows()[0].at(0).asInt() == 1);
        CHECK(t.rows()[0].at(1).asString() == "alice");
        CHECK(t.rows()[1].at(2).isNull());

        const IIndex* idx = t.getIndex("id");
        CHECK(idx != nullptr);
        CHECK(idx->findEqual(Value::makeInt(2)).value() == 1);
        CHECK(idx->findEqual(Value::makeInt(99)).has_value() == false);
    }

    fs::remove_all(dir);
}

void test_empty_dbms() {
    const std::string dir = "/tmp/storage_test_empty";
    fs::remove_all(dir);
    DBMS d;
    Storage s(dir);
    s.saveAll(d);
    DBMS d2;
    s.loadAll(d2);
    CHECK(d2.databaseNames().empty());
    fs::remove_all(dir);
}

void test_multiple_databases() {
    const std::string dir = "/tmp/storage_test_multi";
    fs::remove_all(dir);
    {
        DBMS d;
        d.createDatabase("a");
        d.createDatabase("b");
        Database& a = d.getDatabase("a");
        a.createTable("t1", {Column("x", DataType::Int)});
        Storage s(dir);
        s.saveAll(d);
    }
    {
        DBMS d;
        Storage s(dir);
        s.loadAll(d);
        CHECK(d.hasDatabase("a"));
        CHECK(d.hasDatabase("b"));
        CHECK(d.getDatabase("a").hasTable("t1"));
    }
    fs::remove_all(dir);
}

int main() {
    test_roundtrip_basic();
    test_empty_dbms();
    test_multiple_databases();
    std::cout << "\nStorage: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}