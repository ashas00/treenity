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
make e2e    # builds, then runs ./server and ./client in end-to-end scenarios (tests/e2e/)
make demo   # builds, then walks the subject's example step by step: done, TODO or broken
make re     # full rebuild
make clean  # removes the build directory and the binaries
```

### Linux without GCC 16 or sudo (campus machines)

```sh
make toolchain   # once: GCC 16, CMake 4.4.3 and Ninja
make && make test
```

`make toolchain` installs the tools from conda-forge with micromamba, so it needs no sudo.
They go to `~/sgoinfre/treenity-toolchain` when `~/sgoinfre` exists (the campus home is
small), otherwise to `~/.treenity-toolchain`. Once installed, the Makefile puts them first
in `PATH` on its own; no shell setup is needed. Pass `TOOLCHAIN=<dir>` to both commands to
install it elsewhere, and remove the directory to uninstall it. If a build was configured
with other tools before, run `make clean` first.
