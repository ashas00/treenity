BUILD_DIR  := build
BUILD_TYPE := Debug
SANITIZERS := -fsanitize=address,undefined
# The subject (X.2) asks the Makefile to set the C++ standard in CXXFLAGS. CMake sets it too
# (CMAKE_CXX_STANDARD in CMakeLists.txt), because `import std` needs it: keep the two equal.
CXXFLAGS   := -std=c++23 $(SANITIZERS)

# Where `make toolchain` installs. The campus home is small, so ~/sgoinfre wins when it exists.
ifneq ($(wildcard $(HOME)/sgoinfre),)
    TOOLCHAIN ?= $(HOME)/sgoinfre/treenity-toolchain
else
    TOOLCHAIN ?= $(HOME)/.treenity-toolchain
endif

# The `import std` UUID in CMakeLists.txt belongs to this CMake version.
TOOLCHAIN_CMAKE := 4.4.3

# The compiler is picked from the OS, so the same commands work everywhere:
#   macOS -> Homebrew LLVM clang (Apple clang cannot `import std`)
#   Linux -> GCC 16 (GCC 15 crashes building the std module with UBSan)
ifeq ($(shell uname -s),Darwin)
    LLVM ?= $(shell brew --prefix llvm 2>/dev/null)
    ifeq ($(wildcard $(LLVM)/bin/clang++),)
        $(error Homebrew LLVM not found: run `brew install llvm` or pass LLVM=/path/to/llvm)
    endif
    # Homebrew clang does not find its own std module manifest or the macOS SDK,
    # and binaries must load the libc++ they were built against.
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(LLVM)/bin/clang++ \
        -DCMAKE_CXX_STDLIB_MODULES_JSON=$(LLVM)/lib/c++/libc++.modules.json \
        -DCMAKE_OSX_SYSROOT="$(shell xcrun --sdk macosx --show-sdk-path)" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$(LLVM)/lib/c++ -Wl,-rpath,$(LLVM)/lib/c++"
else
    # GCC 16, CMake and Ninja from `make toolchain`, for machines that lack them and give
    # no sudo (the campus). When installed, they come first in PATH, and binaries load
    # the libstdc++ they were built against instead of the older system one.
    ifneq ($(wildcard $(TOOLCHAIN)/env/bin/g++),)
        export PATH := $(TOOLCHAIN)/env/bin:$(PATH)
        COMPILER_FLAGS = -DCMAKE_EXE_LINKER_FLAGS="-Wl,-rpath,$(TOOLCHAIN)/env/lib"
    endif
    GCC_CXX ?= g++
    COMPILER_FLAGS += -DCMAKE_CXX_COMPILER=$(GCC_CXX)
endif

all: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR) --target server client
	cp $(BUILD_DIR)/server $(BUILD_DIR)/client .

# CXXFLAGS go to every target, the `std` module included: a module and its users must be
# compiled with the same flags.
$(BUILD_DIR)/build.ninja:
	cmake -S . -B $(BUILD_DIR) -G Ninja \
	    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	    -DCMAKE_CXX_FLAGS="$(CXXFLAGS)" \
	    $(COMPILER_FLAGS)

# Each test runs in its own process, so they run in parallel (-j: one per core).
# A test that touches files must work in its own temporary directory.
test: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR) --target unit_tests
	ctest --test-dir $(BUILD_DIR) -j --output-on-failure --no-tests=error

# Runs ./server and ./client the way the evaluator does and checks stdout, exit codes and the
# files left in /tmp (tests/e2e/README.md).
e2e: all
	tests/e2e/run.sh

# Walks the subject's example (VIII.3) and shows each step as done, TODO or broken; never fails.
demo: all
	scripts/demo.sh

clean:
	rm -rf $(BUILD_DIR) server client

re: clean
	$(MAKE) all

# Linux only: installs GCC 16, CMake and Ninja from conda-forge into $(TOOLCHAIN) with
# micromamba (conda as a single binary), so no sudo is needed.
toolchain:
	mkdir -p $(TOOLCHAIN)
	curl -fsSL https://micro.mamba.pm/api/micromamba/linux-64/latest | tar -xj -C $(TOOLCHAIN) bin/micromamba
	$(TOOLCHAIN)/bin/micromamba create --yes --root-prefix $(TOOLCHAIN) --prefix $(TOOLCHAIN)/env \
	    --channel conda-forge gxx=16 cmake=$(TOOLCHAIN_CMAKE) ninja

# Check commit messages and branch names against the project conventions (see COMMITS.md)
gitinette:
	./gitinette --evaluation

.PHONY: all test e2e demo clean re toolchain gitinette
