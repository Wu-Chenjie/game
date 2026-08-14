#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "../player.cpp"

namespace {

constexpr int BUCKET_COUNT = 3;
constexpr int KIND_COUNT = 3;
constexpr int DEFAULT_SAMPLES_PER_BUCKET = 384;
constexpr int DEFAULT_WARMUP_SAMPLES = 64;

enum class RoundBucket : int {
    Early = 0,
    Middle = 1,
    Late = 2,
};

const char* bucket_name(const RoundBucket bucket) {
    switch (bucket) {
        case RoundBucket::Early:
            return "early";
        case RoundBucket::Middle:
            return "middle";
        case RoundBucket::Late:
            return "late";
    }
    return "unknown";
}

int bucket_round(const RoundBucket bucket) {
    switch (bucket) {
        case RoundBucket::Early:
            return 32;
        case RoundBucket::Middle:
            return 220;
        case RoundBucket::Late:
            return 460;
    }
    return 32;
}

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
#if GOLDRUSH_TURBO_PLANNER
    // A real vp=0 host only exposes dynamic cells in the union of the two
    // current radius-2 views.  The historical benchmark populated the full
    // synthetic grid (and put its kind-2 enemies outside those views), so
    // normalize only the Turbo benchmark input to the legal observation
    // contract.  Default/Fast benchmark inputs remain byte-for-byte as before.
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const bool visible =
                (absolute_difference(input.my_units[0].row, row) <=
                     VIEW_RADIUS &&
                 absolute_difference(input.my_units[0].col, col) <=
                     VIEW_RADIUS) ||
                (absolute_difference(input.my_units[1].row, row) <=
                     VIEW_RADIUS &&
                 absolute_difference(input.my_units[1].col, col) <=
                     VIEW_RADIUS);
            if (!visible) {
                input.grid[row][col] = TERRAIN_UNKNOWN;
            }
        }
    }
    if (kind == 2) {
        input.visible_enemies[0] = Position{6, 8};
        input.visible_enemies[1] = Position{1, 3};
        input.grid[input.visible_enemies[0].row]
                  [input.visible_enemies[0].col] = TERRAIN_FREE;
        input.grid[input.visible_enemies[1].row]
                  [input.visible_enemies[1].col] = TERRAIN_FREE;
    }
#endif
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

using Clock = std::chrono::steady_clock;

std::uint64_t elapsed_ns(const Clock::time_point begin,
                         const Clock::time_point end) {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin)
            .count());
}

struct Distribution {
    std::vector<std::uint64_t> values;

    void add(const std::uint64_t value) { values.push_back(value); }

    std::uint64_t percentile(const double fraction) const {
        if (values.empty()) {
            return 0;
        }
        std::vector<std::uint64_t> sorted = values;
        std::sort(sorted.begin(), sorted.end());
        const std::size_t index = static_cast<std::size_t>(
            fraction * static_cast<double>(sorted.size() - 1));
        return sorted[index];
    }

    std::uint64_t maximum() const {
        return values.empty() ? 0
                              : *std::max_element(values.begin(), values.end());
    }

    std::uint64_t average() const {
        if (values.empty()) {
            return 0;
        }
        std::uint64_t total = 0;
        for (const std::uint64_t value : values) {
            total += value;
        }
        return total / values.size();
    }
};

struct PhaseDistributions {
    Distribution observe;
    Distribution model;
    Distribution paths;
    Distribution joint;
    Distribution vision;

    void add(const std::uint64_t observe_ns, const std::uint64_t model_ns,
             const std::uint64_t paths_ns, const std::uint64_t joint_ns,
             const std::uint64_t vision_ns) {
        observe.add(observe_ns);
        model.add(model_ns);
        paths.add(paths_ns);
        joint.add(joint_ns);
        vision.add(vision_ns);
    }
};

struct HotTiming {
    std::uint64_t observe_ns = 0;
    std::uint64_t model_ns = 0;
    std::uint64_t paths_ns = 0;
    std::uint64_t joint_ns = 0;
    std::uint64_t vision_ns = 0;
    GameOutput output{};
};

// Replays the existing production stages in the benchmark translation unit.
// This intentionally calls the existing functions without changing player.cpp.
// The caller snapshots/restores g_state so this is observational only.
HotTiming measure_hot_stages(const GameInput& input,
                             const PersistentState& initial_state,
                             const GameOutput& expected) {
    HotTiming timing;
    g_state = initial_state;

#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    // The bounded direct planners intentionally have no Model/path/joint
    // stages.  Replay
    // the actual public call from the same state and place its bounded direct
    // planning cost in the model slot; this keeps the output comparison
    // meaningful without pretending that the retired heavy stages ran.
    const auto fast_begin = Clock::now();
    timing.output = moveDecision(&input);
    const auto fast_end = Clock::now();
    timing.model_ns = elapsed_ns(fast_begin, fast_end);
    if (std::memcmp(&timing.output, &expected, sizeof(GameOutput)) != 0) {
        std::cerr << "fast-stage replay output mismatch\n";
    }
    return timing;
#else

    const auto observe_begin = Clock::now();
    observe_input(&input);
    const auto observe_end = Clock::now();
    timing.observe_ns = elapsed_ns(observe_begin, observe_end);

    const auto model_begin = Clock::now();
    const Model model = make_model_with_memory(&input, &g_state);
    const auto model_end = Clock::now();
    timing.model_ns = elapsed_ns(model_begin, model_end);
    if (!model.valid) {
        timing.output = fallback_output();
        return timing;
    }

    PathSet paths[2][S + 1]{};
    const auto paths_begin = Clock::now();
    generate_actor_paths(model, 0, paths[0]);
    generate_actor_paths(model, 1, paths[1]);
    const auto paths_end = Clock::now();
    timing.paths_ns = elapsed_ns(paths_begin, paths_end);

    Candidate best{};
    bool found = false;
    const auto joint_begin = Clock::now();
    for (int k = 0; k <= S; ++k) {
        const PathSet& first_paths = paths[0][k];
        const PathSet& second_paths = paths[1][S - k];
        for (int first_index = 0; first_index < first_paths.count;
             ++first_index) {
            for (int second_index = 0; second_index < second_paths.count;
                 ++second_index) {
                int actions[S]{};
                for (int index = 0; index < k; ++index) {
                    actions[index] =
                        first_paths.options[first_index].actions[index];
                }
                for (int index = k; index < S; ++index) {
                    actions[index] = second_paths.options[second_index]
                                         .actions[index - k];
                }

                const int order_count = (k == 0 || k == S) ? 1 : 2;
                for (int order = 0; order < order_count; ++order) {
                    const Candidate candidate =
                        evaluate_candidate(model, actions, k, order);
                    if (!found || better_candidate(candidate, best)) {
                        best = candidate;
                        found = true;
                    }
                }
            }
        }
    }
    const auto joint_end = Clock::now();
    timing.joint_ns = elapsed_ns(joint_begin, joint_end);

    if (!found) {
        timing.output = fallback_output();
        return timing;
    }

    GameOutput output{};
    std::memcpy(output.actions, best.actions, sizeof(output.actions));
    output.k = best.k;
    output.order = best.order;
    output.vp = 0;

    const auto vision_begin = Clock::now();
    const int round = clamp_int(input.round, 0, VISION_LAST_ROUND);
    if (g_state.vision_last_decision_round == round) {
        output.vp = g_state.vision_last_decision_vp;
    } else {
        output.vp = choose_vision_purchase(&input, g_state);
        g_state.vision_last_decision_round = round;
        g_state.vision_last_decision_vp = output.vp;
        if (output.vp == 1 || output.vp == 2) {
            const int cost = output.vp == 1 ? VP1_COST : VP2_COST;
            g_state.vision_spent += cost;
            g_state.vision_last_purchase_round = round;
        }
    }
    const auto vision_end = Clock::now();
    timing.vision_ns = elapsed_ns(vision_begin, vision_end);
    timing.output = output;

    if (std::memcmp(&timing.output, &expected, sizeof(GameOutput)) != 0) {
        std::cerr << "hot-stage replay output mismatch\n";
    }
    return timing;
#endif
}

void print_distribution(const std::string& prefix, const Distribution& values) {
    std::cout << prefix << " samples=" << values.values.size()
              << " avg_ns=" << values.average()
              << " p50_ns=" << values.percentile(0.50)
              << " p90_ns=" << values.percentile(0.90)
              << " p95_ns=" << values.percentile(0.95)
              << " p99_ns=" << values.percentile(0.99)
              << " max_ns=" << values.maximum() << '\n';
}

void print_phase(const char* bucket, const char* phase,
                 const Distribution& values) {
    std::cout << "HOT_SUMMARY bucket=" << bucket << " phase=" << phase
              << " samples=" << values.values.size()
              << " avg_ns=" << values.average()
              << " p50_ns=" << values.percentile(0.50)
              << " p90_ns=" << values.percentile(0.90)
              << " p95_ns=" << values.percentile(0.95)
              << " p99_ns=" << values.percentile(0.99)
              << " max_ns=" << values.maximum() << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    const int samples_per_bucket =
        argc > 1 ? std::atoi(argv[1]) : DEFAULT_SAMPLES_PER_BUCKET;
    const int warmup_samples =
        argc > 2 ? std::atoi(argv[2]) : DEFAULT_WARMUP_SAMPLES;
    if (samples_per_bucket <= 0 || warmup_samples < 0) {
        std::cerr << "samples_per_bucket must be positive; warmup_samples "
                     "must be non-negative\n";
        return 2;
    }

    Distribution total;
    Distribution by_kind[BUCKET_COUNT][KIND_COUNT];
    Distribution by_bucket[BUCKET_COUNT];
    PhaseDistributions hot[BUCKET_COUNT];
    std::uint64_t output_checksum = 0;
    int illegal_outputs = 0;
    int hot_mismatches = 0;
    std::uint64_t cold_start_ns[BUCKET_COUNT][KIND_COUNT]{};

    for (int bucket_index = 0; bucket_index < BUCKET_COUNT; ++bucket_index) {
        const RoundBucket bucket = static_cast<RoundBucket>(bucket_index);
        const int representative_round = bucket_round(bucket);
        Rng rng(0x5eed1234U + static_cast<unsigned int>(bucket_index) * 0x101U);

        // Cold start is deliberately measured outside the steady-state
        // distributions.  Each kind gets an independent fresh state sample.
        for (int kind = 0; kind < KIND_COUNT; ++kind) {
            reset_persistent_state(g_state);
            const GameInput input = benchmark_input(representative_round, kind,
                                                    rng);
            const auto begin = Clock::now();
            const GameOutput output = moveDecision(&input);
            const auto end = Clock::now();
            cold_start_ns[bucket_index][kind] = elapsed_ns(begin, end);
            if (!legal(output)) {
                ++illegal_outputs;
            }
        }

        reset_persistent_state(g_state);
        for (int warmup = 0; warmup < warmup_samples; ++warmup) {
            const int kind = warmup % KIND_COUNT;
            const GameInput input = benchmark_input(representative_round, kind,
                                                    rng);
            const GameOutput output = moveDecision(&input);
            if (!legal(output)) {
                ++illegal_outputs;
            }
        }

        // Within a bucket the representative round remains fixed.  This keeps
        // early/middle/late policy stages stable while deterministic map,
        // hazard and NPC inputs still vary on every sample.
        for (int index = 0; index < samples_per_bucket; ++index) {
            const int kind = index % KIND_COUNT;
            const GameInput input =
                benchmark_input(representative_round, kind, rng);
            const PersistentState before = g_state;
            const auto begin = Clock::now();
            const GameOutput output = moveDecision(&input);
            const auto end = Clock::now();
            const std::uint64_t total_ns = elapsed_ns(begin, end);
            const PersistentState after = g_state;

            if (!legal(output)) {
                ++illegal_outputs;
            }
            for (int action : output.actions) {
                output_checksum = output_checksum * 7U +
                                  static_cast<std::uint64_t>(action + 1);
            }

            total.add(total_ns);
            by_kind[bucket_index][kind].add(total_ns);
            by_bucket[bucket_index].add(total_ns);

            const HotTiming timing = measure_hot_stages(input, before, output);
            if (std::memcmp(&timing.output, &output, sizeof(GameOutput)) != 0) {
                ++hot_mismatches;
            }
            hot[bucket_index].add(timing.observe_ns, timing.model_ns,
                                  timing.paths_ns, timing.joint_ns,
                                  timing.vision_ns);
            // Restore the exact state produced by the real public call.  This
            // makes the internal measurement observational and order-stable.
            g_state = after;
        }
    }

    std::cout << "CONFIG samples_per_bucket=" << samples_per_bucket
              << " warmup_samples=" << warmup_samples
              << " measured_samples=" << total.values.size()
              << " buckets=early,middle,late kinds=0,1,2\n";
    for (int bucket_index = 0; bucket_index < BUCKET_COUNT; ++bucket_index) {
        const char* name = bucket_name(static_cast<RoundBucket>(bucket_index));
        for (int kind = 0; kind < KIND_COUNT; ++kind) {
            std::cout << "COLD bucket=" << name << " kind=" << kind
                      << " ns=" << cold_start_ns[bucket_index][kind] << '\n';
        }
        print_distribution(std::string("DIST bucket=") + name + " kind=all",
                           by_bucket[bucket_index]);
        for (int kind = 0; kind < KIND_COUNT; ++kind) {
            print_distribution(std::string("DIST bucket=") + name +
                                   " kind=" + std::to_string(kind),
                               by_kind[bucket_index][kind]);
        }
        print_phase(name, "observe", hot[bucket_index].observe);
        print_phase(name, "model", hot[bucket_index].model);
        print_phase(name, "paths_both", hot[bucket_index].paths);
        print_phase(name, "joint_candidates", hot[bucket_index].joint);
        print_phase(name, "vision_postprocess", hot[bucket_index].vision);
    }
    print_distribution("SUMMARY", total);
    std::cout << "checksum=" << output_checksum
              << " illegal_outputs=" << illegal_outputs
              << " hot_mismatches=" << hot_mismatches << '\n';

    return illegal_outputs == 0 && hot_mismatches == 0 ? 0 : 1;
}
