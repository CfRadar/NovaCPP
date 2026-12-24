cmake_minimum_required(VERSION 3.16)
project(NovaCPP)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(NOVACPP_BUILD_TESTS "Build NovaCPP test and simulation targets" OFF)
option(NOVACPP_SANITIZERS "Enable AddressSanitizer/UBSan in development builds" OFF)
option(NOVACPP_ENABLE_ODBC "Enable Universal ODBC SQL driver (Windows odbc32 / Linux unixODBC)" OFF)
option(NOVACPP_ENABLE_POSTGRES "Enable native PostgreSQL libpq SQL driver" OFF)
option(NOVACPP_ENABLE_MYSQL "Enable native MySQL/MariaDB SQL driver" OFF)

# MSVC fast-compile flags (/MP parallel compile, /Z7 embedded debug info to avoid mspdbsrv locks)
if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_options(/wd4996 /MP $<$<CONFIG:Debug>:/Z7>)
    if(NOVACPP_SANITIZERS)
        add_compile_options(/fsanitize=address)
    endif()
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
    if(NOVACPP_SANITIZERS)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

# Compile SQLite amalgamation once into an isolated reusable static library
add_library(sqlite3_static STATIC novacpp/sqlite/sqlite3.c)
target_include_directories(sqlite3_static PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/novacpp/sqlite)
target_compile_definitions(sqlite3_static PUBLIC SQLITE_ENABLE_WAL=1 SQLITE_ENABLE_JSON1=1)

# Shared core INTERFACE target: guarantees every app & test inherits all required
# headers and OS libraries (SQLite WAL, CSPRNG bcrypt/OpenSSL, sockets, WinHTTP)
add_library(novacpp_core INTERFACE)
target_include_directories(novacpp_core INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/novacpp
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)
if(WIN32)
    target_link_libraries(novacpp_core INTERFACE sqlite3_static ws2_32 bcrypt winhttp)
else()
    find_package(OpenSSL REQUIRED)
    target_link_libraries(novacpp_core INTERFACE sqlite3_static OpenSSL::SSL OpenSSL::Crypto pthread ${CMAKE_DL_LIBS})
    target_compile_definitions(novacpp_core INTERFACE CPPHTTPLIB_OPENSSL_SUPPORT)
endif()

# Optional Adaptive SQL Drivers (SQLite WAL is always built-in with zero external deps)
if(NOVACPP_ENABLE_ODBC)
    target_compile_definitions(novacpp_core INTERFACE NOVACPP_HAS_ODBC=1)
    if(WIN32)
        target_link_libraries(novacpp_core INTERFACE odbc32)
    else()
        find_library(ODBC_LIB odbc REQUIRED)
        target_link_libraries(novacpp_core INTERFACE ${ODBC_LIB})
    endif()
endif()

if(NOVACPP_ENABLE_POSTGRES)
    find_package(PostgreSQL REQUIRED)
    target_compile_definitions(novacpp_core INTERFACE NOVACPP_HAS_POSTGRES=1)
    target_include_directories(novacpp_core INTERFACE ${PostgreSQL_INCLUDE_DIRS})
    target_link_libraries(novacpp_core INTERFACE ${PostgreSQL_LIBRARIES})
endif()

if(NOVACPP_ENABLE_MYSQL)
    find_path(MYSQL_INCLUDE_DIR mysql.h PATH_SUFFIXES mysql mariadb)
    find_library(MYSQL_LIBRARY NAMES mysqlclient mariadb libmysql REQUIRED)
    target_compile_definitions(novacpp_core INTERFACE NOVACPP_HAS_MYSQL=1)
    target_include_directories(novacpp_core INTERFACE ${MYSQL_INCLUDE_DIR})
    target_link_libraries(novacpp_core INTERFACE ${MYSQL_LIBRARY})
endif()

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
target_link_libraries(NovaCPP PRIVATE novacpp_core)

# Precompiled header: avoids reparsing 17,571-line httplib.h + STL on every incremental edit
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

# Native C++17 .nova Single-File Component Compiler (Zero Node.js required!)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/nova_compiler.cpp")
    add_executable(nova_compiler tools/nova_compiler.cpp)
    file(GLOB_RECURSE NOVACPP_SFC_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.nova")
    if(NOVACPP_SFC_FILES)
        add_custom_target(compile-nova-sfc ALL
            COMMAND $<TARGET_FILE:nova_compiler>
                "${CMAKE_CURRENT_SOURCE_DIR}/src"
                "${CMAKE_CURRENT_BINARY_DIR}/generated"
                "${CMAKE_CURRENT_SOURCE_DIR}/render/dist/scoped.css"
            DEPENDS nova_compiler ${NOVACPP_SFC_FILES}
            COMMENT "Transpiling .nova Single-File Components with native C++17 nova_compiler..."
        )
        add_dependencies(NovaCPP compile-nova-sfc)
    endif()
endif()

# Helper macro for clean, consistent C++ test/simulation targets
macro(novacpp_add_test_target target_name source_file)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${source_file}")
        add_executable(${target_name} ${source_file} ${ARGN})
        target_link_libraries(${target_name} PRIVATE novacpp_core)
    endif()
endmacro()

if(NOVACPP_BUILD_TESTS)
    novacpp_add_test_target(simulate_pool               ../Test/simulate_pool.cpp)
    novacpp_add_test_target(simulate_state_ttl          ../Test/simulate_state_ttl.cpp)
    novacpp_add_test_target(simulate_worker_pool        ../Test/simulate_worker_pool.cpp)
    novacpp_add_test_target(simulate_redis_state        ../Test/simulate_redis_state.cpp)
    novacpp_add_test_target(test_env_and_db_uri         ../Test/test_env_and_db_uri.cpp src/backend/Database.cpp)
    novacpp_add_test_target(test_sql_adapter            ../Test/test_sql_adapter.cpp src/backend/Database.cpp)
    novacpp_add_test_target(simulate_fetch              ../Test/simulate_fetch.cpp)
    novacpp_add_test_target(simulate_graph              ../Test/simulate_graph.cpp)
    novacpp_add_test_target(simulate_reducers           ../Test/simulate_reducers.cpp)
    novacpp_add_test_target(simulate_tools              ../Test/simulate_tools.cpp)
    novacpp_add_test_target(simulate_react              ../Test/simulate_react.cpp)
    novacpp_add_test_target(simulate_checkpoint         ../Test/simulate_checkpoint.cpp)
    novacpp_add_test_target(simulate_interrupt          ../Test/simulate_interrupt.cpp)
    novacpp_add_test_target(simulate_streaming          ../Test/simulate_streaming.cpp)
    novacpp_add_test_target(simulate_vector_memory      ../Test/simulate_vector_memory.cpp)
    novacpp_add_test_target(simulate_dynamic            ../Test/simulate_dynamic.cpp)
    novacpp_add_test_target(simulate_telemetry          ../Test/simulate_telemetry.cpp)
    novacpp_add_test_target(simulate_lifetime_guard     ../Test/simulate_lifetime_guard.cpp)
    novacpp_add_test_target(simulate_rest_api           ../Test/simulate_rest_api.cpp)
    novacpp_add_test_target(test_api_alignment          ../Test/test_api_alignment.cpp)
    novacpp_add_test_target(test_compiler_and_platform  ../Test/test_compiler_and_platform.cpp)
    novacpp_add_test_target(test_boilerplate_flow       ../Test/test_boilerplate_flow.cpp)
endif() # NOVACPP_BUILD_TESTS

# Custom target to open the HTML file using the default browser
if(WIN32)
    add_custom_target(run-html
        COMMAND cmd.exe /c start "" "http://localhost:8080"
        COMMENT "Opening http://localhost:8080 in the default browser..."
    )
endif()
