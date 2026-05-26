#pragma once
#include <string>
#include <unordered_map>
#include <memory>

class StringPool {
public:
    static StringPool& instance();
    
    const std::string* intern(const std::string& s);
    const std::string* intern(std::string&& s);
    
    size_t size() const;
    void clear();
    
private:
    StringPool() = default;
    std::unordered_map<std::string, std::unique_ptr<std::string>> pool_;
};