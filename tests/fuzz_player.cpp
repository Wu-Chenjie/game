#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

#include "../player.cpp"

namespace {

class Rng {
public:
    explicit Rng(std::uint32_t seed) : state_(seed) {}

    std::uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }

    int below(const int limit) {
        return static_cast<int>(next() % static_cast<std::uint32_t>(limit));
    }

private:
    std::uint32_t state_;
};

bool visible_from(const Position& position, const Position& center) {
    return absolute_difference(position.row, center.row) <= VIEW_RADIUS &&
           absolute_difference(position.col, center.col) <= VIEW_RADIUS;
}

Position bounded_step(const Position position, const int action) {
    Position result{position.row + DR[action], position.col + DC[action]};
    result.row = clamp_int(result.row, 0, GRID_SIZE - 1);
    result.col = clamp_int(result.col, 0, GRID_SIZE - 1);
    return result;
}

Position visible_position(Rng& rng, const Position& first,
                          const Position& second) {
    const Position center = rng.below(2) == 0 ? first : second;
    Position position{
        clamp_int(center.row + rng.below(5) - VIEW_RADIUS, 0, GRID_SIZE - 1),
        clamp_int(center.col + rng.below(5) - VIEW_RADIUS, 0, GRID_SIZE - 1)};
    return position;
}

bool enemy_position_free(const Position& position, const Position& first,
                         const Position& second,
                         const Position enemies[2], const int count) {
    if (same_position(position, first) || same_position(position, second)) {
        return false;
    }
    for (int index = 0; index < count; ++index) {
        if (same_position(position, enemies[index])) {
            return false;
        }
    }
    return true;
}

Position non_overlapping_enemy_position(Rng& rng, const Position& first,
                                         const Position& second,
                                         const Position enemies[2],
                                         const int count) {
    for (int attempt = 0; attempt < 32; ++attempt) {
        const Position candidate = visible_position(rng, first, second);
        if (enemy_position_free(candidate, first, second, enemies, count)) {
            return candidate;
        }
    }
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const Position candidate{row, col};
            if ((visible_from(candidate, first) ||
                 visible_from(candidate, second)) &&
                enemy_position_free(candidate, first, second, enemies, count)) {
                return candidate;
            }
        }
    }
    return Position{0, 0};
}

GameInput make_input(const int index, Rng& rng, Position& first,
                     Position& second) {
    GameInput input{};
    const bool reset = index == 0 || index % 1000 == 0;
    input.round = reset ? 0 : index % 1000;
    if (reset) {
        const int pattern = (index / 1000) % 4;
        first = pattern == 0 ? Position{0, 0}
                              : (pattern == 1 ? Position{0, 16}
                                              : (pattern == 2 ? Position{16, 0}
                                                              : Position{8, 8}));
        second = pattern == 0 ? Position{16, 16}
                               : (pattern == 1 ? Position{16, 0}
                                               : (pattern == 2 ? Position{0, 16}
                                                               : Position{8, 9}));
    } else {
        first = bounded_step(first, rng.below(ACTION_COUNT));
        second = bounded_step(second, rng.below(ACTION_COUNT));
        if (same_position(first, second)) {
            second = bounded_step(second, 4);
            if (same_position(first, second)) {
                second = Position{second.row, (second.col + 1) % GRID_SIZE};
            }
        }
    }
    input.my_units[0] = first;
    input.my_units[1] = second;
    input.my_units_gold[0] = rng.below(501);
    input.my_units_gold[1] = rng.below(501);
    input.gold_opp = rng.below(1001);
    input.visible_enemies[0] = Position{-1, -1};
    input.visible_enemies[1] = Position{-1, -1};
    input.num_visible_npcs = rng.below(MAX_NPCS + 1);
    input.snapshot_valid = (index % 5 == 0) ? 1 : 0;
    input.snapshot.window_begin = input.round >= 4 ? input.round - 4 : 0;
    input.snapshot.window_end = input.round;
    for (int region = 0; region < REGION_COUNT; ++region) {
        RegionStat& stat = input.snapshot.regions[region];
        stat.id = region + 1;
        stat.enter = rng.below(20);
        stat.leave = rng.below(20);
        stat.gold_generated = rng.below(501);
        stat.gold_collected = rng.below(501);
        stat.gold_remaining = rng.below(501);
        stat.occupants = rng.below(21);
    }

    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const Position position{row, col};
            if (!visible_from(position, first) && !visible_from(position, second)) {
                input.grid[row][col] = TERRAIN_UNKNOWN;
                continue;
            }
            const int roll = rng.below(100);
            if (roll < 12) {
                input.grid[row][col] = TERRAIN_WALL;
            } else if (roll < 17) {
                input.grid[row][col] = -3;
            } else if (roll < 40) {
                input.grid[row][col] = 1 + rng.below(80);
            } else {
                input.grid[row][col] = TERRAIN_FREE;
            }
        }
    }
    input.grid[first.row][first.col] = TERRAIN_FREE;
    input.grid[second.row][second.col] = TERRAIN_FREE;

    const int enemy_count = rng.below(3);
    for (int enemy = 0; enemy < enemy_count; ++enemy) {
        const Position position = non_overlapping_enemy_position(
            rng, first, second, input.visible_enemies, enemy);
        input.visible_enemies[enemy] = position;
        input.grid[position.row][position.col] = TERRAIN_FREE;
    }

    for (int npc = 0; npc < MAX_NPCS; ++npc) {
        input.visible_npcs[npc].id = npc < input.num_visible_npcs ? npc + 1 : 0;
        input.visible_npcs[npc].pos =
            npc < input.num_visible_npcs
                ? visible_position(rng, first, second)
                : Position{-1, -1};
        if (npc < input.num_visible_npcs) {
            input.grid[input.visible_npcs[npc].pos.row]
                      [input.visible_npcs[npc].pos.col] = TERRAIN_FREE;
        }
    }
    return input;
}

bool legal(const GameOutput& output) {
    for (int index = 0; index < S; ++index) {
        if (output.actions[index] < 0 || output.actions[index] >= ACTION_COUNT) {
            return false;
        }
    }
    return output.k >= 0 && output.k <= S &&
           (output.order == 0 || output.order == 1) && output.vp >= 0 &&
           output.vp <= 2;
}

}  // namespace

int main() {
    constexpr int INPUTS = 10000;
    constexpr std::uint32_t SEED = 0x91e10da5U;
    std::vector<GameOutput> expected;
    expected.reserve(INPUTS);
    int npc_seen[MAX_NPCS + 1]{};
    int enemy_seen[3]{};
    int wall_seen = 0;
    int fog_seen = 0;
    int gold_seen = 0;
    int bomb_seen = 0;
    int snapshot_seen = 0;
    int reset_seen = 0;
    int boundary_seen = 0;
    int npc_overlap_seen = 0;

    const auto run_pass = [&expected, &npc_seen, &enemy_seen, &wall_seen,
                           &fog_seen, &gold_seen, &bomb_seen, &snapshot_seen,
                           &reset_seen, &boundary_seen, &npc_overlap_seen](
                              const bool save_outputs) {
        Rng rng(SEED);
        Position first{0, 0};
        Position second{16, 16};
        std::uint64_t checksum = 0;
        for (int index = 0; index < INPUTS; ++index) {
            const GameInput input = make_input(index, rng, first, second);
            if (save_outputs) {
                ++npc_seen[input.num_visible_npcs];
                int enemies = 0;
                for (const Position& enemy : input.visible_enemies) {
                    if (in_bounds(enemy.row, enemy.col)) {
                        ++enemies;
                    }
                }
                ++enemy_seen[enemies];
                if (input.snapshot_valid != 0) {
                    ++snapshot_seen;
                }
                if (input.round == 0) {
                    ++reset_seen;
                }
                if (first.row == 0 || first.row == GRID_SIZE - 1 ||
                    first.col == 0 || first.col == GRID_SIZE - 1 ||
                    second.row == 0 || second.row == GRID_SIZE - 1 ||
                    second.col == 0 || second.col == GRID_SIZE - 1) {
                    ++boundary_seen;
                }
                for (int row = 0; row < GRID_SIZE; ++row) {
                    for (int col = 0; col < GRID_SIZE; ++col) {
                        const int cell = input.grid[row][col];
                        fog_seen += cell == TERRAIN_UNKNOWN ? 1 : 0;
                        wall_seen += cell == TERRAIN_WALL ? 1 : 0;
                        gold_seen += cell > 0 ? 1 : 0;
                        bomb_seen += cell == -3 ? 1 : 0;
                    }
                }
                for (int lhs = 0; lhs < input.num_visible_npcs; ++lhs) {
                    for (int rhs = lhs + 1; rhs < input.num_visible_npcs;
                         ++rhs) {
                        if (same_position(input.visible_npcs[lhs].pos,
                                          input.visible_npcs[rhs].pos)) {
                            ++npc_overlap_seen;
                        }
                    }
                }
            }
            const GameOutput output = moveDecision(&input);
            if (!legal(output)) {
                std::cerr << "illegal output at input " << index << '\n';
                return std::uint64_t{0};
            }
            if (save_outputs) {
                expected.push_back(output);
            } else if (std::memcmp(&output, &expected[index],
                                   sizeof(GameOutput)) != 0) {
                std::cerr << "non-deterministic output at input " << index
                          << '\n';
                return std::uint64_t{0};
            }
            for (int action : output.actions) {
                checksum = checksum * 11U +
                           static_cast<std::uint64_t>(action + 1);
            }
            checksum = checksum * 7U + static_cast<std::uint64_t>(output.k + 1);
            checksum = checksum * 3U +
                       static_cast<std::uint64_t>(output.order + 1);
        }
        return checksum;
    };

    reset_persistent_state(g_state);
    const std::uint64_t first_checksum = run_pass(true);
    if (expected.size() != INPUTS || first_checksum == 0) {
        return 1;
    }
    reset_persistent_state(g_state);
    const std::uint64_t second_checksum = run_pass(false);
    if (second_checksum != first_checksum) {
        std::cerr << "history replay checksum mismatch\n";
        return 1;
    }
    for (int count = 0; count <= MAX_NPCS; ++count) {
        if (npc_seen[count] == 0) {
            std::cerr << "NPC count coverage missing " << count << '\n';
            return 1;
        }
    }
    for (int count = 0; count <= 2; ++count) {
        if (enemy_seen[count] == 0) {
            std::cerr << "enemy count coverage missing " << count << '\n';
            return 1;
        }
    }
    if (wall_seen == 0 || fog_seen == 0 || gold_seen == 0 || bomb_seen == 0 ||
        snapshot_seen == 0 || reset_seen < 2 || boundary_seen == 0 ||
        npc_overlap_seen == 0) {
        std::cerr << "feature coverage incomplete\n";
        return 1;
    }
    std::cout << "fuzz_inputs=" << INPUTS
              << " passes=2 checksum=" << first_checksum
              << " npc_overlap_pairs=" << npc_overlap_seen << '\n';
    return 0;
}
