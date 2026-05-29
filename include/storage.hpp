#pragma once

#include "dbms.hpp"
#include <string>

class Storage {
public:
    explicit Storage(std::string dataDir) : dataDir_(std::move(dataDir)) {}

    void saveAll(const DBMS& dbms) const;
    void loadAll(DBMS& dbms) const;

    void saveDatabase(const Database& db) const;
    void loadDatabase(DBMS& dbms, const std::string& dbName) const;

    void saveTable(const std::string& dbName, const Table& table) const;
    void loadTable(Database& db, const std::string& tblFile) const;
    void removeTable(const std::string& dbName, const std::string& tblName) const;
    void removeDatabase(const std::string& dbName) const;

private:
    std::string dataDir_;

    std::string dbDir(const std::string& dbName) const;
    std::string tblPath(const std::string& dbName, const std::string& tblName) const;
    std::string idxPath(const std::string& dbName,
                        const std::string& tblName,
                        const std::string& colName) const;

    static void writeString(std::ostream& out, const std::string& s);
    static std::string readString(std::istream& in);
    static void writeValue(std::ostream& out, const Value& v, DataType type);
    static Value readValue(std::istream& in, DataType type);
};