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

/* Scratch files go in the test's own build directory (always writable by
   whoever builds), never in a shared fixed path like /tmp. */
#ifndef SOKOBAN_TEST_TMP
#define SOKOBAN_TEST_TMP "test_tmp"
#endif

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

    const char *test_db = SOKOBAN_TEST_TMP "/suite.db";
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
    const char *test_db = SOKOBAN_TEST_TMP "/game.db";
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
    /* Move history survives a save/resume, so Undo still works */
    assert(stack_size(&resumed.undo_stack) == 1);
    assert(game_undo(&resumed));
    assert(resumed.steps == 0);
    assert(game_redo(&resumed));

    /* Play to victory using BFS hints; reset keeps the per-game quotas */
    int undo_before = resumed.undo_remaining;
    game_reset(&resumed);
    assert(resumed.undo_remaining == undo_before);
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
    assert(storage_save_custom_level(SOKOBAN_TEST_TMP "/custom_levels", resumed.initial_grid,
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

static bool grids_equal(const Grid *a, const Grid *b) {
    if (a->rows != b->rows || a->cols != b->cols) return false;
    for (int r = 0; r < a->rows; r++) {
        if (memcmp(a->cells[r], b->cells[r], (size_t)a->cols * sizeof(Cases)) != 0) return false;
    }
    return a->player_pos.row == b->player_pos.row && a->player_pos.col == b->player_pos.col;
}

/* Random walks on every level: each move must keep the board consistent,
   be exactly reversible by rules_unmove, and replay identically from its
   move string. A refused move must not change the board. */
static void test_movement_fuzz(void) {
    LevelInfo levels[64];
    int count = storage_list_levels("assets/levels", levels, 64);
    unsigned int seed = 12345u;
    long moves_checked = 0;
    for (int i = 0; i < count; i++) {
        Grid *start = storage_load_level(levels[i].path);
        assert(start != NULL);
        int boxes = grid_count_boxes(start);
        for (int trial = 0; trial < 100; trial++) {
            Grid *g = grid_clone(start);
            MvtPile hist;
            stack_init(&hist);
            for (int k = 0; k < 150; k++) {
                seed = seed * 1103515245u + 12345u;
                Directions d = (Directions)((seed >> 16) % 4);
                Grid *before = grid_clone(g);
                MoveResult mr = rules_move(g, d);
                if (mr.moved) {
                    stack_push(&hist, d, mr.pushed_box);
                    Position f = grid_find_player(g);
                    assert(f.row == g->player_pos.row && f.col == g->player_pos.col);
                    assert(grid_count_boxes(g) == boxes);
                    assert(abs(mr.new_player.row - mr.prev_player.row) +
                           abs(mr.new_player.col - mr.prev_player.col) == 1);
                    Grid *back = grid_clone(g);
                    assert(rules_unmove(back, d, mr.pushed_box));
                    assert(grids_equal(back, before));
                    grid_free(back);
                    moves_checked++;
                } else {
                    assert(grids_equal(g, before));
                }
                grid_free(before);
            }
            char *str = stack_to_string(&hist);
            Grid *replayed = grid_clone(start);
            assert(rules_apply_sequence(replayed, str, -1, NULL, NULL));
            assert(grids_equal(replayed, g));
            grid_free(replayed);
            free(str);
            stack_clear(&hist);
            grid_free(g);
        }
        grid_free(start);
    }
    printf("[PASS] test_movement_fuzz (%ld moves checked)\n", moves_checked);
}

static void test_quotas(void) {
    GameState gs;
    game_init(&gs);
    assert(game_start_level(&gs, 1, "assets/levels/level_01.txt", "Level 01"));
    assert(gs.undo_remaining == 3 && gs.hint_remaining == 1);
    assert(game_request_hint(&gs) != DIR_NONE);
    assert(gs.hint_remaining == 0);
    assert(!game_can_request_hint(&gs));
    assert(game_request_hint(&gs) == DIR_NONE);

    /* walk back and forth, then use all 3 undos */
    for (int i = 0; i < 4; i++) {
        assert(game_move(&gs, (i % 2) ? DIR_RIGHT : DIR_LEFT));
    }
    assert(game_undo(&gs) && game_undo(&gs) && game_undo(&gs));
    assert(gs.undo_remaining == 0);
    assert(!game_undo(&gs));
    game_cleanup(&gs);
    printf("[PASS] test_quotas\n");
}

static void test_profile_management(void) {
    const char *test_db = SOKOBAN_TEST_TMP "/profiles.db";
    remove(test_db);
    assert(storage_init_db(test_db));

    Profile a, b, got;
    assert(storage_load_or_create_profile("Alpha", "One", &a));
    assert(storage_load_or_create_profile("Beta", "Two", &b));
    assert(a.character_id == 0);

    assert(storage_get_profile(a.id, &got) && strcmp(got.nom, "Alpha") == 0);
    assert(storage_rename_profile(a.id, "Gamma", "Three"));
    assert(storage_get_profile(a.id, &got) && strcmp(got.nom, "Gamma") == 0);
    assert(!storage_rename_profile(a.id, "Beta", "Two")); /* taken */
    assert(!storage_rename_profile(a.id, "  ", "X"));     /* empty */

    assert(storage_set_profile_character(a.id, 4));
    assert(storage_get_profile(a.id, &got) && got.character_id == 4);

    bool rec = false;
    assert(storage_update_score(a.id, 1, 10, 2, 5, "UD", &rec));
    assert(storage_count_completed_levels(a.id) == 1);
    SavedGame sv = {.profile_id = a.id, .level_id = 1, .grid_state = "#@#", .moves = "LR"};
    assert(storage_save_game(&sv));

    assert(storage_delete_profile(a.id));
    assert(!storage_get_profile(a.id, &got));
    assert(!storage_has_saved_game(a.id, NULL));
    assert(storage_count_completed_levels(a.id) == 0);
    assert(storage_get_profile(b.id, &got)); /* others untouched */

    storage_close_db();
    remove(test_db);
    printf("[PASS] test_profile_management\n");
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
    test_movement_fuzz();
    test_quotas();
    test_profile_management();
    test_all_levels_solvable();
    printf("ALL CORE & STORAGE TESTS PASSED!\n");
    return 0;
}
