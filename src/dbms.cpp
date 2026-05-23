#include "dbms.hpp"

#include <stdexcept>

Database& DBMS::createDatabase(const std::string& name) {
    if (databases_.count(name)) {
        throw std::invalid_argument("DBMS::createDatabase: database already exists: " + name);
    }
    auto db = std::make_unique<Database>(name);
    Database& ref = *db;
    databases_[name] = std::move(db);
    return ref;
}

void DBMS::dropDatabase(const std::string& name) {
    auto it = databases_.find(name);
    if (it == databases_.end()) {
        throw std::invalid_argument("DBMS::dropDatabase: no such database: " + name);
    }
    databases_.erase(it);
    if (currentDb_ == name) currentDb_.clear();
}

Database& DBMS::getDatabase(const std::string& name) {
    auto it = databases_.find(name);
    if (it == databases_.end()) {
        throw std::invalid_argument("DBMS::getDatabase: no such database: " + name);
    }
    return *it->second;
}

bool DBMS::hasDatabase(const std::string& name) const {
    return databases_.count(name) > 0;
}

void DBMS::useDatabase(const std::string& name) {
    if (!hasDatabase(name)) {
        throw std::invalid_argument("DBMS::useDatabase: no such database: " + name);
    }
    currentDb_ = name;
}

Database& DBMS::currentDatabase() {
    if (currentDb_.empty()) {
        throw std::runtime_error("DBMS::currentDatabase: no current database (use USE first)");
    }
    return getDatabase(currentDb_);
}

std::vector<std::string> DBMS::databaseNames() const {
    std::vector<std::string> names;
    names.reserve(databases_.size());
    for (const auto& [name, _] : databases_) {
        names.push_back(name);
    }
    return names;
}