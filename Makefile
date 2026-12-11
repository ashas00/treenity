BUILD_DIR  := build
BUILD_TYPE := Debug
SANITIZERS := -fsanitize=address,undefined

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
    GCC_CXX ?= g++
    COMPILER_FLAGS = -DCMAKE_CXX_COMPILER=$(GCC_CXX)
endif

all: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR) --target server client
	cp $(BUILD_DIR)/server $(BUILD_DIR)/client .

# Sanitizer flags go to every target, the `std` module included: a module and its
# users must be compiled with the same flags.
$(BUILD_DIR)/build.ninja:
	cmake -S . -B $(BUILD_DIR) -G Ninja \
	    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	    -DCMAKE_CXX_FLAGS="$(SANITIZERS)" \
	    $(COMPILER_FLAGS)

test: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR) --target unit_tests
	ctest --test-dir $(BUILD_DIR) --output-on-failure --no-tests=error

clean:
	rm -rf $(BUILD_DIR) server client

re: clean
	$(MAKE) all

# Check commit messages and branch names against the project conventions (see COMMITS.md)
gitinette:
	./gitinette --evaluation

.PHONY: all test clean re gitinette
