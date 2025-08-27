#include "searcher.h"
#include "../search/config_search.h"
#include "../db/database.h"

#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/version.hpp>
#include <boost/regex.hpp>
#include <sstream>
#include <iomanip>
#include <iostream>

using tcp = boost::asio::ip::tcp;
namespace http = boost::beast::http;


std::string Searcher::render_form() {
    return R"(<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<title>Поиск</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body{font-family:system-ui,-apple-system,Segoe UI,Roboto,Arial,sans-serif;margin:0;background:#fafafa;}
.container{max-width:860px;margin:40px auto;padding:24px;background:#fff;border-radius:16px;box-shadow:0 8px 30px rgba(0,0,0,.06);}
h1{margin:0 0 16px;font-size:24px}
form{display:flex;gap:8px}
input[type=text]{flex:1;padding:12px 14px;border-radius:12px;border:1px solid #ddd;font-size:16px}
button{padding:12px 16px;border:none;border-radius:12px;background:#1a73e8;color:#fff;font-size:16px;cursor:pointer}
small{color:#666}
</style>
</head>
<body>
<div class="container">
  <h1>Простой поиск</h1>
  <form method="POST" action="/">
    <input type="text" name="q" placeholder="до 4 слов..." maxlength="200" autofocus>
    <button type="submit">Искать</button>
  </form>
  <p><small>Подсказка: ищем страницы, в которых встречаются <b>все</b> слова запроса. Сортируем по сумме частот.</small></p>
</div>
</body>
</html>)";
}


std::string Searcher::render_results(const std::string& q, const pqxx::result& rows) {
    std::ostringstream out;
    out << R"(<!doctype html><html lang="ru"><head><meta charset="utf-8"><title>Результаты поиска</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body{font-family:system-ui,-apple-system,Segoe UI,Roboto,Arial,sans-serif;margin:0;background:#fafafa;}
.container{max-width:860px;margin:40px auto;padding:24px;background:#fff;border-radius:16px;box-shadow:0 8px 30px rgba(0,0,0,.06);}
h1{margin:0 0 16px;font-size:22px}
.result{padding:12px 0;border-top:1px solid #eee}
.result a{font-size:16px;color:#1a73e8;text-decoration:none}
.score{color:#444;font-size:13px}
.back{margin-top:20px;display:inline-block}
</style></head><body><div class="container">)";

    out << "<h1>Результаты для: " << q << "</h1>\n";

    if (rows.empty()) {
        out << "<p>Ничего не найдено.</p>\n";
    }
    else {
        for (const auto& row : rows) {
            
            std::string url;
            long long score = 0;

            try {
                url = row["url"].c_str();
            }
            catch (const std::exception& e) {
                url = row[0].c_str();
            }
            try {
                score = row["score"].as<long long>();
            }
            catch (const std::exception& e) {
                try { score = row["rank"].as<long long>(); }
                catch (const std::exception& e) { score = row.size() > 1 ? row[1].as<long long>() : 0; }
            }

            out << "<div class=\"result\">";
            out << "<a href=\"" << url << "\" target=\"_blank\" rel=\"noopener noreferrer\">" << url << "</a><br>";
            out << "<span class=\"score\">релевантность: " << score << "</span>";
            out << "</div>\n";
        }
    }

    out << R"(<a class="back" href="/">Назад к поиску</a></div></body></html>)";
    return out.str();
}

std::string Searcher::render_message(const std::string& title, const std::string& text) {
    std::ostringstream out;
    out << R"(<!doctype html><html lang="ru"><head><meta charset="utf-8"><title>)"
        << title << R"(</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
body{font-family:system-ui,-apple-system,Segoe UI,Roboto,Arial,sans-serif;margin:0;background:#fafafa;}
.container{max-width:760px;margin:40px auto;padding:24px;background:#fff;border-radius:16px;box-shadow:0 8px 30px rgba(0,0,0,.06);}
h1{margin:0 0 16px;font-size:22px}
p{color:#444}
a{color:#1a73e8}
</style></head><body><div class="container"><h1>)"
<< title << "</h1><p>" << text << R"(</p><p><a href="/">К поиску</a></p></div></body></html>)";
    return out.str();
}


std::string Searcher::url_decode(const std::string& word) {
    std::string out;
    out.reserve(word.size());

    for (size_t i = 0; i < word.size(); ++i) {
        if (word[i] == '%' && i + 2 < word.size()) {
            try {
                std::string hex_str = word.substr(i + 1, 2);
                char decoded_char = static_cast<char>(std::stoi(hex_str, nullptr, 16));
                out.push_back(decoded_char);
                i += 2;
            }
            catch (const std::exception* e) {
                out.push_back(word[i]);
            }
        }
        else if (word[i] == '+') {  
            out.push_back(' ');
        }
        else {
            out.push_back(word[i]);
        }
    }
    return out;
}

std::string Searcher::extract_q_from_form(const std::string& body) {
    
    auto pos = body.find("q=");
    if (pos == std::string::npos) return {};
    pos += 2;
    auto amp = body.find('&', pos);
    std::string raw = (amp == std::string::npos) ? body.substr(pos) : body.substr(pos, amp - pos);
    return url_decode(raw);
}




std::vector<std::string> Searcher::tokenize_query(const std::string& q_in) {
    std::string q = q_in;
    static const boost::regex clean_regex(R"([^\w\sа-яА-ЯёЁ]+)", boost::regex::icase);
    q = boost::regex_replace(q, clean_regex, " ");
    q = boost::regex_replace(q, boost::regex("\\s+"), " ");

    std::vector<std::string> parts;
    std::istringstream iss(q);
    std::string w;
    while (iss >> w) {
        if (w.size() >= 1 && w.size() <= 32) {
            parts.push_back(w);
            if (parts.size() == 4) break; 
        }
    }
    return parts;
}

void Searcher::do_listen(tcp::acceptor& acc) {
    while(true) {
        boost::system::error_code ec;
        tcp::socket socket(acc.get_executor());
        acc.accept(socket, ec);
        if (ec) {
            std::cerr << "ошибка присоединения: " << ec.message() << "\n";
            continue;
        }
        
        handle_session(std::move(socket));
    }
}

void Searcher::handle_session(tcp::socket socket) {
    try {
        boost::beast::flat_buffer buffer;
        http::request<http::string_body> req;
        http::read(socket, buffer, req);

        http::response<http::string_body> res;
        res.version(req.version());
        res.set(http::field::server, "SimpleSearcher");

        if (req.method() == http::verb::get) {
            res.result(http::status::ok);
            res.set(http::field::content_type, "text/html; charset=utf-8");
            res.body() = render_form();
        }
        else if (req.method() == http::verb::post) {
            auto ctype = req[http::field::content_type];
            if (ctype.find("application/x-www-form-urlencoded") == boost::beast::string_view::npos) {
                res = http::response<http::string_body>(http::status::bad_request, req.version());
                res.set(http::field::content_type, "text/html; charset=utf-8");
                res.body() = render_message("Некорректный запрос", "Ожидается application/x-www-form-urlencoded.");
            }
            else {
                std::string q_raw = extract_q_from_form(req.body());
                auto tokens = tokenize_query(q_raw);

                if (tokens.empty()) {
                    res.result(http::status::ok);
                    res.set(http::field::content_type, "text/html; charset=utf-8");
                    res.body() = render_message("Пустой запрос", "Введите от 1 до 4 слов.");
                }
                else {
        
                    pqxx::result rows = db.search(tokens);
                    res.result(http::status::ok);
                    res.set(http::field::content_type, "text/html; charset=utf-8");
                    res.body() = render_results(q_raw, rows);
                }
            }
        }
        else {
            res = http::response<http::string_body>(http::status::method_not_allowed, req.version());
            res.set(http::field::allow, "GET, POST");
            res.set(http::field::content_type, "text/html; charset=utf-8");
            res.body() = render_message("Метод не поддерживается", "Используйте GET или POST.");
        }

        res.prepare_payload();
        http::write(socket, res);

        
        boost::system::error_code ec;
        socket.shutdown(tcp::socket::shutdown_send, ec);
    }
    catch (const std::exception& ex) {
        try {
            http::response<http::string_body> res{ http::status::internal_server_error, 11 };
            res.set(http::field::content_type, "text/html; charset=utf-8");
            res.body() = render_message("Внутренняя ошибка", std::string("Ошибка: ") + ex.what());
            res.prepare_payload();
            http::write(socket, res);
        }
        catch (const std::exception& e) {}
        std::cerr << "Ошибка сессии: " << ex.what() << "\n";
    }
}

void Searcher::run() {
   
    std::locale::global(std::locale(""));
    int port = 8080;
    try {
        auto p = cfg.get("searcher", "port");
        if (!p.empty()) port = std::stoi(p);
    }
    catch (const std::exception& e) {
        std::cout << "Ошибка поиска порта в Config.ini: " << e.what() << std::endl;
    }

    boost::asio::io_context ioc;
    tcp::endpoint ep(tcp::v4(), static_cast<unsigned short>(port));
    tcp::acceptor acc{ ioc };

    boost::system::error_code ec;
    acc.open(ep.protocol(), ec);
    if (ec) throw std::runtime_error("acceptor open: " + ec.message());
    acc.set_option(boost::asio::socket_base::reuse_address(true), ec);
    acc.bind(ep, ec);
    if (ec) throw std::runtime_error("bind: " + ec.message());
    acc.listen(boost::asio::socket_base::max_listen_connections, ec);
    if (ec) throw std::runtime_error("listen: " + ec.message());

    std::cout << "Сайт поисковика http://127.0.0.1:" << port << std::endl;
    do_listen(acc);
}