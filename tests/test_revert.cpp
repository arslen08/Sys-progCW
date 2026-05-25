#include "revert.hpp"
#include "journal_storage.hpp"
#include "dbms.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <thread>

namespace fs = std::filesystem;

static int passed = 0;
static int failed = 0;
#define CHECK(e) do { if (e) ++passed; else { ++failed; \
    std::cerr << "FAIL: " << #e << " (" << __LINE__ << ")\n"; } } while (0)

void test_revert_after_inserts() {
    const std::string logFile = "/tmp/rev_test.log";
    fs::remove(logFile);

    DBMS d;
    Database& db = d.createDatabase("shop");
    db.createTable("users", {
        Column("id",   DataType::Int,    true, true),
        Column("name", DataType::String, true, false)
    });
    Table& t = db.getTable("users");

    JournalStorage j(logFile);
    t.setJournal(&j);

    t.insertRow(Row({Value::makeInt(1), Value::makeString("alice")}));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto checkpoint = std::chrono::system_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));

    t.insertRow(Row({Value::makeInt(2), Value::makeString("bob")}));
    t.insertRow(Row({Value::makeInt(3), Value::makeString("carol")}));

    CHECK(t.rows().size() == 3);

    Revert::revertTable(db, "users", checkpoint, j);

    CHECK(t.rows().size() == 1);
    CHECK(t.rows()[0].at(0).asInt() == 1);
    CHECK(t.rows()[0].at(1).asString() == "alice");

    fs::remove(logFile);
}

void test_revert_after_delete() {
    const std::string logFile = "/tmp/rev_test2.log";
    fs::remove(logFile);

    DBMS d;
    Database& db = d.createDatabase("s");
    db.createTable("t", {Column("x", DataType::Int, true, true)});
    Table& t = db.getTable("t");
    JournalStorage j(logFile);
    t.setJournal(&j);

    t.insertRow(Row({Value::makeInt(10)}));
    t.insertRow(Row({Value::makeInt(20)}));
    t.insertRow(Row({Value::makeInt(30)}));

    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto checkpoint = std::chrono::system_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));

    t.deleteRows({1});
    CHECK(t.rows().size() == 2);

    Revert::revertTable(db, "t", checkpoint, j);
    CHECK(t.rows().size() == 3);
    CHECK(t.rows()[0].at(0).asInt() == 10);
    CHECK(t.rows()[1].at(0).asInt() == 20);
    CHECK(t.rows()[2].at(0).asInt() == 30);

    fs::remove(logFile);
}

void test_revert_after_replace() {
    const std::string logFile = "/tmp/rev_test3.log";
    fs::remove(logFile);

    DBMS d;
    Database& db = d.createDatabase("s");
    db.createTable("t", {
        Column("id",   DataType::Int,    true, true),
        Column("name", DataType::String, false, false)
    });
    Table& t = db.getTable("t");
    JournalStorage j(logFile);
    t.setJournal(&j);

    t.insertRow(Row({Value::makeInt(1), Value::makeString("old")}));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto checkpoint = std::chrono::system_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));

    t.replaceRow(0, Row({Value::makeInt(1), Value::makeString("new")}));
    CHECK(t.rows()[0].at(1).asString() == "new");

    Revert::revertTable(db, "t", checkpoint, j);
    CHECK(t.rows()[0].at(1).asString() == "old");

    fs::remove(logFile);
}

void test_parse_timestamp() {
    auto tp = Revert::parseTimestamp("2025.05.20-14:30:00.500");
    CHECK(tp.time_since_epoch().count() > 0);

    bool threw = false;
    try { Revert::parseTimestamp("garbage"); } catch (...) { threw = true; }
    CHECK(threw);
}

int main() {
    test_revert_after_inserts();
    test_revert_after_delete();
    test_revert_after_replace();
    test_parse_timestamp();
    std::cout << "\nRevert: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}