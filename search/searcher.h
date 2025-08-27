#pragma once
#include <boost/beast/http.hpp>
#include <boost/asio.hpp>
#include <pqxx/pqxx>
#include <string>
#include <vector>

class Config;
class Database;

class Searcher {
public:
    Searcher(Config& cfg, Database& db) : cfg(cfg), db(db) {}
    void run();

private:
    Config& cfg;
    Database& db;

    void do_listen(boost::asio::ip::tcp::acceptor& acc);

    void handle_session(boost::asio::ip::tcp::socket socket);

    static std::string render_form();
    static std::string render_results(const std::string& q, const pqxx::result& rows);
    static std::string render_message(const std::string& title, const std::string& text);
    static std::string url_decode(const std::string& s);
    static std::string extract_q_from_form(const std::string& body); 
    static std::vector<std::string> tokenize_query(const std::string& q); 

};