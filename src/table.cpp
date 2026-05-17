#include "../include/table.hpp"

#include <stdexcept>
#include <string>

std::optional<std::size_t> Table::columnIndex(const std::string& colName) const {
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        if (columns_[i].name() == colName) {
            return i;
        }
    }
    return std::nullopt;
}

void Table::insertRow(Row row) {
    validateRow(row);
    rows_.push_back(std::move(row));
    // TODO: когда появятся индексы (B*-дерево от В), здесь же
    //       обновлять индексы для всех INDEXED-колонок и
    //       аккуратно откатывать в случае ошибки.
}

void Table::validateRow(const Row& row) const {
    // 1. Количество значений должно совпадать с количеством колонок.
    if (row.size() != columns_.size()) {
        throw std::runtime_error(
            "Table::insertRow: column count mismatch in table \"" + name_ +
            "\": expected " + std::to_string(columns_.size()) +
            ", got " + std::to_string(row.size()));
    }

    // 2. Для каждой колонки проверить тип и NOT_NULL.
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        const Column& col = columns_[i];
        const Value&  val = row.at(i);

        if (val.isNull()) {
            // NULL допустим только если колонка nullable.
            if (col.isNotNull()) {
                throw std::runtime_error(
                    "Table::insertRow: NULL in NOT NULL column \"" +
                    col.name() + "\" of table \"" + name_ + "\"");
            }
            // Для NULL тип не проверяем — NULL "принимает" любой тип колонки.
            continue;
        }

        // Не NULL — проверяем тип.
        if (val.type() != col.type()) {
            throw std::runtime_error(
                "Table::insertRow: type mismatch in column \"" + col.name() +
                "\" of table \"" + name_ + "\": got " + val.toString());
        }

        // TODO: когда появятся индексы — для INDEXED колонок проверять
        //       уникальность через индекс.
    }
}

void Table::deleteRows(const std::vector<std::size_t>& rowIndices) {
    // Удаляем с конца, чтобы индексы более ранних строк не сдвигались.
    for (auto it = rowIndices.rbegin(); it != rowIndices.rend(); ++it) {
        if (*it >= rows_.size()) {
            throw std::runtime_error(
                "Table::deleteRows: row index out of range");
        }
        rows_.erase(rows_.begin() + *it);
    }
}

void Table::replaceRow(std::size_t rowIdx, Row newRow) {
    if (rowIdx >= rows_.size()) {
        throw std::runtime_error(
            "Table::replaceRow: row index out of range");
    }
    validateRow(newRow);
    rows_[rowIdx] = std::move(newRow);
}

