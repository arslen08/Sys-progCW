#include "../include/string_pool.hpp"

StringPool& StringPool::instance() {
    static StringPool pool;
    return pool;
}

const std::string* StringPool::intern(const std::string& s) {
    auto it = pool_.find(s);
    if (it != pool_.end()) {
        return it->second.get();
    }
    auto ptr = std::make_unique<std::string>(s);
    const std::string* result = ptr.get();
    pool_.emplace(s, std::move(ptr));
    return result;
}

const std::string* StringPool::intern(std::string&& s) {
    auto it = pool_.find(s);
    if (it != pool_.end()) {
        return it->second.get();
    }
    auto ptr = std::make_unique<std::string>(std::move(s));
    const std::string* result = ptr.get();
    pool_.emplace(*result, std::move(ptr));
    return result;
}

size_t StringPool::size() const {
    return pool_.size();
}

void StringPool::clear() {
    pool_.clear();
}