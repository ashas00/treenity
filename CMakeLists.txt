cmake_minimum_required(VERSION 4.4)

# Opt-in gate for `import std`. The UUID belongs to CMake 4.4.x: keep it in sync with
# CMAKE_VERSION in the Dockerfile.
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")

project(treenity LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_MODULE_STD ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Warnings for our own targets only, so third-party code (gtest) is built as is.
add_library(warnings INTERFACE)
target_compile_options(warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion)

add_executable(server src/server/main.cpp)
target_link_libraries(server PRIVATE warnings)

add_executable(client src/client/main.cpp)
target_link_libraries(client PRIVATE warnings)
