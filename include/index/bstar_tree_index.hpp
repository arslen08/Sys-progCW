#pragma once

#include <stdexcept>
#include <string>
#include <variant>

#include "iindex.hpp"
#include "index/bstar_tree.hpp"
#include "value.hpp"

class BStarTreeIndex : public IIndex {
public:
    explicit BStarTreeIndex(DataType type) : type_(type) {
        if (type == DataType::Int) {
            tree_ = BStarTree<int>{};
        } else {
            tree_ = BStarTree<std::string>{};
        }
    }

    void insert(const Value& key, std::size_t row_id) override {
        checkNotNull(key);
        if (type_ == DataType::Int) {
            std::get<BStarTree<int>>(tree_).insert(key.asInt(), row_id);
        } else {
            std::get<BStarTree<std::string>>(tree_).insert(key.asString(), row_id);
        }
    }

    void remove(const Value& key) override {
        checkNotNull(key);
        if (type_ == DataType::Int) {
            std::get<BStarTree<int>>(tree_).remove(key.asInt());
        } else {
            std::get<BStarTree<std::string>>(tree_).remove(key.asString());
        }
    }

    std::optional<std::size_t> findEqual(const Value& key) const override {
        if (key.isNull()) return std::nullopt;
        if (type_ == DataType::Int) {
            return std::get<BStarTree<int>>(tree_).find(key.asInt());
        } else {
            return std::get<BStarTree<std::string>>(tree_).find(key.asString());
        }
    }

    std::vector<std::size_t> findRange(const Value& low, const Value& high) const override {
        if (low.isNull() || high.isNull()) return {};
        if (type_ == DataType::Int) {
            return std::get<BStarTree<int>>(tree_).range(low.asInt(), high.asInt());
        } else {
            return std::get<BStarTree<std::string>>(tree_).range(low.asString(), high.asString());
        }
    }

private:
    DataType type_;
    std::variant<BStarTree<int>, BStarTree<std::string>> tree_;

    static void checkNotNull(const Value& v) {
        if (v.isNull()) {
            throw std::invalid_argument("BStarTreeIndex: cannot index NULL value");
        }
    }
};  