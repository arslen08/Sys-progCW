#pragma once

#include "table.hpp"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class Database {
public:
    explicit Database(std::string name) : name_(std::move(name)) {}

    const std::string& name() const { return name_; }

    Table& createTable(const std::string& tableName, std::vector<Column> columns);

    void dropTable(const std::string& tableName);

    Table& getTable(const std::string& tableName);
    const Table& getTable(const std::string& tableName) const;

    bool hasTable(const std::string& tableName) const;

    std::vector<std::string> tableNames() const;

private:
    std::string name_;
    std::unordered_map<std::string, std::unique_ptr<Table>> tables_;
};