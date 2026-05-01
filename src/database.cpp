#include "database.hpp"

#include <stdexcept>
#include <utility>

Table& Database::createTable(const std::string& tableName,
                             std::vector<Column> columns) {
    if (tables_.count(tableName) != 0) {
        throw std::runtime_error(
            "Database::createTable: table \"" + tableName +
            "\" already exists in database \"" + name_ + "\"");
    }

    auto table = std::make_unique<Table>(tableName, std::move(columns));
    Table& ref = *table;
    tables_.emplace(tableName, std::move(table));
    return ref;
}

void Database::dropTable(const std::string& tableName) {
    auto it = tables_.find(tableName);
    if (it == tables_.end()) {
        throw std::runtime_error(
            "Database::dropTable: no such table \"" + tableName +
            "\" in database \"" + name_ + "\"");
    }
    tables_.erase(it);
}

Table& Database::getTable(const std::string& tableName) {
    auto it = tables_.find(tableName);
    if (it == tables_.end()) {
        throw std::runtime_error(
            "Database::getTable: no such table \"" + tableName +
            "\" in database \"" + name_ + "\"");
    }
    return *it->second;
}

const Table& Database::getTable(const std::string& tableName) const {
    auto it = tables_.find(tableName);
    if (it == tables_.end()) {
        throw std::runtime_error(
            "Database::getTable: no such table \"" + tableName +
            "\" in database \"" + name_ + "\"");
    }
    return *it->second;
}

bool Database::hasTable(const std::string& tableName) const {
    return tables_.count(tableName) != 0;
}

std::vector<std::string> Database::tableNames() const {
    std::vector<std::string> names;
    names.reserve(tables_.size());
    for (const auto& kv : tables_) {
        names.push_back(kv.first);
    }
    return names;
}