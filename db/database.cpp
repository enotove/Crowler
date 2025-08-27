#include "database.h"
#include <iostream>
#include <pqxx/pqxx>



Database::Database(const std::string& conn_str)
{
    try {
        conn = std::make_unique<pqxx::connection>(conn_str);

        if (conn->is_open()) {
            std::cout << "Подключенно к базе данных: " << conn->dbname() << std::endl;
        }
        else {
            std::cerr << "Не открывается база данных!" << std::endl;
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Ошибка базы данных: " << e.what() << std::endl;
        throw;
    }
}

void Database::initTables() {
    
    try {
        
        pqxx::work txn(*conn);

        txn.exec(R"(
            CREATE TABLE IF NOT EXISTS documents (
                id SERIAL PRIMARY KEY,
                url TEXT UNIQUE NOT NULL,
                content TEXT
            );
        )");

        txn.exec(R"(
            CREATE TABLE IF NOT EXISTS words (
                id SERIAL PRIMARY KEY,
                word TEXT UNIQUE NOT NULL
            );
        )");

        txn.exec(R"(
            CREATE TABLE IF NOT EXISTS word_document (
                word_id INT REFERENCES words(id) ON DELETE CASCADE,
                document_id INT REFERENCES documents(id) ON DELETE CASCADE,
                count INT NOT NULL,
                PRIMARY KEY (word_id, document_id)
            );
        )");

        txn.commit();
     
    }
    catch (const std::exception& e) {
        std::cerr << "Ошибка в создании таблицы: " << e.what() << std::endl;
    }
}

int Database::savePage(const std::string& url, const std::string& text) {
    
    try {
        pqxx::work txn(*conn);
        pqxx::result res = txn.exec_params(
            "INSERT INTO documents(url, content) VALUES ($1, $2) "
            "ON CONFLICT (url) DO UPDATE SET content = EXCLUDED.content "
            "RETURNING id",
            url, text
        );
       
        txn.commit();
        return res[0][0].as<int>();
        
    }
    catch (const std::exception& e) {
        std::cerr << "savePage ошибка: " << e.what() << "\n";
        return -1;
    }
}

int Database::saveWord(const std::string& word)
{
    try {
        pqxx::work txn(*conn);
        pqxx::result res = txn.exec_params(
            "INSERT INTO words(word) VALUES ($1) "
            "ON CONFLICT (word) DO UPDATE SET word = EXCLUDED.word "
            "RETURNING id",
            word
        );
        txn.commit();
        return res[0][0].as<int>();
    }
    catch (const std::exception& e) {
        std::cerr << "saveWord ошибка: " << e.what() << "\n";
        return -1;
    }
}

void Database::saveCountWords(const int& document_id,const int& word_id, const int& count)
{
    try {
        pqxx::work txn(*conn);
        txn.exec_params(
            "INSERT INTO word_document(word_id, document_id, count) "
            "VALUES ($1, $2, $3) "
            "ON CONFLICT (word_id, document_id) "
            "DO UPDATE SET count = EXCLUDED.count",
            word_id, document_id, count
        );
        txn.commit();
    }
    catch (const std::exception& e) {
        std::cerr << "saveCountWords ошибка: " << e.what() << "\n";
    }
}


pqxx::result Database::search(const std::vector<std::string>& words) {
    if (words.empty()) {
        throw std::runtime_error("Поиск запросы пустой");
    }

    pqxx::work txn(*conn);
    std::ostringstream oss;
    oss << "ARRAY[";
    for (size_t i = 0; i < words.size(); i++) {
        if (i > 0) oss << ",";
        oss << txn.quote(words[i]);
    }
    oss << "]";

    std::string sql = R"(
    WITH word_ids AS (
        SELECT id FROM words WHERE word = ANY()" + oss.str() + R"()
    ),
    hits AS (
        SELECT wd.document_id,
               SUM(wd.count) AS score,
               COUNT(DISTINCT wd.word_id) AS matched_words
        FROM word_document wd
        JOIN words w ON w.id = wd.word_id
        WHERE wd.word_id IN (SELECT id FROM word_ids)
        GROUP BY wd.document_id
    )
    SELECT d.url, h.score
    FROM hits h
    JOIN documents d ON d.id = h.document_id
    WHERE h.matched_words = )" + std::to_string(words.size()) + R"(
    ORDER BY h.score DESC
    LIMIT 10;
)";

    size_t pos;
    while ((pos = sql.find("ANY()")) != std::string::npos) {
        sql.replace(pos, 5, "ANY(" + oss.str() + ")");
    }

    pqxx::result r = txn.exec(sql);
    txn.commit();
    return r;

}

