#include <cstring>
#include <iostream>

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

bool output_equal(const GameOutput& lhs, const GameOutput& rhs) {
    return std::memcmp(&lhs, &rhs, sizeof(GameOutput)) == 0;
}

bool output_is_legal(const GameOutput& output) {
    for (int index = 0; index < S; ++index) {
        if (output.actions[index] < 0 || output.actions[index] >= ACTION_COUNT) {
            return false;
        }
    }
    return output.k >= 0 && output.k <= S &&
           (output.order == 0 || output.order == 1) && output.vp == 0;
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
    ok = check(output.k == 5,
               "planner must allocate five steps to the role beside the large gold") &&
         ok;
    ok = check(output_is_legal(output), "repeated-pickup output must be legal") && ok;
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
    ok = check(output.k == 1,
               "planner must give one freeing step to role 0 and five to role 1") &&
         ok;
    ok = check(output.order == 1,
               "the role occupying the target square must execute first") && ok;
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
    return ok;
}

}  // namespace

int main() {
    bool ok = true;
    ok = test_repeated_pickup() && ok;
    ok = test_collision_then_continue() && ok;
    ok = test_order_frees_square() && ok;
    ok = test_planner_uses_order_and_split() && ok;
    ok = test_bomb_tradeoff() && ok;
    ok = test_npc_trample() && ok;
    ok = test_legality_determinism_and_fallback() && ok;
    if (!ok) {
        return 1;
    }
    std::cout << "all player planner tests passed\n";
    return 0;
}
