#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/bfs.h"
#include "core/game.h"
#include "core/grid.h"
#include "core/rules.h"
#include "core/stack.h"
#include "storage/storage.h"

static void test_grid_and_rules(void) {
    const char *raw =
        "#######\n"
        "# .$. #\n"
        "#  @  #\n"
        "#  $  #\n"
        "#     #\n"
        "#######";

    Grid *g = grid_deserialize(raw);
    assert(g != NULL);
    assert(g->rows == 6 && g->cols == 7);
    assert(g->player_pos.row == 2 && g->player_pos.col == 3);
    assert(rules_validate_grid(g) == VALID_OK);
    assert(!grid_won(g));
    assert(!grid_lost(g));

    MoveResult mr = rules_move(g, DIR_UP);
    assert(!mr.moved);

    mr = rules_move(g, DIR_LEFT);
    assert(mr.moved && !mr.pushed_box);
    mr = rules_move(g, DIR_UP);
    assert(mr.moved && !mr.pushed_box);
    mr = rules_move(g, DIR_RIGHT);
    assert(mr.moved && mr.pushed_box && mr.box_placed_on_target);

    assert(rules_unmove(g, DIR_RIGHT, true));
    assert(g->cells[1][3] == CASE_BOX);
    assert(g->cells[1][4] == CASE_TARGET);

    grid_free(g);
    printf("[PASS] test_grid_and_rules\n");
}

static void test_deadlock_detection(void) {
    Grid *c1 = grid_deserialize(
        "#####\n"
        "#.  #\n"
        "# $ #\n"
        "# @ #\n"
        "#####");
    assert(c1 != NULL);
    assert(!grid_lost(c1));
    MoveResult mr = rules_move(c1, DIR_UP);
    assert(mr.moved && mr.pushed_box);
    assert(!grid_lost(c1));
    assert(rules_move(c1, DIR_LEFT).moved);
    assert(rules_move(c1, DIR_UP).moved);
    mr = rules_move(c1, DIR_RIGHT);
    assert(mr.moved && mr.pushed_box);
    assert(grid_lost(c1));
    grid_free(c1);

    Grid *w1 = grid_deserialize(
        "#######\n"
        "#  $  #\n"
        "#  @ .#\n"
        "#######");
    assert(w1 != NULL);
    assert(grid_lost(w1));
    grid_free(w1);

    Grid *f1 = grid_deserialize(
        "######\n"
        "# $$ #\n"
        "# @  #\n"
        "# .. #\n"
        "######");
    assert(f1 != NULL);
    assert(grid_lost(f1));
    grid_free(f1);

    printf("[PASS] test_deadlock_detection\n");
}

static void test_stack_and_storage(void) {
    MvtPile p;
    stack_init(&p);
    stack_push(&p, DIR_UP, false);
    stack_push(&p, DIR_RIGHT, true);
    stack_push(&p, DIR_DOWN, false);
    char *s = stack_to_string(&p);
    assert(strcmp(s, "URD") == 0);
    free(s);
    stack_clear(&p);

    const char *test_db = "/tmp/sokoban_test_suite.db";
    remove(test_db);
    assert(storage_init_db(test_db));

    Profile prof;
    assert(storage_load_or_create_profile("Atir", "Mohammed", &prof));
    assert(prof.id > 0);

    Profile prof2;
    assert(storage_load_or_create_profile("Atir", "Mohammed", &prof2));
    assert(prof2.id == prof.id);

    bool new_rec = false;
    assert(storage_update_score(prof.id, 1, 20, 4, 15, "UDLR", &new_rec));
    assert(new_rec == true);
    assert(storage_is_level_completed(prof.id, 1));

    assert(storage_update_score(prof.id, 1, 25, 4, 10, "UDLRU", &new_rec));
    assert(new_rec == false);

    assert(storage_update_score(prof.id, 1, 18, 4, 12, "URL", &new_rec));
    assert(new_rec == true);

    ScoreEntry top[5];
    int n = storage_get_top_scores(1, top, 5);
    assert(n == 1);
    assert(top[0].best_steps == 18);
    assert(strcmp(top[0].replay_moves, "URL") == 0);
    storage_free_score_entries(top, n);

    storage_close_db();
    remove(test_db);
    printf("[PASS] test_stack_and_storage\n");
}

static void test_game_orchestration(void) {
    const char *test_db = "/tmp/sokoban_test_game.db";
    remove(test_db);
    assert(storage_init_db(test_db));

    Profile prof;
    assert(storage_load_or_create_profile("Tester", "Agent", &prof));

    GameState gs;
    game_init(&gs);
    game_set_profile(&gs, prof.id, prof.nom, prof.prenom);

    assert(game_start_level(&gs, 1, "assets/levels/level_01.txt", "Level 01"));
    assert(gs.status == GAME_STATUS_PLAYING);

    /* Hint test */
    Directions h = game_request_hint(&gs);
    assert(h != DIR_NONE);
    assert(gs.hint_active);
    assert(gs.hint_remaining == GAME_DEFAULT_HINT_QUOTA - 1);

    /* Move, Undo, Redo, Save & Resume */
    assert(game_move(&gs, h));
    assert(gs.steps == 1);
    assert(game_undo(&gs));
    assert(gs.steps == 0);
    assert(gs.undo_remaining == GAME_DEFAULT_UNDO_QUOTA - 1);
    assert(game_redo(&gs));
    assert(gs.steps == 1);

    assert(game_save_progress(&gs));
    int saved_lvl = 0;
    assert(storage_has_saved_game(prof.id, &saved_lvl) && saved_lvl == 1);

    GameState resumed;
    game_init(&resumed);
    game_set_profile(&resumed, prof.id, prof.nom, prof.prenom);
    assert(game_resume_saved(&resumed, prof.id));
    assert(resumed.steps == 1);
    assert(resumed.undo_remaining == GAME_DEFAULT_UNDO_QUOTA - 1);

    /* Play to victory using BFS hints */
    game_reset(&resumed);
    while (resumed.status == GAME_STATUS_PLAYING) {
        Directions next = bfs_get_hint(resumed.grid, 50000);
        assert(next != DIR_NONE);
        assert(game_move(&resumed, next));
    }
    assert(resumed.status == GAME_STATUS_WON);
    assert(resumed.score_saved);
    assert(resumed.is_new_record);
    assert(!storage_has_saved_game(prof.id, &saved_lvl));

    /* Optimal solution unlocked after win */
    const char *opt = game_get_optimal_solution(&resumed);
    assert(opt != NULL && opt[0] != '\0');

    /* Replay optimal solution step-by-step */
    assert(game_start_replay(&resumed, resumed.level_path, opt, "Opt Replay"));
    while (game_step_replay(&resumed)) {
    }
    assert(grid_won(resumed.grid));

    /* Custom level export test */
    char exported_path[512] = "";
    assert(storage_save_custom_level("/tmp/sokoban_custom_test", resumed.initial_grid,
                                     "Unit Map", exported_path, sizeof(exported_path)));
    Grid *reloaded = storage_load_level(exported_path);
    assert(reloaded != NULL);
    assert(rules_validate_grid(reloaded) == VALID_OK);
    grid_free(reloaded);
    remove(exported_path);

    game_cleanup(&resumed);
    game_cleanup(&gs);
    storage_close_db();
    remove(test_db);
    printf("[PASS] test_game_orchestration\n");
}

static void test_all_levels_solvable(void) {
    LevelInfo levels[64];
    int count = storage_list_levels("assets/levels", levels, 64);
    printf("Found %d level files in assets/levels\n", count);
    assert(count >= 10);

    for (int i = 0; i < count; i++) {
        Grid *g = storage_load_level(levels[i].path);
        assert(g != NULL);
        ValidationResult vr = rules_validate_grid(g);
        if (vr != VALID_OK) {
            fprintf(stderr, "Level %s failed validation: %s\n",
                    levels[i].path, rules_validation_message(vr));
        }
        assert(vr == VALID_OK);

        BfsResult sol = bfs_solve(g, 250000);
        printf("  %-24s -> solved=%d steps=%d explored=%d\n",
               levels[i].name, sol.solved, sol.move_count, sol.states_explored);
        assert(sol.solved);

        Grid *check = grid_clone(g);
        int steps = 0, pushes = 0;
        assert(rules_apply_sequence(check, sol.moves, -1, &steps, &pushes));
        assert(grid_won(check));
        grid_free(check);

        bfs_result_free(&sol);
        grid_free(g);
    }
    printf("[PASS] test_all_levels_solvable\n");
}

int main(void) {
    test_grid_and_rules();
    test_deadlock_detection();
    test_stack_and_storage();
    test_game_orchestration();
    test_all_levels_solvable();
    printf("ALL CORE & STORAGE TESTS PASSED!\n");
    return 0;
}
