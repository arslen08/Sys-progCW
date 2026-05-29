#include <filesystem>
#include "storage.hpp"
#include "index/bstar_tree_index.hpp"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

static constexpr char TBL_MAGIC[4] = {'T', 'B', 'L', '1'};
static constexpr std::uint8_t TBL_VERSION = 1;

// ============================================================================
//  Helpers
// ============================================================================

std::string Storage::dbDir(const std::string& dbName) const {
    return dataDir_ + "/" + dbName;
}

std::string Storage::tblPath(const std::string& dbName, const std::string& tblName) const {
    return dbDir(dbName) + "/" + tblName + ".tbl";
}

std::string Storage::idxPath(const std::string& dbName,
                             const std::string& tblName,
                             const std::string& colName) const {
    return dbDir(dbName) + "/" + tblName + "." + colName + ".idx";
}

void Storage::writeString(std::ostream& out, const std::string& s) {
    std::uint32_t len = static_cast<std::uint32_t>(s.size());
    out.write(reinterpret_cast<const char*>(&len), 4);
    out.write(s.data(), len);
}

std::string Storage::readString(std::istream& in) {
    std::uint32_t len = 0;
    in.read(reinterpret_cast<char*>(&len), 4);
    if (!in) throw std::runtime_error("Storage: failed to read string length");
    std::string s(len, '\0');
    if (len > 0) in.read(s.data(), len);
    if (!in) throw std::runtime_error("Storage: failed to read string body");
    return s;
}

void Storage::writeValue(std::ostream& out, const Value& v, DataType type) {
    std::uint8_t nullFlag = v.isNull() ? 1 : 0;
    out.write(reinterpret_cast<const char*>(&nullFlag), 1);
    if (v.isNull()) return;
    if (type == DataType::Int) {
        std::int32_t x = v.asInt();
        out.write(reinterpret_cast<const char*>(&x), 4);
    } else {
        writeString(out, v.asString());
    }
}

Value Storage::readValue(std::istream& in, DataType type) {
    std::uint8_t nullFlag = 0;
    in.read(reinterpret_cast<char*>(&nullFlag), 1);
    if (!in) throw std::runtime_error("Storage: failed to read null flag");
    if (nullFlag) return Value::makeNull();
    if (type == DataType::Int) {
        std::int32_t x = 0;
        in.read(reinterpret_cast<char*>(&x), 4);
        if (!in) throw std::runtime_error("Storage: failed to read int");
        return Value::makeInt(x);
    } else {
        return Value::makeString(readString(in));
    }
}

// ============================================================================
//  Save
// ============================================================================

void Storage::saveAll(const DBMS& dbms) const {
    fs::create_directories(dataDir_);
    for (const auto& name : const_cast<DBMS&>(dbms).databaseNames()) {
        saveDatabase(const_cast<DBMS&>(dbms).getDatabase(name));
    }
}

void Storage::saveDatabase(const Database& db) const {
    fs::create_directories(dbDir(db.name()));
    for (const auto& tblName : db.tableNames()) {
        saveTable(db.name(), db.getTable(tblName));
    }
}

void Storage::saveTable(const std::string& dbName, const Table& table) const {
    const std::string path = tblPath(dbName, table.name());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("Storage::saveTable: cannot open " + path);

    out.write(TBL_MAGIC, 4);
    out.write(reinterpret_cast<const char*>(&TBL_VERSION), 1);

    writeString(out, table.name());

    const auto& cols = table.columns();
    std::uint32_t colCount = static_cast<std::uint32_t>(cols.size());
    out.write(reinterpret_cast<const char*>(&colCount), 4);

    for (const auto& c : cols) {
        writeString(out, c.name());
        std::uint8_t type = (c.type() == DataType::Int) ? 0 : 1;
        std::uint8_t flags = 0;
        if (c.isNotNull()) flags |= 0x01;
        if (c.isIndexed()) flags |= 0x02;
        out.write(reinterpret_cast<const char*>(&type), 1);
        out.write(reinterpret_cast<const char*>(&flags), 1);
    }

    const auto& rows = table.rows();
    std::uint64_t rowCount = rows.size();
    out.write(reinterpret_cast<const char*>(&rowCount), 8);

    for (const auto& row : rows) {
        for (std::size_t i = 0; i < cols.size(); ++i) {
            writeValue(out, row.at(i), cols[i].type());
        }
    }

    out.close();

    for (const auto& [colName, idx] : table.indexes()) {
        idx->save(idxPath(dbName, table.name(), colName));
    }
}

// ============================================================================
//  Load
// ============================================================================

void Storage::loadAll(DBMS& dbms) const {
    if (!fs::exists(dataDir_)) return;
    for (const auto& entry : fs::directory_iterator(dataDir_)) {
        if (entry.is_directory()) {
            loadDatabase(dbms, entry.path().filename().string());
        }
    }
}

void Storage::loadDatabase(DBMS& dbms, const std::string& dbName) const {
    Database& db = dbms.createDatabase(dbName);
    const std::string dir = dbDir(dbName);
    if (!fs::exists(dir)) return;

    for (const auto& entry : fs::directory_iterator(dir)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() == ".tbl") {
            loadTable(db, entry.path().string());
        }
    }
}

void Storage::loadTable(Database& db, const std::string& tblFile) const {
    std::ifstream in(tblFile, std::ios::binary);
    if (!in) throw std::runtime_error("Storage::loadTable: cannot open " + tblFile);

    char magic[4];
    in.read(magic, 4);
    if (in.gcount() != 4 || std::memcmp(magic, TBL_MAGIC, 4) != 0) {
        throw std::runtime_error("Storage::loadTable: bad magic in " + tblFile);
    }

    std::uint8_t version = 0;
    in.read(reinterpret_cast<char*>(&version), 1);
    if (version != TBL_VERSION) {
        throw std::runtime_error("Storage::loadTable: unsupported version");
    }

    std::string tableName = readString(in);

    std::uint32_t colCount = 0;
    in.read(reinterpret_cast<char*>(&colCount), 4);
    if (!in) throw std::runtime_error("Storage::loadTable: failed to read column count");

    std::vector<Column> cols;
    cols.reserve(colCount);
    for (std::uint32_t i = 0; i < colCount; ++i) {
        std::string name = readString(in);
        std::uint8_t type = 0, flags = 0;
        in.read(reinterpret_cast<char*>(&type), 1);
        in.read(reinterpret_cast<char*>(&flags), 1);
        DataType dt   = (type == 0) ? DataType::Int : DataType::String;
        bool notNull  = (flags & 0x01) != 0;
        bool indexed  = (flags & 0x02) != 0;
        cols.emplace_back(name, dt, notNull, indexed);
    }

    Table& table = db.createTable(tableName, cols);

    std::uint64_t rowCount = 0;
    in.read(reinterpret_cast<char*>(&rowCount), 8);
    if (!in) throw std::runtime_error("Storage::loadTable: failed to read row count");

    for (std::uint64_t r = 0; r < rowCount; ++r) {
        std::vector<Value> vals;
        vals.reserve(colCount);
        for (std::uint32_t c = 0; c < colCount; ++c) {
            vals.push_back(readValue(in, cols[c].type()));
        }
        table.rows().push_back(Row(std::move(vals)));
    }

    in.close();

    const std::string dbName = db.name();
    bool allIndexesLoaded = true;
    for (const auto& c : cols) {
        if (!c.isIndexed()) continue;
        const std::string idxFile = idxPath(dbName, tableName, c.name());
        IIndex* idx = table.getIndex(c.name());
        if (!idx) {
            allIndexesLoaded = false;
            continue;
        }
        if (fs::exists(idxFile)) {
            try {
                idx->load(idxFile);
            } catch (...) {
                allIndexesLoaded = false;
            }
        } else {
            allIndexesLoaded = false;
        }
    }

    if (!allIndexesLoaded) {
        table.rebuildIndexes();
    }
}

void Storage::removeTable(const std::string& dbName, const std::string& tblName) const {
    std::remove(tblPath(dbName, tblName).c_str());
    // удаляем индексные файлы если есть — можно через glob или просто игнорировать
}

void Storage::removeDatabase(const std::string& dbName) const {
    std::filesystem::remove_all(dbDir(dbName));
}