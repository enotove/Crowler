#include "config_search.h"
#include <fstream>
#include <sstream>
#include <iostream>

bool Config::load(const std::string& filename) {
    std::ifstream f(filename);
    if (!f.is_open()) {
        std::cerr << "Не удалось открыть ini файл\n";
        return false;
    }

    std::string line, section;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        if (line[0] == '[') {
            section = line.substr(1, line.find(']') - 1);
        }
        else {
            size_t pos = line.find('=');
            if (pos != std::string::npos) {
                std::string key = line.substr(0, pos);
                std::string value = line.substr(pos + 1);
                data[section][key] = value;
            }
        }
    }
    return true;
}

std::string Config::get(const std::string& section, const std::string& key) {
    return data[section][key];
}
