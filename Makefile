BUILD_DIR  := build
BUILD_TYPE := Debug
SANITIZERS := -fsanitize=address,undefined
IMAGE      := treenity-dev
HOST_UID   := $(shell id -u)
HOST_GID   := $(shell id -g)

CMAKE_4_4_OR_NEWER := $(shell cmake --version 2>/dev/null | \
	awk '/^cmake version / { split($$3, v, "."); if (v[1] > 4 || (v[1] == 4 && v[2] >= 4)) print 1; exit }')

ifeq ($(CMAKE_4_4_OR_NEWER),1)
all: host-all
test: host-test
else
all:
	@echo "CMake 4.4+ is unavailable; using the project Docker toolchain."
	@$(MAKE) docker-all

test:
	@echo "CMake 4.4+ is unavailable; using the project Docker toolchain."
	@$(MAKE) docker-test
endif

host-all: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR) --target server client
	cp $(BUILD_DIR)/server $(BUILD_DIR)/client .

# Sanitizer flags go to every target, the `std` module included: a module and its
# users must be compiled with the same flags.
$(BUILD_DIR)/build.ninja:
	cmake -S . -B $(BUILD_DIR) -G Ninja \
	    -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	    -DCMAKE_CXX_FLAGS="$(SANITIZERS)"

host-test: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR) --target unit_tests
	ctest --test-dir $(BUILD_DIR) --output-on-failure --no-tests=error

clean:
	rm -rf $(BUILD_DIR) server client

re: clean
	$(MAKE) all

# Run any target inside the toolchain image, e.g. `make docker-all`, `make docker-test`.
# SYS_PTRACE lets LeakSanitizer (part of ASan) work inside the container.
docker-%:
	docker build -q -t $(IMAGE) . > /dev/null
	docker run --rm --cap-add=SYS_PTRACE \
	    -e HOST_UID=$(HOST_UID) -e HOST_GID=$(HOST_GID) \
	    -v "$(CURDIR):$(CURDIR)" -w "$(CURDIR)" $(IMAGE) \
	    sh -c 'trap '"'"'status=$$?; \
	        if [ "$$(stat -c %u .)" != "$$(id -u)" ]; then \
	            for path in build server client; do \
	                if [ -e "$$path" ]; then \
	                    chown -R "$$HOST_UID:$$HOST_GID" "$$path" || status=$$?; \
	                fi; \
	            done; \
	        fi; \
	        exit $$status'"'"' EXIT; \
	        make "$$1"' -- $*

# Check commit messages and branch names against the project conventions (see COMMITS.md)
gitinette:
	./gitinette --evaluation

.PHONY: all test host-all host-test clean re gitinette
