#include "json_writer.hpp"

#include <sstream>
#include <stdexcept>

namespace {

// Экранирование строки по правилам JSON.
// Внутри двойных кавычек запрещены: ", \, и управляющие символы (< 0x20).
// Эта функция возвращает строку БЕЗ обрамляющих кавычек — их добавляет вызывающий.
std::string escapeJsonString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);  // мелкая оптимизация: чаще всего экранировать почти нечего

    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            default:
                // Управляющие символы (0x00..0x1F кроме перечисленных выше)
                // экранируются как \u00XX. На практике в наших данных их почти не будет,
                // но JSON их формально требует.
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x",
                                  static_cast<unsigned char>(c));
                    out += buf;
                } else {
                    out += c;
                }
                break;
        }
    }

    return out;
}

}  // namespace

std::string valueToJson(const Value& value) {
    if (value.isNull()) {
        return "null";
    }
    if (value.type() == DataType::Int) {
        return std::to_string(value.asInt());
    }
    // String: экранируем содержимое и оборачиваем в кавычки.
    return "\"" + escapeJsonString(value.asString()) + "\"";
}

std::string rowToJson(const Row& row, const std::vector<Column>& schema) {
    if (row.size() != schema.size()) {
        throw std::runtime_error(
            "rowToJson: row size " + std::to_string(row.size()) +
            " does not match schema size " + std::to_string(schema.size()));
    }

    std::ostringstream out;
    out << "{";
    for (std::size_t i = 0; i < schema.size(); ++i) {
        if (i > 0) {
            out << ", ";
        }
        // Ключ — имя колонки в кавычках с экранированием.
        // Имена колонок у нас валидируются (только латиница/цифры/_), так что
        // экранирование избыточно. Но дешевле сделать единообразно.
        out << "\"" << escapeJsonString(schema[i].name()) << "\": "
            << valueToJson(row.at(i));
    }
    out << "}";
    return out.str();
}

std::string rowsToJson(const std::vector<Row>& rows,
                       const std::vector<Column>& schema) {
    std::ostringstream out;
    out << "[";
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (i > 0) {
            out << ", ";
        }
        out << rowToJson(rows[i], schema);
    }
    out << "]";
    return out.str();
}