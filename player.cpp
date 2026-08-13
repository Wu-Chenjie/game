// player.cpp — GoldRush 2.0 确定性核心联合规划器
//
// 每轮枚举 5^6 个动作序列、7 个分割点和 2 种己方执行顺序。
// 规划器只使用本轮可见信息；跨回合记忆、快照建模、敌方预测和视野购买
// 留给后续策略层实现。
//
// 编译: make -> 生成 player.so
#include <cstring>

#include "game_api.h"

namespace {

constexpr int ACTION_COUNT = 5;
constexpr int ACTION_SPACE = 15625;  // 5^6
constexpr int DR[5] = {-1, 1, 0, 0, 0};
constexpr int DC[5] = {0, 0, -1, 1, 0};

struct Model {
    bool valid;
    Position starts[2];
    long long starting_gold[2];
    int terrain[GRID_SIZE][GRID_SIZE];
    int dynamic_tiles[GRID_SIZE][GRID_SIZE];
    int npc_count[GRID_SIZE][GRID_SIZE];
    bool enemy_block[GRID_SIZE][GRID_SIZE];
};

struct Simulation {
    Position positions[2];
    long long gold[2];
    int dynamic_tiles[GRID_SIZE][GRID_SIZE];
};

struct SimulationStats {
    long long collected;
    long long bomb_loss;
    long long trample_loss;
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

Model make_model(const GameInput* input) {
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
            model.terrain[row][col] = cell;
            model.dynamic_tiles[row][col] = 0;
            if (cell == -3 || cell > 0) {
                model.dynamic_tiles[row][col] = cell;
            }
            model.npc_count[row][col] = 0;
            model.enemy_block[row][col] = false;
        }
    }

    for (int enemy = 0; enemy < 2; ++enemy) {
        const Position position = input->visible_enemies[enemy];
        if (in_bounds(position.row, position.col)) {
            model.enemy_block[position.row][position.col] = true;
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
            ++model.npc_count[position.row][position.col];
        }
    }

    return model;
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

bool blocked_target(const Model& model, const Simulation& simulation,
                    const int actor, const Position& target) {
    if (!in_bounds(target.row, target.col)) {
        return true;
    }
    if (model.terrain[target.row][target.col] == -1) {
        return true;
    }
    if (model.enemy_block[target.row][target.col]) {
        return true;
    }
    return same_position(target, simulation.positions[1 - actor]);
}

void execute_step(const Model& model, Simulation& simulation, const int actor,
                  const int action, SimulationStats& stats) {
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

    int& tile = simulation.dynamic_tiles[target.row][target.col];
    if (tile > 0) {
        const long long pickup = pickup_amount(tile);
        simulation.gold[actor] += pickup;
        stats.collected += pickup;
        tile -= static_cast<int>(pickup);
    } else if (tile == -3) {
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
        execute_step(model, simulation, actor, actions[index], stats);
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
    const Model model = make_model(input);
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
