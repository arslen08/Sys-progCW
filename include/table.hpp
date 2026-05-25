#pragma once

#include "column.hpp"
#include "iindex.hpp"
#include "journal.hpp"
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
    void deleteRows(const std::vector<std::size_t>& rowIndices);
    void replaceRow(std::size_t rowIdx, Row newRow);

    void insertRowSilent(Row row);
    void deleteRowsSilent(const std::vector<std::size_t>& rowIndices);
    void replaceRowSilent(std::size_t rowIdx, Row newRow);

    const IIndex* getIndex(const std::string& colName) const;
    IIndex*       getIndex(const std::string& colName);

    const std::unordered_map<std::string, std::unique_ptr<IIndex>>& indexes() const {
        return indexes_;
    }

    void rebuildIndexes();

    void setJournal(IJournal* j) { journal_ = j; }
    IJournal* journal() const { return journal_; }

private:
    void validateRow(const Row& row) const;

    std::string                                                name_;
    std::vector<Column>                                        columns_;
    std::vector<Row>                                           rows_;
    std::unordered_map<std::string, std::unique_ptr<IIndex>>   indexes_;

    IJournal* journal_ = nullptr;
};