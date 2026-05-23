#pragma once

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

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

    void save(const std::string& filename) const override {
        std::ofstream out(filename, std::ios::binary | std::ios::trunc);
        if (!out) {
            throw std::runtime_error("BStarTreeIndex::save: cannot open " + filename);
        }

        const char magic[4] = {'B', 'S', 'T', 'I'};
        out.write(magic, 4);

        std::uint8_t version   = 1;
        std::uint8_t type_byte = (type_ == DataType::Int) ? 0 : 1;
        out.write(reinterpret_cast<const char*>(&version), 1);
        out.write(reinterpret_cast<const char*>(&type_byte), 1);

        if (type_ == DataType::Int) {
            const auto& tree = std::get<BStarTree<int>>(tree_);
            auto pairs = tree.entries();
            std::uint64_t count = pairs.size();
            out.write(reinterpret_cast<const char*>(&count), 8);
            for (const auto& p : pairs) {
                std::int32_t k  = p.first;
                std::uint64_t v = p.second;
                out.write(reinterpret_cast<const char*>(&k), 4);
                out.write(reinterpret_cast<const char*>(&v), 8);
            }
        } else {
            const auto& tree = std::get<BStarTree<std::string>>(tree_);
            auto pairs = tree.entries();
            std::uint64_t count = pairs.size();
            out.write(reinterpret_cast<const char*>(&count), 8);
            for (const auto& p : pairs) {
                std::uint32_t len = static_cast<std::uint32_t>(p.first.size());
                out.write(reinterpret_cast<const char*>(&len), 4);
                out.write(p.first.data(), len);
                std::uint64_t v = p.second;
                out.write(reinterpret_cast<const char*>(&v), 8);
            }
        }
    }

    void load(const std::string& filename) override {
        std::ifstream in(filename, std::ios::binary);
        if (!in) {
            throw std::runtime_error("BStarTreeIndex::load: cannot open " + filename);
        }

        char magic[4];
        in.read(magic, 4);
        if (in.gcount() != 4 ||
            magic[0] != 'B' || magic[1] != 'S' ||
            magic[2] != 'T' || magic[3] != 'I') {
            throw std::runtime_error("BStarTreeIndex::load: bad magic in " + filename);
        }

        std::uint8_t version = 0, type_byte = 0;
        in.read(reinterpret_cast<char*>(&version), 1);
        in.read(reinterpret_cast<char*>(&type_byte), 1);
        if (version != 1) {
            throw std::runtime_error("BStarTreeIndex::load: unsupported version");
        }
        DataType file_type = (type_byte == 0) ? DataType::Int : DataType::String;
        if (file_type != type_) {
            throw std::runtime_error("BStarTreeIndex::load: type mismatch");
        }

        if (type_ == DataType::Int) {
            tree_ = BStarTree<int>{};
        } else {
            tree_ = BStarTree<std::string>{};
        }

        std::uint64_t count = 0;
        in.read(reinterpret_cast<char*>(&count), 8);

        for (std::uint64_t i = 0; i < count; ++i) {
            if (type_ == DataType::Int) {
                std::int32_t k  = 0;
                std::uint64_t v = 0;
                in.read(reinterpret_cast<char*>(&k), 4);
                in.read(reinterpret_cast<char*>(&v), 8);
                std::get<BStarTree<int>>(tree_).insert(k, v);
            } else {
                std::uint32_t len = 0;
                in.read(reinterpret_cast<char*>(&len), 4);
                std::string s(len, '\0');
                in.read(s.data(), len);
                std::uint64_t v = 0;
                in.read(reinterpret_cast<char*>(&v), 8);
                std::get<BStarTree<std::string>>(tree_).insert(s, v);
            }
            if (!in) {
                throw std::runtime_error("BStarTreeIndex::load: unexpected EOF");
            }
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