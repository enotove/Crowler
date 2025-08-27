#include "search/config_search.h"
#include "db/database.h"
#include "spider/spider.h"
#include "search/searcher.h"
#include <iostream>

int main() {
    
     
    Config cfg;
    if (!cfg.load("C:\\Users\\DNS\\Desktop\\for homework\\Crowler\\config.ini")) {
        std::cerr << "Ошибка: не удалось загрузить config.ini\n";
        return 1;
    }

    std::string conninfo = "host=" + cfg.get("database", "host") +
        " port=" + cfg.get("database", "port") +
        " dbname=" + cfg.get("database", "dbname") +
        " user=" + cfg.get("database", "user") +
        " password=" + cfg.get("database", "password");
        

    try {
        Database db(conninfo);
        db.initTables();

        std::cout << "1. Запустить паука (скачивает и сохраняет страницу)\n";
        std::cout << "2. Запустить поисковик слов(HTTP-сервер)\n";
        int choice;
        if (!(std::cin >> choice)) {
            std::cerr << "Неверный ввод\n";
            return 1;
        }

        if (choice == 1) {
            Spider spider(cfg, db);
            spider.run();
        }
        else if (choice == 2) {
            Searcher searcher(cfg, db);
            searcher.run();
        }
        else {
            std::cout << "Неизвестный выбор\n";
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Ошибка при инициализации: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
