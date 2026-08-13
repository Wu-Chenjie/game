// player.cpp — GoldRush 2.0 确定性核心联合规划器
//
// 每轮枚举 5^6 个动作序列、7 个分割点和 2 种己方执行顺序。
// 当前回合规则仍按可见信息精确模拟；跨回合静态/动态记忆、快照热度和
// 探索评分在联合搜索的终态上提供确定性 tie-break。敌方预测和视野购买
// 不在本层实现。
//
// 编译: make -> 生成 player.so
#include <cstring>

#include "game_api.h"

namespace {

constexpr int ACTION_COUNT = 5;
constexpr int ACTION_SPACE = 15625;  // 5^6
constexpr int DR[5] = {-1, 1, 0, 0, 0};
constexpr int DC[5] = {0, 0, -1, 1, 0};
constexpr int TERRAIN_UNKNOWN = -5;
constexpr int TERRAIN_WALL = -1;
constexpr int TERRAIN_FREE = 0;
constexpr int BOMB_UNKNOWN = -1;
constexpr int BOMB_ABSENT = 0;
constexpr int BOMB_PRESENT = 1;
constexpr int VIEW_RADIUS = 2;
constexpr int REGION_CENTER = 0;
constexpr int REGION_TOP = 1;
constexpr int REGION_LEFT = 2;
constexpr int REGION_BOTTOM = 3;
constexpr int REGION_RIGHT = 4;
constexpr int MAX_HEAT = 4000;

struct RegionMemory {
    int last_round;
    int generated;
    int collected;
    int remaining;
    int occupants;
    int heat;
};

struct PersistentState {
    bool initialized;
    int last_round;
    int last_snapshot_begin;
    int last_snapshot_end;
    Position last_units[2];
    long long last_gold[2];
    int terrain[GRID_SIZE][GRID_SIZE];
    int terrain_last_seen[GRID_SIZE][GRID_SIZE];
    int gold[GRID_SIZE][GRID_SIZE];
    int gold_last_seen[GRID_SIZE][GRID_SIZE];
    int bomb_state[GRID_SIZE][GRID_SIZE];
    int bomb_last_seen[GRID_SIZE][GRID_SIZE];
    int npc_count[GRID_SIZE][GRID_SIZE];
    int npc_last_seen[GRID_SIZE][GRID_SIZE];
    bool enemy_present[GRID_SIZE][GRID_SIZE];
    int enemy_last_seen[GRID_SIZE][GRID_SIZE];
    RegionMemory regions[REGION_COUNT];
};

PersistentState g_state{};

struct Model {
    bool valid;
    int round;
    Position starts[2];
    long long starting_gold[2];
    int terrain[GRID_SIZE][GRID_SIZE];
    int terrain_last_seen[GRID_SIZE][GRID_SIZE];
    bool current_visible[GRID_SIZE][GRID_SIZE];
    int dynamic_tiles[GRID_SIZE][GRID_SIZE];
    int npc_count[GRID_SIZE][GRID_SIZE];
    bool enemy_block[GRID_SIZE][GRID_SIZE];
    int remembered_gold[GRID_SIZE][GRID_SIZE];
    int remembered_gold_last_seen[GRID_SIZE][GRID_SIZE];
    int remembered_bomb_state[GRID_SIZE][GRID_SIZE];
    int remembered_bomb_last_seen[GRID_SIZE][GRID_SIZE];
    int remembered_npc_count[GRID_SIZE][GRID_SIZE];
    int remembered_npc_last_seen[GRID_SIZE][GRID_SIZE];
    bool remembered_enemy[GRID_SIZE][GRID_SIZE];
    int remembered_enemy_last_seen[GRID_SIZE][GRID_SIZE];
    int unknown_view_count[GRID_SIZE][GRID_SIZE];
    long long stale_gold_hint[GRID_SIZE][GRID_SIZE];
    long long hazard_hint[GRID_SIZE][GRID_SIZE];
    long long region_guidance[GRID_SIZE][GRID_SIZE];
    int central_distance[GRID_SIZE][GRID_SIZE];
    unsigned char view_overlap[GRID_SIZE][GRID_SIZE][GRID_SIZE][GRID_SIZE];
    unsigned char unknown_view_overlap[GRID_SIZE][GRID_SIZE][GRID_SIZE]
                                    [GRID_SIZE];
    int miner_actor;
    int explorer_actor;
    RegionMemory regions[REGION_COUNT];
};

struct Simulation {
    Position positions[2];
    long long gold[2];
    int dynamic_tiles[GRID_SIZE][GRID_SIZE];
    int changed_count;
    int changed_rows[S];
    int changed_cols[S];
    int unknown_chain[2];
};

struct SimulationStats {
    long long collected;
    long long bomb_loss;
    long long trample_loss;
    long long unknown_path_penalty;
    long long stale_hazard_penalty;
    int moved_steps;
};

struct Candidate {
    int actions[S];
    int k;
    int order;
    long long final_gold;
    long long collected;
    long long total_loss;
    long long future_value;
    long long strategy_value;
    int moved_steps;
};

bool in_bounds(const int row, const int col) {
    return row >= 0 && row < GRID_SIZE && col >= 0 && col < GRID_SIZE;
}

bool same_position(const Position& lhs, const Position& rhs) {
    return lhs.row == rhs.row && lhs.col == rhs.col;
}

long long ceil_fraction(const long long value, const int numerator,
                        const int denominator) {
    if (value <= 0) {
        return 0;
    }
    return (value * numerator + denominator - 1) / denominator;
}

long long pickup_amount(const int amount) {
    return ceil_fraction(static_cast<long long>(amount), 13, 20);
}

long long bomb_loss(const long long held_gold) {
    return ceil_fraction(held_gold, 1, 10);
}

long long trample_loss(const long long held_gold) {
    return ceil_fraction(held_gold, 1, 20);
}

int clamp_int(const int value, const int low, const int high) {
    return value < low ? low : (value > high ? high : value);
}

long long clamp_long_long(const long long value, const long long low,
                          const long long high) {
    return value < low ? low : (value > high ? high : value);
}

int absolute_difference(const int lhs, const int rhs) {
    return lhs > rhs ? lhs - rhs : rhs - lhs;
}

int region_for_position(const Position& position) {
    if (!in_bounds(position.row, position.col)) {
        return -1;
    }
    if (position.row >= 4 && position.row <= 12 && position.col >= 4 &&
        position.col <= 12) {
        return REGION_CENTER;
    }
    if (position.row >= 0 && position.row <= 3 && position.col >= 0 &&
        position.col <= 12) {
        return REGION_TOP;
    }
    if (position.row >= 4 && position.row <= 16 && position.col >= 0 &&
        position.col <= 3) {
        return REGION_LEFT;
    }
    if (position.row >= 13 && position.row <= 16 && position.col >= 4 &&
        position.col <= 16) {
        return REGION_BOTTOM;
    }
    if (position.row >= 0 && position.row <= 12 && position.col >= 13 &&
        position.col <= 16) {
        return REGION_RIGHT;
    }
    return -1;
}

[[maybe_unused]] bool in_view_square(const Position& origin, const int row,
                                     const int col) {
    return absolute_difference(origin.row, row) <= VIEW_RADIUS &&
           absolute_difference(origin.col, col) <= VIEW_RADIUS;
}

int view_low(const int coordinate) {
    return coordinate > VIEW_RADIUS ? coordinate - VIEW_RADIUS : 0;
}

int view_high(const int coordinate) {
    const int high = coordinate + VIEW_RADIUS;
    return high < GRID_SIZE ? high : GRID_SIZE - 1;
}

int distance_to_region(const Position& position, const int region) {
    if (!in_bounds(position.row, position.col)) {
        return GRID_SIZE * 2;
    }
    int best = GRID_SIZE * 2;
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const Position candidate{row, col};
            if (region_for_position(candidate) != region) {
                continue;
            }
            const int distance = absolute_difference(position.row, row) +
                                 absolute_difference(position.col, col);
            if (distance < best) {
                best = distance;
            }
        }
    }
    return best;
}

int memory_age(const int current_round, const int last_seen) {
    if (last_seen < 0 || current_round < last_seen) {
        return GRID_SIZE * GRID_SIZE;
    }
    return current_round - last_seen;
}

int stale_confidence(const int age) {
    if (age <= 0) {
        return 100;
    }
    if (age >= 20) {
        return 4;
    }
    const int confidence = 90 - age * 4;
    return confidence < 4 ? 4 : confidence;
}

int snapshot_heat(const RegionStat& stat) {
    const long long generated =
        clamp_long_long(static_cast<long long>(stat.gold_generated), 0, 500);
    const long long collected =
        clamp_long_long(static_cast<long long>(stat.gold_collected), 0, 500);
    const long long remaining =
        clamp_long_long(static_cast<long long>(stat.gold_remaining), 0, 500);
    const long long occupants =
        clamp_long_long(static_cast<long long>(stat.occupants), 0, 20);
    const long long value = remaining * 8 + generated * 2 - collected * 2 -
                            occupants * 60;
    return clamp_int(static_cast<int>(value), -MAX_HEAT, MAX_HEAT);
}

void reset_persistent_state(PersistentState& state) {
    std::memset(&state, 0, sizeof(state));
    state.initialized = false;
    state.last_round = -1;
    state.last_snapshot_begin = -1;
    state.last_snapshot_end = -1;
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            state.terrain[row][col] = TERRAIN_UNKNOWN;
            state.terrain_last_seen[row][col] = -1;
            state.gold_last_seen[row][col] = -1;
            state.bomb_state[row][col] = BOMB_UNKNOWN;
            state.bomb_last_seen[row][col] = -1;
            state.npc_last_seen[row][col] = -1;
            state.enemy_last_seen[row][col] = -1;
        }
    }
    for (int index = 0; index < REGION_COUNT; ++index) {
        state.regions[index].last_round = -1;
    }
}

bool looks_like_new_game(const GameInput* input,
                         const PersistentState& state) {
    if (!state.initialized || input == nullptr) {
        return false;
    }
    if (input->round == 0 || input->round < state.last_round) {
        return true;
    }
    const int displacement0 =
        absolute_difference(input->my_units[0].row, state.last_units[0].row) +
        absolute_difference(input->my_units[0].col, state.last_units[0].col);
    const int displacement1 =
        absolute_difference(input->my_units[1].row, state.last_units[1].row) +
        absolute_difference(input->my_units[1].col, state.last_units[1].col);
    if (displacement0 > S || displacement1 > S) {
        return true;
    }
    // A fresh snapshot window is a useful secondary reset signal when a host
    // reuses a round counter across matches.  It does not fire on ordinary
    // rounds because snapshot windows are monotonic within a match.
    return input->snapshot_valid != 0 && input->snapshot.window_begin == 0 &&
           state.last_snapshot_begin > 0;
}

void observe_snapshot(const GameInput& input, PersistentState& state,
                      const int round) {
    if (input.snapshot_valid == 0) {
        return;
    }
    for (int index = 0; index < REGION_COUNT; ++index) {
        int region_index = input.snapshot.regions[index].id - 1;
        if (region_index < 0 || region_index >= REGION_COUNT) {
            region_index = index;
        }
        const RegionStat& stat = input.snapshot.regions[index];
        RegionMemory& memory = state.regions[region_index];
        memory.last_round = round;
        memory.generated = clamp_int(stat.gold_generated, 0, 500);
        memory.collected = clamp_int(stat.gold_collected, 0, 500);
        memory.remaining = clamp_int(stat.gold_remaining, 0, 500);
        memory.occupants = clamp_int(stat.occupants, 0, 20);
        memory.heat = snapshot_heat(stat);
    }
    state.last_snapshot_begin = input.snapshot.window_begin;
    state.last_snapshot_end = input.snapshot.window_end;
}

void mark_seen_free(PersistentState& state, const int row, const int col,
                    const int round) {
    if (!in_bounds(row, col)) {
        return;
    }
    if (state.terrain[row][col] != TERRAIN_WALL) {
        state.terrain[row][col] = TERRAIN_FREE;
        state.terrain_last_seen[row][col] = round;
    }
}

void observe_input(const GameInput* input) {
    if (input == nullptr) {
        return;
    }
    if (!g_state.initialized || looks_like_new_game(input, g_state)) {
        reset_persistent_state(g_state);
    }

    const int round = input->round < 0 ? 0 : input->round;
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const int cell = input->grid[row][col];
            if (cell == TERRAIN_UNKNOWN) {
                continue;
            }
            const bool was_wall = g_state.terrain[row][col] == TERRAIN_WALL;
            if (cell == TERRAIN_WALL) {
                g_state.terrain[row][col] = TERRAIN_WALL;
                g_state.terrain_last_seen[row][col] = round;
            } else if (!was_wall) {
                g_state.terrain[row][col] = TERRAIN_FREE;
                g_state.terrain_last_seen[row][col] = round;
            }
            g_state.gold[row][col] = cell > 0 ? cell : 0;
            g_state.gold_last_seen[row][col] = round;
            g_state.bomb_state[row][col] =
                cell == -3 ? BOMB_PRESENT : BOMB_ABSENT;
            g_state.bomb_last_seen[row][col] = round;
            g_state.npc_count[row][col] = 0;
            g_state.npc_last_seen[row][col] = round;
            g_state.enemy_present[row][col] = false;
            g_state.enemy_last_seen[row][col] = round;
        }
    }

    for (int index = 0; index < 2; ++index) {
        mark_seen_free(g_state, input->my_units[index].row,
                       input->my_units[index].col, round);
    }

    int npc_limit = clamp_int(input->num_visible_npcs, 0, MAX_NPCS);
    for (int index = 0; index < npc_limit; ++index) {
        const Position position = input->visible_npcs[index].pos;
        if (!in_bounds(position.row, position.col)) {
            continue;
        }
        mark_seen_free(g_state, position.row, position.col, round);
        if (g_state.npc_last_seen[position.row][position.col] != round) {
            g_state.npc_count[position.row][position.col] = 0;
            g_state.npc_last_seen[position.row][position.col] = round;
        }
        if (g_state.npc_count[position.row][position.col] < MAX_NPCS) {
            ++g_state.npc_count[position.row][position.col];
        }
    }

    for (int index = 0; index < 2; ++index) {
        const Position position = input->visible_enemies[index];
        if (!in_bounds(position.row, position.col)) {
            continue;
        }
        mark_seen_free(g_state, position.row, position.col, round);
        g_state.enemy_present[position.row][position.col] = true;
        g_state.enemy_last_seen[position.row][position.col] = round;
    }

    observe_snapshot(*input, g_state, round);
    g_state.last_round = round;
    g_state.last_units[0] = input->my_units[0];
    g_state.last_units[1] = input->my_units[1];
    g_state.last_gold[0] = input->my_units_gold[0] > 0
                                ? input->my_units_gold[0]
                                : 0;
    g_state.last_gold[1] = input->my_units_gold[1] > 0
                                ? input->my_units_gold[1]
                                : 0;
    g_state.initialized = true;
}

void prepare_model_metrics(Model& model);

Model make_model_with_memory(const GameInput* input,
                             const PersistentState* memory) {
    Model model{};
    if (input == nullptr) {
        return model;
    }

    model.valid = in_bounds(input->my_units[0].row, input->my_units[0].col) &&
                  in_bounds(input->my_units[1].row, input->my_units[1].col) &&
                  !same_position(input->my_units[0], input->my_units[1]);
    if (!model.valid) {
        return model;
    }

    model.round = input->round < 0 ? 0 : input->round;
    model.starts[0] = input->my_units[0];
    model.starts[1] = input->my_units[1];
    model.starting_gold[0] = input->my_units_gold[0] > 0
                                 ? static_cast<long long>(input->my_units_gold[0])
                                 : 0;
    model.starting_gold[1] = input->my_units_gold[1] > 0
                                 ? static_cast<long long>(input->my_units_gold[1])
                                 : 0;

    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const int cell = input->grid[row][col];
            model.current_visible[row][col] = cell != TERRAIN_UNKNOWN;
            if (memory != nullptr) {
                model.terrain[row][col] = memory->terrain[row][col];
                model.terrain_last_seen[row][col] =
                    memory->terrain_last_seen[row][col];
                model.remembered_gold[row][col] = memory->gold[row][col];
                model.remembered_gold_last_seen[row][col] =
                    memory->gold_last_seen[row][col];
                model.remembered_bomb_state[row][col] =
                    memory->bomb_state[row][col];
                model.remembered_bomb_last_seen[row][col] =
                    memory->bomb_last_seen[row][col];
                model.remembered_npc_count[row][col] =
                    memory->npc_count[row][col];
                model.remembered_npc_last_seen[row][col] =
                    memory->npc_last_seen[row][col];
                model.remembered_enemy[row][col] =
                    memory->enemy_present[row][col];
                model.remembered_enemy_last_seen[row][col] =
                    memory->enemy_last_seen[row][col];
            } else {
                model.terrain[row][col] =
                    cell == TERRAIN_UNKNOWN
                        ? TERRAIN_UNKNOWN
                        : (cell == TERRAIN_WALL ? TERRAIN_WALL
                                                 : TERRAIN_FREE);
                model.terrain_last_seen[row][col] =
                    cell == TERRAIN_UNKNOWN ? -1 : model.round;
                model.remembered_gold[row][col] = cell > 0 ? cell : 0;
                model.remembered_gold_last_seen[row][col] =
                    cell > 0 ? model.round : -1;
                model.remembered_bomb_state[row][col] =
                    cell == -3 ? BOMB_PRESENT
                                : (cell == TERRAIN_UNKNOWN ? BOMB_UNKNOWN
                                                            : BOMB_ABSENT);
                model.remembered_bomb_last_seen[row][col] =
                    cell == TERRAIN_UNKNOWN ? -1 : model.round;
                model.remembered_npc_count[row][col] = 0;
                model.remembered_npc_last_seen[row][col] = -1;
                model.remembered_enemy[row][col] = false;
                model.remembered_enemy_last_seen[row][col] = -1;
            }
            if (model.current_visible[row][col] && cell == TERRAIN_WALL) {
                model.terrain[row][col] = TERRAIN_WALL;
            }
            model.dynamic_tiles[row][col] =
                model.current_visible[row][col] &&
                        (cell == -3 || cell > 0)
                    ? cell
                    : 0;
            model.npc_count[row][col] = 0;
            model.enemy_block[row][col] = false;
        }
    }

    if (memory != nullptr) {
        for (int row = 0; row < GRID_SIZE; ++row) {
            for (int col = 0; col < GRID_SIZE; ++col) {
                if (memory->npc_last_seen[row][col] == model.round) {
                    model.npc_count[row][col] = memory->npc_count[row][col];
                }
                if (memory->enemy_last_seen[row][col] == model.round) {
                    model.enemy_block[row][col] =
                        memory->enemy_present[row][col];
                }
            }
        }
        std::memcpy(model.regions, memory->regions, sizeof(model.regions));
    }

    for (int enemy = 0; enemy < 2; ++enemy) {
        const Position position = input->visible_enemies[enemy];
        if (in_bounds(position.row, position.col)) {
            model.enemy_block[position.row][position.col] = true;
            model.current_visible[position.row][position.col] = true;
        }
    }

    for (int index = 0; index < 2; ++index) {
        const Position position = input->my_units[index];
        if (in_bounds(position.row, position.col)) {
            model.current_visible[position.row][position.col] = true;
        }
    }

    int npc_limit = input->num_visible_npcs;
    if (npc_limit < 0) {
        npc_limit = 0;
    }
    if (npc_limit > MAX_NPCS) {
        npc_limit = MAX_NPCS;
    }
    for (int index = 0; index < npc_limit; ++index) {
        const Position position = input->visible_npcs[index].pos;
        if (in_bounds(position.row, position.col)) {
            if (memory == nullptr) {
                ++model.npc_count[position.row][position.col];
            }
            model.current_visible[position.row][position.col] = true;
        }
    }

    prepare_model_metrics(model);
    return model;
}

[[maybe_unused]] Model make_model(const GameInput* input) {
    return make_model_with_memory(input, nullptr);
}

[[maybe_unused]] int view_overlap_count(const Position& lhs,
                                        const Position& rhs) {
    const int row_low =
        view_low(lhs.row) > view_low(rhs.row) ? view_low(lhs.row)
                                              : view_low(rhs.row);
    const int row_high =
        view_high(lhs.row) < view_high(rhs.row) ? view_high(lhs.row)
                                                : view_high(rhs.row);
    const int col_low =
        view_low(lhs.col) > view_low(rhs.col) ? view_low(lhs.col)
                                              : view_low(rhs.col);
    const int col_high =
        view_high(lhs.col) < view_high(rhs.col) ? view_high(lhs.col)
                                                : view_high(rhs.col);
    if (row_low > row_high || col_low > col_high) {
        return 0;
    }
    return (row_high - row_low + 1) * (col_high - col_low + 1);
}

int prefix_rectangle_sum(const int prefix[GRID_SIZE + 1][GRID_SIZE + 1],
                         const int row_low, const int row_high,
                         const int col_low, const int col_high) {
    if (row_low > row_high || col_low > col_high) {
        return 0;
    }
    return prefix[row_high + 1][col_high + 1] -
           prefix[row_low][col_high + 1] - prefix[row_high + 1][col_low] +
           prefix[row_low][col_low];
}

long long compute_region_guidance(const Model& model,
                                  const Position& position) {
    long long value = 0;
    for (int index = 0; index < REGION_COUNT; ++index) {
        const RegionMemory& region = model.regions[index];
        if (region.last_round < 0) {
            continue;
        }
        const int age = memory_age(model.round, region.last_round);
        const int confidence = stale_confidence(age);
        const int heat = region.heat * confidence / 100;
        const int distance = distance_to_region(position, index);
        const int closeness = 20 - (distance > 20 ? 20 : distance);
        if (closeness > 0) {
            value += static_cast<long long>(heat) * closeness / 20;
        }
    }
    return clamp_long_long(value, -MAX_HEAT, MAX_HEAT);
}

long long region_guidance(const Model& model, const Position& position) {
    return model.region_guidance[position.row][position.col];
}

long long visible_gold_near(const Model& model, const Position& position) {
    long long value = 0;
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const int amount = model.dynamic_tiles[row][col];
            if (amount <= 0) {
                continue;
            }
            const int distance = absolute_difference(position.row, row) +
                                 absolute_difference(position.col, col);
            if (distance <= 3 && model.terrain[row][col] != TERRAIN_WALL &&
                !model.enemy_block[row][col]) {
                value += static_cast<long long>(amount) * 10 / (distance + 1);
            }
        }
    }
    return value;
}

long long miner_preference(const Model& model, const int actor) {
    const Position& position = model.starts[actor];
    const int central_distance = model.central_distance[position.row][position.col];
    long long value = static_cast<long long>(20 -
                                             (central_distance > 20
                                                  ? 20
                                                  : central_distance)) *
                      8;
    value += visible_gold_near(model, position) * 2;
    value -= clamp_long_long(model.starting_gold[actor], 0, 400);
    value -= model.hazard_hint[position.row][position.col] / 2;
    if (model.npc_count[position.row][position.col] >= 3) {
        value -= 40;
    }
    if (model.enemy_block[position.row][position.col]) {
        value -= 40;
    }
    return value;
}

void prepare_model_metrics(Model& model) {
    int unknown_prefix[GRID_SIZE + 1][GRID_SIZE + 1]{};
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            unknown_prefix[row + 1][col + 1] =
                unknown_prefix[row][col + 1] + unknown_prefix[row + 1][col] -
                unknown_prefix[row][col] +
                (model.terrain[row][col] == TERRAIN_UNKNOWN ? 1 : 0);
        }
    }

    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const Position endpoint{row, col};
            model.unknown_view_count[row][col] = prefix_rectangle_sum(
                unknown_prefix, view_low(row), view_high(row), view_low(col),
                view_high(col));
            model.central_distance[row][col] =
                distance_to_region(endpoint, REGION_CENTER);

            long long stale_gold = 0;
            long long hazard = 0;
            for (int hint_row = 0; hint_row < GRID_SIZE; ++hint_row) {
                for (int hint_col = 0; hint_col < GRID_SIZE; ++hint_col) {
                    const int distance =
                        absolute_difference(row, hint_row) +
                        absolute_difference(col, hint_col);
                    if (distance > 4 ||
                        model.terrain[hint_row][hint_col] == TERRAIN_WALL) {
                        continue;
                    }
                    const int age = memory_age(
                        model.round,
                        model.remembered_gold_last_seen[hint_row][hint_col]);
                    if (!model.current_visible[hint_row][hint_col] &&
                        model.remembered_gold[hint_row][hint_col] > 0) {
                        const int confidence = stale_confidence(age);
                        stale_gold += static_cast<long long>(
                                           model.remembered_gold[hint_row][hint_col]) *
                                       confidence / (100 * (distance + 1));
                    }

                    const int bomb_age = memory_age(
                        model.round,
                        model.remembered_bomb_last_seen[hint_row][hint_col]);
                    if (!model.current_visible[hint_row][hint_col] &&
                        model.remembered_bomb_state[hint_row][hint_col] ==
                            BOMB_PRESENT) {
                        hazard += 18LL * stale_confidence(bomb_age) /
                                  (100 * (distance + 1));
                    }
                    const int npc_age = memory_age(
                        model.round,
                        model.remembered_npc_last_seen[hint_row][hint_col]);
                    if (!model.current_visible[hint_row][hint_col] &&
                        model.remembered_npc_count[hint_row][hint_col] >= 3) {
                        hazard += static_cast<long long>(
                                      model.remembered_npc_count[hint_row][hint_col] -
                                      2) *
                                  10 * stale_confidence(npc_age) /
                                  (100 * (distance + 1));
                    }
                    const int enemy_age = memory_age(
                        model.round,
                        model.remembered_enemy_last_seen[hint_row][hint_col]);
                    if (!model.current_visible[hint_row][hint_col] &&
                        model.remembered_enemy[hint_row][hint_col]) {
                        hazard += 12LL * stale_confidence(enemy_age) /
                                  (100 * (distance + 1));
                    }
                }
            }
            model.stale_gold_hint[row][col] =
                clamp_long_long(stale_gold, 0, 1000);
            model.hazard_hint[row][col] = clamp_long_long(hazard, 0, 1000);
            model.region_guidance[row][col] =
                compute_region_guidance(model, endpoint);
        }
    }

    for (int row0 = 0; row0 < GRID_SIZE; ++row0) {
        for (int col0 = 0; col0 < GRID_SIZE; ++col0) {
            const Position lhs{row0, col0};
            for (int row1 = 0; row1 < GRID_SIZE; ++row1) {
                for (int col1 = 0; col1 < GRID_SIZE; ++col1) {
                    const Position rhs{row1, col1};
                    model.view_overlap[row0][col0][row1][col1] =
                        static_cast<unsigned char>(view_overlap_count(lhs, rhs));
                    const int row_low =
                        view_low(row0) > view_low(row1) ? view_low(row0)
                        : view_low(row1);
                    const int row_high =
                        view_high(row0) < view_high(row1) ? view_high(row0)
                                                           : view_high(row1);
                    const int col_low =
                        view_low(col0) > view_low(col1) ? view_low(col0)
                        : view_low(col1);
                    const int col_high =
                        view_high(col0) < view_high(col1) ? view_high(col0)
                                                           : view_high(col1);
                    model.unknown_view_overlap[row0][col0][row1][col1] =
                        static_cast<unsigned char>(prefix_rectangle_sum(
                            unknown_prefix, row_low, row_high, col_low,
                            col_high));
                }
            }
        }
    }

    const long long preference0 = miner_preference(model, 0);
    const long long preference1 = miner_preference(model, 1);
    model.miner_actor = preference0 >= preference1 ? 0 : 1;
    model.explorer_actor = 1 - model.miner_actor;
}

Simulation make_simulation(const Model& model) {
    Simulation simulation{};
    simulation.positions[0] = model.starts[0];
    simulation.positions[1] = model.starts[1];
    simulation.gold[0] = model.starting_gold[0];
    simulation.gold[1] = model.starting_gold[1];
    std::memcpy(simulation.dynamic_tiles, model.dynamic_tiles,
                sizeof(simulation.dynamic_tiles));
    return simulation;
}

void mark_dynamic_changed(Simulation& simulation, const int row,
                          const int col) {
    for (int index = 0; index < simulation.changed_count; ++index) {
        if (simulation.changed_rows[index] == row &&
            simulation.changed_cols[index] == col) {
            return;
        }
    }
    if (simulation.changed_count < S) {
        simulation.changed_rows[simulation.changed_count] = row;
        simulation.changed_cols[simulation.changed_count] = col;
        ++simulation.changed_count;
    }
}

bool blocked_target(const Model& model, const Simulation& simulation,
                    const int actor, const Position& target) {
    if (!in_bounds(target.row, target.col)) {
        return true;
    }
    if (model.terrain[target.row][target.col] == TERRAIN_WALL) {
        return true;
    }
    if (model.enemy_block[target.row][target.col]) {
        return true;
    }
    return same_position(target, simulation.positions[1 - actor]);
}

void execute_step(const Model& model, Simulation& simulation, const int actor,
                  const int action, const int sequence_index,
                  SimulationStats& stats) {
    if (action == 4) {
        return;
    }

    const Position current = simulation.positions[actor];
    const Position target{current.row + DR[action], current.col + DC[action]};
    if (blocked_target(model, simulation, actor, target)) {
        return;
    }

    simulation.positions[actor] = target;
    ++stats.moved_steps;

    if (model.terrain[target.row][target.col] == TERRAIN_UNKNOWN) {
        ++simulation.unknown_chain[actor];
        const int early_weight = S - sequence_index;
        stats.unknown_path_penalty +=
            static_cast<long long>(early_weight) *
            simulation.unknown_chain[actor] * 4;
    } else {
        simulation.unknown_chain[actor] = 0;
    }

    if (!model.current_visible[target.row][target.col]) {
        const int bomb_age = memory_age(
            model.round,
            model.remembered_bomb_last_seen[target.row][target.col]);
        if (model.remembered_bomb_state[target.row][target.col] ==
            BOMB_PRESENT) {
            stats.stale_hazard_penalty +=
                16LL * stale_confidence(bomb_age) / 100;
        }
        const int npc_age = memory_age(
            model.round,
            model.remembered_npc_last_seen[target.row][target.col]);
        if (model.remembered_npc_count[target.row][target.col] >= 3) {
            stats.stale_hazard_penalty += static_cast<long long>(
                                              model.remembered_npc_count
                                                  [target.row][target.col] -
                                              2) *
                                          stale_confidence(npc_age);
        }
        const int enemy_age = memory_age(
            model.round,
            model.remembered_enemy_last_seen[target.row][target.col]);
        if (model.remembered_enemy[target.row][target.col]) {
            stats.stale_hazard_penalty += stale_confidence(enemy_age) / 2;
        }
    }

    int& tile = simulation.dynamic_tiles[target.row][target.col];
    if (tile > 0) {
        mark_dynamic_changed(simulation, target.row, target.col);
        const long long pickup = pickup_amount(tile);
        simulation.gold[actor] += pickup;
        stats.collected += pickup;
        tile -= static_cast<int>(pickup);
    } else if (tile == -3) {
        mark_dynamic_changed(simulation, target.row, target.col);
        const long long loss = bomb_loss(simulation.gold[actor]);
        simulation.gold[actor] -= loss;
        stats.bomb_loss += loss;
        tile = 0;
    }

    if (model.npc_count[target.row][target.col] >= 3) {
        const long long loss = trample_loss(simulation.gold[actor]);
        simulation.gold[actor] -= loss;
        stats.trample_loss += loss;
    }
}

void execute_actor(const Model& model, Simulation& simulation, const int actor,
                   const int actions[S], const int k,
                   SimulationStats& stats) {
    const int begin = actor == 0 ? 0 : k;
    const int end = actor == 0 ? k : S;
    for (int index = begin; index < end; ++index) {
        const int local_index = index - begin;
        execute_step(model, simulation, actor, actions[index], local_index,
                     stats);
    }
}

SimulationStats simulate(const Model& model, const int actions[S], const int k,
                         const int order, Simulation& simulation) {
    SimulationStats stats{};
    const int first = order;
    const int second = 1 - order;
    execute_actor(model, simulation, first, actions, k, stats);
    execute_actor(model, simulation, second, actions, k, stats);
    return stats;
}

long long remaining_gold_value(const Model& model, const Simulation& simulation,
                               const int actor) {
    const Position origin = simulation.positions[actor];
    long long value = 0;
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const int amount = simulation.dynamic_tiles[row][col];
            if (amount <= 0) {
                continue;
            }
            const int distance = (origin.row > row ? origin.row - row
                                                    : row - origin.row) +
                                 (origin.col > col ? origin.col - col
                                                   : col - origin.col);
            if (distance > 3 || model.terrain[row][col] == -1 ||
                model.enemy_block[row][col]) {
                continue;
            }
            // This is a deliberately small tie-break value. Exact coins
            // collected this turn always dominate it through final_gold.
            value += (static_cast<long long>(amount) * 10) / (distance + 1);
        }
    }
    return value;
}

long long candidate_future_value(const Model& model,
                                 const Simulation& simulation) {
    return remaining_gold_value(model, simulation, 0) +
           remaining_gold_value(model, simulation, 1);
}

int exploration_weight(const int round) {
    if (round >= 430) {
        return 2;
    }
    if (round < 30) {
        return 28;
    }
    return 12;
}

int unknown_view_overlap(const Model& model, const Position& lhs,
                         const Position& rhs) {
    return model.unknown_view_overlap[lhs.row][lhs.col][rhs.row][rhs.col];
}

long long miner_endpoint_value(const Model& model, const Position& position) {
    const int central_distance = model.central_distance[position.row][position.col];
    const int central_closeness =
        20 - (central_distance > 20 ? 20 : central_distance);
    return static_cast<long long>(central_closeness) * 12 +
           model.stale_gold_hint[position.row][position.col] * 5 -
           model.hazard_hint[position.row][position.col] * 3;
}

long long explorer_endpoint_value(const Model& model,
                                  const Position& position) {
    const int weight = exploration_weight(model.round);
    return static_cast<long long>(model.unknown_view_count[position.row]
                                      [position.col]) *
               weight +
           model.stale_gold_hint[position.row][position.col] * 3 +
           region_guidance(model, position) -
           model.hazard_hint[position.row][position.col] * 3;
}

long long candidate_strategy_value(const Model& model,
                                   const Simulation& simulation,
                                   const SimulationStats& stats) {
    const Position& miner_position =
        simulation.positions[model.miner_actor];
    const Position& explorer_position =
        simulation.positions[model.explorer_actor];
    const int weight = exploration_weight(model.round);
    long long value = miner_endpoint_value(model, miner_position) +
                      explorer_endpoint_value(model, explorer_position);
    const int overlap =
        model.view_overlap[simulation.positions[0].row]
                          [simulation.positions[0].col]
                          [simulation.positions[1].row]
                          [simulation.positions[1].col];
    const int unknown_overlap =
        unknown_view_overlap(model, simulation.positions[0],
                             simulation.positions[1]);
    value -= static_cast<long long>(overlap) * (weight / 2 + 1);
    value -= static_cast<long long>(unknown_overlap) * (weight + 2);
    value -= stats.unknown_path_penalty * 3;
    value -= stats.stale_hazard_penalty * 2;
    return value;
}

bool lexicographically_less(const int lhs[S], const int rhs[S]) {
    for (int index = 0; index < S; ++index) {
        if (lhs[index] != rhs[index]) {
            return lhs[index] < rhs[index];
        }
    }
    return false;
}

bool better_candidate(const Candidate& candidate, const Candidate& best) {
    if (candidate.final_gold != best.final_gold) {
        return candidate.final_gold > best.final_gold;
    }
    if (candidate.total_loss != best.total_loss) {
        return candidate.total_loss < best.total_loss;
    }
    if (candidate.future_value != best.future_value) {
        return candidate.future_value > best.future_value;
    }
    if (candidate.strategy_value != best.strategy_value) {
        return candidate.strategy_value > best.strategy_value;
    }
    if (candidate.moved_steps != best.moved_steps) {
        return candidate.moved_steps < best.moved_steps;
    }
    if (candidate.k != best.k) {
        const int candidate_distance = candidate.k > 3 ? candidate.k - 3
                                                         : 3 - candidate.k;
        const int best_distance = best.k > 3 ? best.k - 3 : 3 - best.k;
        if (candidate_distance != best_distance) {
            return candidate_distance < best_distance;
        }
    }
    if (candidate.order != best.order) {
        return candidate.order < best.order;
    }
    return lexicographically_less(candidate.actions, best.actions);
}

Candidate evaluate_candidate(const Model& model, const int actions[S],
                             const int k, const int order) {
    Simulation simulation = make_simulation(model);
    const SimulationStats stats =
        simulate(model, actions, k, order, simulation);

    Candidate candidate{};
    std::memcpy(candidate.actions, actions, sizeof(candidate.actions));
    candidate.k = k;
    candidate.order = order;
    candidate.final_gold = simulation.gold[0] + simulation.gold[1];
    candidate.collected = stats.collected;
    candidate.total_loss = stats.bomb_loss + stats.trample_loss;
    candidate.future_value = candidate_future_value(model, simulation);
    candidate.strategy_value =
        candidate_strategy_value(model, simulation, stats);
    candidate.moved_steps = stats.moved_steps;
    return candidate;
}

GameOutput fallback_output() {
    GameOutput output{};
    for (int index = 0; index < S; ++index) {
        output.actions[index] = 4;
    }
    output.k = 3;
    output.order = 0;
    output.vp = 0;
    return output;
}

GameOutput plan(const GameInput* input) {
    if (input != nullptr) {
        observe_input(input);
    }
    const Model model = make_model_with_memory(input, input != nullptr
                                                           ? &g_state
                                                           : nullptr);
    if (!model.valid) {
        return fallback_output();
    }

    Candidate best{};
    bool found = false;
    for (int code = 0; code < ACTION_SPACE; ++code) {
        int actions[S]{};
        int value = code;
        for (int index = 0; index < S; ++index) {
            actions[index] = value % ACTION_COUNT;
            value /= ACTION_COUNT;
        }

        for (int k = 0; k <= S; ++k) {
            for (int order = 0; order <= 1; ++order) {
                const Candidate candidate =
                    evaluate_candidate(model, actions, k, order);
                if (!found || better_candidate(candidate, best)) {
                    best = candidate;
                    found = true;
                }
            }
        }
    }

    if (!found) {
        return fallback_output();
    }

    GameOutput output{};
    std::memcpy(output.actions, best.actions, sizeof(output.actions));
    output.k = best.k;
    output.order = best.order;
    output.vp = 0;
    return output;
}

}  // namespace

extern "C" GameOutput moveDecision(const GameInput* input) {
    try {
        return plan(input);
    } catch (...) {
        return fallback_output();
    }
}
