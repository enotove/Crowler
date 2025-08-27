#include "spider.h"
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/asio.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/locale.hpp>
#include <boost/regex.hpp>
#include <boost/url.hpp>
#include <boost/algorithm/string.hpp>
#include <boost/beast/version.hpp>
#include <sstream>
#include <unordered_map>
#include <regex>
#include <iostream>

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
namespace ssl = boost::asio::ssl;
using tcp = boost::asio::ip::tcp;



http::response<http::dynamic_body> Spider::download_http(const std::string& host, const std::string& target)
{
    net::io_context ioc;
    tcp::resolver resolver(ioc);
    beast::tcp_stream stream(ioc);

    auto const results = resolver.resolve(host, "80");
    stream.connect(results);

    http::request<http::string_body> req{ http::verb::get, target, 11 };
    req.set(http::field::host, host);
    req.set(http::field::user_agent, BOOST_BEAST_VERSION_STRING);

    http::write(stream, req);

    beast::flat_buffer buffer;
    http::response<http::dynamic_body> result;
    http::read(stream, buffer, result);

    beast::error_code ec;
    stream.socket().shutdown(tcp::socket::shutdown_both, ec);

    return result;
}

http::response<http::dynamic_body>Spider::download_https(const std::string& host, const std::string& target)
{
    try {
        net::io_context ioc;
        ssl::context ctx{ ssl::context::sslv23_client };
        ctx.add_verify_path("C:\\vcpkg\\vcpkg\\downloads\\tools\\perl\\5.42.0.1\\perl\\vendor\\lib\\Mozilla\\CA\\cacert.pem");

        tcp::resolver resolver(ioc);
        beast::ssl_stream<beast::tcp_stream> stream(ioc, ctx);

        if (!SSL_set_tlsext_host_name(stream.native_handle(), host.c_str())) {
            throw beast::system_error(
                beast::error_code(static_cast<int>(::ERR_get_error()), net::error::get_ssl_category()),
                "");
        }

        auto const results = resolver.resolve(host, "443");
        beast::get_lowest_layer(stream).connect(results);
        stream.handshake(ssl::stream_base::client);

        http::request<http::string_body> req{ http::verb::get, target, 11 };
        req.set(http::field::host, host);
        req.set(http::field::user_agent, BOOST_BEAST_VERSION_STRING);

        http::write(stream, req);

        beast::flat_buffer buffer;
        http::response<http::dynamic_body> result;
        http::read(stream, buffer, result);

        beast::error_code ec;
        stream.shutdown(ec);
        if (ec == net::error::eof || ec == ssl::error::stream_truncated) {
            
            ec.assign(0, ec.category());
        }
        if (ec) throw beast::system_error{ ec };

        return result;
    }
    catch (const std::exception& e)
    {
        std::cout << "Ошибка в download_https: " << e.what() << std::endl;
        return {};
    }
}

std::string Spider::download_url_follow(const std::string& url, int max_redirects)
{
    std::string current_url = url;

    for (int i = 0; i < max_redirects; i++) {

        std::regex url_regex(R"((http|https)://([^/:]+)(:\d+)?(/.*)?)");
        std::smatch match;
        if (!std::regex_match(current_url, match, url_regex)) {
            throw std::runtime_error("Invalid URL format: " + current_url);
        }

        std::string scheme = match[1];
        std::string host = match[2];
        std::string target = match[4].matched ? match[4].str() : "/";

        http::response<http::dynamic_body> res =
            (scheme == "http")
            ? download_http(host, target)
            : download_https(host, target);

        int status = res.result_int();

        if (status >= 300 && status < 400) {
   
            auto loc_header = res[http::field::location];
            if (loc_header.empty())
                throw std::runtime_error("Перенаправление без локатора");
            std::string loc(loc_header.data(), loc_header.size());
          
            if (loc.find("http") != 0 && loc.find("//") != 0) {
                if (loc[0] == '/') {
                    loc = scheme + "://" + host + loc;
                }
                else {
                    loc = scheme + "://" + host + "/" + loc;
                }
            }
            else if (loc.find("//") == 0) {
                loc = scheme + ":" + loc;
            }

            current_url = loc;
            continue; 
        }

        if (status == 200) {
            return boost::beast::buffers_to_string(res.body().data());
        }

        throw std::runtime_error("HTTP ошибка: " + std::to_string(status));
    }

    throw std::runtime_error("Слишком много переходов");
}

std::vector<std::string> Spider::takeLinks(const std::string& html, const std::string& base_url)
{
    std::vector<std::string> links;
    static const std::regex href_re(R"(<a\s+(?:[^>]*?\s+)?href=[\"']([^\"'#>]+)[\"'])", std::regex::icase);
    auto begin = std::sregex_iterator(html.begin(), html.end(), href_re);
    auto end = std::sregex_iterator();

    std::string base_scheme, base_host, base_port, base_target;
    parseUrl(base_url, base_scheme, base_host, base_port, base_target);
    std::string base_origin = base_scheme + "://" + base_host + ((base_port == "80" || base_port == "443") ? "" : ":" + base_port);

    for (auto it = begin; it != end; ++it) {
        std::string href = (*it)[1].str();
        if (href.rfind("http://", 0) == 0 || href.rfind("https://", 0) == 0) {
            links.push_back(href);
        }
        else if (!href.empty() && href[0] == '/') {
            links.push_back(base_origin + href);
        }
        else if (!href.empty()) {
           
            std::string path = base_target;
            auto pos = path.find_last_of('/');
            if (pos == std::string::npos) path = "/";
            else path = path.substr(0, pos + 1);
            links.push_back(base_origin + path + href);
        }
    }
    return links;
}

std::unordered_map<std::string, int> Spider::indexer(std::string& str)
{

    str = std::regex_replace(str, std::regex("<script[^>]*>[\\s\\S]*?</script>", std::regex::icase), " ");
    str = std::regex_replace(str, std::regex("<style[^>]*>[\\s\\S]*?</style>", std::regex::icase), " ");
    str = std::regex_replace(str, std::regex("<[^>]+>"), " ");
    str = std::regex_replace(str, std::regex("[[:punct:]\t\r\n]+"), " ");
    str = std::regex_replace(str, std::regex("\\s+"), " ");
    if (!str.empty()) {
        auto first = str.find_first_not_of(' ');
        if (first != std::string::npos) str.erase(0, first);
        auto last = str.find_last_not_of(' ');
        if (last != std::string::npos) str.erase(last + 1);
    }

    
    

    boost::locale::generator gen;
    std::locale loc = gen("ru_RU.UTF-8"); 
    str = boost::locale::to_lower(str, loc);
   

    std::unordered_map<std::string, int> words;
    std::istringstream iss(str);
    std::string word;
    while (iss >> word) {
        if (!isNumber(word) && word.size() >= 4 && word.size() <= 31) {
            word.erase(std::remove(word.begin(), word.end(), ' '), word.end());
            words[word]++;
            
        }
    }
    return words;


}

bool Spider::parseUrl(const std::string& url, std::string& scheme, std::string& host, std::string& port, std::string& target)
{

    try {
 
        boost::urls::result<boost::urls::url_view> rv = boost::urls::parse_uri(url);

        if (!rv) {
            std::cerr << "Ошибка парсинга URL: " << rv.error().message() << " для URL: " << url << "\n";
            return false;
        }

        boost::urls::url_view uv = *rv;

        scheme = uv.scheme();
        host = uv.host();

        if (uv.has_port()) {
            port = uv.port();
        }
        else {
            port = (scheme == "https") ? "443" : "80";
        }

        target = uv.encoded_path();
        if (!uv.query().empty()) {
            target += "?" + std::string(uv.encoded_query());
        }

        if (target.empty()) {
            target = "/";
        }

        return true;

    }
    catch (const std::exception& e) {
        std::cerr << "Исключение при парсинге URL " << url << ": " << e.what() << "\n";
        return false;
    }
}

bool Spider::isNumber(const std::string& str)
{
    {
        static const std::regex number_regex(R"(^[-+]?[0-9]*\.?[0-9]+([eE][-+]?[0-9]+)?$)");
        return std::regex_match(str, number_regex);
    }
}

bool Spider::visited_func(const std::string& url)
{
    std::lock_guard<std::mutex> lk(visited_m);

    if (visited.find(url) != visited.end()) {
        return false; 
    }

    visited.insert(url);
    return true; 
}

void Spider::process(const std::string& url, int depth)
{
    
    Counter counter(in_flight);
    if (stop_flag.load()) {
        return;
    }
    if (!visited_func(url)) {
        return;
    }

    std::string scheme, host, port, target;
    if (!parseUrl(url, scheme, host, port, target)) {
        std::cerr << "Плохая ссылка: " << url << "\n";
        return;
    }
    
    try {
        std::string body = download_url_follow(url, 5);

        if (body.empty()) {
            std::cerr << "Пустое тело ответа для: " << url << "\n";
            return;
        }
        std::string clear_text = body;
        auto words = indexer(clear_text);
        {
            std::lock_guard<std::mutex> db_lk(db_mutex);
            int doc_id = db.savePage(url, clear_text);
            if (doc_id == -1) {
                std::cerr << "Ошибка сохранения страницы: " << url << "\n";
                return;
            }

            std::cout << "Сохранена страница url=" << url << " под id=" << doc_id << "\n";


            for (auto& [word, count] : words) {
                int word_id = db.saveWord(word);
                if (word_id != -1) {
                    db.saveCountWords(doc_id, word_id, count);
                }
            }
        }
        {
            std::lock_guard<std::mutex> lk(visited_m);
            if (visited.size() >= max_visited) {
               
                return;
            }
        }
        
        {
            std::lock_guard<std::mutex> lk(visited_m);
            if (visited.size() >= max_visited) {
                stop_flag.store(true);
                finish_cv.notify_one();  
                return;
            }
        }
        if (stop_flag.load() || depth >= max_depth) {
            return;
        }
        auto links = takeLinks(body, url);

        for (auto& lnk : links) {
            {
                if (stop_flag.load()) break;
                std::lock_guard<std::mutex> lk(visited_m);
                if (visited.find(lnk) != visited.end()) continue;
                if (visited.size() >= max_visited) {
                    stop_flag.store(true);
                    finish_cv.notify_one(); 
                    break;
                }
            }

            in_flight.fetch_add(1);
            boost::asio::post(*pool, [this, lnk, depth]() {
                process(lnk, depth + 1);
                });
        }
        
    }

    catch (const std::exception& e) {
        std::cerr << "Ошибка при работе паука: " << url << ": " << e.what() << "\n";
    }
    
    
    
}



void Spider::run() {
    std::string start_url = cfg.get("spider", "start_url");
    max_depth = std::stoi(cfg.get("spider", "depth"));
    max_visited = std::stoi(cfg.get("spider", "max_pages"));
    int num_threads = 4;

    boost::asio::thread_pool local_pool(num_threads);
    pool = std::make_unique<boost::asio::thread_pool>(num_threads);

    in_flight.fetch_add(1);
    boost::asio::post(*pool, [this, start_url]() {
        process(start_url, 0);
        });

    {
        std::unique_lock<std::mutex> lk(finish_m);
        finish_cv.wait(lk, [&] { return in_flight.load() == 0 || stop_flag.load(); });
    }
    stop_flag.store(true);
    pool->stop();
    pool->join();
    std::cout << "Паук закакончил поиск слов" << std::endl;


 
}
