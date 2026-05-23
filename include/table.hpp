#pragma once

#include "column.hpp"
#include "iindex.hpp"
#include "row.hpp"
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class Table {
public:
    Table(std::string name, std::vector<Column> columns);

    const std::string& name() const { return name_; }
    const std::vector<Column>& columns() const { return columns_; }
    const std::vector<Row>&    rows()    const { return rows_; }
    std::vector<Row>&          rows()          { return rows_; }

    std::optional<std::size_t> columnIndex(const std::string& colName) const;

    void insertRow(Row row);

    const std::unordered_map<std::string, std::unique_ptr<IIndex>>& indexes() const {
        return indexes_;
    }
    IIndex* getIndex(const std::string& colName) const;

    void rebuildIndexes();

private:
    void validateRow(const Row& row) const;
    void createIndexesForSchema();

    std::string         name_;
    std::vector<Column> columns_;
    std::vector<Row>    rows_;
    std::unordered_map<std::string, std::unique_ptr<IIndex>> indexes_;
};