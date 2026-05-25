#pragma once

#include "database.hpp"
#include "journal_storage.hpp"

#include <chrono>
#include <string>

class Revert {
public:
    static void revertTable(Database& db,
                            const std::string& tableName,
                            std::chrono::system_clock::time_point upTo,
                            JournalStorage& journal);

    static void revertDatabase(Database& db,
                               std::chrono::system_clock::time_point upTo,
                               JournalStorage& journal);

    static std::chrono::system_clock::time_point parseTimestamp(const std::string& ts);
};