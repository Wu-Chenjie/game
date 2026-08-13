# GoldRush 2.0 C++ 选手 Makefile
# make        -> 编译出 player.so
# make clean  -> 清理产物

CXX      = g++
CXXFLAGS = -std=c++17 -O2 -march=native -fPIC -Wall
TARGET   = player.so
SRC      = player.cpp
TEST_TARGET = tests/test_player
TEST_SRC = tests/test_player.cpp
TEST_CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Werror

all: $(TARGET)

$(TARGET): $(SRC) game_api.h
	$(CXX) $(CXXFLAGS) -shared -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET) $(TEST_TARGET)

$(TEST_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(TEST_CXXFLAGS) -I. -o $(TEST_TARGET) $(TEST_SRC)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

check: test

.PHONY: all clean test check
