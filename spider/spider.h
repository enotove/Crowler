#pragma once
#include "../search/config_search.h"
#include "../db/database.h"
#include <unordered_set>
#include <boost/asio.hpp>
#include <boost/beast/http.hpp>
#include <string>
#include <condition_variable>
#include <atomic>
#include <memory> 
#include <mutex>


class Config;
class Database;
namespace http = boost::beast::http;

class Counter {
public:
    Counter(std::atomic<int>& counter) : counter_(counter) {
        ++counter_;
    };
    ~Counter() { --counter_; };
private:
    std::atomic<int>& counter_;
};
class Spider {
public:
    Spider(Config& cfg, Database& db) : cfg(cfg), db(db) {};
    void run();
    
private:
    Config& cfg;
    Database& db;
    int max_depth;
    int max_visited;
    http::response<http::dynamic_body>  download_http(const std::string& host, const std::string& target);
    http::response<http::dynamic_body>  download_https(const std::string& host, const std::string& target);
    std::string download_url_follow(const std::string& url, int max_redirects = 5);
    std::vector<std::string> takeLinks(const std::string& html, const std::string& base_url);
    std::unordered_map<std::string, int> indexer(std::string& str);
    bool parseUrl(const std::string& url, std::string& scheme, std::string& host, std::string& port, std::string& target);
    bool isNumber(const std::string& str);
    std::unordered_set<std::string> visited;
    std::mutex visited_m;
    std::mutex db_mutex;
    std::atomic<int> in_flight{ 0 };
    std::atomic<bool> stop_flag{ false };
    std::mutex finish_m;
    std::condition_variable finish_cv;

    std::unique_ptr<boost::asio::thread_pool> pool;

    bool visited_func(const std::string& url);
    void process(const std::string& url, int depth); 
    
};
  
