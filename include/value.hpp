#pragma once

#include <stdexcept>
#include <string>
#include <variant>

enum class DataType {
    Int,
    String
};

class Value {
public:
    static Value makeNull();
    static Value makeInt(int v);
    static Value makeString(std::string v);

    bool isNull() const { return isNull_; }
    DataType type() const; 

    int asInt() const;
    const std::string& asString() const;

    bool equals(const Value& other) const;
    bool less(const Value& other) const;

    std::string toString() const;

private:
    Value() = default;

    bool isNull_ = true;
    DataType type_ = DataType::Int;
    std::variant<int, std::string> data_;
};