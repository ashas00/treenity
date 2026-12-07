CXX = g++
CXXFLAGS = -std=c++23 -Wall -Wextra -O2
TARGET = treenity
SRCS = main.cpp
GITINETTE ?= ./gitinette

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

clean:
	rm -f $(TARGET)

# Check commit messages and branch names against the project conventions (see COMMITS.md)
gitinette:
	$(GITINETTE) --evaluation

.PHONY: all clean gitinette
