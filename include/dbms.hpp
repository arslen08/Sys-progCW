#pragma once

#include "database.hpp"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class DBMS {
public:
    Database& createDatabase(const std::string& name);
    void      dropDatabase(const std::string& name);
    Database& getDatabase(const std::string& name);
    bool      hasDatabase(const std::string& name) const;

    void                useDatabase(const std::string& name);
    const std::string&  currentDatabaseName() const { return currentDb_; }
    Database&           currentDatabase();
    bool                hasCurrentDatabase() const { return !currentDb_.empty(); }

    std::vector<std::string> databaseNames() const;

private:
    std::unordered_map<std::string, std::unique_ptr<Database>> databases_;
    std::string currentDb_;  
};