cmake_minimum_required(VERSION 3.20)
project(log_analyzer_service VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

find_package(cpprestsdk CONFIG REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)

# ---------------------------------------------------------------------------
# Architectural Boundary:
#   1. `log_analyzer_domain` contains ONLY library-agnostic C++17 + SQLite C API.
#      It NEVER includes or links cpprestsdk/pplx, guaranteeing Stage 3's POCO
#      migration leaves config, logging, domain models, parsers, and DB untouched.
#   2. `log_analyzer_runtime` wraps HTTP, PPLX async jobs, streaming, and App lifecycle.
# ---------------------------------------------------------------------------
add_library(log_analyzer_domain STATIC
    src/config/config_loader.cpp
    src/core/classifier/security_classifier.cpp
    src/core/enum_strings.cpp
    src/core/export_formatter.cpp
    src/core/parsers/parser_dispatcher.cpp
    src/core/parsers/syslog_bsd_parser.cpp
    src/core/parsers/syslog_iso_parser.cpp
    src/database/job_repository.cpp
    src/database/log_repository.cpp
    src/database/schema_manager.cpp
    src/database/sqlite_connection.cpp
    src/database/statistics_repository.cpp
    src/jobs/job_store.cpp
    src/jobs/upload_resolver.cpp
    src/logging/logger.cpp
    src/streams/line_framer.cpp
)

target_include_directories(log_analyzer_domain PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(log_analyzer_domain PUBLIC
    unofficial::sqlite3::sqlite3
)

target_compile_features(log_analyzer_domain PUBLIC cxx_std_17)
set_target_properties(log_analyzer_domain PROPERTIES CXX_EXTENSIONS OFF)

target_compile_definitions(log_analyzer_domain PUBLIC
    $<$<PLATFORM_ID:Windows>:NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00>
)

target_compile_options(log_analyzer_domain PUBLIC
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /utf-8>
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
)

add_library(log_analyzer_runtime STATIC
    src/app/application.cpp
    src/http/api_handlers.cpp
    src/http/callback_client.cpp
    src/http/http_server.cpp
    src/http/json_codec.cpp
    src/http/router.cpp
    src/http/string_utils.cpp
    src/jobs/job_executor.cpp
    src/jobs/log_pipeline.cpp
    src/jobs/job_service.cpp
    src/streams/bounded_byte_stream.cpp
    src/streams/chunked_file_reader.cpp
    src/streams/export_streamer.cpp
)

target_link_libraries(log_analyzer_runtime PUBLIC
    log_analyzer_domain
    cpprestsdk::cpprest
)

# 1. `_SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING`: cpprestsdk uses <codecvt> under MSVC C++17.
# 2. `_TURN_OFF_PLATFORM_STRING`: disables cpprestsdk's global `#define U(x)` macro, which
#    otherwise breaks template parameters named `U` (e.g., in GoogleTest and Boost).
target_compile_definitions(log_analyzer_runtime PUBLIC
    _TURN_OFF_PLATFORM_STRING
    $<$<CXX_COMPILER_ID:MSVC>:_SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING>
)

set_target_properties(log_analyzer_runtime PROPERTIES CXX_EXTENSIONS OFF)

add_executable(log_analyzer_service
    src/main.cpp
)

target_link_libraries(log_analyzer_service PRIVATE log_analyzer_runtime)
set_target_properties(log_analyzer_service PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)

    add_executable(log_analyzer_tests
        tests/smoke/deps_smoke_test.cpp
        tests/unit/test_database_and_api.cpp
        tests/unit/test_http_layer.cpp
        tests/unit/test_parsers_and_classifier.cpp
        tests/unit/test_streams_and_jobs.cpp
    )

    target_link_libraries(log_analyzer_tests PRIVATE
        log_analyzer_runtime
        GTest::gtest_main
    )

    set_target_properties(log_analyzer_tests PROPERTIES CXX_EXTENSIONS OFF)

    # Treat third-party headers cleanly without dropping /W4 on our own translation units.
    include(GoogleTest)
    gtest_discover_tests(log_analyzer_tests
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
