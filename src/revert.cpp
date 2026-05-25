#include "../include/revert.hpp"

#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>

void Revert::revertTable(Database& db,
                         const std::string& tableName,
                         std::chrono::system_clock::time_point upTo,
                         JournalStorage& journal) {
    if (!db.hasTable(tableName)) {
        throw std::runtime_error("Revert: no such table \"" + tableName + "\"");
    }
    Table& table = db.getTable(tableName);

    table.rows().clear();
    table.rebuildIndexes();

    auto entries = journal.readAll();
    IJournal* saved = table.journal();
    table.setJournal(nullptr);

    try {
        for (const auto& e : entries) {
            if (e.ts > upTo) break;
            if (e.table != tableName) continue;

            switch (e.op) {
                case JournalOp::Insert:
                    table.insertRowSilent(Row(std::vector<Value>(e.rowA.values())));
                    break;
                case JournalOp::Delete:
                    if (e.rowIdx < table.rows().size()) {
                        table.deleteRowsSilent({e.rowIdx});
                    }
                    break;
                case JournalOp::Replace:
                    if (e.rowIdx < table.rows().size()) {
                        table.replaceRowSilent(e.rowIdx,
                            Row(std::vector<Value>(e.rowB.values())));
                    }
                    break;
            }
        }
    } catch (...) {
        table.setJournal(saved);
        throw;
    }
    table.setJournal(saved);
}

void Revert::revertDatabase(Database& db,
                            std::chrono::system_clock::time_point upTo,
                            JournalStorage& journal) {
    for (const auto& name : db.tableNames()) {
        revertTable(db, name, upTo, journal);
    }
}

std::chrono::system_clock::time_point Revert::parseTimestamp(const std::string& ts) {
    int y, mo, d, h, mi, s, ms;
    char c1, c2, c3, c4, c5, c6;
    std::istringstream iss(ts);
    iss >> y >> c1 >> mo >> c2 >> d >> c3 >> h >> c4 >> mi >> c5 >> s >> c6 >> ms;
    if (iss.fail() || c1 != '.' || c2 != '.' || c3 != '-' || c4 != ':' || c5 != ':' || c6 != '.') {
        throw std::runtime_error("Revert: bad timestamp format, expected yyyy.mm.dd-hh:mm:ss.msmsms");
    }

    std::tm tm{};
    tm.tm_year = y - 1900;
    tm.tm_mon  = mo - 1;
    tm.tm_mday = d;
    tm.tm_hour = h;
    tm.tm_min  = mi;
    tm.tm_sec  = s;

    std::time_t tt = std::mktime(&tm);
    if (tt == -1) throw std::runtime_error("Revert: invalid date/time");

    using namespace std::chrono;
    auto tp = system_clock::from_time_t(tt) + milliseconds(ms);
    return tp;
}