#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <vector>

#include "../player.cpp"

namespace {

class Rng {
public:
    explicit Rng(unsigned int seed) : state_(seed) {}

    unsigned int next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }

    int below(const int limit) {
        return static_cast<int>(next() % static_cast<unsigned int>(limit));
    }

private:
    unsigned int state_;
};

GameInput benchmark_input(const int round, const int kind, Rng& rng) {
    GameInput input{};
    input.round = round;
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{1, 1};
    input.my_units_gold[0] = kind == 2 ? 100 : 20;
    input.my_units_gold[1] = kind == 2 ? 50 : 5;
    input.gold_opp = 80;
    input.visible_enemies[0] = Position{-1, -1};
    input.visible_enemies[1] = Position{-1, -1};
    input.num_visible_npcs = 0;
    input.snapshot_valid = (round % 5 == 0) ? 1 : 0;
    input.snapshot.window_begin = round >= 4 ? round - 4 : 0;
    input.snapshot.window_end = round;
    for (int index = 0; index < REGION_COUNT; ++index) {
        input.snapshot.regions[index].id = index + 1;
        input.snapshot.regions[index].gold_remaining = 20 + index * 3;
        input.snapshot.regions[index].gold_generated = 30 + index * 2;
        input.snapshot.regions[index].gold_collected = index;
        input.snapshot.regions[index].occupants = index % 3;
    }

    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            input.grid[row][col] = TERRAIN_FREE;
            if (kind == 1 && rng.below(100) < 18) {
                input.grid[row][col] = 1 + rng.below(30);
            } else if (kind == 1 && rng.below(100) < 3) {
                input.grid[row][col] = -3;
            } else if (kind == 2 && (row + col) % 5 == 0) {
                input.grid[row][col] = 10 + ((row * 7 + col) % 40);
            }
        }
    }
    input.grid[input.my_units[0].row][input.my_units[0].col] = TERRAIN_FREE;
    input.grid[input.my_units[1].row][input.my_units[1].col] = TERRAIN_FREE;

    if (kind == 2) {
        input.visible_enemies[0] = Position{8, 14};
        input.visible_enemies[1] = Position{14, 8};
        input.num_visible_npcs = MAX_NPCS;
        for (int index = 0; index < MAX_NPCS; ++index) {
            input.visible_npcs[index].id = index + 1;
            input.visible_npcs[index].pos = Position{
                7 + (index % 3), 9 + (index / 3)};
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

int main(int argc, char** argv) {
    const int samples = argc > 1 ? std::atoi(argv[1]) : 128;
    if (samples <= 0) {
        std::cerr << "sample count must be positive\n";
        return 2;
    }

    std::vector<double> milliseconds;
    milliseconds.reserve(static_cast<std::size_t>(samples));
    double kind_total[3]{};
    int kind_count[3]{};
    unsigned long long output_checksum = 0;
    Rng rng(0x5eed1234U);
    for (int index = 0; index < samples; ++index) {
        const int kind = index % 3;
        GameInput input = benchmark_input(index == 0 ? 0 : index, kind, rng);
        const auto begin = std::chrono::steady_clock::now();
        const GameOutput output = moveDecision(&input);
        const auto end = std::chrono::steady_clock::now();
        if (!legal(output)) {
            std::cerr << "illegal output at sample " << index << '\n';
            return 1;
        }
        for (int action : output.actions) {
            output_checksum = output_checksum * 7U +
                              static_cast<unsigned long long>(action + 1);
        }
        const double elapsed =
            std::chrono::duration<double, std::milli>(end - begin).count();
        milliseconds.push_back(elapsed);
        kind_total[kind] += elapsed;
        ++kind_count[kind];
    }

    std::sort(milliseconds.begin(), milliseconds.end());
    const auto percentile = [&milliseconds](const double fraction) {
        const std::size_t index = static_cast<std::size_t>(
            fraction * static_cast<double>(milliseconds.size() - 1));
        return milliseconds[index];
    };
    double total = 0.0;
    for (const double value : milliseconds) {
        total += value;
    }
    std::cout << "samples=" << samples << " avg_ms=" << total / samples
              << " p90_ms=" << percentile(0.90)
              << " p99_ms=" << percentile(0.99)
              << " max_ms=" << milliseconds.back()
              << " checksum=" << output_checksum << '\n';
    for (int kind = 0; kind < 3; ++kind) {
        if (kind_count[kind] > 0) {
            std::cout << "kind" << kind << "_avg_ms="
                      << kind_total[kind] / kind_count[kind] << '\n';
        }
    }
    return 0;
}
