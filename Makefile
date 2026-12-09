CXX = g++
CXXFLAGS = -std=c++23 -Wall -Wextra -O2
TARGET = treenity
SRCS = main.cpp
TEST_TARGET = protocol-test
TEST_SRCS = test.cpp
GITINETTE ?= ./gitinette

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

$(TEST_TARGET): $(TEST_SRCS) types.cpp
	$(CXX) $(CXXFLAGS) $(TEST_SRCS) -o $(TEST_TARGET)

clean:
	rm -f $(TARGET) $(TEST_TARGET)

# Check commit messages and branch names against the project conventions (see COMMITS.md)
gitinette:
	$(GITINETTE) --evaluation

.PHONY: all clean test gitinette
