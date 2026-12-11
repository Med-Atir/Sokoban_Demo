#include "core/game.h"
#include "storage/storage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void free_level_buffers(GameState *gs) {
    grid_free(gs->initial_grid);
    gs->initial_grid = NULL;
    grid_free(gs->grid);
    gs->grid = NULL;
    stack_clear(&gs->undo_stack);
    stack_clear(&gs->redo_stack);
    free(gs->optimal_solution);
    gs->optimal_solution = NULL;
    gs->optimal_length = 0;
    free(gs->replay_moves);
    gs->replay_moves = NULL;
    gs->replay_index = 0;
    gs->replay_total = 0;
}

static char *dup_string(const char *s) {
    if (!s) {
        return NULL;
    }
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (copy) {
        memcpy(copy, s, len + 1);
    }
    return copy;
}

void game_init(GameState *gs) {
    if (!gs) {
        return;
    }
    memset(gs, 0, sizeof(GameState));
    gs->status = GAME_STATUS_MENU;
    gs->player_dir = DIR_DOWN;
    gs->hint_dir = DIR_NONE;
    gs->max_undo_quota = GAME_DEFAULT_UNDO_QUOTA;
    gs->max_hint_quota = GAME_DEFAULT_HINT_QUOTA;
    gs->undo_remaining = gs->max_undo_quota;
    gs->hint_remaining = gs->max_hint_quota;
    stack_init(&gs->undo_stack);
    stack_init(&gs->redo_stack);
}

void game_cleanup(GameState *gs) {
    if (!gs) {
        return;
    }
    free_level_buffers(gs);
}

void game_set_profile(GameState *gs, int profile_id, const char *nom, const char *prenom) {
    if (!gs) {
        return;
    }
    gs->profile_id = profile_id;
    if (nom) {
        snprintf(gs->profile_nom, sizeof(gs->profile_nom), "%s", nom);
    } else {
        gs->profile_nom[0] = '\0';
    }
    if (prenom) {
        snprintf(gs->profile_prenom, sizeof(gs->profile_prenom), "%s", prenom);
    } else {
        gs->profile_prenom[0] = '\0';
    }
}

static void reset_play_counters(GameState *gs) {
    gs->player_dir = DIR_DOWN;
    gs->hint_dir = DIR_NONE;
    gs->hint_active = false;
    gs->steps = 0;
    gs->pushes = 0;
    gs->elapsed_seconds = 0;
    gs->max_undo_quota = GAME_DEFAULT_UNDO_QUOTA;
    gs->max_hint_quota = GAME_DEFAULT_HINT_QUOTA;
    gs->undo_remaining = gs->max_undo_quota;
    gs->hint_remaining = gs->max_hint_quota;
    gs->score_saved = false;
    gs->is_new_record = false;
    memset(&gs->last_move, 0, sizeof(gs->last_move));
}

bool game_start_level(GameState *gs, int level_id, const char *level_path, const char *level_name) {
    if (!gs || !level_path) {
        return false;
    }

    Grid *loaded = storage_load_level(level_path);
    if (!loaded) {
        return false;
    }

    free_level_buffers(gs);
    gs->initial_grid = loaded;
    gs->grid = grid_clone(loaded);
    if (!gs->grid) {
        free_level_buffers(gs);
        return false;
    }

    gs->level_id = level_id;
    snprintf(gs->level_path, sizeof(gs->level_path), "%s", level_path);
    snprintf(gs->level_name, sizeof(gs->level_name), "%s",
             level_name ? level_name : "Level");
    gs->is_test_play = false;
    reset_play_counters(gs);
    gs->state_version++;
    gs->status = grid_lost(gs->grid) ? GAME_STATUS_DEADLOCK : GAME_STATUS_PLAYING;
    return true;
}

bool game_start_custom_grid(GameState *gs, const Grid *editor_grid, const char *name) {
    if (!gs || !editor_grid) {
        return false;
    }
    Grid *copy = grid_clone(editor_grid);
    if (!copy) {
        return false;
    }

    free_level_buffers(gs);
    gs->initial_grid = copy;
    gs->grid = grid_clone(copy);
    if (!gs->grid) {
        free_level_buffers(gs);
        return false;
    }

    gs->level_id = -1;
    gs->level_path[0] = '\0';
    snprintf(gs->level_name, sizeof(gs->level_name), "%s",
             (name && name[0]) ? name : "Editor Test");
    gs->is_test_play = true;
    reset_play_counters(gs);
    gs->state_version++;
    gs->status = grid_lost(gs->grid) ? GAME_STATUS_DEADLOCK : GAME_STATUS_PLAYING;
    return true;
}

bool game_resume_saved(GameState *gs, int profile_id) {
    if (!gs || profile_id <= 0) {
        return false;
    }

    SavedGame save;
    memset(&save, 0, sizeof(save));
    if (!storage_load_game(profile_id, &save)) {
        return false;
    }

    Grid *saved_grid = grid_deserialize(save.grid_state);
    if (!saved_grid) {
        storage_free_saved_game(&save);
        return false;
    }

    LevelInfo levels[64];
    int n_levels = storage_list_levels("assets/levels", levels, 64);
    const char *found_path = NULL;
    const char *found_name = "Saved Level";
    for (int i = 0; i < n_levels; i++) {
        if (levels[i].level_id == save.level_id) {
            found_path = levels[i].path;
            found_name = levels[i].name;
            break;
        }
    }

    Grid *init_grid = found_path ? storage_load_level(found_path) : NULL;
    if (!init_grid) {
        init_grid = grid_clone(saved_grid);
    }

    free_level_buffers(gs);
    gs->initial_grid = init_grid;
    gs->grid = saved_grid;
    gs->level_id = save.level_id;
    if (found_path) {
        snprintf(gs->level_path, sizeof(gs->level_path), "%s", found_path);
    } else {
        gs->level_path[0] = '\0';
    }
    snprintf(gs->level_name, sizeof(gs->level_name), "%s", found_name);

    reset_play_counters(gs);
    gs->steps = save.steps;
    gs->pushes = save.pushes;

    /* Rebuild the undo history by replaying the saved moves from the level's
       start. This keeps Undo working after a resume and makes the replay saved
       on victory start from the real initial position. If the moves don't
       lead to the saved board (old save without history), keep the board as-is. */
    if (save.moves && save.moves[0] != '\0' && found_path) {
        Grid *rebuilt = grid_clone(init_grid);
        bool ok = rebuilt != NULL;
        int st = 0, pu = 0;
        for (int i = 0; ok && save.moves[i] != '\0'; i++) {
            Directions d = char_to_dir(save.moves[i]);
            if (d == DIR_NONE) {
                continue;
            }
            MoveResult mr = rules_move(rebuilt, d);
            if (!mr.moved) {
                ok = false;
                break;
            }
            stack_push(&gs->undo_stack, d, mr.pushed_box);
            st++;
            if (mr.pushed_box) {
                pu++;
            }
        }
        char *a = ok ? grid_serialize(rebuilt) : NULL;
        char *b = ok ? grid_serialize(saved_grid) : NULL;
        if (ok && a && b && strcmp(a, b) == 0) {
            grid_free(gs->grid);
            gs->grid = rebuilt;
            rebuilt = NULL;
            gs->steps = st;
            gs->pushes = pu;
        } else {
            stack_clear(&gs->undo_stack);
        }
        free(a);
        free(b);
        grid_free(rebuilt);
    }
    gs->elapsed_seconds = save.elapsed_time;
    gs->undo_remaining = save.undo_remaining;
    gs->hint_remaining = save.hint_remaining;
    gs->is_test_play = false;
    gs->state_version++;
    gs->status = grid_lost(gs->grid) ? GAME_STATUS_DEADLOCK : GAME_STATUS_PLAYING;

    storage_free_saved_game(&save);
    return true;
}

bool game_save_progress(const GameState *gs) {
    if (!gs || gs->is_test_play || gs->profile_id <= 0 || !gs->grid) {
        return false;
    }
    if (gs->status == GAME_STATUS_WON || gs->status == GAME_STATUS_REPLAY ||
        gs->status == GAME_STATUS_MENU || gs->status == GAME_STATUS_EDITOR) {
        return false;
    }

    char *serialized = grid_serialize(gs->grid);
    if (!serialized) {
        return false;
    }
    char *moves = stack_to_string(&gs->undo_stack);

    SavedGame save = {
        .profile_id = gs->profile_id,
        .level_id = gs->level_id,
        .grid_state = serialized,
        .steps = gs->steps,
        .pushes = gs->pushes,
        .elapsed_time = gs->elapsed_seconds,
        .undo_remaining = gs->undo_remaining,
        .hint_remaining = gs->hint_remaining,
        .moves = moves
    };

    bool ok = storage_save_game(&save);
    free(serialized);
    free(moves);
    return ok;
}

static void handle_victory(GameState *gs) {
    gs->status = GAME_STATUS_WON;
    gs->hint_active = false;
    gs->hint_dir = DIR_NONE;

    if (!gs->is_test_play && gs->profile_id > 0 && gs->level_id > 0 && !gs->score_saved) {
        char *moves = stack_to_string(&gs->undo_stack);
        bool new_rec = false;
        if (storage_update_score(gs->profile_id, gs->level_id,
                                 gs->steps, gs->pushes, gs->elapsed_seconds,
                                 moves ? moves : "", &new_rec)) {
            gs->score_saved = true;
            gs->is_new_record = new_rec;
        }
        free(moves);

        int saved_lvl = 0;
        if (storage_has_saved_game(gs->profile_id, &saved_lvl) && saved_lvl == gs->level_id) {
            storage_delete_saved_game(gs->profile_id);
        }
    }
}

bool game_move(GameState *gs, Directions dir) {
    if (!gs || !gs->grid || dir == DIR_NONE) {
        return false;
    }
    if (gs->status != GAME_STATUS_PLAYING) {
        return false;
    }

    gs->player_dir = dir;
    MoveResult mr = rules_move(gs->grid, dir);
    if (!mr.moved) {
        return false;
    }

    stack_push(&gs->undo_stack, dir, mr.pushed_box);
    stack_clear(&gs->redo_stack);
    gs->state_version++;

    gs->steps++;
    if (mr.pushed_box) {
        gs->pushes++;
    }
    gs->hint_active = false;
    gs->hint_dir = DIR_NONE;

    gs->last_move.active = true;
    gs->last_move.player_from = mr.prev_player;
    gs->last_move.player_to = mr.new_player;
    gs->last_move.pushed_box = mr.pushed_box;
    gs->last_move.box_from = mr.prev_box;
    gs->last_move.box_to = mr.new_box;

    if (grid_won(gs->grid)) {
        handle_victory(gs);
    } else if (grid_lost(gs->grid)) {
        gs->status = GAME_STATUS_DEADLOCK;
    }

    return true;
}

bool game_undo(GameState *gs) {
    if (!gs || !gs->grid) {
        return false;
    }
    if (gs->status != GAME_STATUS_PLAYING && gs->status != GAME_STATUS_DEADLOCK) {
        return false;
    }
    if (gs->undo_remaining <= 0 || stack_is_empty(&gs->undo_stack)) {
        return false;
    }

    Directions dir = DIR_NONE;
    bool was_push = false;
    if (!stack_pop(&gs->undo_stack, &dir, &was_push)) {
        return false;
    }

    if (!rules_unmove(gs->grid, dir, was_push)) {
        stack_push(&gs->undo_stack, dir, was_push);
        return false;
    }

    stack_push(&gs->redo_stack, dir, was_push);
    gs->state_version++;
    gs->undo_remaining--;
    if (gs->steps > 0) {
        gs->steps--;
    }
    if (was_push && gs->pushes > 0) {
        gs->pushes--;
    }
    gs->player_dir = dir;
    gs->hint_active = false;
    gs->hint_dir = DIR_NONE;
    memset(&gs->last_move, 0, sizeof(gs->last_move));
    gs->status = grid_lost(gs->grid) ? GAME_STATUS_DEADLOCK : GAME_STATUS_PLAYING;
    return true;
}

bool game_redo(GameState *gs) {
    if (!gs || !gs->grid) {
        return false;
    }
    if (gs->status != GAME_STATUS_PLAYING && gs->status != GAME_STATUS_DEADLOCK) {
        return false;
    }
    if (stack_is_empty(&gs->redo_stack)) {
        return false;
    }

    Directions dir = DIR_NONE;
    bool was_push = false;
    if (!stack_pop(&gs->redo_stack, &dir, &was_push)) {
        return false;
    }

    MoveResult mr = rules_move(gs->grid, dir);
    if (!mr.moved) {
        stack_push(&gs->redo_stack, dir, was_push);
        return false;
    }

    stack_push(&gs->undo_stack, dir, mr.pushed_box);
    gs->state_version++;
    gs->steps++;
    if (mr.pushed_box) {
        gs->pushes++;
    }
    gs->player_dir = dir;
    gs->hint_active = false;
    gs->hint_dir = DIR_NONE;

    gs->last_move.active = true;
    gs->last_move.player_from = mr.prev_player;
    gs->last_move.player_to = mr.new_player;
    gs->last_move.pushed_box = mr.pushed_box;
    gs->last_move.box_from = mr.prev_box;
    gs->last_move.box_to = mr.new_box;

    if (grid_won(gs->grid)) {
        handle_victory(gs);
    } else if (grid_lost(gs->grid)) {
        gs->status = GAME_STATUS_DEADLOCK;
    } else {
        gs->status = GAME_STATUS_PLAYING;
    }
    return true;
}

void game_reset(GameState *gs) {
    if (!gs || !gs->initial_grid) {
        return;
    }
    Grid *fresh = grid_clone(gs->initial_grid);
    if (!fresh) {
        return;
    }
    grid_free(gs->grid);
    gs->grid = fresh;
    stack_clear(&gs->undo_stack);
    stack_clear(&gs->redo_stack);
    free(gs->optimal_solution);
    gs->optimal_solution = NULL;
    gs->optimal_length = 0;

    gs->player_dir = DIR_DOWN;
    gs->hint_dir = DIR_NONE;
    gs->hint_active = false;
    gs->steps = 0;
    gs->pushes = 0;
    gs->elapsed_seconds = 0;
    /* Quotas are per game: a reset does not give undos/hints back. */
    gs->score_saved = false;
    gs->is_new_record = false;
    memset(&gs->last_move, 0, sizeof(gs->last_move));
    gs->state_version++;
    gs->status = grid_lost(gs->grid) ? GAME_STATUS_DEADLOCK : GAME_STATUS_PLAYING;
}

bool game_can_request_hint(const GameState *gs) {
    return gs && gs->grid && gs->status == GAME_STATUS_PLAYING && gs->hint_remaining > 0;
}

bool game_apply_hint(GameState *gs, Directions dir) {
    if (!game_can_request_hint(gs) || dir == DIR_NONE) {
        return false;
    }
    gs->hint_dir = dir;
    gs->hint_active = true;
    gs->hint_remaining--;
    return true;
}

Directions game_request_hint(GameState *gs) {
    if (!game_can_request_hint(gs)) {
        return DIR_NONE;
    }
    Directions hint = bfs_get_hint(gs->grid, GAME_BFS_MAX_STATES);
    return game_apply_hint(gs, hint) ? hint : DIR_NONE;
}

void game_set_optimal_solution(GameState *gs, char *moves, int length) {
    if (!gs) {
        free(moves);
        return;
    }
    free(gs->optimal_solution);
    gs->optimal_solution = moves;
    gs->optimal_length = moves ? length : 0;
}

const char *game_get_optimal_solution(GameState *gs) {
    if (!gs || !gs->initial_grid) {
        return NULL;
    }
    if (gs->status != GAME_STATUS_WON && gs->status != GAME_STATUS_REPLAY) {
        return NULL;
    }
    if (gs->optimal_solution) {
        return gs->optimal_solution;
    }

    BfsResult res = bfs_solve(gs->initial_grid, GAME_BFS_MAX_STATES);
    if (res.solved && res.moves) {
        gs->optimal_solution = res.moves;
        gs->optimal_length = res.move_count;
        return gs->optimal_solution;
    }
    bfs_result_free(&res);
    return NULL;
}

bool game_start_replay(GameState *gs, const char *level_path, const char *moves, const char *title) {
    if (!gs || !moves) {
        return false;
    }

    char *moves_copy = dup_string(moves);
    char *path_copy = level_path ? dup_string(level_path) : dup_string("");
    char title_copy[128];
    snprintf(title_copy, sizeof(title_copy), "%s", title ? title : "Replay");
    if (!moves_copy || !path_copy) {
        free(moves_copy);
        free(path_copy);
        return false;
    }

    Grid *loaded = NULL;
    if (level_path && level_path[0] != '\0') {
        loaded = storage_load_level(level_path);
    } else if (gs->initial_grid) {
        loaded = grid_clone(gs->initial_grid);
    }
    if (!loaded) {
        free(moves_copy);
        free(path_copy);
        return false;
    }

    free_level_buffers(gs);
    gs->initial_grid = loaded;
    gs->grid = grid_clone(loaded);
    if (!gs->grid) {
        free(moves_copy);
        free(path_copy);
        free_level_buffers(gs);
        return false;
    }

    gs->replay_moves = moves_copy;
    gs->replay_total = (int)strlen(moves_copy);
    gs->replay_index = 0;
    snprintf(gs->level_path, sizeof(gs->level_path), "%s", path_copy);
    snprintf(gs->level_name, sizeof(gs->level_name), "%s", title_copy);
    free(path_copy);
    gs->steps = 0;
    gs->pushes = 0;
    gs->player_dir = DIR_DOWN;
    gs->hint_active = false;
    gs->hint_dir = DIR_NONE;
    memset(&gs->last_move, 0, sizeof(gs->last_move));
    gs->state_version++;
    gs->status = GAME_STATUS_REPLAY;
    return true;
}

bool game_step_replay(GameState *gs) {
    if (!gs || gs->status != GAME_STATUS_REPLAY || !gs->grid || !gs->replay_moves) {
        return false;
    }
    while (gs->replay_index < gs->replay_total) {
        Directions dir = char_to_dir(gs->replay_moves[gs->replay_index++]);
        if (dir == DIR_NONE) {
            continue;
        }
        gs->player_dir = dir;
        MoveResult mr = rules_move(gs->grid, dir);
        if (!mr.moved) {
            return false;
        }
        gs->steps++;
        if (mr.pushed_box) {
            gs->pushes++;
        }
        gs->last_move.active = true;
        gs->last_move.player_from = mr.prev_player;
        gs->last_move.player_to = mr.new_player;
        gs->last_move.pushed_box = mr.pushed_box;
        gs->last_move.box_from = mr.prev_box;
        gs->last_move.box_to = mr.new_box;
        return true;
    }
    return false;
}

void game_reset_replay(GameState *gs) {
    if (!gs || gs->status != GAME_STATUS_REPLAY || !gs->initial_grid) {
        return;
    }
    Grid *fresh = grid_clone(gs->initial_grid);
    if (!fresh) {
        return;
    }
    grid_free(gs->grid);
    gs->grid = fresh;
    gs->replay_index = 0;
    gs->steps = 0;
    gs->pushes = 0;
    gs->player_dir = DIR_DOWN;
    memset(&gs->last_move, 0, sizeof(gs->last_move));
}

void game_set_paused(GameState *gs, bool paused) {
    if (!gs) {
        return;
    }
    if (paused && gs->status == GAME_STATUS_PLAYING) {
        gs->status = GAME_STATUS_PAUSED;
    } else if (!paused && gs->status == GAME_STATUS_PAUSED) {
        gs->status = GAME_STATUS_PLAYING;
    }
}

void game_tick_second(GameState *gs) {
    if (!gs) {
        return;
    }
    if (gs->status == GAME_STATUS_PLAYING) {
        gs->elapsed_seconds++;
    }
}

char *game_get_moves_string(const GameState *gs) {
    if (!gs) {
        return NULL;
    }
    return stack_to_string(&gs->undo_stack);
}
