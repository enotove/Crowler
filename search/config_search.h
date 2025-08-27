#pragma once
#include <string>
#include <map>

class Config {
public:
    bool load(const std::string& filename);
    std::string get(const std::string& section, const std::string& key);
private:
    std::map<std::string, std::map<std::string, std::string>> data;
};
