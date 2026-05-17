#pragma once

#include "column.hpp"
#include "row.hpp"
#include <optional>
#include <string>
#include <vector>

class Table {
public:
    Table(std::string name, std::vector<Column> columns)
        : name_(std::move(name)), columns_(std::move(columns)) {}

    const std::string& name() const { return name_; }
    const std::vector<Column>& columns() const { return columns_; }
    const std::vector<Row>&    rows()    const { return rows_; }
    std::vector<Row>&          rows()          { return rows_; }

    std::optional<std::size_t> columnIndex(const std::string& colName) const;

    void insertRow(Row row);
    void deleteRows(const std::vector<std::size_t>& rowIndices);
    void replaceRow(std::size_t rowIdx, Row newRow);

private:
    void validateRow(const Row& row) const;

    std::string         name_;
    std::vector<Column> columns_;
    std::vector<Row>    rows_;
};