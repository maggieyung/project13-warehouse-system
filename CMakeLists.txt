# 3.20: FindPostgreSQL no longer needs the PostgreSQL server headers, only libpq.
cmake_minimum_required(VERSION 3.20)
project(WarehouseOrderFulfillment CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT MSVC)
    add_compile_options(-Wall -Wextra)
else()
    # std::getenv is fine here; keep MSVC from suggesting _dupenv_s.
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

include(FetchContent)

# --- PostgreSQL client library (libpq) ---------------------------------------
# macOS:   brew install libpq            (keg-only, so its folder is added below)
# Windows: the PostgreSQL installer from postgresql.org (found under Program Files or
#          %PGROOT%), or `vcpkg install libpq` with the vcpkg toolchain file
# Linux:   sudo apt install libpq-dev
# Anywhere else: pass -DPostgreSQL_ROOT=<folder holding include/ and lib/>.
if(APPLE)
    list(APPEND CMAKE_PREFIX_PATH /opt/homebrew/opt/libpq /usr/local/opt/libpq)
endif()
if(WIN32)
    if(DEFINED ENV{PGROOT})
        file(TO_CMAKE_PATH "$ENV{PGROOT}" _pg_root)
        list(APPEND CMAKE_PREFIX_PATH "${_pg_root}")
    endif()
    file(TO_CMAKE_PATH "$ENV{ProgramFiles}" _program_files)
    file(GLOB _pg_installs LIST_DIRECTORIES true "${_program_files}/PostgreSQL/*")
    list(SORT _pg_installs COMPARE NATURAL ORDER DESCENDING)  # newest version first
    list(APPEND CMAKE_PREFIX_PATH ${_pg_installs})
endif()
find_package(PostgreSQL)
if(NOT PostgreSQL_FOUND)
    message(FATAL_ERROR
        "libpq (the PostgreSQL client library) was not found.\n"
        "  macOS:   brew install libpq\n"
        "  Windows: install PostgreSQL from https://www.postgresql.org/download/windows/\n"
        "           (or `vcpkg install libpq`), then configure again\n"
        "  Linux:   sudo apt install libpq-dev\n"
        "Or pass -DPostgreSQL_ROOT=<folder with include/ and lib/>. See README.md.")
endif()

# --- Header-only libraries for the web server ---------------------------------
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_Declare(
    httplib
    URL https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.18.3.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
# Plain HTTP on localhost: no TLS or compression libraries needed.
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(nlohmann_json httplib)

# Core domain + command logic, shared by the app and the tests
add_library(warehouse_core
    src/Order.cpp
    src/OrderBook.cpp
    src/OrderCommand.cpp
    src/CommandRegistry.cpp
    src/commands/OrderCommands.cpp
    src/commands/InventoryCommands.cpp
    src/commands/ProductCommands.cpp
    src/commands/ReportCommands.cpp
    src/commands/registerCommands.cpp
    src/inventory.cpp
    src/product.cpp
    src/ProductCatalog.cpp
    src/ProductCommand.cpp
    src/ReportService.cpp
    src/WarehouseState.cpp
)
target_include_directories(warehouse_core PUBLIC include)

# Saving and loading the warehouse in PostgreSQL
add_library(warehouse_db src/PostgresStore.cpp)
target_link_libraries(warehouse_db PUBLIC warehouse_core PRIVATE PostgreSQL::PostgreSQL)

# The JSON API behind the web UI (no HTTP or database code, so it is unit-tested directly)
add_library(warehouse_api src/WebApi.cpp src/WebAuth.cpp)
target_link_libraries(warehouse_api PUBLIC warehouse_core nlohmann_json::nlohmann_json)

# Console application
add_executable(warehouse src/main.cpp)
target_link_libraries(warehouse PRIVATE warehouse_db)

# Web server and UI (web/ is read from the source tree, so page edits need no rebuild)
add_executable(warehouse_web src/web_main.cpp)
target_link_libraries(warehouse_web PRIVATE warehouse_api warehouse_db httplib::httplib)
target_compile_definitions(warehouse_web PRIVATE
    WAREHOUSE_WEB_DIR="${CMAKE_CURRENT_SOURCE_DIR}/web")

# Warehouse demo
add_executable(warehouse_demo src/warehouse_demo.cpp)
target_link_libraries(warehouse_demo PRIVATE warehouse_core)

# Product creation demo
add_executable(product_demo src/product_demo.cpp)
target_link_libraries(product_demo PRIVATE warehouse_core)

# Tests (GoogleTest pinned to a release tag so CI does not change under us)
enable_testing()
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)
include(GoogleTest)

add_executable(warehouse_tests
    test/order_book_test.cpp
    test/order_command_test.cpp
    test/order_lifecycle_test.cpp
    test/command_registry_test.cpp
    test/catalog_commands_test.cpp
    test/inventory_test.cpp
    test/product_test.cpp
    test/product_command_test.cpp
    test/report_service_test.cpp
    test/persistence_hooks_test.cpp
    test/web_api_test.cpp
    test/postgres_store_test.cpp
    test/web_auth_test.cpp
    test/backorder_test.cpp
)
target_link_libraries(warehouse_tests PRIVATE
    warehouse_api warehouse_db PostgreSQL::PostgreSQL GTest::gtest_main)
# PRE_TEST: list the tests when CTest runs, after the Windows DLLs below are in place.
gtest_discover_tests(warehouse_tests DISCOVERY_MODE PRE_TEST)

# --- Windows: put libpq.dll and its dependencies next to the programs ---------
# The PostgreSQL installer keeps them in <install>/bin, which is usually not on PATH.
# (vcpkg builds copy their own DLLs, so this finds nothing extra to do there.)
if(WIN32)
    get_filename_component(_pg_lib_dir "${PostgreSQL_LIBRARY}" DIRECTORY)
    file(GLOB _pg_dlls "${_pg_lib_dir}/../bin/*.dll")
    if(_pg_dlls)
        foreach(_target warehouse warehouse_web warehouse_tests)
            add_custom_command(TARGET ${_target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_pg_dlls}
                        $<TARGET_FILE_DIR:${_target}>
                COMMENT "Copying PostgreSQL DLLs next to ${_target}")
        endforeach()
    endif()
endif()
