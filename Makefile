CXX = g++
CXXFLAGS = -std=c++23 -Wall -Wextra -O2
TARGET = treenity
SRCS = main.cpp

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all clean
