cmake_minimum_required(VERSION 3.16)
project(NovaCPP)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(NOVACPP_BUILD_TESTS "Build NovaCPP test and simulation targets" OFF)
option(NOVACPP_ENABLE_ODBC "Enable Universal ODBC SQL driver (Windows odbc32 / Linux unixODBC)" OFF)
option(NOVACPP_ENABLE_POSTGRES "Enable native PostgreSQL libpq SQL driver" OFF)
option(NOVACPP_ENABLE_MYSQL "Enable native MySQL/MariaDB SQL driver" OFF)

# MSVC fast-compile flags (/MP parallel compile, /Z7 embedded debug info to avoid mspdbsrv locks)
if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_options(/wd4996 /MP $<$<CONFIG:Debug>:/Z7>)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Compile SQLite amalgamation once into an isolated reusable static library
add_library(sqlite3_static STATIC novacpp/sqlite/sqlite3.c)
target_include_directories(sqlite3_static PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/novacpp/sqlite)
target_compile_definitions(sqlite3_static PUBLIC SQLITE_ENABLE_WAL=1 SQLITE_ENABLE_JSON1=1)

# Auto-discover all application .cpp files across modular src/ layers
# CONFIGURE_DEPENDS ensures newly added .cpp files automatically trigger CMake reconfigure
file(GLOB_RECURSE NOVACPP_APP_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/components/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pages/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/routes/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/backend/*.cpp"
)

add_executable(NovaCPP ${NOVACPP_APP_SOURCES})
target_include_directories(NovaCPP PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/novacpp
)

# Precompiled header: avoids reparsing 17,571-line httplib.h + STL on every incremental App.cpp edit
target_precompile_headers(NovaCPP PRIVATE
    <string>
    <vector>
    <map>
    <memory>
    <mutex>
    <shared_mutex>
    <thread>
    <functional>
    <sstream>
    <iostream>
    <regex>
    "novacpp/html.hpp"
)

# Run vendor bundling ONLY when package.json changes (not unconditionally on every C++ edit)
find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/bundle-vendor.js" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/package.json")
    add_custom_command(
        OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/render/dist/importmap.json"
        COMMAND ${NODE_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/scripts/bundle-vendor.js"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/package.json" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/bundle-vendor.js"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Pre-bundling npm dependencies into render/dist/..."
    )
    add_custom_target(bundle-vendor DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/render/dist/importmap.json")
    add_dependencies(NovaCPP bundle-vendor)
endif()

if(WIN32)
    target_link_libraries(NovaCPP PRIVATE sqlite3_static ws2_32 bcrypt)
else()
    # On Linux, find OpenSSL and link it for the cpp-httplib fallback
    find_package(OpenSSL REQUIRED)
    target_link_libraries(NovaCPP PRIVATE sqlite3_static OpenSSL::SSL OpenSSL::Crypto pthread ${CMAKE_DL_LIBS})
    target_compile_definitions(NovaCPP PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)
endif()

# Optional Adaptive SQL Drivers (SQLite WAL is always built-in with zero external deps)
if(NOVACPP_ENABLE_ODBC)
    target_compile_definitions(NovaCPP PRIVATE NOVACPP_HAS_ODBC=1)
    if(WIN32)
        target_link_libraries(NovaCPP PRIVATE odbc32)
    else()
        find_library(ODBC_LIB odbc REQUIRED)
        target_link_libraries(NovaCPP PRIVATE ${ODBC_LIB})
    endif()
endif()

if(NOVACPP_ENABLE_POSTGRES)
    find_package(PostgreSQL REQUIRED)
    target_compile_definitions(NovaCPP PRIVATE NOVACPP_HAS_POSTGRES=1)
    target_include_directories(NovaCPP PRIVATE ${PostgreSQL_INCLUDE_DIRS})
    target_link_libraries(NovaCPP PRIVATE ${PostgreSQL_LIBRARIES})
endif()

if(NOVACPP_ENABLE_MYSQL)
    find_path(MYSQL_INCLUDE_DIR mysql.h PATH_SUFFIXES mysql mariadb)
    find_library(MYSQL_LIBRARY NAMES mysqlclient mariadb libmysql REQUIRED)
    target_compile_definitions(NovaCPP PRIVATE NOVACPP_HAS_MYSQL=1)
    target_include_directories(NovaCPP PRIVATE ${MYSQL_INCLUDE_DIR})
    target_link_libraries(NovaCPP PRIVATE ${MYSQL_LIBRARY})
endif()

if(NOVACPP_BUILD_TESTS)
# Test simulation target for RAII connection pool on real SQLite DB
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_pool.cpp")
    add_executable(simulate_pool ../Test/simulate_pool.cpp)
    target_include_directories(simulate_pool PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_pool PRIVATE sqlite3_static ws2_32)
    else()
        target_link_libraries(simulate_pool PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

# Test simulation target for Session State TTL and Eviction
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_state_ttl.cpp")
    add_executable(simulate_state_ttl ../Test/simulate_state_ttl.cpp)
    target_include_directories(simulate_state_ttl PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_state_ttl ws2_32)
    else()
        target_link_libraries(simulate_state_ttl pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_worker_pool.cpp")
    add_executable(simulate_worker_pool ../Test/simulate_worker_pool.cpp)
    target_include_directories(simulate_worker_pool PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_worker_pool ws2_32)
    else()
        target_link_libraries(simulate_worker_pool pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_redis_state.cpp")
    add_executable(simulate_redis_state ../Test/simulate_redis_state.cpp)
    target_include_directories(simulate_redis_state PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_redis_state ws2_32)
    else()
        target_link_libraries(simulate_redis_state pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/test_env_and_db_uri.cpp")
    add_executable(test_env_and_db_uri ../Test/test_env_and_db_uri.cpp src/backend/Database.cpp)
    target_include_directories(test_env_and_db_uri PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(test_env_and_db_uri PRIVATE sqlite3_static ws2_32)
    else()
        target_link_libraries(test_env_and_db_uri PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/test_sql_adapter.cpp")
    add_executable(test_sql_adapter ../Test/test_sql_adapter.cpp src/backend/Database.cpp)
    target_include_directories(test_sql_adapter PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(test_sql_adapter PRIVATE sqlite3_static ws2_32)
    else()
        target_link_libraries(test_sql_adapter PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_fetch.cpp")
    add_executable(simulate_fetch ../Test/simulate_fetch.cpp)
    target_include_directories(simulate_fetch PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_fetch ws2_32 winhttp)
    else()
        target_link_libraries(simulate_fetch pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_graph.cpp")
    add_executable(simulate_graph ../Test/simulate_graph.cpp)
    target_include_directories(simulate_graph PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_graph ws2_32)
    else()
        target_link_libraries(simulate_graph pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_reducers.cpp")
    add_executable(simulate_reducers ../Test/simulate_reducers.cpp)
    target_include_directories(simulate_reducers PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_reducers ws2_32)
    else()
        target_link_libraries(simulate_reducers pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_tools.cpp")
    add_executable(simulate_tools ../Test/simulate_tools.cpp)
    target_include_directories(simulate_tools PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_tools ws2_32 winhttp)
    else()
        target_link_libraries(simulate_tools pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_react.cpp")
    add_executable(simulate_react ../Test/simulate_react.cpp)
    target_include_directories(simulate_react PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_react ws2_32 winhttp)
    else()
        target_link_libraries(simulate_react pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_checkpoint.cpp")
    add_executable(simulate_checkpoint ../Test/simulate_checkpoint.cpp)
    target_include_directories(simulate_checkpoint PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_checkpoint PRIVATE sqlite3_static ws2_32 winhttp)
    else()
        target_link_libraries(simulate_checkpoint PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_interrupt.cpp")
    add_executable(simulate_interrupt ../Test/simulate_interrupt.cpp)
    target_include_directories(simulate_interrupt PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_interrupt PRIVATE sqlite3_static ws2_32 winhttp)
    else()
        target_link_libraries(simulate_interrupt PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_streaming.cpp")
    add_executable(simulate_streaming ../Test/simulate_streaming.cpp)
    target_include_directories(simulate_streaming PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_streaming PRIVATE sqlite3_static ws2_32 winhttp)
    else()
        target_link_libraries(simulate_streaming PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_vector_memory.cpp")
    add_executable(simulate_vector_memory ../Test/simulate_vector_memory.cpp)
    target_include_directories(simulate_vector_memory PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_vector_memory PRIVATE sqlite3_static ws2_32 winhttp)
    else()
        target_link_libraries(simulate_vector_memory PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_dynamic.cpp")
    add_executable(simulate_dynamic ../Test/simulate_dynamic.cpp)
    target_include_directories(simulate_dynamic PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_dynamic PRIVATE sqlite3_static ws2_32 winhttp)
    else()
        target_link_libraries(simulate_dynamic PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_telemetry.cpp")
    add_executable(simulate_telemetry ../Test/simulate_telemetry.cpp)
    target_include_directories(simulate_telemetry PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_telemetry PRIVATE sqlite3_static ws2_32 winhttp)
    else()
        target_link_libraries(simulate_telemetry PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_lifetime_guard.cpp")
    add_executable(simulate_lifetime_guard ../Test/simulate_lifetime_guard.cpp)
    target_include_directories(simulate_lifetime_guard PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_lifetime_guard PRIVATE ws2_32)
    else()
        target_link_libraries(simulate_lifetime_guard PRIVATE pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/simulate_rest_api.cpp")
    add_executable(simulate_rest_api ../Test/simulate_rest_api.cpp)
    target_include_directories(simulate_rest_api PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(simulate_rest_api PRIVATE ws2_32)
    else()
        target_link_libraries(simulate_rest_api PRIVATE pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/test_api_alignment.cpp")
    add_executable(test_api_alignment ../Test/test_api_alignment.cpp)
    target_include_directories(test_api_alignment PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(test_api_alignment PRIVATE sqlite3_static ws2_32)
    else()
        target_link_libraries(test_api_alignment PRIVATE sqlite3_static pthread ${CMAKE_DL_LIBS})
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/test_compiler_and_platform.cpp")
    add_executable(test_compiler_and_platform ../Test/test_compiler_and_platform.cpp)
    target_include_directories(test_compiler_and_platform PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(test_compiler_and_platform PRIVATE ws2_32)
    else()
        target_link_libraries(test_compiler_and_platform PRIVATE pthread)
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Test/test_boilerplate_flow.cpp")
    add_executable(test_boilerplate_flow ../Test/test_boilerplate_flow.cpp)
    target_include_directories(test_boilerplate_flow PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/novacpp)
    if(WIN32)
        target_link_libraries(test_boilerplate_flow PRIVATE ws2_32)
    else()
        target_link_libraries(test_boilerplate_flow PRIVATE pthread)
    endif()
endif()
endif() # NOVACPP_BUILD_TESTS

# Custom target to open the HTML file using the default browser
if(WIN32)
    add_custom_target(run-html
        COMMAND cmd.exe /c start "" "http://localhost:8080"
        COMMENT "Opening http://localhost:8080 in the default browser..."
    )
endif()
