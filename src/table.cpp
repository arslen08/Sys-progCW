#include "table.hpp"
#include "index/bstar_tree_index.hpp"

#include <stdexcept>

Table::Table(std::string name, std::vector<Column> columns)
    : name_(std::move(name)), columns_(std::move(columns)) {
    createIndexesForSchema();
}

void Table::createIndexesForSchema() {
    for (const auto& c : columns_) {
        if (c.isIndexed()) {
            indexes_[c.name()] = std::make_unique<BStarTreeIndex>(c.type());
        }
    }
}

std::optional<std::size_t> Table::columnIndex(const std::string& colName) const {
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        if (columns_[i].name() == colName) return i;
    }
    return std::nullopt;
}

IIndex* Table::getIndex(const std::string& colName) const {
    auto it = indexes_.find(colName);
    if (it == indexes_.end()) return nullptr;
    return it->second.get();
}

void Table::validateRow(const Row& row) const {
    if (row.size() != columns_.size()) {
        throw std::invalid_argument(
            "Table::insertRow: column count mismatch in table '" + name_ + "'");
    }
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        const auto& col = columns_[i];
        const auto& val = row.at(i);

        if (val.isNull()) {
            if (col.isNotNull()) {
                throw std::invalid_argument(
                    "Table::insertRow: NULL in NOT_NULL column '" + col.name() + "'");
            }
            continue;
        }

        if (val.type() != col.type()) {
            throw std::invalid_argument(
                "Table::insertRow: type mismatch in column '" + col.name() + "'");
        }
    }

    for (const auto& [colName, idx] : indexes_) {
        auto ci = columnIndex(colName);
        if (!ci) continue;
        const Value& v = row.at(*ci);
        if (v.isNull()) continue;
        if (idx->findEqual(v).has_value()) {
            throw std::invalid_argument(
                "Table::insertRow: duplicate value in INDEXED column '" + colName + "'");
        }
    }
}

void Table::insertRow(Row row) {
    validateRow(row);
    std::size_t rowId = rows_.size();
    rows_.push_back(std::move(row));

    for (const auto& [colName, idx] : indexes_) {
        auto ci = columnIndex(colName);
        if (!ci) continue;
        const Value& v = rows_.back().at(*ci);
        if (!v.isNull()) {
            idx->insert(v, rowId);
        }
    }
}

void Table::rebuildIndexes() {
    indexes_.clear();
    createIndexesForSchema();
    for (std::size_t r = 0; r < rows_.size(); ++r) {
        for (const auto& [colName, idx] : indexes_) {
            auto ci = columnIndex(colName);
            if (!ci) continue;
            const Value& v = rows_[r].at(*ci);
            if (!v.isNull()) {
                idx->insert(v, r);
            }
        }
    }
}