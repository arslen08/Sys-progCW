#include "../include/string_pool.hpp"
#include <iostream>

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

void test_intern_same_string_returns_same_ptr() {
    StringPool::instance().clear();
    
    const std::string* p1 = StringPool::instance().intern("hello");
    const std::string* p2 = StringPool::instance().intern("hello");
    
    CHECK(p1 == p2);
    CHECK(*p1 == "hello");
    CHECK(*p2 == "hello");
}

void test_intern_different_strings_return_different_ptrs() {
    StringPool::instance().clear();
    
    const std::string* p1 = StringPool::instance().intern("hello");
    const std::string* p2 = StringPool::instance().intern("world");
    
    CHECK(p1 != p2);
    CHECK(*p1 == "hello");
    CHECK(*p2 == "world");
}

void test_intern_with_rvalue() {
    StringPool::instance().clear();
    
    std::string s = "test";
    const std::string* p1 = StringPool::instance().intern(std::move(s));
    const std::string* p2 = StringPool::instance().intern("test");
    
    CHECK(p1 == p2);
    CHECK(*p1 == "test");
}

void test_pool_size() {
    StringPool::instance().clear();
    CHECK(StringPool::instance().size() == 0);
    
    StringPool::instance().intern("a");
    CHECK(StringPool::instance().size() == 1);
    
    StringPool::instance().intern("a");  // повтор
    CHECK(StringPool::instance().size() == 1);  // не увеличился
    
    StringPool::instance().intern("b");
    CHECK(StringPool::instance().size() == 2);
}

int main() {
    test_intern_same_string_returns_same_ptr();
    test_intern_different_strings_return_different_ptrs();
    test_intern_with_rvalue();
    test_pool_size();
    
    std::cout << "\nРезультат: " << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}