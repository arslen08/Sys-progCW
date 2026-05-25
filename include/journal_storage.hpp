#pragma once

#include "journal.hpp"
#include "row.hpp"

#include <chrono>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

enum class JournalOp : std::uint8_t {
    Insert  = 0,
    Delete  = 1,
    Replace = 2,
};

struct JournalEntry {
    std::chrono::system_clock::time_point ts;
    JournalOp                              op;
    std::string                            table;
    std::size_t                            rowIdx = 0;
    Row                                    rowA;
    Row                                    rowB;
};

class JournalStorage : public IJournal {
public:
    explicit JournalStorage(std::string filename);

    void logInsert(const std::string& table, const Row& row) override;
    void logDelete(const std::string& table, std::size_t rowIdx, const Row& deleted) override;
    void logReplace(const std::string& table, std::size_t rowIdx,
                    const Row& oldRow, const Row& newRow) override;

    std::vector<JournalEntry> readAll() const;

    const std::string& filename() const { return filename_; }

private:
    std::string filename_;

    void appendEntry(JournalOp op,
                     const std::string& table,
                     std::size_t rowIdx,
                     const Row* rowA,
                     const Row* rowB);

    static void writeRow(std::ostream& out, const Row& row);
    static Row  readRow(std::istream& in);
    static void writeValue(std::ostream& out, const Value& v);
    static Value readValue(std::istream& in);
    static void writeString(std::ostream& out, const std::string& s);
    static std::string readString(std::istream& in);
};