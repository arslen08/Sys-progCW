#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "value.hpp"

class IIndex {
public:
    virtual ~IIndex() = default;

    virtual void insert(const Value& key, std::size_t row_id) = 0;
    virtual void remove(const Value& key) = 0;
    virtual std::optional<std::size_t> findEqual(const Value& key) const = 0;
    virtual std::vector<std::size_t> findRange(const Value& low, const Value& high) const = 0;

    virtual void save(const std::string& filename) const = 0;
    virtual void load(const std::string& filename) = 0;
};