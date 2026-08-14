#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>

#include "../player.cpp"

namespace {

GameInput blank_input() {
    GameInput input{};
    input.round = 0;
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{0, 0};
    input.my_units_gold[0] = 0;
    input.my_units_gold[1] = 0;
    input.gold_opp = 0;
    input.visible_enemies[0] = Position{-1, -1};
    input.visible_enemies[1] = Position{-1, -1};
    input.num_visible_npcs = 0;
    for (int index = 0; index < MAX_NPCS; ++index) {
        input.visible_npcs[index].id = 0;
        input.visible_npcs[index].pos = Position{-1, -1};
    }
    input.snapshot_valid = 0;
    input.snapshot.window_begin = -1;
    input.snapshot.window_end = -1;
    return input;
}

GameInput fog_input() {
    GameInput input = blank_input();
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            input.grid[row][col] = TERRAIN_UNKNOWN;
        }
    }
    return input;
}

void reveal_view(GameInput& input, const Position& center) {
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            if (absolute_difference(center.row, row) <= VIEW_RADIUS &&
                absolute_difference(center.col, col) <= VIEW_RADIUS) {
                input.grid[row][col] = TERRAIN_FREE;
            }
        }
    }
}

void add_snapshot(GameInput& input, const int hot_region) {
    input.snapshot_valid = 1;
    input.snapshot.window_begin = input.round;
    input.snapshot.window_end = input.round;
    for (int index = 0; index < REGION_COUNT; ++index) {
        input.snapshot.regions[index].id = index + 1;
    }
    input.snapshot.regions[hot_region].gold_remaining = 400;
    input.snapshot.regions[hot_region].gold_generated = 300;
    input.snapshot.regions[hot_region].gold_collected = 0;
    input.snapshot.regions[hot_region].occupants = 0;
}

void set_snapshot_region(GameInput& input, const int region,
                         const int generated, const int collected,
                         const int remaining, const int occupants) {
    input.snapshot_valid = 1;
    input.snapshot.window_begin = input.round;
    input.snapshot.window_end = input.round;
    for (int index = 0; index < REGION_COUNT; ++index) {
        input.snapshot.regions[index].id = index + 1;
    }
    RegionStat& stat = input.snapshot.regions[region];
    stat.gold_generated = generated;
    stat.gold_collected = collected;
    stat.gold_remaining = remaining;
    stat.occupants = occupants;
}

bool output_equal(const GameOutput& lhs, const GameOutput& rhs) {
    return std::memcmp(&lhs, &rhs, sizeof(GameOutput)) == 0;
}

bool plan_fields_equal(const GameOutput& lhs, const GameOutput& rhs) {
    return std::memcmp(lhs.actions, rhs.actions, sizeof(lhs.actions)) == 0 &&
           lhs.k == rhs.k && lhs.order == rhs.order;
}

bool output_is_legal(const GameOutput& output) {
    for (int index = 0; index < S; ++index) {
        if (output.actions[index] < 0 || output.actions[index] >= ACTION_COUNT) {
            return false;
        }
    }
    return output.k >= 0 && output.k <= S &&
           (output.order == 0 || output.order == 1) &&
           output.vp >= 0 && output.vp <= 2;
}

bool check(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        return false;
    }
    return true;
}

bool test_repeated_pickup() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 7};
    input.my_units[1] = Position{0, 0};
    input.grid[8][8] = 10;

    const Model model = make_model(&input);
    const int actions[S] = {3, 2, 3, 2, 3, 4};
    const Candidate candidate = evaluate_candidate(model, actions, 6, 0);

    bool ok = true;
    ok = check(candidate.collected == 10,
               "10 gold must be collected as 7 + 2 + 1") && ok;
    ok = check(candidate.final_gold == 10,
               "repeated entry must exhaust the visible gold") && ok;

    const GameOutput output = moveDecision(&input);
#if GOLDRUSH_TURBO_PLANNER
    ok = check(output_is_legal(output),
               "turbo repeated-pickup output must be legal") &&
         ok;
#else
    ok = check(output.k == 5,
               "planner must allocate five steps to the role beside the large gold") &&
         ok;
#endif
    ok = check(output_is_legal(output), "repeated-pickup output must be legal") && ok;
    return ok;
}

bool test_fast_search_reaches_six_step_gold() {
    GameInput input = blank_input();
#if GOLDRUSH_TURBO_PLANNER
    // Turbo only promises dynamic cells inside the two current radius-2
    // views; keep this public quality case legal under that contract.
    input.my_units[0] = Position{8, 6};
#else
    input.my_units[0] = Position{8, 2};
#endif
    input.my_units[1] = Position{0, 0};
    input.grid[8][8] = 100;

    const GameOutput output = moveDecision(&input);
    const GameOutput repeated = moveDecision(&input);
    const Model model = make_model_with_memory(&input, &g_state);
    Simulation simulation = make_simulation(model);
    const SimulationStats stats =
        simulate(model, output.actions, output.k, output.order, simulation);

    bool ok = true;
    ok = check(output_is_legal(output),
               "six-step gold-search output must be legal") &&
         ok;
    ok = check(output_equal(output, repeated),
               "finite candidate generation must be byte-deterministic") &&
         ok;
    ok = check(output.k == 6 && stats.collected > 0 &&
                   same_position(simulation.positions[0], Position{8, 8}),
               "finite search must preserve a six-step path to visible high-value gold") &&
         ok;
    return ok;
}

[[maybe_unused]] bool test_fast_search_balances_safe_exploration() {
    GameInput input = fog_input();
    input.my_units[0] = Position{8, 4};
    input.my_units[1] = Position{8, 12};
    reveal_view(input, input.my_units[0]);
    reveal_view(input, input.my_units[1]);

    const GameOutput output = moveDecision(&input);
    const Model model = make_model_with_memory(&input, &g_state);
    Simulation simulation = make_simulation(model);
    const SimulationStats stats =
        simulate(model, output.actions, output.k, output.order, simulation);

    bool ok = true;
    ok = check(output_is_legal(output),
               "balanced exploration output must be legal") &&
         ok;
    ok = check(output.k >= 1 && output.k <= 5,
               "safe two-sided exploration must allocate actions to both roles") &&
         ok;
    ok = check(!same_position(simulation.positions[0], model.starts[0]) &&
                   !same_position(simulation.positions[1], model.starts[1]) &&
                   stats.moved_steps >= 2 &&
                   model.unknown_view_count[simulation.positions[0].row]
                                           [simulation.positions[0].col] >
                       model.unknown_view_count[model.starts[0].row]
                                               [model.starts[0].col] &&
                   model.unknown_view_count[simulation.positions[1].row]
                                           [simulation.positions[1].col] >
                       model.unknown_view_count[model.starts[1].row]
                                               [model.starts[1].col],
               "safe two-sided exploration must advance both role views") &&
         ok;
    return ok;
}

bool test_bounded_balanced_allocation() {
    bool ok = true;

    GameInput exploration = fog_input();
    exploration.my_units[0] = Position{8, 4};
    exploration.my_units[1] = Position{8, 12};
    reveal_view(exploration, exploration.my_units[0]);
    reveal_view(exploration, exploration.my_units[1]);
    const GameOutput exploration_output = moveDecision(&exploration);
    const Model exploration_model =
        make_model_with_memory(&exploration, &g_state);
    Simulation exploration_simulation = make_simulation(exploration_model);
    const SimulationStats exploration_stats = simulate(
        exploration_model, exploration_output.actions, exploration_output.k,
        exploration_output.order, exploration_simulation);
    ok = check(exploration_output.k >= 1 && exploration_output.k <= 5 &&
                   exploration_stats.actor_moved_steps[0] > 0 &&
                   exploration_stats.actor_moved_steps[1] > 0,
               "safe exploration must give both actors successful movement") &&
         ok;

    GameInput dual_gold = blank_input();
    dual_gold.my_units[0] = Position{8, 7};
    dual_gold.my_units[1] = Position{0, 1};
    dual_gold.grid[8][8] = 10;
    dual_gold.grid[0][0] = 10;
    const GameOutput dual_gold_output = moveDecision(&dual_gold);
    const Model dual_gold_model =
        make_model_with_memory(&dual_gold, &g_state);
    Simulation dual_gold_simulation = make_simulation(dual_gold_model);
    const SimulationStats dual_gold_stats =
        simulate(dual_gold_model, dual_gold_output.actions,
                 dual_gold_output.k, dual_gold_output.order,
                 dual_gold_simulation);
    ok = check(dual_gold_output.k >= 1 && dual_gold_output.k <= 5 &&
                   dual_gold_stats.actor_moved_steps[0] > 0 &&
                   dual_gold_stats.actor_moved_steps[1] > 0 &&
                   dual_gold_stats.collected >= 14,
               "two reachable gold piles must keep both actors active without losing collection") &&
         ok;

    GameInput six_step = blank_input();
#if GOLDRUSH_TURBO_PLANNER
    six_step.my_units[0] = Position{8, 6};
#else
    six_step.my_units[0] = Position{8, 2};
#endif
    six_step.my_units[1] = Position{0, 0};
    six_step.grid[8][8] = 100;
    const GameOutput six_step_output = moveDecision(&six_step);
    const Model six_step_model =
        make_model_with_memory(&six_step, &g_state);
    Simulation six_step_simulation = make_simulation(six_step_model);
    const SimulationStats six_step_stats = simulate(
        six_step_model, six_step_output.actions, six_step_output.k,
        six_step_output.order, six_step_simulation);
    ok = check(six_step_output.k == S && six_step_stats.collected > 0 &&
                   same_position(six_step_simulation.positions[0],
                                 Position{8, 8}),
               "a uniquely valuable six-step route must retain an extreme split") &&
         ok;

    GameInput blocked = six_step;
    blocked.grid[0][1] = TERRAIN_WALL;
    blocked.grid[1][0] = TERRAIN_WALL;
    const GameOutput blocked_output = moveDecision(&blocked);
    const Model blocked_model = make_model_with_memory(&blocked, &g_state);
    Simulation blocked_simulation = make_simulation(blocked_model);
    const SimulationStats blocked_stats =
        simulate(blocked_model, blocked_output.actions, blocked_output.k,
                 blocked_output.order, blocked_simulation);
    ok = check(blocked_output.k == S && blocked_stats.collected > 0 &&
                   blocked_stats.actor_moved_steps[1] == 0,
               "a wall-bound teammate must not be forced an action allocation") &&
         ok;

    for (int hazard = 0; hazard < 3; ++hazard) {
        GameInput risky = blank_input();
        risky.my_units[0] = Position{8, 8};
        risky.my_units[1] = Position{0, 0};
        risky.my_units_gold[1] = 100;
        risky.grid[1][0] = TERRAIN_WALL;
        if (hazard == 0) {
            risky.grid[0][1] = -3;
        } else if (hazard == 1) {
            risky.num_visible_npcs = 3;
            for (int npc = 0; npc < 3; ++npc) {
                risky.visible_npcs[npc].id = npc + 1;
                risky.visible_npcs[npc].pos = Position{0, 1};
            }
        } else {
            risky.visible_enemies[0] = Position{0, 1};
        }
        const GameOutput risky_output = moveDecision(&risky);
        const Model risky_model = make_model_with_memory(&risky, &g_state);
        Simulation risky_simulation = make_simulation(risky_model);
        const SimulationStats risky_stats =
            simulate(risky_model, risky_output.actions, risky_output.k,
                     risky_output.order, risky_simulation);
        ok = check(risky_stats.bomb_loss == 0 &&
                       risky_stats.trample_loss == 0 &&
                       risky_stats.actor_moved_steps[1] == 0,
                   "shared-activity preference must not force bomb, NPC, or visible-enemy risk") &&
             ok;
    }

    SimulationStats asymmetric{};
    asymmetric.actor_moved_steps[0] = 1;
    asymmetric.actor_moved_steps[1] = 3;
    SimulationStats swapped = asymmetric;
    swapped.actor_moved_steps[0] = asymmetric.actor_moved_steps[1];
    swapped.actor_moved_steps[1] = asymmetric.actor_moved_steps[0];
    ok = check(shared_safe_activity_bonus(asymmetric) > 0 &&
                   shared_safe_activity_bonus(asymmetric) ==
                       shared_safe_activity_bonus(swapped),
               "shared-activity value must be invariant under actor exchange") &&
         ok;
    SimulationStats unsafe_activity = asymmetric;
    unsafe_activity.unsafe_steps = 1;
    ok = check(shared_safe_activity_bonus(unsafe_activity) == 0,
               "an explicit hazard must suppress the shared-activity value") &&
         ok;

    Candidate economic_winner{};
    Candidate strategic_balanced{};
    economic_winner.k = S;
    strategic_balanced.k = 3;
    economic_winner.future_value = 1;
    strategic_balanced.strategy_value = 1000000;
    ok = check(better_candidate(economic_winner, strategic_balanced) &&
                   !better_candidate(strategic_balanced, economic_winner),
               "balanced strategy must not override even a future-gold difference") &&
         ok;

    GameInput labeled = blank_input();
    labeled.my_units[0] = Position{8, 7};
    labeled.my_units[1] = Position{8, 9};
    labeled.my_units_gold[0] = 30;
    labeled.my_units_gold[1] = 5;
    labeled.grid[8][6] = 10;
    labeled.grid[8][10] = 10;
    const GameOutput labeled_output = moveDecision(&labeled);
    const Model labeled_model = make_model_with_memory(&labeled, &g_state);
    Simulation labeled_simulation = make_simulation(labeled_model);
    const SimulationStats labeled_stats =
        simulate(labeled_model, labeled_output.actions, labeled_output.k,
                 labeled_output.order, labeled_simulation);

    GameInput exchanged = labeled;
    exchanged.my_units[0] = labeled.my_units[1];
    exchanged.my_units[1] = labeled.my_units[0];
    exchanged.my_units_gold[0] = labeled.my_units_gold[1];
    exchanged.my_units_gold[1] = labeled.my_units_gold[0];
    const GameOutput exchanged_output = moveDecision(&exchanged);
    const Model exchanged_model =
        make_model_with_memory(&exchanged, &g_state);
    Simulation exchanged_simulation = make_simulation(exchanged_model);
    const SimulationStats exchanged_stats = simulate(
        exchanged_model, exchanged_output.actions, exchanged_output.k,
        exchanged_output.order, exchanged_simulation);
    ok = check(labeled_output.k == S - exchanged_output.k &&
                   labeled_stats.actor_moved_steps[0] ==
                       exchanged_stats.actor_moved_steps[1] &&
                   labeled_stats.actor_moved_steps[1] ==
                       exchanged_stats.actor_moved_steps[0] &&
                   labeled_stats.collected == exchanged_stats.collected &&
                   same_position(labeled_simulation.positions[0],
                                 exchanged_simulation.positions[1]) &&
                   same_position(labeled_simulation.positions[1],
                                 exchanged_simulation.positions[0]),
               "exchanging actor positions and held gold must exchange the chosen allocation") &&
         ok;

    return ok;
}

#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
bool fast_public_route_safe(const GameInput& input,
                            const GameOutput& output) {
    Position positions[2] = {input.my_units[0], input.my_units[1]};
    const int lengths[2] = {output.k, S - output.k};
    const int actors[2] = {output.order, 1 - output.order};
    for (int sequence = 0; sequence < 2; ++sequence) {
        const int actor = actors[sequence];
        for (int local_step = 0; local_step < lengths[actor]; ++local_step) {
            const int index = actor == 0 ? local_step : output.k + local_step;
            const int action = output.actions[index];
            if (action == 4) {
                continue;
            }
            if (action < 0 || action >= ACTION_COUNT) {
                return false;
            }
            const Position target{positions[actor].row + DR[action],
                                  positions[actor].col + DC[action]};
            if (!in_bounds(target.row, target.col) ||
                same_position(target, positions[1 - actor])) {
                return false;
            }
            const int cell = input.grid[target.row][target.col];
            if (cell == TERRAIN_WALL || cell == -3) {
                return false;
            }
            for (const Position& enemy : input.visible_enemies) {
                if (same_position(target, enemy)) {
                    return false;
                }
            }
            int npc_count = 0;
            const int npc_limit =
                clamp_int(input.num_visible_npcs, 0, MAX_NPCS);
            for (int npc = 0; npc < npc_limit; ++npc) {
                if (same_position(target, input.visible_npcs[npc].pos)) {
                    ++npc_count;
                }
            }
            if (npc_count >= 3) {
                return false;
            }
            positions[actor] = target;
        }
    }
    return true;
}

SimulationStats simulate_public_fast_output(const GameInput& input,
                                            const GameOutput& output,
                                            Simulation& simulation) {
#if GOLDRUSH_TURBO_PLANNER
    const Model model = make_model_with_memory(&input, nullptr);
#else
    const Model model = make_model_with_memory(&input, &g_state);
#endif
    simulation = make_simulation(model);
    return simulate(model, output.actions, output.k, output.order,
                    simulation);
}

bool test_fast_public_safety_and_targeting() {
    bool ok = true;
    int quality_cases = 0;
    int quality_legal = 0;
    int quality_risk_violations = 0;
    long long quality_collected = 0;
    int quality_moved = 0;
    GameInput base = blank_input();
    base.my_units[0] = Position{8, 8};
    base.my_units[1] = Position{0, 0};
    base.grid[8][10] = 50;

    auto check_safe_case = [&ok, &quality_cases, &quality_legal,
                            &quality_risk_violations, &quality_collected,
                            &quality_moved](const GameInput& input,
                                            const char* label) {
#if GOLDRUSH_TURBO_PLANNER
        const PersistentState before_state = g_state;
#endif
        const GameOutput output = moveDecision(&input);
#if GOLDRUSH_TURBO_PLANNER
        const bool state_unchanged =
            std::memcmp(&g_state, &before_state, sizeof(g_state)) == 0;
#endif
        ++quality_cases;
        const bool is_legal = output_is_legal(output);
        const bool is_safe = fast_public_route_safe(input, output);
        if (is_legal) {
            ++quality_legal;
        }
        if (!is_safe) {
            ++quality_risk_violations;
        }
        Simulation simulation{};
        const SimulationStats stats =
            simulate_public_fast_output(input, output, simulation);
        quality_collected += stats.collected;
        quality_moved += stats.moved_steps;
        ok = check(is_legal, label) && ok;
        ok = check(is_safe,
                   "fast public route must avoid the declared hazard") &&
             ok;
#if GOLDRUSH_TURBO_PLANNER
        ok = check(state_unchanged, "turbo must not mutate persistent state") &&
             ok;
        ok = check(output.vp == 0, "turbo must never purchase vision") && ok;
#endif
    };

    GameInput wall = base;
    wall.grid[8][9] = TERRAIN_WALL;
    check_safe_case(wall, "fast wall case output must be legal");

    GameInput bomb = base;
    bomb.grid[8][9] = -3;
    check_safe_case(bomb, "fast bomb case output must be legal");

    GameInput enemy = base;
    enemy.visible_enemies[0] = Position{8, 9};
    check_safe_case(enemy, "fast enemy case output must be legal");

    GameInput npc = base;
    npc.num_visible_npcs = 3;
    for (int index = 0; index < 3; ++index) {
        npc.visible_npcs[index].id = index + 1;
        npc.visible_npcs[index].pos = Position{8, 9};
    }
    check_safe_case(npc, "fast NPC case output must be legal");

    GameInput teammate = base;
    teammate.my_units[1] = Position{8, 9};
    check_safe_case(teammate, "fast teammate case output must be legal");

    GameInput piles = blank_input();
    piles.my_units[0] = Position{8, 8};
    piles.my_units[1] = Position{0, 0};
    piles.grid[8][9] = 6;
#if GOLDRUSH_TURBO_PLANNER
    // Keep both dynamic cells inside actor 0's legal radius-2 view.
    piles.grid[8][10] = 100;
#else
    piles.grid[8][11] = 100;
#endif
#if GOLDRUSH_TURBO_PLANNER
    const PersistentState piles_before_state = g_state;
#endif
    const GameOutput piles_output = moveDecision(&piles);
#if GOLDRUSH_TURBO_PLANNER
    ok = check(std::memcmp(&g_state, &piles_before_state, sizeof(g_state)) == 0,
               "turbo piles decision must not mutate persistent state") &&
         ok;
#endif
    Simulation piles_simulation{};
    const SimulationStats piles_stats = simulate_public_fast_output(
        piles, piles_output, piles_simulation);
    ++quality_cases;
    if (output_is_legal(piles_output)) {
        ++quality_legal;
    }
    if (!fast_public_route_safe(piles, piles_output)) {
        ++quality_risk_violations;
    }
    quality_collected += piles_stats.collected;
    quality_moved += piles_stats.moved_steps;
    ok = check(piles_stats.collected > 6,
               "fast target scoring must collect more than the complete near small pile") &&
         ok;
    ok = check(fast_target_collection_estimate(100, 3) > pickup_amount(100),
               "fast target estimate must account for bounded repeated visits") &&
         ok;

    GameInput blocked_gold = blank_input();
    blocked_gold.my_units[0] = Position{8, 8};
    blocked_gold.my_units[1] = Position{0, 0};
    blocked_gold.grid[7][8] = 10;
    blocked_gold.grid[8][10] = 100;
    blocked_gold.num_visible_npcs = 3;
    for (int index = 0; index < 3; ++index) {
        blocked_gold.visible_npcs[index].id = index + 1;
        blocked_gold.visible_npcs[index].pos = Position{8, 10};
    }
    const GameOutput blocked_gold_output = moveDecision(&blocked_gold);
    Simulation blocked_gold_simulation{};
    const SimulationStats blocked_gold_stats = simulate_public_fast_output(
        blocked_gold, blocked_gold_output, blocked_gold_simulation);
    ++quality_cases;
    if (output_is_legal(blocked_gold_output)) {
        ++quality_legal;
    }
    if (!fast_public_route_safe(blocked_gold, blocked_gold_output)) {
        ++quality_risk_violations;
    }
    quality_collected += blocked_gold_stats.collected;
    quality_moved += blocked_gold_stats.moved_steps;
    ok = check(blocked_gold_stats.collected >= pickup_amount(10) &&
                   fast_public_route_safe(blocked_gold, blocked_gold_output),
               "a high-value NPC-blocked pile must yield to safe visible gold") &&
         ok;
#if GOLDRUSH_TURBO_PLANNER
    TurboTarget blocked_gold_targets[2]{};
    turbo_find_targets(blocked_gold, blocked_gold_targets);
    ok = check(blocked_gold_targets[0].valid &&
                   same_position(blocked_gold_targets[0].position,
                                 Position{7, 8}),
               "turbo target scan must exclude a 3-NPC gold cell") &&
         ok;
#endif

    GameInput shared = blank_input();
    shared.my_units[0] = Position{8, 7};
    shared.my_units[1] = Position{8, 9};
    shared.grid[8][8] = 100;
#if GOLDRUSH_TURBO_PLANNER
    const PersistentState shared_before_state = g_state;
#endif
    const GameOutput shared_output = moveDecision(&shared);
#if GOLDRUSH_TURBO_PLANNER
    ok = check(std::memcmp(&g_state, &shared_before_state, sizeof(g_state)) == 0,
               "turbo shared-target decision must not mutate persistent state") &&
         ok;
#endif
    Simulation shared_simulation{};
    const SimulationStats shared_stats =
        simulate_public_fast_output(shared, shared_output, shared_simulation);
    ++quality_cases;
    if (output_is_legal(shared_output)) {
        ++quality_legal;
    }
    if (!fast_public_route_safe(shared, shared_output)) {
        ++quality_risk_violations;
    }
    quality_collected += shared_stats.collected;
    quality_moved += shared_stats.moved_steps;
    ok = check(shared_stats.collected >= pickup_amount(100) &&
                   shared_stats.collected <= shared.grid[8][8],
               "shared target must provide pickup without duplicate counting") &&
         ok;
#if GOLDRUSH_TURBO_PLANNER
    Position shared_visited[2 * S]{};
    int shared_remaining[2 * S]{};
    int shared_visited_count = 0;
    TurboCandidate shared_candidate{};
    const int first_pickup = static_cast<int>(pickup_amount(100));
    const int second_pickup =
        static_cast<int>(pickup_amount(100 - first_pickup));
    turbo_collect(shared, Position{8, 8}, shared_visited, shared_remaining,
                  shared_visited_count, shared_candidate);
    turbo_collect(shared, Position{8, 8}, shared_visited, shared_remaining,
                  shared_visited_count, shared_candidate);
    ok = check(shared_visited_count == 1 &&
                   shared_remaining[0] == 100 - first_pickup - second_pickup &&
                   shared_candidate.collected == first_pickup + second_pickup,
               "turbo shared log must retain one pile and apply two legal pickups") &&
         ok;
#endif

    GameInput blocked_actor = blank_input();
    blocked_actor.my_units[0] = Position{8, 8};
    blocked_actor.my_units[1] = Position{8, 10};
    blocked_actor.grid[8][12] = 100;
    blocked_actor.grid[7][8] = TERRAIN_WALL;
    blocked_actor.grid[9][8] = TERRAIN_WALL;
    blocked_actor.grid[8][7] = TERRAIN_WALL;
    blocked_actor.grid[8][9] = TERRAIN_WALL;
#if GOLDRUSH_TURBO_PLANNER
    const PersistentState blocked_before_state = g_state;
#endif
    const GameOutput blocked_actor_output = moveDecision(&blocked_actor);
#if GOLDRUSH_TURBO_PLANNER
    ok = check(std::memcmp(&g_state, &blocked_before_state, sizeof(g_state)) == 0,
               "turbo blocked decision must not mutate persistent state") &&
         ok;
#endif
    Simulation blocked_actor_simulation{};
    const SimulationStats blocked_actor_stats = simulate_public_fast_output(
        blocked_actor, blocked_actor_output, blocked_actor_simulation);
    ++quality_cases;
    if (output_is_legal(blocked_actor_output)) {
        ++quality_legal;
    }
    if (!fast_public_route_safe(blocked_actor, blocked_actor_output)) {
        ++quality_risk_violations;
    }
    quality_collected += blocked_actor_stats.collected;
    quality_moved += blocked_actor_stats.moved_steps;
    ok = check(blocked_actor_stats.actor_moved_steps[0] == 0 &&
                   blocked_actor_stats.actor_moved_steps[1] > 0 &&
                   blocked_actor_stats.collected >= pickup_amount(100),
                   "actor1 must retain a shared target when actor0 is unreachable") &&
         ok;
    std::cout << "QUALITY_SUMMARY cases=" << quality_cases
              << " legal=" << quality_legal
              << " known_risk_violations=" << quality_risk_violations
              << " simulated_collected=" << quality_collected
              << " successful_moves=" << quality_moved << '\n';
    ok = check(quality_legal == quality_cases,
               "quality corpus must have only legal outputs") &&
         ok;
    ok = check(quality_risk_violations == 0,
               "quality corpus must have no known-risk route violations") &&
         ok;
    ok = check(quality_collected > 0 && quality_moved > 0,
               "quality corpus must demonstrate immediate pickup and movement") &&
         ok;
    return ok;
}
#endif

#if GOLDRUSH_TURBO_PLANNER
bool test_turbo_snapshot_id_mapping() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{8, 9};
    input.snapshot_valid = 1;
    for (int index = 0; index < REGION_COUNT; ++index) {
        input.snapshot.regions[index].id = index + 1;
    }
    // Put the strongest right-region record in slot zero and move the weak
    // center record to slot four. Correct code must use id, not array order.
    input.snapshot.regions[0].id = 5;
    input.snapshot.regions[0].gold_remaining = 1000;
    input.snapshot.regions[0].gold_generated = 1000;
    input.snapshot.regions[4].id = 1;

    const PersistentState before_state = g_state;
    const GameOutput output = moveDecision(&input);
    Simulation simulation{};
    simulate_public_fast_output(input, output, simulation);
    bool ok = true;
    ok = check(output_is_legal(output) && output.vp == 0,
               "turbo snapshot-id output must be legal with vp=0") &&
         ok;
    ok = check(std::memcmp(&g_state, &before_state, sizeof(g_state)) == 0,
               "turbo snapshot-id decision must not mutate persistent state") &&
         ok;
    ok = check(simulation.positions[0].col > input.my_units[0].col &&
                   simulation.positions[1].col > input.my_units[1].col,
               "snapshot id=5 must direct both routes toward the right region") &&
         ok;
    return ok;
}

bool turbo_visible_from(const Position& position, const Position& center) {
    return absolute_difference(position.row, center.row) <= VIEW_RADIUS &&
           absolute_difference(position.col, center.col) <= VIEW_RADIUS;
}

bool turbo_legal_visible(const Position& position, const Position& first,
                         const Position& second) {
    return turbo_visible_from(position, first) ||
           turbo_visible_from(position, second);
}

class TurboWindowRng {
public:
    explicit TurboWindowRng(const std::uint32_t seed) : state_(seed) {}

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

bool turbo_position_available(const Position& candidate,
                              const GameInput& input, const int enemy_count,
                              const int npc_count) {
    if (!turbo_legal_visible(candidate, input.my_units[0],
                             input.my_units[1]) ||
        same_position(candidate, input.my_units[0]) ||
        same_position(candidate, input.my_units[1])) {
        return false;
    }
    for (int index = 0; index < enemy_count; ++index) {
        if (same_position(candidate, input.visible_enemies[index])) {
            return false;
        }
    }
    for (int index = 0; index < npc_count; ++index) {
        if (same_position(candidate, input.visible_npcs[index].pos)) {
            return false;
        }
    }
    return true;
}

Position turbo_random_visible_position(TurboWindowRng& rng,
                                       const GameInput& input,
                                       const int enemy_count,
                                       const int npc_count) {
    for (int attempt = 0; attempt < 64; ++attempt) {
        const Position center = rng.below(2) == 0 ? input.my_units[0]
                                                   : input.my_units[1];
        const Position candidate{
            clamp_int(center.row + rng.below(5) - VIEW_RADIUS, 0,
                      GRID_SIZE - 1),
            clamp_int(center.col + rng.below(5) - VIEW_RADIUS, 0,
                      GRID_SIZE - 1)};
        if (turbo_position_available(candidate, input, enemy_count,
                                     npc_count)) {
            return candidate;
        }
    }
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const Position candidate{row, col};
            if (turbo_position_available(candidate, input, enemy_count,
                                         npc_count)) {
                return candidate;
            }
        }
    }
    return Position{0, 0};
}

GameInput turbo_legal_window_input(TurboWindowRng& rng, const int index) {
    GameInput input = blank_input();
    const int pattern = index & 3;
    if (pattern == 0) {
        input.my_units[0] = Position{0, 0};
        input.my_units[1] = Position{16, 16};
    } else if (pattern == 1) {
        input.my_units[0] = Position{0, 2};
        input.my_units[1] = Position{0, 4};
    } else if (pattern == 2) {
        input.my_units[0] = Position{8, 8};
        input.my_units[1] = Position{8, 10};
    } else {
        input.my_units[0] = Position{8, 2};
        input.my_units[1] = Position{8, 14};
    }
    if (index >= 4) {
        input.my_units[0] = Position{rng.below(GRID_SIZE),
                                     rng.below(GRID_SIZE)};
        do {
            input.my_units[1] = Position{rng.below(GRID_SIZE),
                                         rng.below(GRID_SIZE)};
        } while (same_position(input.my_units[0], input.my_units[1]));
    }
    input.round = index % (VISION_LAST_ROUND + 1);
    input.my_units_gold[0] = rng.below(501);
    input.my_units_gold[1] = rng.below(501);
    input.gold_opp = rng.below(1001);

    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const Position position{row, col};
            if (!turbo_legal_visible(position, input.my_units[0],
                                     input.my_units[1])) {
                input.grid[row][col] = TERRAIN_UNKNOWN;
                continue;
            }
            const int roll = rng.below(100);
            if (roll < 12) {
                input.grid[row][col] = TERRAIN_WALL;
            } else if (roll < 17) {
                input.grid[row][col] = -3;
            } else if (roll < 47) {
                input.grid[row][col] = 1 + rng.below(100);
            } else {
                input.grid[row][col] = TERRAIN_FREE;
            }
        }
    }
    input.grid[input.my_units[0].row][input.my_units[0].col] = TERRAIN_FREE;
    input.grid[input.my_units[1].row][input.my_units[1].col] = TERRAIN_FREE;

    input.visible_enemies[0] = Position{-1, -1};
    input.visible_enemies[1] = Position{-1, -1};
    const int enemy_count = rng.below(3);
    for (int enemy = 0; enemy < enemy_count; ++enemy) {
        Position position =
            turbo_random_visible_position(rng, input, enemy, 0);
        input.visible_enemies[enemy] = position;
        input.grid[position.row][position.col] = TERRAIN_FREE;
    }

    input.num_visible_npcs = rng.below(MAX_NPCS + 1);
    for (int npc = 0; npc < MAX_NPCS; ++npc) {
        input.visible_npcs[npc].id = npc < input.num_visible_npcs ? npc + 1 : 0;
        if (npc < input.num_visible_npcs) {
            input.visible_npcs[npc].pos =
                turbo_random_visible_position(rng, input, enemy_count, npc);
            input.grid[input.visible_npcs[npc].pos.row]
                      [input.visible_npcs[npc].pos.col] = TERRAIN_FREE;
        } else {
            input.visible_npcs[npc].pos = Position{-1, -1};
        }
    }
    return input;
}

void turbo_full_reference_targets(const GameInput& input,
                                  TurboTarget targets[2]) {
    targets[0] = TurboTarget{input.my_units[0], 0, false};
    targets[1] = TurboTarget{input.my_units[1], 0, false};
    for (int row = 0; row < GRID_SIZE; ++row) {
        for (int col = 0; col < GRID_SIZE; ++col) {
            const int amount = input.grid[row][col];
            if (amount <= 0 || turbo_visible_enemy_at(input, row, col) ||
                turbo_visible_npc_count(input, row, col) >= 3) {
                continue;
            }
            for (int actor = 0; actor < 2; ++actor) {
                const Position origin = input.my_units[actor];
                const int distance = absolute_difference(origin.row, row) +
                                     absolute_difference(origin.col, col);
                if (distance > S) {
                    continue;
                }
                const long long score =
                    turbo_collection_estimate(amount, distance) * 1000LL -
                    distance * 17LL;
                TurboTarget& best = targets[actor];
                if (!best.valid || score > best.value ||
                    (score == best.value &&
                     (row < best.position.row ||
                      (row == best.position.row && col < best.position.col)))) {
                    best.position = Position{row, col};
                    best.value = score;
                    best.valid = true;
                }
            }
        }
    }
}

bool turbo_target_equal(const TurboTarget& lhs, const TurboTarget& rhs) {
    return lhs.valid == rhs.valid && lhs.value == rhs.value &&
           same_position(lhs.position, rhs.position);
}

bool test_turbo_visible_window_equivalence() {
    constexpr int INPUTS = 20000;
    constexpr std::uint32_t SEED = 0x4f1bbcdcU;
    std::uint64_t first_checksum = 0;
    std::uint64_t second_checksum = 0;
    int edge_cases = 0;
    int overlap_cases = 0;
    int separated_cases = 0;
    int gold_cells = 0;
    int npc_cases = 0;
    int enemy_cases = 0;
    bool ok = true;

    for (int pass = 0; pass < 2; ++pass) {
        TurboWindowRng rng(SEED);
        std::uint64_t checksum = 0;
        for (int index = 0; index < INPUTS; ++index) {
            const GameInput input = turbo_legal_window_input(rng, index);
            if (pass == 0) {
                const bool edge = input.my_units[0].row == 0 ||
                                  input.my_units[0].row == GRID_SIZE - 1 ||
                                  input.my_units[0].col == 0 ||
                                  input.my_units[0].col == GRID_SIZE - 1 ||
                                  input.my_units[1].row == 0 ||
                                  input.my_units[1].row == GRID_SIZE - 1 ||
                                  input.my_units[1].col == 0 ||
                                  input.my_units[1].col == GRID_SIZE - 1;
                const bool overlap =
                    turbo_visible_from(input.my_units[0], input.my_units[1]) ||
                    turbo_visible_from(input.my_units[1], input.my_units[0]);
                edge_cases += edge ? 1 : 0;
                overlap_cases += overlap ? 1 : 0;
                separated_cases += overlap ? 0 : 1;
                for (int row = 0; row < GRID_SIZE; ++row) {
                    for (int col = 0; col < GRID_SIZE; ++col) {
                        gold_cells += input.grid[row][col] > 0 ? 1 : 0;
                    }
                }
                npc_cases += input.num_visible_npcs > 0 ? 1 : 0;
                enemy_cases += in_bounds(input.visible_enemies[0].row,
                                         input.visible_enemies[0].col)
                                   ? 1
                                   : 0;
            }
            TurboTarget reference[2]{};
            TurboTarget optimized[2]{};
            turbo_full_reference_targets(input, reference);
            turbo_find_targets(input, optimized);
            ok = check(turbo_target_equal(reference[0], optimized[0]) &&
                           turbo_target_equal(reference[1], optimized[1]),
                       "Turbo visible-window targets must match full reference") &&
                 ok;

            const GameOutput actual = moveDecision(&input);
            const GameOutput expected =
                turbo_plan_from_targets(&input, reference);
            ok = check(output_equal(actual, expected),
                       "Turbo visible-window output must match full reference") &&
                 ok;
            if (!output_is_legal(actual)) {
                ok = check(false, "Turbo visible-window output must be legal") &&
                     ok;
            }
            for (int action : actual.actions) {
                checksum = checksum * 11U +
                           static_cast<std::uint64_t>(action + 1);
            }
            checksum = checksum * 7U + static_cast<std::uint64_t>(actual.k + 1);
            checksum = checksum * 3U +
                       static_cast<std::uint64_t>(actual.order + 1);
        }
        if (pass == 0) {
            first_checksum = checksum;
        } else {
            second_checksum = checksum;
        }
    }
    std::cout << "TURBO_WINDOW_EQUIV inputs=" << INPUTS
              << " passes=2 checksum=" << first_checksum << '\n';
    ok = check(edge_cases > 0 && overlap_cases > 0 && separated_cases > 0 &&
                   gold_cells > 0 && npc_cases > 0 && enemy_cases > 0,
               "Turbo equivalence corpus must cover view/risk categories") &&
         ok;
    ok = check(first_checksum != 0 && first_checksum == second_checksum,
               "Turbo visible-window checksum must be stable") &&
         ok;
    return ok;
}
#endif

bool test_full_tie_prefers_successful_movement() {
    Candidate staying{};
    Candidate moving{};
    staying.k = 3;
    moving.k = 3;
    staying.order = 0;
    moving.order = 0;
    for (int index = 0; index < S; ++index) {
        staying.actions[index] = 4;
        moving.actions[index] = 4;
    }
    moving.actions[0] = 0;
    moving.moved_steps = 1;

    bool ok = true;
    ok = check(better_candidate(moving, staying),
               "a complete scoring tie must prefer more successful movement") &&
         ok;
    ok = check(!better_candidate(staying, moving),
               "lexicographic order must not restore a meaningless stay plan") &&
         ok;
    return ok;
}

bool test_collision_then_continue() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{8, 9};
    input.grid[9][8] = 10;

    const Model model = make_model(&input);
    const int actions[S] = {3, 1, 4, 4, 4, 4};
    const Candidate candidate = evaluate_candidate(model, actions, 2, 0);

    bool ok = true;
    ok = check(candidate.collected == 7,
               "a blocked first step must not cancel the later successful step") && ok;
    ok = check(candidate.moved_steps == 1,
               "only the post-collision step should have moved") && ok;
    return ok;
}

bool test_order_frees_square() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{8, 9};
    input.grid[8][9] = 10;

    const Model model = make_model(&input);
    const int actions[S] = {3, 3, 4, 4, 4, 4};
    const Candidate blocked_first = evaluate_candidate(model, actions, 1, 0);
    const Candidate freeing_first = evaluate_candidate(model, actions, 1, 1);

    bool ok = true;
    ok = check(blocked_first.final_gold == 0,
               "role 0 must be blocked while role 1 still occupies the square") &&
         ok;
    ok = check(freeing_first.final_gold == 7,
               "role 1 moving first must free its old square for role 0") &&
         ok;
    return ok;
}

bool test_planner_uses_order_and_split() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{8, 9};
    input.grid[8][9] = 10;
    input.grid[8][14] = 10;

    const GameOutput output = moveDecision(&input);
    bool ok = true;
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    ok = check(output_is_legal(output),
               "fast planner must keep shared-target output legal") &&
         ok;
#else
    ok = check(output.k == 1,
               "planner must give one freeing step to role 0 and five to role 1") &&
         ok;
    ok = check(output.order == 1,
               "the role occupying the target square must execute first") && ok;
#endif
    return ok;
}

bool test_bomb_tradeoff() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{0, 0};
    input.my_units_gold[0] = 20;
    input.grid[8][9] = -3;
    input.grid[8][10] = 10;

    const Model model = make_model(&input);
    const int through_bomb[S] = {3, 3, 4, 4, 4, 4};
    const int around_bomb[S] = {1, 3, 3, 0, 4, 4};
    const Candidate bomb_candidate =
        evaluate_candidate(model, through_bomb, 6, 0);
    const Candidate safe_candidate =
        evaluate_candidate(model, around_bomb, 6, 0);

    bool ok = true;
    ok = check(bomb_candidate.final_gold == 25,
               "bomb route must apply ceil(10% of 20) before the pickup") && ok;
    ok = check(safe_candidate.final_gold == 27,
               "safe detour must collect the gold without bomb loss") && ok;
    ok = check(safe_candidate.final_gold > bomb_candidate.final_gold,
               "planner score must prefer the higher net-gold route") && ok;
    return ok;
}

bool test_npc_trample() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{0, 0};
    input.my_units_gold[0] = 20;
    input.grid[8][9] = 10;
    input.num_visible_npcs = 3;
    for (int index = 0; index < 3; ++index) {
        input.visible_npcs[index].id = index + 1;
        input.visible_npcs[index].pos = Position{8, 9};
    }

    const Model model = make_model(&input);
    const int actions[S] = {3, 4, 4, 4, 4, 4};
    Simulation simulation = make_simulation(model);
    const SimulationStats stats = simulate(model, actions, 6, 0, simulation);

    bool ok = true;
    ok = check(stats.collected == 7,
               "NPC stomp must happen after the visible gold pickup") && ok;
    ok = check(stats.trample_loss == 2,
               "stomp loss must be ceil(5% of post-pickup 27)") && ok;
    ok = check(simulation.gold[0] == 25,
               "post-pickup stomp must leave 25 gold") && ok;
    return ok;
}

bool test_sparse_dynamic_log_consistency() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 7};
    input.my_units[1] = Position{0, 0};
    input.grid[8][8] = 10;
    input.grid[8][9] = -3;

    const Model model = make_model(&input);
    const int actions[S] = {3, 2, 3, 3, 2, 3};
    Simulation simulation = make_simulation(model);
    const SimulationStats stats = simulate(model, actions, 6, 0, simulation);

    bool ok = true;
    ok = check(stats.collected == 10,
               "sparse logging must preserve repeated same-cell pickup") &&
         ok;
    ok = check(stats.bomb_loss == 1 && simulation.gold[0] == 9,
               "sparse logging must preserve repeated bomb traversal") &&
         ok;
    ok = check(simulation.changed_count == 2 &&
                   dynamic_tile_at(model, simulation, 8, 8) == 0 &&
                   dynamic_tile_at(model, simulation, 8, 9) == 0,
               "each modified dynamic cell must have one stable log entry") &&
         ok;
    return ok;
}

bool test_enemy_timing_and_competition() {
    GameInput input = blank_input();
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{0, 0};
    input.visible_enemies[0] = Position{8, 9};
    input.grid[8][10] = 10;

    const Model model = make_model(&input);
    const int actions[S] = {3, 3, 4, 4, 4, 4};
    Simulation hard = make_simulation(model);
    const SimulationStats hard_stats =
        simulate(model, actions, 6, 0, hard, OUR_TURN_FIRST);
    Simulation soft = make_simulation(model);
    const SimulationStats soft_stats =
        simulate(model, actions, 6, 0, soft, OUR_TURN_SECOND);

    bool ok = true;
    ok = check(same_position(hard.positions[0], Position{8, 8}) &&
                   hard_stats.moved_steps == 0,
               "current enemy square must be hard occupied when we are first") &&
         ok;
    ok = check(same_position(soft.positions[0], Position{8, 10}) &&
                   soft_stats.collected == 7,
               "after the enemy acts, its original square must be enterable") &&
         ok;
    ok = check(model.enemy_reachable[8][10] > 0 &&
                   soft_stats.enemy_competition_penalty > 0,
               "enemy-reachable gold must carry bounded competition risk") &&
         ok;

    GameInput ranking = blank_input();
    ranking.visible_enemies[0] = Position{8, 14};
    ranking.grid[8][13] = 10;
    ranking.grid[8][5] = 10;
    const Model ranking_model = make_model(&ranking);
    const int near_actions[S] = {3, 3, 3, 3, 3, 4};
    const int far_actions[S] = {2, 2, 2, 4, 4, 4};
    const Candidate near =
        evaluate_candidate(ranking_model, near_actions, 6, 0);
    const Candidate far = evaluate_candidate(ranking_model, far_actions, 6, 0);
    ok = check(near.hard_final_gold == 7 && near.soft_final_gold < 7,
               "soft enemy timing must reduce the approximate value of near gold") &&
         ok;
    ok = check(far.final_gold > near.final_gold &&
                   !better_candidate(near, far),
               "enemy-near gold must change approximate candidate ordering") &&
         ok;
    return ok;
}

[[maybe_unused]] bool test_old_enemy_memory_is_soft_and_decays() {
    GameInput first = blank_input();
    first.visible_enemies[0] = Position{8, 9};
    moveDecision(&first);

    GameInput next = fog_input();
    next.round = 1;
    moveDecision(&next);
    const Model recent = make_model_with_memory(&next, &g_state);
    const int actions[S] = {3, 4, 4, 4, 4, 4};
    Simulation recent_simulation = make_simulation(recent);
    const SimulationStats recent_stats =
        simulate(recent, actions, 6, 0, recent_simulation);
    const int recent_soft = recent.enemy_memory_soft[8][9];

    GameInput old = fog_input();
    old.round = 8;
    moveDecision(&old);
    const Model old_model = make_model_with_memory(&old, &g_state);

    bool ok = true;
    ok = check(!recent.enemy_block[8][9] && recent_simulation.positions[0].col == 9,
               "old enemy memory must never hard-block its remembered square") &&
         ok;
    ok = check(recent_soft > old_model.enemy_memory_soft[8][9] &&
                   recent_stats.enemy_path_penalty > 0,
               "old enemy memory must remain only as a decaying soft prompt") &&
         ok;
    ok = check(!old_model.enemy_block[8][9],
               "decayed enemy memory must remain non-blocking") &&
         ok;
    return ok;
}

bool test_legality_determinism_and_fallback() {
    GameInput input = blank_input();
    input.my_units[0] = Position{1, 1};
    input.my_units[1] = Position{15, 15};
    input.grid[1][2] = 4;
    input.grid[2][1] = -3;
    input.grid[2][2] = -1;
    input.visible_enemies[0] = Position{1, 3};
    input.visible_enemies[1] = Position{14, 15};
    input.my_units_gold[0] = 13;
    input.my_units_gold[1] = 4;

    const GameOutput first = moveDecision(&input);
    const GameOutput second = moveDecision(&input);
    const PersistentState before_null = g_state;
    const GameOutput fallback = moveDecision(nullptr);

    bool ok = true;
    ok = check(output_is_legal(first), "planner output must stay in API ranges") && ok;
    ok = check(output_equal(first, second),
               "same input must produce byte-identical output") && ok;
    ok = check(output_is_legal(fallback), "fallback output must be legal") && ok;
    for (int index = 0; index < S; ++index) {
        ok = check(fallback.actions[index] == 4,
                   "fallback actions must all be stay") && ok;
    }
    ok = check(fallback.k == 3 && fallback.order == 0 && fallback.vp == 0,
               "fallback must be the fixed stay/k=3/order=0/vp=0 result") && ok;
    ok = check(std::memcmp(&g_state, &before_null, sizeof(g_state)) == 0,
               "null input fallback must not mutate persistent state") &&
         ok;
    return ok;
}

#if GOLDRUSH_TURBO_PLANNER
bool test_turbo_invalid_entrypoints() {
    bool ok = true;
    const GameOutput expected = fallback_output();

    auto check_invalid = [&ok](const GameInput* input, const char* label) {
        const PersistentState before_state = g_state;
        const GameOutput first = moveDecision(input);
        const GameOutput second = moveDecision(input);
        ok = check(output_is_legal(first) && output_equal(first, second), label) &&
             ok;
        ok = check(output_equal(first, fallback_output()) && first.vp == 0,
                   "turbo invalid input must use the fixed vp=0 fallback") &&
             ok;
        ok = check(std::memcmp(&g_state, &before_state, sizeof(g_state)) == 0,
                   "turbo invalid input must not mutate persistent state") &&
             ok;
    };

    check_invalid(nullptr, "turbo nullptr input must be legal and deterministic");

    GameInput out_of_bounds = blank_input();
    out_of_bounds.my_units[0] = Position{-1, 0};
    check_invalid(&out_of_bounds,
                  "turbo out-of-bounds units must be legal and deterministic");

    GameInput overlap = blank_input();
    overlap.my_units[1] = overlap.my_units[0];
    check_invalid(&overlap,
                  "turbo overlapping units must be legal and deterministic");

    ok = check(output_is_legal(expected) && expected.vp == 0,
               "the fixed fallback used by turbo invalid tests must be legal") &&
         ok;
    return ok;
}
#endif

[[maybe_unused]] bool test_invalid_input_is_state_neutral_and_extremes_are_safe() {
    reset_persistent_state(g_state);
    GameInput seed = blank_input();
    seed.grid[8][9] = TERRAIN_WALL;
    seed.grid[8][7] = 9;
    moveDecision(&seed);
    const PersistentState before_invalid = g_state;

    GameInput invalid = seed;
    invalid.round = 1;
    invalid.my_units[0] =
        Position{std::numeric_limits<int>::min(),
                 std::numeric_limits<int>::max()};
    invalid.my_units[1] = invalid.my_units[0];
    invalid.num_visible_npcs = std::numeric_limits<int>::max();
    invalid.snapshot_valid = 1;
    invalid.snapshot.window_begin = std::numeric_limits<int>::min();
    invalid.snapshot.window_end = std::numeric_limits<int>::max();
    const GameOutput invalid_output = moveDecision(&invalid);

    bool ok = true;
    ok = check(output_is_legal(invalid_output),
               "invalid unit coordinates must return a legal fallback") &&
         ok;
    for (int index = 0; index < S; ++index) {
        ok = check(invalid_output.actions[index] == 4,
                   "invalid input fallback actions must all stay") &&
             ok;
    }
    ok = check(invalid_output.k == 3 && invalid_output.order == 0 &&
                   invalid_output.vp == 0,
               "invalid input must return the fixed fallback") &&
         ok;
    ok = check(std::memcmp(&g_state, &before_invalid, sizeof(g_state)) == 0,
               "invalid input must not mutate persistent state") &&
         ok;

    GameInput overlapping = seed;
    overlapping.round = 1;
    overlapping.my_units[1] = overlapping.my_units[0];
    const GameOutput overlapping_output = moveDecision(&overlapping);
    ok = check(output_is_legal(overlapping_output) &&
                   output_equal(overlapping_output, invalid_output) &&
                   std::memcmp(&g_state, &before_invalid, sizeof(g_state)) == 0,
               "overlapping own units must fall back without state mutation") &&
         ok;

    reset_persistent_state(g_state);
    GameInput extreme = blank_input();
    extreme.round = VISION_LAST_ROUND;
    extreme.my_units_gold[0] = std::numeric_limits<int>::max();
    extreme.my_units_gold[1] = std::numeric_limits<int>::max();
    extreme.gold_opp = std::numeric_limits<int>::max();
    extreme.grid[8][9] = std::numeric_limits<int>::max();
    extreme.grid[9][8] = -3;
    extreme.num_visible_npcs = MAX_NPCS;
    for (int index = 0; index < MAX_NPCS; ++index) {
        extreme.visible_npcs[index].id =
            std::numeric_limits<int>::max() - index;
        extreme.visible_npcs[index].pos = Position{7, 8};
    }
    extreme.snapshot_valid = 1;
    extreme.snapshot.window_begin = 0;
    extreme.snapshot.window_end = VISION_LAST_ROUND;
    for (int region = 0; region < REGION_COUNT; ++region) {
        RegionStat& stat = extreme.snapshot.regions[region];
        stat.id = region + 1;
        stat.enter = std::numeric_limits<int>::max();
        stat.leave = std::numeric_limits<int>::max();
        stat.gold_generated = std::numeric_limits<int>::max();
        stat.gold_collected = std::numeric_limits<int>::max();
        stat.gold_remaining = std::numeric_limits<int>::max();
        stat.occupants = std::numeric_limits<int>::max();
    }
    const GameOutput extreme_first = moveDecision(&extreme);
    const GameOutput extreme_second = moveDecision(&extreme);
    ok = check(output_is_legal(extreme_first) &&
                   output_equal(extreme_first, extreme_second),
               "extreme bounded API fields must remain legal and deterministic") &&
         ok;
    for (int region = 0; region < REGION_COUNT; ++region) {
        ok = check(g_state.regions[region].enter == 40 &&
                       g_state.regions[region].leave == 40 &&
                       g_state.regions[region].generated == 500 &&
                       g_state.regions[region].collected == 500 &&
                       g_state.regions[region].remaining == 500 &&
                       g_state.regions[region].occupants == 20,
                   "extreme snapshot fields must saturate at documented bounds") &&
             ok;
    }
    return ok;
}

[[maybe_unused]] bool test_wall_memory_and_fog_timestamp() {
    GameInput first = fog_input();
    reveal_view(first, first.my_units[0]);
    reveal_view(first, first.my_units[1]);
    first.grid[8][9] = TERRAIN_WALL;
    moveDecision(&first);
    const int first_seen = g_state.terrain_last_seen[8][9];

    GameInput second = fog_input();
    second.round = 1;
    moveDecision(&second);
    const Model model = make_model_with_memory(&second, &g_state);
    const int actions[S] = {3, 3, 3, 3, 3, 3};
    Simulation simulation = make_simulation(model);
    const SimulationStats stats =
        simulate(model, actions, 6, 0, simulation);

    bool ok = true;
    ok = check(g_state.terrain[8][9] == TERRAIN_WALL,
               "a wall seen in an earlier round must survive fog") &&
         ok;
    ok = check(g_state.terrain_last_seen[8][9] == first_seen &&
                   first_seen == 0,
               "fog must not refresh the static wall last-seen round") &&
         ok;
    ok = check(stats.moved_steps == 0 && simulation.positions[0].col == 8,
               "a remembered wall must still block simulated movement") &&
         ok;
    return ok;
}

[[maybe_unused]] bool test_path_does_not_explore_along_the_way() {
    GameInput first = fog_input();
    reveal_view(first, first.my_units[0]);
    reveal_view(first, first.my_units[1]);
    moveDecision(&first);
    const Model model = make_model_with_memory(&first, &g_state);
    const int actions[S] = {3, 3, 3, 3, 3, 3};
    Simulation simulation = make_simulation(model);
    simulate(model, actions, 6, 0, simulation);

    bool ok = true;
    ok = check(simulation.positions[0].col == 14,
               "the fixed path should reach its simulated endpoint") && ok;
    ok = check(g_state.terrain[8][11] == TERRAIN_UNKNOWN,
               "simulated path cells must not be marked explored") &&
         ok;

    GameInput second = fog_input();
    second.round = 1;
    second.my_units[0] = Position{8, 14};
    reveal_view(second, second.my_units[0]);
    reveal_view(second, second.my_units[1]);
    moveDecision(&second);
    ok = check(g_state.terrain[8][11] == TERRAIN_UNKNOWN,
               "a path cell outside the endpoint view must remain unknown") &&
         ok;
    return ok;
}

bool test_unknown_path_penalty_is_role_symmetric() {
    GameInput left_to_right = fog_input();
    left_to_right.my_units[0] = Position{8, 5};
    left_to_right.my_units[1] = Position{8, 11};
    reveal_view(left_to_right, left_to_right.my_units[0]);
    reveal_view(left_to_right, left_to_right.my_units[1]);
    const Model left_model = make_model(&left_to_right);
    const int left_actions[S] = {2, 2, 2, 3, 3, 3};
    Simulation left_simulation = make_simulation(left_model);
    const SimulationStats left_stats =
        simulate(left_model, left_actions, 3, 0, left_simulation);
    Simulation left_order_simulation = make_simulation(left_model);
    const SimulationStats left_order_stats =
        simulate(left_model, left_actions, 3, 1, left_order_simulation);

    GameInput right_to_left = fog_input();
    right_to_left.my_units[0] = Position{8, 11};
    right_to_left.my_units[1] = Position{8, 5};
    reveal_view(right_to_left, right_to_left.my_units[0]);
    reveal_view(right_to_left, right_to_left.my_units[1]);
    const Model right_model = make_model(&right_to_left);
    const int right_actions[S] = {3, 3, 3, 2, 2, 2};
    Simulation right_simulation = make_simulation(right_model);
    const SimulationStats right_stats =
        simulate(right_model, right_actions, 3, 0, right_simulation);

    bool ok = true;
    ok = check(left_stats.unknown_path_penalty == 32 &&
                   right_stats.unknown_path_penalty == 32,
               "each role must charge the same local early-step risk") &&
         ok;
    ok = check(left_stats.unknown_path_penalty ==
                   right_stats.unknown_path_penalty,
               "swapping role numbers and mirrored segments must preserve risk") &&
         ok;
    ok = check(left_stats.unknown_path_penalty ==
                   left_order_stats.unknown_path_penalty,
               "execution order must not change local path-risk weighting") &&
         ok;
    return ok;
}

[[maybe_unused]] bool test_dynamic_memory_is_discounted_and_reset() {
    GameInput first = blank_input();
    first.grid[8][9] = 10;
    moveDecision(&first);

    GameInput fogged = fog_input();
    fogged.round = 1;
    moveDecision(&fogged);
    const Model fogged_model = make_model_with_memory(&fogged, &g_state);
    const int actions[S] = {3, 4, 4, 4, 4, 4};
    const Candidate stale_candidate =
        evaluate_candidate(fogged_model, actions, 6, 0);

    bool ok = true;
    ok = check(fogged_model.dynamic_tiles[8][9] == 0,
               "fogged historical gold must not be simulated as current gold") &&
         ok;
    ok = check(fogged_model.remembered_gold[8][9] == 10 &&
                   fogged_model.stale_gold_hint[8][8] > 0,
               "historical gold should remain as a discounted local hint") &&
         ok;
    ok = check(stale_candidate.final_gold == 0,
               "discounted historical gold must not be added to current gold") &&
         ok;

    GameInput seeded = blank_input();
    seeded.grid[8][9] = TERRAIN_WALL;
    seeded.grid[8][7] = 17;
    seeded.grid[8][6] = -3;
    seeded.visible_enemies[0] = Position{8, 10};
    seeded.num_visible_npcs = 3;
    for (int index = 0; index < 3; ++index) {
        seeded.visible_npcs[index].id = index + 1;
        seeded.visible_npcs[index].pos = Position{8, 7};
    }
    moveDecision(&seeded);
    GameInput advanced = fog_input();
    advanced.round = 5;
    moveDecision(&advanced);
    GameInput rollback = fog_input();
    rollback.round = 2;
    moveDecision(&rollback);
    ok = check(g_state.terrain[8][9] == TERRAIN_UNKNOWN &&
                   g_state.gold[8][7] == 0 &&
                   g_state.bomb_state[8][6] == BOMB_UNKNOWN,
               "round rollback must clear static and dynamic memory") &&
         ok;
    ok = check(g_state.npc_last_seen[8][7] == -1 &&
                   !g_state.enemy_present[8][10],
               "round rollback must clear NPC and enemy memory") &&
         ok;

    GameInput reseeded = blank_input();
    reseeded.grid[8][9] = TERRAIN_WALL;
    moveDecision(&reseeded);
    GameInput zero_reset = fog_input();
    moveDecision(&zero_reset);
    ok = check(g_state.terrain[8][9] == TERRAIN_UNKNOWN,
               "round zero must reset the previous match memory") &&
         ok;
    return ok;
}

bool test_exploration_targets_deduplicate_views() {
    GameInput input = fog_input();
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{8, 12};
    reveal_view(input, input.my_units[0]);
    reveal_view(input, input.my_units[1]);
    const Model model = make_model(&input);
    const int overlapping_actions[S] = {3, 3, 3, 2, 2, 2};
    const int separated_actions[S] = {2, 2, 2, 3, 3, 3};
    const Candidate overlapping =
        evaluate_candidate(model, overlapping_actions, 3, 0);
    const Candidate separated =
        evaluate_candidate(model, separated_actions, 3, 0);

    bool ok = true;
    ok = check(model.view_overlap[8][11][8][9] >
                   model.view_overlap[8][5][8][15],
               "endpoint view overlap lookup must distinguish shared targets") &&
         ok;
    ok = check(separated.strategy_value > overlapping.strategy_value,
               "exploration scoring must prefer deduplicated endpoint views") &&
         ok;
    return ok;
}

[[maybe_unused]] bool test_snapshot_direction_and_region_boundaries() {
    bool ok = true;
    ok = check(region_for_position(Position{4, 4}) == REGION_CENTER &&
                   region_for_position(Position{3, 4}) == REGION_TOP &&
                   region_for_position(Position{4, 3}) == REGION_LEFT &&
                   region_for_position(Position{13, 4}) == REGION_BOTTOM &&
                   region_for_position(Position{12, 13}) == REGION_RIGHT,
               "snapshot regions must use the strict five-region partition") &&
         ok;

    GameInput top_base = fog_input();
    top_base.my_units[0] = Position{8, 8};
    top_base.my_units[1] = Position{8, 12};
    reveal_view(top_base, top_base.my_units[0]);
    reveal_view(top_base, top_base.my_units[1]);
    moveDecision(&top_base);
    GameInput top = top_base;
    top.round = 5;
    add_snapshot(top, REGION_TOP);
    const GameOutput top_output = moveDecision(&top);
    const Model top_model = make_model_with_memory(&top, &g_state);
    Simulation top_simulation = make_simulation(top_model);
    simulate(top_model, top_output.actions, top_output.k, top_output.order,
             top_simulation);
    const bool top_moves_up = top_simulation.positions[0].row < 8 ||
                              top_simulation.positions[1].row < 8;
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    (void)top_moves_up;
#endif

    GameInput right_base = fog_input();
    right_base.my_units[0] = Position{8, 8};
    right_base.my_units[1] = Position{8, 12};
    reveal_view(right_base, right_base.my_units[0]);
    reveal_view(right_base, right_base.my_units[1]);
    moveDecision(&right_base);
    GameInput right = right_base;
    right.round = 5;
    add_snapshot(right, REGION_RIGHT);
    const GameOutput right_output = moveDecision(&right);
    const Model right_model = make_model_with_memory(&right, &g_state);
    Simulation right_simulation = make_simulation(right_model);
    simulate(right_model, right_output.actions, right_output.k,
             right_output.order, right_simulation);
    const bool right_moves_right = right_simulation.positions[0].col > 8 ||
                                   right_simulation.positions[1].col > 12;
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    (void)right_moves_right;
#endif

    ok = check(g_state.regions[REGION_RIGHT].heat > 0,
               "a valid snapshot must update the selected region heat") && ok;
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    ok = check(output_is_legal(top_output) && output_is_legal(right_output),
               "fast snapshot decisions must remain legal") &&
         ok;
#else
    ok = check(top_moves_up && right_moves_right &&
                   !output_equal(top_output, right_output),
               "high-value low-occupancy snapshots must bias direction") &&
         ok;
#endif
    return ok;
}

[[maybe_unused]] bool test_snapshot_throughput_and_visible_gold_priority() {
    RegionStat productive{};
    productive.gold_generated = 400;
    productive.gold_collected = 400;
    productive.gold_remaining = 0;
    productive.occupants = 20;
    const int productive_heat = snapshot_heat(productive, REGION_TOP);

    RegionStat exhausted_and_crowded{};
    exhausted_and_crowded.gold_generated = 10;
    exhausted_and_crowded.gold_collected = 0;
    exhausted_and_crowded.gold_remaining = 10;
    exhausted_and_crowded.occupants = 20;
    const int exhausted_heat =
        snapshot_heat(exhausted_and_crowded, REGION_LEFT);

    RegionStat high_throughput{};
    high_throughput.gold_generated = 300;
    high_throughput.gold_collected = 250;
    high_throughput.gold_remaining = 150;
    high_throughput.occupants = 8;
    const int high_heat = snapshot_heat(high_throughput, REGION_RIGHT);
    const int center_heat = snapshot_heat(high_throughput, REGION_CENTER);

    bool ok = true;
    ok = check(productive_heat > 1000,
               "high generated and collected totals must remain a clear positive signal") &&
         ok;
    ok = check(exhausted_heat < high_heat && high_heat > 0,
               "a low-opportunity crowded region must not beat sustained throughput") &&
         ok;
    ok = check(center_heat > 0 && center_heat < high_heat &&
                   high_heat <= MAX_HEAT,
               "throughput heat must normalize region area and remain capped") &&
         ok;

    GameInput center = blank_input();
    center.my_units[0] = Position{8, 7};
    center.my_units[1] = Position{8, 10};
    set_snapshot_region(center, REGION_CENTER, 300, 250, 150, 0);
    const GameOutput center_output = moveDecision(&center);
    const Model center_model = make_model_with_memory(&center, &g_state);
    Simulation center_simulation = make_simulation(center_model);
    simulate(center_model, center_output.actions, center_output.k,
             center_output.order, center_simulation);

    GameInput right = blank_input();
    right.my_units[0] = Position{8, 7};
    right.my_units[1] = Position{8, 10};
    set_snapshot_region(right, REGION_RIGHT, 300, 250, 150, 0);
    const GameOutput right_output = moveDecision(&right);
    const Model right_model = make_model_with_memory(&right, &g_state);
    Simulation right_simulation = make_simulation(right_model);
    simulate(right_model, right_output.actions, right_output.k,
             right_output.order, right_simulation);
    const int center_columns = center_simulation.positions[0].col +
                               center_simulation.positions[1].col;
    const int right_columns = right_simulation.positions[0].col +
                              right_simulation.positions[1].col;
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    (void)center_columns;
    (void)right_columns;
#endif
    const Position right_region{8, 13};
    const Position inner_center{8, 7};
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    ok = check(output_is_legal(center_output) && output_is_legal(right_output),
               "fast throughput decisions must remain legal") &&
         ok;
#else
    ok = check(!output_equal(center_output, right_output) &&
                   right_columns > center_columns,
               "moving the same throughput snapshot from center to a peripheral region must redirect the plan") &&
         ok;
#endif
    ok = check(miner_endpoint_value(right_model, right_region) >
                       miner_endpoint_value(right_model, inner_center) &&
                   explorer_endpoint_value(right_model, right_region) >
                       explorer_endpoint_value(right_model, inner_center),
               "positive peripheral throughput must guide both miner and explorer endpoints") &&
         ok;

    GameInput visible_gold = blank_input();
    visible_gold.my_units[0] = Position{8, 8};
    visible_gold.my_units[1] = Position{0, 0};
    visible_gold.grid[8][14] = 100;
    set_snapshot_region(visible_gold, REGION_LEFT, 500, 500, 500, 0);
    const GameOutput gold_output = moveDecision(&visible_gold);
    const Model gold_model = make_model_with_memory(&visible_gold, &g_state);
    Simulation gold_simulation = make_simulation(gold_model);
    const SimulationStats gold_stats =
        simulate(gold_model, gold_output.actions, gold_output.k,
                 gold_output.order, gold_simulation);
    ok = check(gold_output.k == S && gold_stats.collected > 0 &&
                   same_position(gold_simulation.positions[0], Position{8, 14}),
               "six-step visible high-value gold must outrank the opposite snapshot hot region") &&
         ok;
    return ok;
}

[[maybe_unused]] bool test_adaptive_region_density_freshness_and_hysteresis() {
    RegionStat peripheral_density{};
    peripheral_density.gold_generated = 52;
    peripheral_density.gold_collected = 52;
    peripheral_density.gold_remaining = 52;
    RegionStat center_density{};
    center_density.gold_generated = 81;
    center_density.gold_collected = 81;
    center_density.gold_remaining = 81;

    RegionStat low_competition = peripheral_density;
    RegionStat high_flow = peripheral_density;
    high_flow.enter = 10;
    high_flow.leave = 10;
    RegionStat crowded = peripheral_density;
    crowded.occupants = MAX_COMPETING_OCCUPANTS;

    bool ok = true;
    ok = check(snapshot_heat(peripheral_density, REGION_TOP) ==
                   snapshot_heat(center_density, REGION_CENTER),
               "equal per-cell snapshot statistics must produce equal heat") &&
         ok;
    ok = check(snapshot_heat(high_flow, REGION_TOP) <
                       snapshot_heat(low_competition, REGION_TOP) &&
                   snapshot_heat(crowded, REGION_TOP) <
                       snapshot_heat(low_competition, REGION_TOP),
               "enter/leave traffic and occupants must independently discount density") &&
         ok;

    GameInput current_input = blank_input();
    GameInput fogged_input = fog_input();
    const Model current_model = make_model(&current_input);
    const Model fogged_model = make_model(&fogged_input);
    ok = check(compute_region_dynamic_confidence(current_model, REGION_TOP) ==
                       100 &&
                   compute_region_dynamic_confidence(fogged_model,
                                                     REGION_TOP) == 52,
               "regional dynamic freshness must stay inside its documented bounds") &&
         ok;

    GameInput fresh = blank_input();
    set_snapshot_region(fresh, REGION_TOP, 300, 200, 200, 0);
    moveDecision(&fresh);
    const Model fresh_model = make_model_with_memory(&fresh, &g_state);
    const long long fresh_guidance =
        region_guidance(fresh_model, Position{3, 8});

    GameInput old = blank_input();
    old.round = 10;
    moveDecision(&old);
    const Model old_model = make_model_with_memory(&old, &g_state);
    const long long old_guidance =
        region_guidance(old_model, Position{3, 8});
    ok = check(fresh_guidance > old_guidance &&
                   old_guidance * 5 <= fresh_guidance + 4,
               "ten-round-old region evidence must decay to its bounded floor") &&
         ok;

    PersistentState state{};
    reset_persistent_state(state);
    GameInput first = blank_input();
    set_snapshot_region(first, REGION_TOP, 100, 0, 0, 0);
    observe_snapshot(first, state, 0);
    GameInput close_challenger = blank_input();
    set_snapshot_region(close_challenger, REGION_TOP, 100, 0, 0, 0);
    close_challenger.snapshot.regions[REGION_RIGHT].gold_generated = 140;
    observe_snapshot(close_challenger, state, 5);
    const bool held_close_target = state.committed_region == REGION_TOP;
    GameInput clear_challenger = close_challenger;
    clear_challenger.snapshot.regions[REGION_RIGHT].gold_generated = 200;
    observe_snapshot(clear_challenger, state, 10);
    ok = check(held_close_target && state.committed_region == REGION_RIGHT,
               "bounded hysteresis must hold a close target and yield to a clear lead") &&
         ok;
    return ok;
}

[[maybe_unused]] bool test_region_commitment_is_directional_and_symmetric() {
    const int regions[REGION_COUNT] = {REGION_CENTER, REGION_TOP, REGION_LEFT,
                                       REGION_BOTTOM, REGION_RIGHT};
    const Position targets[REGION_COUNT] = {
        Position{8, 8}, Position{3, 8}, Position{8, 3}, Position{13, 8},
        Position{8, 13}};
    const Position comparisons[REGION_COUNT] = {
        Position{0, 0}, Position{13, 8}, Position{8, 13}, Position{3, 8},
        Position{8, 3}};
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    (void)targets;
    (void)comparisons;
#endif

    bool ok = true;
    for (int index = 0; index < REGION_COUNT; ++index) {
        GameInput input = blank_input();
        input.my_units[0] = Position{8, 8};
        input.my_units[1] = Position{8, 9};
        if (regions[index] == REGION_CENTER) {
            input.my_units[0] = Position{2, 7};
            input.my_units[1] = Position{2, 9};
        }
        set_snapshot_region(input, regions[index], 500, 500, 500, 0);
        const GameOutput output = moveDecision(&input);
        const Model model = make_model_with_memory(&input, &g_state);
        Simulation simulation = make_simulation(model);
        simulate(model, output.actions, output.k, output.order, simulation);
        const int start_distance =
            distance_to_region(model.starts[0], regions[index]) +
            distance_to_region(model.starts[1], regions[index]);
        const int end_distance =
            distance_to_region(simulation.positions[0], regions[index]) +
            distance_to_region(simulation.positions[1], regions[index]);
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
        (void)start_distance;
        (void)end_distance;
#endif
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
        ok = check(output_is_legal(output),
                   "fast regional decisions must remain legal") &&
             ok;
#else
        ok = check(region_guidance(model, targets[index]) >
                           region_guidance(model, comparisons[index]) &&
                       end_distance < start_distance,
                   "the same hot snapshot must redirect progress toward its own region") &&
             ok;
#endif
    }

    GameInput progress = blank_input();
    progress.my_units[0] = Position{8, 8};
    progress.my_units[1] = Position{8, 9};
    set_snapshot_region(progress, REGION_TOP, 500, 500, 500, 0);
    moveDecision(&progress);
    const Model progress_model =
        make_model_with_memory(&progress, &g_state);
    ok = check(region_progress_value(progress_model, Position{8, 8},
                                     Position{7, 8}) > 0 &&
                   explorer_endpoint_value(progress_model, Position{3, 8}) >
                       explorer_endpoint_value(progress_model,
                                               Position{13, 8}),
               "regional commitment must affect intermediate beam progress and final endpoints") &&
         ok;
    return ok;
}

void seed_vision_history(const Position& first, const Position& second) {
    GameInput seed = fog_input();
    seed.my_units[0] = first;
    seed.my_units[1] = second;
    reveal_view(seed, first);
    reveal_view(seed, second);
    moveDecision(&seed);
}

void seed_known_map(const Position& first, const Position& second) {
    GameInput seed = blank_input();
    seed.my_units[0] = first;
    seed.my_units[1] = second;
    moveDecision(&seed);
}

GameInput vision_input(const int round, const int held_gold) {
    GameInput input = fog_input();
    input.round = round;
    input.my_units[0] = Position{8, 8};
    input.my_units[1] = Position{0, 0};
    input.my_units_gold[0] = held_gold;
    reveal_view(input, input.my_units[0]);
    reveal_view(input, input.my_units[1]);
    return input;
}

[[maybe_unused]] bool test_selective_vision_policy() {
    bool ok = true;

    seed_vision_history(Position{8, 8}, Position{0, 0});
    GameInput early_drought = vision_input(1, VP2_COST);
    const int early_vision3 =
        incremental_vision_value(early_drought, g_state, 3);
    const GameOutput early_output = moveDecision(&early_drought);
    ok = check(early_vision3 > 0 && early_output.vp == 1,
               "an early information drought must prefer affordable vp1 even when vp2 is affordable") &&
         ok;

    seed_vision_history(Position{8, 8}, Position{0, 0});
    GameInput insufficient = vision_input(1, VP1_COST - 1);
    const GameOutput insufficient_output = moveDecision(&insufficient);
    ok = check(insufficient_output.vp == 0,
               "vision must not be purchased when held gold cannot cover vp1") &&
         ok;

    seed_known_map(Position{8, 8}, Position{0, 0});
    GameInput midgame_drought = vision_input(260, VP2_COST);
    const int midgame_vision3 =
        incremental_vision_value(midgame_drought, g_state, 3);
    const int midgame_vision4 =
        incremental_vision_value(midgame_drought, g_state, 4);
    const GameOutput midgame_output = moveDecision(&midgame_drought);
    ok = check(midgame_vision3 > 0 && midgame_vision4 > midgame_vision3 &&
                   midgame_output.vp == 2,
               "known terrain with stale dynamic information and a useful outer ring must prefer midgame vp2") &&
         ok;

    seed_known_map(Position{8, 8}, Position{8, 9});
    GameInput overlap = fog_input();
    overlap.round = 150;
    overlap.my_units[0] = Position{8, 8};
    overlap.my_units[1] = Position{8, 9};
    overlap.my_units_gold[0] = VP2_COST;
    reveal_view(overlap, overlap.my_units[0]);
    reveal_view(overlap, overlap.my_units[1]);
    const int overlap_vision3 =
        incremental_vision_value(overlap, g_state, 3);
    const int overlap_vision4 =
        incremental_vision_value(overlap, g_state, 4);
    ok = check(overlap_vision3 == 26 && overlap_vision4 == 60,
               "two enlarged views must deduplicate overlap while retaining the radius-4 outer ring") &&
         ok;

    seed_vision_history(Position{8, 8}, Position{0, 0});
    GameInput low_visible = vision_input(100, VP1_COST);
    low_visible.grid[8][8] = 2;
    const GameOutput low_visible_output = moveDecision(&low_visible);
    ok = check(low_visible_output.vp == 1,
               "low visible gold with significant radius-3 coverage may buy vp1") &&
         ok;

    seed_vision_history(Position{8, 8}, Position{0, 0});
    GameInput high_visible = vision_input(100, 100);
    high_visible.grid[8][8] = 3;
    high_visible.grid[8][9] = 3;
    const GameOutput high_visible_output = moveDecision(&high_visible);
    ok = check(high_visible_output.vp == 0,
               "six or more currently visible gold must suppress vision purchase") &&
         ok;

    seed_known_map(Position{8, 8}, Position{0, 0});
    GameInput covered = blank_input();
    covered.round = 200;
    covered.my_units_gold[0] = 100;
    const int covered_vision4 =
        incremental_vision_value(covered, g_state, 4);
    const GameOutput covered_output = moveDecision(&covered);
    ok = check(covered_vision4 == 0 && covered_output.vp == 0,
               "a fully current-visible enlarged view has no incremental coverage and must not buy") &&
         ok;

    seed_vision_history(Position{8, 8}, Position{0, 0});
    GameInput final_round = vision_input(VISION_LAST_ROUND, 100);
    const GameOutput final_output = moveDecision(&final_round);
    ok = check(final_output.vp == 0,
               "the final round must not buy next-round vision") &&
         ok;
    return ok;
}

bool test_vision_postprocess_preserves_plan() {
    GameInput cases[3] = {vision_input(0, VP2_COST),
                          vision_input(0, VP1_COST), blank_input()};
    cases[1].grid[8][8] = 2;
    cases[2].my_units_gold[0] = 100;
    cases[2].grid[8][8] = 6;

    bool ok = true;
    for (int index = 0; index < 3; ++index) {
        const GameOutput baseline = plan(&cases[index]);
        const GameOutput with_vision = moveDecision(&cases[index]);
        ok = check(plan_fields_equal(baseline, with_vision),
                   "vision postprocessing must preserve actions, k, and order") &&
             ok;
    }
    return ok;
}

[[maybe_unused]] bool test_vision_cooldown_budget_and_reset() {
    GameInput first = vision_input(0, 100);
    const GameOutput first_output = moveDecision(&first);
    const int spent_after_first = g_state.vision_spent;

    GameInput consecutive = vision_input(1, 100);
    const GameOutput consecutive_output = moveDecision(&consecutive);
    const int last_purchase_after_consecutive =
        g_state.vision_last_purchase_round;

    GameInput refreshed_stale = vision_input(VISION_REFRESH_INTERVAL, 100);
    const GameOutput refreshed_output = moveDecision(&refreshed_stale);
    const int spent_after_refresh = g_state.vision_spent;
    const GameOutput repeated_refresh = moveDecision(&refreshed_stale);

    bool ok = true;
    ok = check(first_output.vp == 1 && spent_after_first == VP1_COST,
               "the first useful early information purchase must consume its estimated budget") &&
         ok;
    ok = check(consecutive_output.vp == 0 &&
                   last_purchase_after_consecutive == 0,
               "the same information drought must not trigger purchases on consecutive rounds") &&
         ok;
    ok = check(refreshed_output.vp == 1 &&
                   spent_after_refresh == VP1_COST * 2,
               "persistent information drought may buy again after refreshed information becomes stale") &&
         ok;
    ok = check(output_equal(refreshed_output, repeated_refresh) &&
                   g_state.vision_spent == spent_after_refresh,
               "repeating a round must reuse vp deterministically without charging budget twice") &&
         ok;

    GameInput reset = blank_input();
    reset.grid[8][8] = VISIBLE_GOLD_VISION_CUTOFF;
    reset.my_units_gold[0] = 100;
    const GameOutput reset_output = moveDecision(&reset);
    ok = check(reset_output.vp == 0 && g_state.vision_spent == 0 &&
                   g_state.vision_last_purchase_round ==
                       -VISION_REFRESH_INTERVAL,
               "a new match must clear vision cooldown and accumulated budget") &&
         ok;

    g_state.vision_spent = VISION_MATCH_BUDGET - 1;
    g_state.vision_last_purchase_round = -VISION_REFRESH_INTERVAL;
    g_state.vision_last_decision_round = -1;
    GameInput budget_limited = vision_input(100, 100);
    const GameOutput budget_output = moveDecision(&budget_limited);
    ok = check(budget_output.vp == 0 &&
                   g_state.vision_spent == VISION_MATCH_BUDGET - 1,
               "a purchase must not exceed the cumulative per-match vision budget") &&
         ok;

    g_state.vision_spent = 0;
    g_state.vision_last_purchase_round = -VISION_REFRESH_INTERVAL;
    g_state.vision_last_decision_round = -1;
    GameInput poor = vision_input(101, VP1_COST - 1);
    const GameOutput poor_output = moveDecision(&poor);
    ok = check(poor_output.vp == 0 && g_state.vision_spent == 0,
               "held gold must cover the selected vision fee") &&
         ok;
    return ok;
}

bool test_endgame_weight_and_dynamic_roles() {
    GameInput early_input = fog_input();
    early_input.round = 100;
    early_input.my_units[0] = Position{8, 8};
    early_input.my_units[1] = Position{8, 12};
    reveal_view(early_input, early_input.my_units[0]);
    reveal_view(early_input, early_input.my_units[1]);
    GameInput late_input = early_input;
    late_input.round = 430;
    const Model early_model = make_model(&early_input);
    const Model late_model = make_model(&late_input);
    const int unknown_route[S] = {1, 1, 1, 1, 1, 1};
    const Candidate early_candidate =
        evaluate_candidate(early_model, unknown_route, 0, 0);
    const Candidate late_candidate =
        evaluate_candidate(late_model, unknown_route, 0, 0);

    bool ok = true;
    ok = check(exploration_weight(429) > exploration_weight(430),
               "exploration weight must drop after round 430") &&
         ok;
    ok = check(early_candidate.strategy_value > late_candidate.strategy_value,
               "the endgame must materially lower unknown exploration value") &&
         ok;

    GameInput left_high = blank_input();
    left_high.my_units[0] = Position{8, 3};
    left_high.my_units[1] = Position{8, 13};
    left_high.my_units_gold[0] = 100;
    const GameOutput left_output = moveDecision(&left_high);
    const Model left_model = make_model_with_memory(&left_high, &g_state);

    GameInput right_high = blank_input();
    right_high.my_units[0] = Position{8, 3};
    right_high.my_units[1] = Position{8, 13};
    right_high.my_units_gold[1] = 100;
    const GameOutput right_output = moveDecision(&right_high);
    const Model right_model = make_model_with_memory(&right_high, &g_state);
    ok = check(left_model.miner_actor == 1 && right_model.miner_actor == 0,
               "miner/explorer assignment must respond to held gold") &&
         ok;
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    ok = check(output_is_legal(left_output) && output_is_legal(right_output),
               "fast held-gold decisions must remain legal") &&
         ok;
#else
    ok = check(!output_equal(left_output, right_output),
               "swapping held gold must be able to swap role-driven actions") &&
         ok;
#endif
    return ok;
}

bool test_deterministic_history_sequence() {
    GameInput first = fog_input();
    first.my_units_gold[0] = VP2_COST;
    reveal_view(first, first.my_units[0]);
    reveal_view(first, first.my_units[1]);
    const GameOutput first_output = moveDecision(&first);
    GameInput second = fog_input();
    second.round = 1;
    second.my_units_gold[0] = VP2_COST;
    second.my_units[0] = Position{8, 9};
    reveal_view(second, second.my_units[0]);
    reveal_view(second, second.my_units[1]);
    const GameOutput second_output = moveDecision(&second);

    GameInput repeated_first = fog_input();
    repeated_first.my_units_gold[0] = VP2_COST;
    reveal_view(repeated_first, repeated_first.my_units[0]);
    reveal_view(repeated_first, repeated_first.my_units[1]);
    const GameOutput repeated_first_output = moveDecision(&repeated_first);
    GameInput repeated_second = fog_input();
    repeated_second.round = 1;
    repeated_second.my_units_gold[0] = VP2_COST;
    repeated_second.my_units[0] = Position{8, 9};
    reveal_view(repeated_second, repeated_second.my_units[0]);
    reveal_view(repeated_second, repeated_second.my_units[1]);
    const GameOutput repeated_second_output =
        moveDecision(&repeated_second);

    bool ok = true;
    ok = check(output_is_legal(first_output) && output_is_legal(second_output),
               "historical decisions and vision purchases must remain legal") &&
         ok;
    ok = check(output_equal(first_output, repeated_first_output) &&
                   output_equal(second_output, repeated_second_output),
               "the same history and input sequence must be deterministic") &&
         ok;
    return ok;
}

}  // namespace

int main() {
    bool ok = true;
    ok = test_repeated_pickup() && ok;
    ok = test_fast_search_reaches_six_step_gold() && ok;
#if !GOLDRUSH_TURBO_PLANNER
    ok = test_fast_search_balances_safe_exploration() && ok;
#endif
    ok = test_bounded_balanced_allocation() && ok;
#if GOLDRUSH_FAST_PLANNER || GOLDRUSH_TURBO_PLANNER
    ok = test_fast_public_safety_and_targeting() && ok;
#endif
#if GOLDRUSH_TURBO_PLANNER
    ok = test_turbo_snapshot_id_mapping() && ok;
    ok = test_turbo_visible_window_equivalence() && ok;
#endif
    ok = test_full_tie_prefers_successful_movement() && ok;
    ok = test_collision_then_continue() && ok;
    ok = test_order_frees_square() && ok;
    ok = test_planner_uses_order_and_split() && ok;
    ok = test_bomb_tradeoff() && ok;
    ok = test_npc_trample() && ok;
    ok = test_sparse_dynamic_log_consistency() && ok;
    ok = test_enemy_timing_and_competition() && ok;
#if !GOLDRUSH_TURBO_PLANNER
    ok = test_old_enemy_memory_is_soft_and_decays() && ok;
#endif
    ok = test_legality_determinism_and_fallback() && ok;
#if GOLDRUSH_TURBO_PLANNER
    ok = test_turbo_invalid_entrypoints() && ok;
#endif
#if !GOLDRUSH_TURBO_PLANNER
    ok = test_invalid_input_is_state_neutral_and_extremes_are_safe() && ok;
    ok = test_wall_memory_and_fog_timestamp() && ok;
    ok = test_path_does_not_explore_along_the_way() && ok;
#endif
    ok = test_unknown_path_penalty_is_role_symmetric() && ok;
#if !GOLDRUSH_TURBO_PLANNER
    ok = test_dynamic_memory_is_discounted_and_reset() && ok;
#endif
    ok = test_exploration_targets_deduplicate_views() && ok;
#if !GOLDRUSH_TURBO_PLANNER
    ok = test_snapshot_direction_and_region_boundaries() && ok;
    ok = test_snapshot_throughput_and_visible_gold_priority() && ok;
    ok = test_adaptive_region_density_freshness_and_hysteresis() && ok;
    ok = test_region_commitment_is_directional_and_symmetric() && ok;
#endif
#if !GOLDRUSH_TURBO_PLANNER
    ok = test_selective_vision_policy() && ok;
#endif
    ok = test_vision_postprocess_preserves_plan() && ok;
#if !GOLDRUSH_TURBO_PLANNER
    ok = test_vision_cooldown_budget_and_reset() && ok;
#endif
    ok = test_endgame_weight_and_dynamic_roles() && ok;
    ok = test_deterministic_history_sequence() && ok;
    if (!ok) {
        return 1;
    }
    std::cout << "all player planner tests passed\n";
    return 0;
}
