#pragma once

#include "value.hpp"
#include <string>

class Column {
public:
    Column(std::string name, DataType type, bool notNull = false, bool indexed = false)
        : name_(std::move(name)), type_(type), notNull_(notNull), indexed_(indexed) {
        if (indexed_) {
            notNull_ = true;
        }
    }

    const std::string& name() const { return name_; }
    DataType type() const { return type_; }
    bool isNotNull() const { return notNull_; }
    bool isIndexed() const { return indexed_; }

private:
    std::string name_;
    DataType    type_;
    bool        notNull_;
    bool        indexed_;
};