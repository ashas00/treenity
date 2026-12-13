# 0003: C++23 modules with `import std`

- Status: accepted
- Date: 2026-12 (recorded 2026-12-13)
- Deciders: Anton, Sasha

## Context

The subject requires C++17 or later, gtest, and a Makefile with `all`, `clean`, `re`, `test`.

## Decision

C++23 with named modules (`.cppm`) and `import std`, built by CMake + Ninja behind the required Makefile,
with ASan and UBSan in Debug. Errors are returned as `std::expected` instead of exceptions.

## Consequences

- Needs GCC 16 on Linux (GCC 15 crashes building the std module with UBSan), Homebrew LLVM on macOS,
  and CMake 4.4.x, whose `import std` UUID is pinned in `CMakeLists.txt`. `make toolchain` installs them on campus.
- Every new module must be added to the `protocol` (or a new) library in `CMakeLists.txt`, and its tests to a test target.
- Upgrading CMake means updating the UUID in `CMakeLists.txt` and `TOOLCHAIN_CMAKE` in the Makefile
  (see the comment in `CMakeLists.txt`).
