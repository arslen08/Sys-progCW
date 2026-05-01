#include "index/bstar_tree.hpp"
#include <cassert>
#include <iostream>
#include <string>
#include <stdexcept>

static int passed = 0;
static int failed = 0;

#define CHECK(expr)                                                         \
    do {                                                                    \
        if (expr) {                                                         \
            ++passed;                                                       \
        } else {                                                            \
            ++failed;                                                       \
            std::cerr << "FAIL: " << #expr << " (" << __FILE__             \
                      << ":" << __LINE__ << ")\n";                         \
        }                                                                   \
    } while (0)

void test_empty_tree() {
    BStarTree<int> t;
    CHECK(t.empty());
    CHECK(t.size() == 0);
    CHECK(!t.find(1).has_value());
    CHECK(t.range(0, 100).empty());
    CHECK(!t.remove(42));
}

void test_single_insert_find() {
    BStarTree<int> t;
    t.insert(10, 0);
    CHECK(t.size() == 1);
    CHECK(!t.empty());
    CHECK(t.find(10).has_value());
    CHECK(t.find(10).value() == 0);
    CHECK(!t.find(99).has_value());
}

void test_duplicate_throws() {
    BStarTree<int> t;
    t.insert(5, 0);
    bool threw = false;
    try {
        t.insert(5, 1);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(t.size() == 1);
}

void test_insert_many_find_all() {
    BStarTree<int> t;
    const int N = 50;
    for (int i = 0; i < N; ++i) {
        t.insert(i, static_cast<std::size_t>(i * 10));
    }
    CHECK(t.size() == N);
    for (int i = 0; i < N; ++i) {
        auto res = t.find(i);
        CHECK(res.has_value());
        CHECK(res.value() == static_cast<std::size_t>(i * 10));
    }
    CHECK(!t.find(-1).has_value());
    CHECK(!t.find(N).has_value());
}

void test_insert_reverse_order() {
    BStarTree<int> t;
    const int N = 30;
    for (int i = N - 1; i >= 0; --i) {
        t.insert(i, static_cast<std::size_t>(i));
    }
    CHECK(t.size() == N);
    for (int i = 0; i < N; ++i) {
        CHECK(t.find(i).has_value());
        CHECK(t.find(i).value() == static_cast<std::size_t>(i));
    }
}

void test_range_basic() {
    BStarTree<int> t;
    for (int i = 0; i < 20; ++i) {
        t.insert(i, static_cast<std::size_t>(i));
    }
    auto res = t.range(5, 10);
    CHECK(res.size() == 5);
    for (std::size_t i = 0; i < res.size(); ++i) {
        CHECK(res[i] == i + 5);
    }
}

void test_range_empty_interval() {
    BStarTree<int> t;
    for (int i = 0; i < 10; ++i) t.insert(i, i);
    CHECK(t.range(5, 5).empty());
    CHECK(t.range(10, 20).empty());
    CHECK(t.range(-5, 0).empty());
}

void test_range_full() {
    BStarTree<int> t;
    const int N = 15;
    for (int i = 0; i < N; ++i) t.insert(i, i);
    auto res = t.range(0, N);
    CHECK(static_cast<int>(res.size()) == N);
}

void test_remove_basic() {
    BStarTree<int> t;
    t.insert(1, 0);
    t.insert(2, 1);
    t.insert(3, 2);

    CHECK(t.remove(2));
    CHECK(t.size() == 2);
    CHECK(!t.find(2).has_value());
    CHECK(t.find(1).has_value());
    CHECK(t.find(3).has_value());
}

void test_remove_nonexistent() {
    BStarTree<int> t;
    t.insert(1, 0);
    CHECK(!t.remove(99));
    CHECK(t.size() == 1);
}

void test_remove_all() {
    BStarTree<int> t;
    const int N = 20;
    for (int i = 0; i < N; ++i) t.insert(i, i);
    for (int i = 0; i < N; ++i) {
        CHECK(t.remove(i));
        CHECK(!t.find(i).has_value());
    }
    CHECK(t.empty());
}

void test_remove_triggers_split() {
    BStarTree<int> t;
    for (int i = 0; i < 30; ++i) t.insert(i, i);
    for (int i = 0; i < 15; ++i) t.remove(i);
    CHECK(t.size() == 15);
    for (int i = 15; i < 30; ++i) {
        CHECK(t.find(i).has_value());
    }
}

void test_string_keys() {
    BStarTree<std::string> t;
    t.insert("banana", 0);
    t.insert("apple",  1);
    t.insert("cherry", 2);
    t.insert("date",   3);
    t.insert("fig",    4);

    CHECK(t.size() == 5);
    CHECK(t.find("apple").has_value());
    CHECK(t.find("apple").value() == 1);
    CHECK(t.find("banana").value() == 0);
    CHECK(!t.find("grape").has_value());

    CHECK(t.remove("banana"));
    CHECK(!t.find("banana").has_value());
    CHECK(t.size() == 4);
}

void test_string_range() {
    BStarTree<std::string> t;
    t.insert("aaa", 0);
    t.insert("bbb", 1);
    t.insert("ccc", 2);
    t.insert("ddd", 3);
    t.insert("eee", 4);

    auto res = t.range("bbb", "ddd");
    CHECK(res.size() == 2);
    CHECK(res[0] == 1);
    CHECK(res[1] == 2);
}

void test_large_insert_remove() {
    BStarTree<int> t;
    const int N = 200;
    for (int i = 0; i < N; ++i) t.insert(i, i);
    CHECK(t.size() == N);

    for (int i = 0; i < N; i += 2) t.remove(i);
    CHECK(t.size() == N / 2);

    for (int i = 0; i < N; ++i) {
        if (i % 2 == 0) CHECK(!t.find(i).has_value());
        else             CHECK(t.find(i).has_value());
    }
}

void test_reinsert_after_remove() {
    BStarTree<int> t;
    t.insert(42, 0);
    t.remove(42);
    CHECK(!t.find(42).has_value());
    t.insert(42, 99);
    CHECK(t.find(42).has_value());
    CHECK(t.find(42).value() == 99);
}

int main() {
    test_empty_tree();
    test_single_insert_find();
    test_duplicate_throws();
    test_insert_many_find_all();
    test_insert_reverse_order();
    test_range_basic();
    test_range_empty_interval();
    test_range_full();
    test_remove_basic();
    test_remove_nonexistent();
    test_remove_all();
    test_remove_triggers_split();
    test_string_keys();
    test_string_range();
    test_large_insert_remove();
    test_reinsert_after_remove();

    std::cout << "\nРезультат: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}