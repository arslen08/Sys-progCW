#include "../include/table.hpp"
#include "index/bstar_tree_index.hpp"

#include <stdexcept>
#include <string>


Table::Table(std::string name, std::vector<Column> columns)
    : name_(std::move(name)), columns_(std::move(columns)) {
    // Автоматически создаём индекс для каждой INDEXED-колонки.
    for (const Column& col : columns_) {
        if (col.isIndexed()) {
            indexes_.emplace(col.name(),
                             std::make_unique<BStarTreeIndex>(col.type()));
        }
    }
}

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

    std::size_t row_id = rows_.size();

    // Сначала пытаемся обновить индексы. Если хоть один бросит — откатываем уже добавленные.
    std::vector<std::string> committed;
    committed.reserve(indexes_.size());
    try {
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            const Column& col = columns_[i];
            if (!col.isIndexed()) continue;
            auto it = indexes_.find(col.name());
            if (it == indexes_.end()) continue;
            it->second->insert(row.at(i), row_id);
            committed.push_back(col.name());
        }
    } catch (...) {
        // Откат: удаляем уже добавленные ключи в обратном порядке.
        for (auto rit = committed.rbegin(); rit != committed.rend(); ++rit) {
            auto it = indexes_.find(*rit);
            if (it == indexes_.end()) continue;
            for (std::size_t i = 0; i < columns_.size(); ++i) {
                if (columns_[i].name() == *rit) {
                    it->second->remove(row.at(i));
                    break;
                }
            }
        }
        throw;
    }

    rows_.push_back(std::move(row));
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
    // Удаляем с конца, чтобы не сдвигались индексы остающихся строк.
    for (auto it = rowIndices.rbegin(); it != rowIndices.rend(); ++it) {
        std::size_t idx = *it;
        if (idx >= rows_.size()) {
            throw std::runtime_error("Table::deleteRows: row index out of range");
        }
        // Из индексов вынимаем ключи удаляемой строки.
        const Row& row = rows_[idx];
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            const Column& col = columns_[i];
            if (!col.isIndexed()) continue;
            auto it2 = indexes_.find(col.name());
            if (it2 == indexes_.end()) continue;
            it2->second->remove(row.at(i));
        }
        rows_.erase(rows_.begin() + idx);
    }
    // ВАЖНО: после удаления у оставшихся строк row_id сдвинулись.
    // Перестраиваем индексы заново — это самый простой и надёжный способ.
    rebuildIndexes();
}

void Table::rebuildIndexes() {
    // Сбрасываем все индексы и заполняем заново.
    // Создаём новые экземпляры — старые могут быть в неконсистентном состоянии.
    indexes_.clear();
    for (const Column& col : columns_) {
        if (col.isIndexed()) {
            indexes_.emplace(col.name(),
                             std::make_unique<BStarTreeIndex>(col.type()));
        }
    }
    // Перезаливаем все ключи.
    for (std::size_t row_id = 0; row_id < rows_.size(); ++row_id) {
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            const Column& col = columns_[i];
            if (!col.isIndexed()) continue;
            auto it = indexes_.find(col.name());
            if (it == indexes_.end()) continue;
            it->second->insert(rows_[row_id].at(i), row_id);
        }
    }
}

void Table::replaceRow(std::size_t rowIdx, Row newRow) {
    if (rowIdx >= rows_.size()) {
        throw std::runtime_error("Table::replaceRow: row index out of range");
    }
    validateRow(newRow);

    // Сначала пробуем обновить индексы: убираем старые ключи, вставляем новые.
    // Если на вставке что-то упадёт — откатываем.
    Row& oldRow = rows_[rowIdx];

    std::vector<std::pair<std::string, std::size_t>> committed;
    try {
        for (std::size_t i = 0; i < columns_.size(); ++i) {
            const Column& col = columns_[i];
            if (!col.isIndexed()) continue;
            auto it = indexes_.find(col.name());
            if (it == indexes_.end()) continue;
            // Если значение в этой колонке не меняется — индекс трогать не надо.
            if (oldRow.at(i).equals(newRow.at(i))) continue;

            it->second->remove(oldRow.at(i));
            it->second->insert(newRow.at(i), rowIdx);
            committed.emplace_back(col.name(), i);
        }
    } catch (...) {
        // Откатываем уже обновлённые: возвращаем старые ключи.
        for (auto rit = committed.rbegin(); rit != committed.rend(); ++rit) {
            auto itIdx = indexes_.find(rit->first);
            if (itIdx == indexes_.end()) continue;
            itIdx->second->remove(newRow.at(rit->second));
            itIdx->second->insert(oldRow.at(rit->second), rowIdx);
        }
        throw;
    }

    rows_[rowIdx] = std::move(newRow);
}

const IIndex* Table::getIndex(const std::string& colName) const {
    auto it = indexes_.find(colName);
    if (it == indexes_.end()) return nullptr;
    return it->second.get();
}