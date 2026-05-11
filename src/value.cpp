#include "../include/value.hpp"

#include <stdexcept>
#include <string>

// ----- Фабрики -----

Value Value::makeNull() {
    Value res;
    // res уже в нужном состоянии благодаря инициализаторам полей в .hpp:
    // isNull_ = true, type_ = DataType::Int, data_ держит дефолтное значение int.
    return res;
}

Value Value::makeInt(int v) {
    Value res;
    res.isNull_ = false;
    res.type_   = DataType::Int;
    res.data_   = v;
    return res;
}

Value Value::makeString(std::string v) {
    Value res;
    res.isNull_ = false;
    res.type_   = DataType::String;
    res.data_   = std::move(v);
    return res;
}

// ----- Геттеры -----

DataType Value::type() const {
    return type_;
}

int Value::asInt() const {
    if (isNull_) {
        throw std::runtime_error("Value::asInt: value is NULL");
    }
    if (type_ != DataType::Int) {
        throw std::runtime_error("Value::asInt: value is not Int");
    }
    return std::get<int>(data_);
}

const std::string& Value::asString() const {
    if (isNull_) {
        throw std::runtime_error("Value::asString: value is NULL");
    }
    if (type_ != DataType::String) {
        throw std::runtime_error("Value::asString: value is not String");
    }
    return std::get<std::string>(data_);
}

// ----- Сравнения -----

bool Value::equals(const Value& other) const {
    // SQL-семантика: любое сравнение с NULL даёт false.
    if (isNull_ || other.isNull_) {
        return false;
    }
    // Типы должны совпадать. Сравнение int со string — это ошибка типов
    // в запросе пользователя, а не "false".
    if (type_ != other.type_) {
        throw std::runtime_error("Value::equals: type mismatch");
    }
    if (type_ == DataType::Int) {
        return std::get<int>(data_) == std::get<int>(other.data_);
    }
    return std::get<std::string>(data_) == std::get<std::string>(other.data_);
}

bool Value::less(const Value& other) const {
    // SQL-семантика: любое сравнение с NULL даёт false (включая less).
    if (isNull_ || other.isNull_) {
        return false;
    }
    if (type_ != other.type_) {
        throw std::runtime_error("Value::less: type mismatch");
    }
    if (type_ == DataType::Int) {
        return std::get<int>(data_) < std::get<int>(other.data_);
    }
    // Строки сравниваются лексикографически — это поведение operator< у std::string.
    return std::get<std::string>(data_) < std::get<std::string>(other.data_);
}

// ----- Сериализация для отладки и сообщений об ошибках -----

std::string Value::toString() const {
    if (isNull_) {
        return "null";
    }
    if (type_ == DataType::Int) {
        return std::to_string(std::get<int>(data_));
    }
    // Строка — в кавычках, чтобы было видно, что это строка.
    // Здесь специально без экранирования: это формат для ошибок и отладки.
    // Для JSON-вывода SELECT будет отдельная функция в executor'е.
    return "\"" + std::get<std::string>(data_) + "\"";
}