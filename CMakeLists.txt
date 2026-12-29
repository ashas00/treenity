cmake_minimum_required(VERSION 4.4)

# Opt-in gate for `import std`. The UUID belongs to CMake 4.4.x: keep it in sync with
# TOOLCHAIN_CMAKE in the Makefile.
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")

project(treenity LANGUAGES CXX)

# Keep equal to -std in CXXFLAGS in the Makefile.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_MODULE_STD ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Warnings for our own targets only, so third-party code (gtest) is built as is.
add_library(warnings INTERFACE)
target_compile_options(warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion)

add_library(protocol)
target_sources(protocol PUBLIC FILE_SET CXX_MODULES FILES
    src/common/byte_reader.cppm
    src/common/byte_writer.cppm
    src/common/delivery_messages.cppm
    src/common/exit_codes.cppm
    src/common/fifo.cppm
    src/common/frame_codec.cppm
    src/common/ipc_paths.cppm
    src/common/last_error.cppm
    src/common/message_codec.cppm
    src/common/name_validation.cppm
    src/common/protocol_constants.cppm
    src/common/protocol_types.cppm
    src/common/reply_messages.cppm
    src/common/request_lock.cppm
    src/common/request_messages.cppm
    src/common/stop_signal.cppm
)
target_link_libraries(protocol PRIVATE warnings)

# Server-only modules, a library so the unit tests can link them too.
add_library(server_core)
target_sources(server_core PUBLIC FILE_SET CXX_MODULES FILES
    src/server/hash_map.cppm
    src/server/prefix_index.cppm
    src/server/request_handlers.cppm
    src/server/server.cppm
    src/server/topic.cppm
    src/server/topic_log.cppm
)
target_link_libraries(server_core PUBLIC protocol PRIVATE warnings)

add_executable(server src/server/main.cpp)
target_link_libraries(server PRIVATE server_core warnings)

# Client-only modules, a library so the unit tests can link them too.
add_library(client_core)
target_sources(client_core PUBLIC FILE_SET CXX_MODULES FILES
    src/client/arguments.cppm
    src/client/client_request.cppm
    src/client/commands.cppm
    src/client/input_buffer.cppm
    src/client/producer.cppm
    src/client/record_reader.cppm
)
target_link_libraries(client_core PUBLIC protocol PRIVATE warnings)

add_executable(client src/client/main.cpp)
target_link_libraries(client PRIVATE client_core warnings)

# --- unit tests ---

include(FetchContent)
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
)
FetchContent_MakeAvailable(googletest)

enable_testing()
include(GoogleTest)

# `make test` builds this target: add every test executable to it.
add_custom_target(unit_tests)

# Helpers shared by the test executables.
add_library(test_support EXCLUDE_FROM_ALL)
target_sources(test_support PUBLIC FILE_SET CXX_MODULES FILES
    tests/temporary_directory.cppm
)
target_link_libraries(test_support PRIVATE warnings)

add_executable(protocol_tests EXCLUDE_FROM_ALL
    tests/byte_reader_test.cpp
    tests/byte_writer_test.cpp
    tests/delivery_messages_test.cpp
    tests/exit_codes_test.cpp
    tests/fifo_test.cpp
    tests/frame_codec_test.cpp
    tests/ipc_paths_test.cpp
    tests/message_codec_test.cpp
    tests/name_validation_test.cpp
    tests/protocol_constants_test.cpp
    tests/protocol_types_test.cpp
    tests/reply_messages_test.cpp
    tests/request_lock_test.cpp
    tests/request_messages_test.cpp
    tests/stop_signal_test.cpp
)
target_link_libraries(protocol_tests PRIVATE protocol test_support warnings GTest::gtest_main)
gtest_discover_tests(protocol_tests)
add_dependencies(unit_tests protocol_tests)
add_executable(server_tests EXCLUDE_FROM_ALL
    tests/hash_map_test.cpp
    tests/prefix_index_test.cpp
    tests/request_handlers_test.cpp
    tests/server_test.cpp
    tests/topic_log_test.cpp
    tests/topic_test.cpp
)
target_link_libraries(server_tests PRIVATE server_core test_support warnings GTest::gtest_main)
gtest_discover_tests(server_tests)
add_dependencies(unit_tests server_tests)
add_executable(client_tests EXCLUDE_FROM_ALL
    tests/arguments_test.cpp
    tests/client_request_test.cpp
    tests/commands_test.cpp
    tests/input_buffer_test.cpp
    tests/producer_test.cpp
    tests/record_reader_test.cpp
)
target_link_libraries(client_tests PRIVATE client_core test_support warnings GTest::gtest_main)
gtest_discover_tests(client_tests)
add_dependencies(unit_tests client_tests)
