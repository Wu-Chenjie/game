# GoldRush 2.0 C++ 选手 Makefile
# make                 -> 严格编译 player.so
# make check           -> 单元测试
# make final-check     -> clean 后完成提交前全量校验
# make clean           -> 清理所有本地产物

CXX      = g++
CXXFLAGS = -std=c++17 -O2 -march=native -fPIC -Wall -Wextra -Werror
DEFAULT_DEFINES = -DGOLDRUSH_TURBO_PLANNER=1 -DGOLDRUSH_FAST_PLANNER=0
LEGACY_DEFINES = -DGOLDRUSH_TURBO_PLANNER=0 -DGOLDRUSH_FAST_PLANNER=0
FAST_DEFINES = -DGOLDRUSH_TURBO_PLANNER=0 -DGOLDRUSH_FAST_PLANNER=1
TURBO_DEFINES = -DGOLDRUSH_TURBO_PLANNER=1 -DGOLDRUSH_FAST_PLANNER=0
TARGET   = player.so
SRC      = player.cpp
TEST_TARGET = tests/test_player
TEST_SRC = tests/test_player.cpp
TEST_BASE_CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Werror
TEST_CXXFLAGS = $(TEST_BASE_CXXFLAGS) $(DEFAULT_DEFINES)
LEGACY_CXXFLAGS = $(TEST_BASE_CXXFLAGS) $(LEGACY_DEFINES)
FAST_CXXFLAGS = $(TEST_BASE_CXXFLAGS) $(FAST_DEFINES)
TURBO_CXXFLAGS = $(TEST_BASE_CXXFLAGS) $(TURBO_DEFINES)
FUZZ_TARGET = tests/fuzz_player
FUZZ_SRC = tests/fuzz_player.cpp
BENCHMARK_TARGET = tests/benchmark_player
BENCHMARK_SRC = tests/benchmark_player.cpp
SAN_FLAGS = -std=c++17 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
SAN_DEFAULT_FLAGS = $(SAN_FLAGS) $(DEFAULT_DEFINES)
SAN_LEGACY_FLAGS = $(SAN_FLAGS) $(LEGACY_DEFINES)
SAN_FAST_FLAGS = $(SAN_FLAGS) $(FAST_DEFINES)
SAN_TURBO_FLAGS = $(SAN_FLAGS) $(TURBO_DEFINES)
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
LEGACY_TARGET = tests/test_player_legacy
LEGACY_FUZZ_TARGET = tests/fuzz_player_legacy
LEGACY_BENCHMARK_TARGET = tests/benchmark_player_legacy
LEGACY_SAN_TEST_TARGET = tests/test_player_legacy_san
LEGACY_SAN_FUZZ_TARGET = tests/fuzz_player_legacy_san
LEGACY_TARGET_SO = player_legacy.so

all: $(TARGET)

strict-build: $(TARGET)

$(TARGET): $(SRC) game_api.h
	$(CXX) $(CXXFLAGS) $(DEFAULT_DEFINES) -shared -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET) $(TEST_TARGET) $(FUZZ_TARGET) $(BENCHMARK_TARGET) \
		$(SAN_TEST_TARGET) $(SAN_FUZZ_TARGET) $(FAST_TARGET_SO) \
		$(FAST_TARGET) $(FAST_FUZZ_TARGET) $(FAST_BENCHMARK_TARGET) \
		$(FAST_SAN_TEST_TARGET) $(FAST_SAN_FUZZ_TARGET) $(TURBO_TARGET_SO) \
		$(TURBO_TARGET) $(TURBO_FUZZ_TARGET) $(TURBO_BENCHMARK_TARGET) \
		$(TURBO_SAN_TEST_TARGET) $(TURBO_SAN_FUZZ_TARGET) \
		$(LEGACY_TARGET_SO) $(LEGACY_TARGET) $(LEGACY_FUZZ_TARGET) \
		$(LEGACY_BENCHMARK_TARGET) $(LEGACY_SAN_TEST_TARGET) \
		$(LEGACY_SAN_FUZZ_TARGET)
	rm -rf $(SAN_TEST_TARGET).dSYM $(SAN_FUZZ_TARGET).dSYM \
		$(FAST_SAN_TEST_TARGET).dSYM $(FAST_SAN_FUZZ_TARGET).dSYM \
		$(TURBO_SAN_TEST_TARGET).dSYM $(TURBO_SAN_FUZZ_TARGET).dSYM \
		$(LEGACY_SAN_TEST_TARGET).dSYM $(LEGACY_SAN_FUZZ_TARGET).dSYM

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
	$(CXX) $(SAN_DEFAULT_FLAGS) -Wall -Wextra -Werror -I. -o $(SAN_TEST_TARGET) \
		$(TEST_SRC)

$(SAN_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_DEFAULT_FLAGS) -Wall -Wextra -Werror -I. -o $(SAN_FUZZ_TARGET) \
		$(FUZZ_SRC)

sanitize-test: $(SAN_TEST_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(SAN_TEST_TARGET)

sanitize-fuzz: $(SAN_FUZZ_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(SAN_FUZZ_TARGET)

sanitize: sanitize-test sanitize-fuzz

$(FAST_TARGET_SO): $(SRC) game_api.h
	$(CXX) $(CXXFLAGS) $(FAST_DEFINES) -shared -o $(FAST_TARGET_SO) $(SRC)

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
	$(CXX) $(SAN_FAST_FLAGS) -Wall -Wextra -Werror \
		-I. -o $(FAST_SAN_TEST_TARGET) $(TEST_SRC)

$(FAST_SAN_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_FAST_FLAGS) -Wall -Wextra -Werror \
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
	$(CXX) $(CXXFLAGS) $(TURBO_DEFINES) -shared -o $(TURBO_TARGET_SO) $(SRC)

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
	$(CXX) $(SAN_TURBO_FLAGS) -Wall -Wextra -Werror \
		-I. -o $(TURBO_SAN_TEST_TARGET) $(TEST_SRC)

$(TURBO_SAN_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_TURBO_FLAGS) -Wall -Wextra -Werror \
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

$(LEGACY_TARGET_SO): $(SRC) game_api.h
	$(CXX) $(CXXFLAGS) $(LEGACY_DEFINES) -shared -o $(LEGACY_TARGET_SO) $(SRC)

legacy-strict-build: $(LEGACY_TARGET_SO)

$(LEGACY_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(LEGACY_CXXFLAGS) -I. -o $(LEGACY_TARGET) $(TEST_SRC)

legacy-test: $(LEGACY_TARGET)
	./$(LEGACY_TARGET)

$(LEGACY_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(LEGACY_CXXFLAGS) -I. -o $(LEGACY_FUZZ_TARGET) $(FUZZ_SRC)

legacy-fuzz: $(LEGACY_FUZZ_TARGET)
	./$(LEGACY_FUZZ_TARGET)

$(LEGACY_BENCHMARK_TARGET): $(BENCHMARK_SRC) $(SRC) game_api.h
	$(CXX) $(LEGACY_CXXFLAGS) -I. -o $(LEGACY_BENCHMARK_TARGET) $(BENCHMARK_SRC)

legacy-benchmark: $(LEGACY_BENCHMARK_TARGET)
	./$(LEGACY_BENCHMARK_TARGET) 384 64

$(LEGACY_SAN_TEST_TARGET): $(TEST_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_LEGACY_FLAGS) -Wall -Wextra -Werror -I. -o \
		$(LEGACY_SAN_TEST_TARGET) $(TEST_SRC)

$(LEGACY_SAN_FUZZ_TARGET): $(FUZZ_SRC) $(SRC) game_api.h
	$(CXX) $(SAN_LEGACY_FLAGS) -Wall -Wextra -Werror -I. -o \
		$(LEGACY_SAN_FUZZ_TARGET) $(FUZZ_SRC)

legacy-sanitize-test: $(LEGACY_SAN_TEST_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(LEGACY_SAN_TEST_TARGET)

legacy-sanitize-fuzz: $(LEGACY_SAN_FUZZ_TARGET)
	ASAN_OPTIONS=detect_leaks=0 ./$(LEGACY_SAN_FUZZ_TARGET)

legacy-sanitize: legacy-sanitize-test legacy-sanitize-fuzz

legacy-release-check: legacy-test legacy-benchmark legacy-fuzz

legacy-artifact-check: $(LEGACY_TARGET_SO)
	@nm -g $(LEGACY_TARGET_SO) | awk \
		'($$NF == "moveDecision" || $$NF == "_moveDecision") && \
		 $$(NF - 1) == "T" { found += 1 } END { exit found == 1 ? 0 : 1 }'
	@test "$$(wc -c < $(LEGACY_TARGET_SO))" -lt 16777216
	@echo "artifact=$$(pwd)/$(LEGACY_TARGET_SO) bytes=$$(wc -c < $(LEGACY_TARGET_SO) | tr -d ' ') abi=moveDecision turbo=0 fast=0"

legacy-final-check:
	$(MAKE) clean
	$(MAKE) legacy-strict-build
	$(MAKE) legacy-release-check
	$(MAKE) legacy-sanitize
	$(MAKE) legacy-artifact-check

check: test

release-check: test benchmark fuzz

artifact-check: $(TARGET)
	@nm -g $(TARGET) | awk \
		'($$NF == "moveDecision" || $$NF == "_moveDecision") && \
		 $$(NF - 1) == "T" { found += 1 } END { exit found == 1 ? 0 : 1 }'
	@test "$$(wc -c < $(TARGET))" -lt 16777216
	@echo "artifact=$$(pwd)/$(TARGET) bytes=$$(wc -c < $(TARGET) | tr -d ' ') abi=moveDecision turbo=1 fast=0"

default-turbo-equivalence: $(TARGET)
	@set -eu; \
	tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/goldrush-default.XXXXXX"); \
	trap 'rm -rf "$$tmp"' EXIT; \
	$(CXX) $(CXXFLAGS) -shared -o "$$tmp/source-default.so" $(SRC); \
	$(CXX) $(CXXFLAGS) $(TURBO_DEFINES) -shared -o "$$tmp/explicit-turbo.so" $(SRC); \
	$(CXX) $(TEST_BASE_CXXFLAGS) -I. -o "$$tmp/source-fuzz" $(FUZZ_SRC); \
	$(CXX) $(TURBO_CXXFLAGS) -I. -o "$$tmp/explicit-turbo-fuzz" $(FUZZ_SRC); \
	source_output=$$("$$tmp/source-fuzz" 2>/dev/null | tail -1); \
	turbo_output=$$("$$tmp/explicit-turbo-fuzz" 2>/dev/null | tail -1); \
	test "$$source_output" = "$$turbo_output"; \
	echo "default-turbo-output=$$source_output"; \
	if command -v sha256sum >/dev/null 2>&1; then \
		sha256sum $(TARGET) | sed 's/^/default-player-sha256 /'; \
	else \
		shasum -a 256 $(TARGET) | sed 's/^/default-player-sha256 /'; \
	fi

macro-check:
	@set -eu; \
	tmp=$$(mktemp -d "$${TMPDIR:-/tmp}/goldrush-macros.XXXXXX"); \
	trap 'rm -rf "$$tmp"' EXIT; \
	$(CXX) $(CXXFLAGS) -I. -c $(SRC) -o "$$tmp/default.o"; \
	$(CXX) $(CXXFLAGS) $(TURBO_DEFINES) -I. -c $(SRC) -o "$$tmp/turbo.o"; \
	$(CXX) $(CXXFLAGS) $(LEGACY_DEFINES) -I. -c $(SRC) -o "$$tmp/legacy.o"; \
	$(CXX) $(CXXFLAGS) $(FAST_DEFINES) -I. -c $(SRC) -o "$$tmp/fast.o"; \
	if $(CXX) $(CXXFLAGS) -DGOLDRUSH_FAST_PLANNER=1 -DGOLDRUSH_TURBO_PLANNER=1 \
		-I. -c $(SRC) -o "$$tmp/conflict.o" >/dev/null 2>&1; then \
		echo "macro conflict unexpectedly compiled" >&2; exit 1; \
	fi; \
	if $(CXX) $(CXXFLAGS) -DGOLDRUSH_TURBO_PLANNER=2 \
		-I. -c $(SRC) -o "$$tmp/turbo-invalid.o" >/dev/null 2>&1; then \
		echo "invalid Turbo macro unexpectedly compiled" >&2; exit 1; \
	fi; \
	if $(CXX) $(CXXFLAGS) -DGOLDRUSH_FAST_PLANNER=-1 \
		-I. -c $(SRC) -o "$$tmp/fast-invalid.o" >/dev/null 2>&1; then \
		echo "invalid Fast macro unexpectedly compiled" >&2; exit 1; \
	fi; \
	echo "macro-matrix=default,turbo,legacy,fast:pass; conflict,invalid:fail"

# Recursive invocations keep the sequence deterministic even under make -j:
# cleanup, strict shared library, release checks, full sanitizer, final ABI/size.
final-check:
	$(MAKE) clean
	$(MAKE) strict-build
	$(MAKE) release-check
	$(MAKE) sanitize
	$(MAKE) artifact-check
	$(MAKE) default-turbo-equivalence
	$(MAKE) macro-check

.PHONY: all strict-build clean test fuzz benchmark sanitize-test sanitize-fuzz \
	sanitize check release-check artifact-check final-check fast-strict-build \
	fast-test fast-fuzz fast-benchmark fast-sanitize-test fast-sanitize-fuzz \
	fast-sanitize fast-release-check fast-artifact-check fast-final-check \
	turbo-strict-build turbo-test turbo-fuzz turbo-benchmark turbo-sanitize-test \
	turbo-sanitize-fuzz turbo-sanitize turbo-release-check turbo-artifact-check \
	turbo-final-check legacy-strict-build legacy-test legacy-fuzz legacy-benchmark \
	legacy-sanitize-test legacy-sanitize-fuzz legacy-sanitize legacy-release-check \
	legacy-artifact-check legacy-final-check default-turbo-equivalence macro-check
