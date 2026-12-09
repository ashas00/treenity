BUILD_DIR  := build
BUILD_TYPE := Debug
SANITIZERS := -fsanitize=address,undefined
IMAGE      := treenity-dev

all: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR) --target server client
	cp $(BUILD_DIR)/server $(BUILD_DIR)/client .

# Sanitizer flags go to every target, the `std` module included: a module and its
# users must be compiled with the same flags.
$(BUILD_DIR)/build.ninja:
	cmake -S . -B $(BUILD_DIR) -G Ninja \
	    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	    -DCMAKE_CXX_FLAGS="$(SANITIZERS)"

test: test.cpp types.cpp
	g++ -std=c++23 -Wall -Wextra test.cpp -o protocol-test
	./protocol-test

clean:
	rm -rf $(BUILD_DIR) server client protocol-test

re: clean
	$(MAKE) all

# Run any target inside the toolchain image, e.g. `make docker-all`, `make docker-test`.
# SYS_PTRACE lets LeakSanitizer (part of ASan) work inside the container.
docker-%:
	docker build -q -t $(IMAGE) . > /dev/null
	docker run --rm --cap-add=SYS_PTRACE -u "$$(id -u):$$(id -g)" \
	    -v "$(CURDIR):/src" -w /src $(IMAGE) make $*

# Check commit messages and branch names against the project conventions (see COMMITS.md)
gitinette:
	./gitinette --evaluation

.PHONY: all test clean re gitinette
