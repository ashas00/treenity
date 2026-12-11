# TREENITY

## Build and test

Requirements: Make, Ninja, CMake 4.4+ and a compiler with C++23 modules and `import std`:

- macOS: Xcode Command Line Tools and Homebrew LLVM (`brew install llvm cmake ninja`).
  Apple clang cannot `import std`.
- Linux: GCC 16, as in CI (GCC 15 crashes building the std module with UBSan).

The Makefile picks the compiler from the OS, so the same commands work on both:

```sh
make        # builds ./server and ./client (Debug, ASan + UBSan)
make test   # builds and runs the unit tests
make re     # full rebuild
make clean  # removes the build directory and the binaries
```
