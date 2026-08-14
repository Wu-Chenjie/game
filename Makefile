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
FAST_CXXFLAGS = $(TEST_CXXFLAGS) -DGOLDRUSH_FAST_PLANNER=1
TURBO_CXXFLAGS = $(TEST_CXXFLAGS) -DGOLDRUSH_TURBO_PLANNER=1
FUZZ_TARGET = tests/fuzz_player
FUZZ_SRC = tests/fuzz_player.cpp
BENCHMARK_TARGET = tests/benchmark_player
BENCHMARK_SRC = tests/benchmark_player.cpp
SAN_FLAGS = -std=c++17 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
SAN_TEST_TARGET = tests/test_player_san
SAN_FUZZ_TARGET = tests/fuzz_player_san
FAST_TARGET = tests/test_player_fast
FAST_FUZZ_TARGET = tests/fuzz_player_fast
FAST_BENCHMARK_TARGET = tests/benchmark_player_fast
FAST_SAN_TEST_TARGET = tests/test_player_fast_san
FAST_SAN_FUZZ_TARGET = tests/fuzz_player_fast_san
FAST_TARGET_SO = player_fast.so
TURBO_TARGET = tests/test_player_turbo
TURBO_FUZZ_TARGET = tests/fuzz_player_turbo
TURBO_BENCHMARK_TARGET = tests/benchmark_player_turbo
TURBO_SAN_TEST_TARGET = tests/test_player_turbo_san
TURBO_SAN_FUZZ_TARGET = tests/fuzz_player_turbo_san
TURBO_TARGET_SO = player_turbo.so

all: $(TARGET)

strict-build: $(TARGET)

$(TARGET): $(SRC) game_api.h
	$(CXX) $(CXXFLAGS) -shared -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET) $(TEST_TARGET) $(FUZZ_TARGET) $(BENCHMARK_TARGET) \
		$(SAN_TEST_TARGET) $(SAN_FUZZ_TARGET) $(FAST_TARGET_SO) \
		$(FAST_TARGET) $(FAST_FUZZ_TARGET) $(FAST_BENCHMARK_TARGET) \
		$(FAST_SAN_TEST_TARGET) $(FAST_SAN_FUZZ_TARGET) $(TURBO_TARGET_SO) \
		$(TURBO_TARGET) $(TURBO_FUZZ_TARGET) $(TURBO_BENCHMARK_TARGET) \
		$(TURBO_SAN_TEST_TARGET) $(TURBO_SAN_FUZZ_TARGET)
	rm -rf $(SAN_TEST_TARGET).dSYM $(SAN_FUZZ_TARGET).dSYM \
		$(FAST_SAN_TEST_TARGET).dSYM $(FAST_SAN_FUZZ_TARGET).dSYM \
		$(TURBO_SAN_TEST_TARGET).dSYM $(TURBO_SAN_FUZZ_TARGET).dSYM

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

$(FAST_TARGET_SO): $(SRC) game_api.h
	$(CXX) $(CXXFLAGS) -DGOLDRUSH_FAST_PLANNER=1 -shared -o $(FAST_TARGET_SO) $(SRC)

fast-strict-build: $(FAST_TARGET_SO)

$(FAST_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(FAST_CXXFLAGS) -I. -o $(FAST_TARGET) $(TEST_SRC)

fast-test: $(FAST_TARGET)
	./$(FAST_TARGET)

$(FAST_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(FAST_CXXFLAGS) -I. -o $(FAST_FUZZ_TARGET) $(FUZZ_SRC)

fast-fuzz: $(FAST_FUZZ_TARGET)
	./$(FAST_FUZZ_TARGET)

$(FAST_BENCHMARK_TARGET): $(BENCHMARK_SRC) $(SRC) game_api.h
	$(CXX) $(FAST_CXXFLAGS) -I. -o $(FAST_BENCHMARK_TARGET) $(BENCHMARK_SRC)

fast-benchmark: $(FAST_BENCHMARK_TARGET)
	./$(FAST_BENCHMARK_TARGET) 384 64

$(FAST_SAN_TEST_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_FLAGS) -DGOLDRUSH_FAST_PLANNER=1 -Wall -Wextra -Werror \
		-I. -o $(FAST_SAN_TEST_TARGET) $(TEST_SRC)

$(FAST_SAN_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_FLAGS) -DGOLDRUSH_FAST_PLANNER=1 -Wall -Wextra -Werror \
		-I. -o $(FAST_SAN_FUZZ_TARGET) $(FUZZ_SRC)

fast-sanitize-test: $(FAST_SAN_TEST_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(FAST_SAN_TEST_TARGET)

fast-sanitize-fuzz: $(FAST_SAN_FUZZ_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(FAST_SAN_FUZZ_TARGET)

fast-sanitize: fast-sanitize-test fast-sanitize-fuzz

fast-release-check: fast-test fast-benchmark fast-fuzz

fast-artifact-check: $(FAST_TARGET_SO)
	@nm -g $(FAST_TARGET_SO) | awk \
		'($$NF == "moveDecision" || $$NF == "_moveDecision") && \
		 $$(NF - 1) == "T" { found += 1 } END { exit found == 1 ? 0 : 1 }'
	@test "$$(wc -c < $(FAST_TARGET_SO))" -lt 16777216
	@echo "artifact=$$(pwd)/$(FAST_TARGET_SO) bytes=$$(wc -c < $(FAST_TARGET_SO) | tr -d ' ') abi=moveDecision fast=1"

fast-final-check:
	$(MAKE) clean
	$(MAKE) fast-strict-build
	$(MAKE) fast-release-check
	$(MAKE) fast-sanitize
	$(MAKE) fast-artifact-check

$(TURBO_TARGET_SO): $(SRC) game_api.h
	$(CXX) $(CXXFLAGS) -DGOLDRUSH_TURBO_PLANNER=1 -shared -o $(TURBO_TARGET_SO) $(SRC)

turbo-strict-build: $(TURBO_TARGET_SO)

$(TURBO_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(TURBO_CXXFLAGS) -I. -o $(TURBO_TARGET) $(TEST_SRC)

turbo-test: $(TURBO_TARGET)
	./$(TURBO_TARGET)

$(TURBO_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(TURBO_CXXFLAGS) -I. -o $(TURBO_FUZZ_TARGET) $(FUZZ_SRC)

turbo-fuzz: $(TURBO_FUZZ_TARGET)
	./$(TURBO_FUZZ_TARGET)

$(TURBO_BENCHMARK_TARGET): $(BENCHMARK_SRC) $(SRC) game_api.h
	$(CXX) $(TURBO_CXXFLAGS) -I. -o $(TURBO_BENCHMARK_TARGET) $(BENCHMARK_SRC)

turbo-benchmark: $(TURBO_BENCHMARK_TARGET)
	./$(TURBO_BENCHMARK_TARGET) 384 64

$(TURBO_SAN_TEST_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_FLAGS) -DGOLDRUSH_TURBO_PLANNER=1 -Wall -Wextra -Werror \
		-I. -o $(TURBO_SAN_TEST_TARGET) $(TEST_SRC)

$(TURBO_SAN_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_FLAGS) -DGOLDRUSH_TURBO_PLANNER=1 -Wall -Wextra -Werror \
		-I. -o $(TURBO_SAN_FUZZ_TARGET) $(FUZZ_SRC)

turbo-sanitize-test: $(TURBO_SAN_TEST_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(TURBO_SAN_TEST_TARGET)

turbo-sanitize-fuzz: $(TURBO_SAN_FUZZ_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(TURBO_SAN_FUZZ_TARGET)

turbo-sanitize: turbo-sanitize-test turbo-sanitize-fuzz

turbo-release-check: turbo-test turbo-benchmark turbo-fuzz

turbo-artifact-check: $(TURBO_TARGET_SO)
	@nm -g $(TURBO_TARGET_SO) | awk \
		'($$NF == "moveDecision" || $$NF == "_moveDecision") && \
		 $$(NF - 1) == "T" { found += 1 } END { exit found == 1 ? 0 : 1 }'
	@test "$$(wc -c < $(TURBO_TARGET_SO))" -lt 16777216
	@echo "artifact=$$(pwd)/$(TURBO_TARGET_SO) bytes=$$(wc -c < $(TURBO_TARGET_SO) | tr -d ' ') abi=moveDecision turbo=1"

turbo-final-check:
	$(MAKE) clean
	$(MAKE) turbo-strict-build
	$(MAKE) turbo-release-check
	$(MAKE) turbo-sanitize
	$(MAKE) turbo-artifact-check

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
	sanitize check release-check artifact-check final-check fast-strict-build \
	fast-test fast-fuzz fast-benchmark fast-sanitize-test fast-sanitize-fuzz \
	fast-sanitize fast-release-check fast-artifact-check fast-final-check \
	turbo-strict-build turbo-test turbo-fuzz turbo-benchmark turbo-sanitize-test \
	turbo-sanitize-fuzz turbo-sanitize turbo-release-check turbo-artifact-check \
	turbo-final-check
