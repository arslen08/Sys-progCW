#pragma once

#include "row.hpp"

#include <chrono>
#include <cstddef>
#include <string>

class IJournal {
public:
    virtual ~IJournal() = default;

    virtual void logInsert(const std::string& table, const Row& row) = 0;
    virtual void logDelete(const std::string& table, std::size_t rowIdx, const Row& deleted) = 0;
    virtual void logReplace(const std::string& table, std::size_t rowIdx,
                            const Row& oldRow, const Row& newRow) = 0;
};