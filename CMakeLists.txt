cmake_minimum_required(VERSION 3.10)
project(Crowler)

set(CMAKE_TOOLCHAIN_FILE "C:/vcpkg/vcpkg/scripts/buildsystems/vcpkg.cmake")

set(CMAKE_CXX_STANDARD 20)

find_package(Boost REQUIRED COMPONENTS locale url)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED COMPONENTS SSL Crypto)


find_path(PQXX_INCLUDE_DIR NAMES pqxx/pqxx)
find_library(PQXX_LIBRARY NAMES pqxx)

set(SOURCES
    main.cpp
    spider/spider.cpp
    search/searcher.cpp
    db/database.cpp
    search/config_search.cpp
)

add_executable(crowler ${SOURCES})

target_include_directories(crowler PRIVATE spider search db
 ${PQXX_INCLUDE_DIR})
target_link_libraries(crowler PRIVATE ${Boost_LIBRARIES}
    Boost::locale
    Boost::url ${PQXX_LIBRARY} Threads::Threads OpenSSL::SSL
    OpenSSL::Crypto)