#pragma once

#include "value.hpp"

#include <optional>
#include <string>

class Column {
public:
    Column(std::string                    name,
           DataType                       type,
           bool                           notNull      = false,
           bool                           indexed      = false,
           std::optional<Value>           defaultValue = std::nullopt)
        : name_(std::move(name)),
          type_(type),
          notNull_(notNull),
          indexed_(indexed),
          defaultValue_(std::move(defaultValue)) {
        if (indexed_) {
            notNull_ = true;
        }
    }

    const std::string& name()      const { return name_; }
    DataType           type()      const { return type_; }
    bool               isNotNull() const { return notNull_; }
    bool               isIndexed() const { return indexed_; }

    bool hasDefault() const { return defaultValue_.has_value(); }
    const Value& defaultValue() const { return *defaultValue_; }

private:
    std::string          name_;
    DataType             type_;
    bool                 notNull_;
    bool                 indexed_;
    std::optional<Value> defaultValue_;
};