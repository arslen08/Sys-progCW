#pragma once

#include "value.hpp"
#include <cstddef>
#include <vector>

class Row {
public:
    Row() = default;
    explicit Row(std::vector<Value> values) : values_(std::move(values)) {}

    std::size_t size() const { return values_.size(); }

    const Value& at(std::size_t i) const { return values_.at(i); }
    Value&       at(std::size_t i)       { return values_.at(i); }

    const std::vector<Value>& values() const { return values_; }
    std::vector<Value>&       values()       { return values_; }

private:
    std::vector<Value> values_;
};