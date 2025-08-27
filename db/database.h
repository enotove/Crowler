#pragma once
#include <pqxx/pqxx>
#include <string>
#include <vector>

class Database {
public:
    Database(const std::string& conn_str);
    void initTables();
   
    int savePage(const std::string& url, const std::string& text);
    int saveWord(const std::string& word);
    void saveCountWords(const int& document_id, const int& word, const int& count);
    pqxx::result search(const std::vector<std::string>& words);
private:
    std::unique_ptr<pqxx::connection> conn;
};
