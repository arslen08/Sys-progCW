#include "index/bstar_tree_index.hpp"
#include "value.hpp"

#include <cassert>
#include <cstdio>
#include <iostream>
#include <string>

static int passed = 0;
static int failed = 0;

#define CHECK(expr)                                                          \
    do {                                                                     \
        if (expr) { ++passed; }                                              \
        else { ++failed;                                                     \
            std::cerr << "FAIL: " << #expr << " (" << __LINE__ << ")\n"; }   \
    } while (0)

void test_int_save_load() {
    const std::string fname = "/tmp/bstar_test_int.idx";

    {
        BStarTreeIndex idx(DataType::Int);
        for (int i = 0; i < 50; ++i) {
            idx.insert(Value::makeInt(i * 3), static_cast<std::size_t>(i + 100));
        }
        idx.save(fname);
    }

    {
        BStarTreeIndex idx(DataType::Int);
        idx.load(fname);
        for (int i = 0; i < 50; ++i) {
            auto r = idx.findEqual(Value::makeInt(i * 3));
            CHECK(r.has_value());
            CHECK(r.value() == static_cast<std::size_t>(i + 100));
        }
        CHECK(!idx.findEqual(Value::makeInt(7)).has_value());
    }

    std::remove(fname.c_str());
}

void test_string_save_load() {
    const std::string fname = "/tmp/bstar_test_str.idx";

    {
        BStarTreeIndex idx(DataType::String);
        idx.insert(Value::makeString("alpha"),   0);
        idx.insert(Value::makeString("bravo"),   1);
        idx.insert(Value::makeString("charlie"), 2);
        idx.insert(Value::makeString("delta"),   3);
        idx.save(fname);
    }

    {
        BStarTreeIndex idx(DataType::String);
        idx.load(fname);
        CHECK(idx.findEqual(Value::makeString("alpha")).value() == 0);
        CHECK(idx.findEqual(Value::makeString("delta")).value() == 3);
        CHECK(!idx.findEqual(Value::makeString("zulu")).has_value());
    }

    std::remove(fname.c_str());
}

void test_empty_save_load() {
    const std::string fname = "/tmp/bstar_test_empty.idx";

    {
        BStarTreeIndex idx(DataType::Int);
        idx.save(fname);
    }
    {
        BStarTreeIndex idx(DataType::Int);
        idx.load(fname);
        CHECK(!idx.findEqual(Value::makeInt(0)).has_value());
    }

    std::remove(fname.c_str());
}

void test_bad_magic() {
    const std::string fname = "/tmp/bstar_test_bad.idx";
    {
        FILE* f = std::fopen(fname.c_str(), "wb");
        std::fwrite("XXXX", 1, 4, f);
        std::fclose(f);
    }
    BStarTreeIndex idx(DataType::Int);
    bool threw = false;
    try { idx.load(fname); } catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
    std::remove(fname.c_str());
}

void test_type_mismatch() {
    const std::string fname = "/tmp/bstar_test_mismatch.idx";
    {
        BStarTreeIndex idx(DataType::Int);
        idx.insert(Value::makeInt(1), 0);
        idx.save(fname);
    }
    BStarTreeIndex idx(DataType::String);
    bool threw = false;
    try { idx.load(fname); } catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
    std::remove(fname.c_str());
}

void test_range_after_load() {
    const std::string fname = "/tmp/bstar_test_range.idx";
    {
        BStarTreeIndex idx(DataType::Int);
        for (int i = 0; i < 20; ++i) idx.insert(Value::makeInt(i), i);
        idx.save(fname);
    }
    BStarTreeIndex idx(DataType::Int);
    idx.load(fname);
    auto res = idx.findRange(Value::makeInt(5), Value::makeInt(10));
    CHECK(res.size() == 5);
    std::remove(fname.c_str());
}

int main() {
    test_int_save_load();
    test_string_save_load();
    test_empty_save_load();
    test_bad_magic();
    test_type_mismatch();
    test_range_after_load();
    std::cout << "\nИндекс persistence: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}