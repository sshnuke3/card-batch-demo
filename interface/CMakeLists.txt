cmake_minimum_required(VERSION 3.15)
project(chat_demo LANGUAGES CXX)

# C++20: 用了 designated initializers (.api_key = "", .base_url = "")
# GCC 9+ / Clang 10+ 都支持,见 README 环境要求
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 严格警告: -Wall -Wextra -Wpedantic
# 这是开发期必备,LLM 生成的代码尤其需要(常写死变量 / 未使用变量)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(CURL REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(SQLite3 REQUIRED)

add_executable(chat_demo
    test.cpp
    provider.cpp
    knowledge_points.cpp
    batch_meta.cpp
    review.cpp
    retry.cpp
    checkpoint.cpp
    publish.cpp 
    db.cpp
    expander.cpp
)

target_link_libraries(chat_demo PRIVATE
    CURL::libcurl
    nlohmann_json::nlohmann_json
    SQLite::SQLite3
)