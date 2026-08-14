# GoldRush 2.0 C++ 选手 Makefile
# make                 -> 严格编译 player.so
# make check           -> 单元测试
# make final-check     -> clean 后完成提交前全量校验
# make clean           -> 清理所有本地产物

CXX      = g++
CXXFLAGS = -std=c++17 -O2 -march=native -fPIC -Wall -Wextra -Werror
TARGET   = player.so
SRC      = player.cpp
TEST_TARGET = tests/test_player
TEST_SRC = tests/test_player.cpp
TEST_CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Werror
FUZZ_TARGET = tests/fuzz_player
FUZZ_SRC = tests/fuzz_player.cpp
BENCHMARK_TARGET = tests/benchmark_player
BENCHMARK_SRC = tests/benchmark_player.cpp
SAN_FLAGS = -std=c++17 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
SAN_TEST_TARGET = tests/test_player_san
SAN_FUZZ_TARGET = tests/fuzz_player_san

all: $(TARGET)

strict-build: $(TARGET)

$(TARGET): $(SRC) game_api.h
	$(CXX) $(CXXFLAGS) -shared -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET) $(TEST_TARGET) $(FUZZ_TARGET) $(BENCHMARK_TARGET) \
		$(SAN_TEST_TARGET) $(SAN_FUZZ_TARGET)
	rm -rf $(SAN_TEST_TARGET).dSYM $(SAN_FUZZ_TARGET).dSYM

$(TEST_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(TEST_CXXFLAGS) -I. -o $(TEST_TARGET) $(TEST_SRC)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

$(FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(TEST_CXXFLAGS) -I. -o $(FUZZ_TARGET) $(FUZZ_SRC)

fuzz: $(FUZZ_TARGET)
	./$(FUZZ_TARGET)

$(BENCHMARK_TARGET): $(BENCHMARK_SRC) $(SRC) game_api.h
	$(CXX) $(TEST_CXXFLAGS) -I. -o $(BENCHMARK_TARGET) $(BENCHMARK_SRC)

benchmark: $(BENCHMARK_TARGET)
	./$(BENCHMARK_TARGET) 384 64

$(SAN_TEST_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_FLAGS) -Wall -Wextra -Werror -I. -o $(SAN_TEST_TARGET) \
		$(TEST_SRC)

$(SAN_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_FLAGS) -Wall -Wextra -Werror -I. -o $(SAN_FUZZ_TARGET) \
		$(FUZZ_SRC)

sanitize-test: $(SAN_TEST_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(SAN_TEST_TARGET)

sanitize-fuzz: $(SAN_FUZZ_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(SAN_FUZZ_TARGET)

sanitize: sanitize-test sanitize-fuzz

check: test

release-check: test benchmark fuzz

artifact-check: $(TARGET)
	@nm -g $(TARGET) | awk \
		'($$NF == "moveDecision" || $$NF == "_moveDecision") && \
		 $$(NF - 1) == "T" { found += 1 } END { exit found == 1 ? 0 : 1 }'
	@test "$$(wc -c < $(TARGET))" -lt 16777216
	@echo "artifact=$$(pwd)/$(TARGET) bytes=$$(wc -c < $(TARGET) | tr -d ' ') abi=moveDecision"

# Recursive invocations keep the sequence deterministic even under make -j:
# cleanup, strict shared library, release checks, full sanitizer, final ABI/size.
final-check:
	$(MAKE) clean
	$(MAKE) strict-build
	$(MAKE) release-check
	$(MAKE) sanitize
	$(MAKE) artifact-check

.PHONY: all strict-build clean test fuzz benchmark sanitize-test sanitize-fuzz \
	sanitize check release-check artifact-check final-check
