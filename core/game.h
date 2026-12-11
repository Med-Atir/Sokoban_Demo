#ifndef SOKOBAN_CORE_GAME_H
#define SOKOBAN_CORE_GAME_H

#include <stdbool.h>
#include "core/grid.h"
#include "core/rules.h"
#include "core/stack.h"
#include "core/bfs.h"

#define GAME_DEFAULT_UNDO_QUOTA 3
#define GAME_DEFAULT_HINT_QUOTA 1
#define GAME_BFS_MAX_STATES 250000

/* Note: the class diagram's LOST status is GAME_STATUS_DEADLOCK here
   (a box is stuck for good, so the level can no longer be won). */
typedef enum {
    GAME_STATUS_MENU = 0,
    GAME_STATUS_PLAYING,
    GAME_STATUS_PAUSED,
    GAME_STATUS_WON,
    GAME_STATUS_DEADLOCK,
    GAME_STATUS_REPLAY,
    GAME_STATUS_EDITOR
} GameStatus;

typedef struct {
    bool active;
    Position player_from;
    Position player_to;
    bool pushed_box;
    Position box_from;
    Position box_to;
} MoveAnimInfo;

typedef struct {
    GameStatus status;

    int profile_id;
    char profile_nom[64];
    char profile_prenom[64];

    int level_id;
    char level_name[128];
    char level_path[512];

    Grid *initial_grid;
    Grid *grid;

    Directions player_dir;
    Directions hint_dir;
    bool hint_active;

    int steps;
    int pushes;
    int elapsed_seconds;
    int undo_remaining;
    int hint_remaining;
    int max_undo_quota;
    int max_hint_quota;

    MvtPile undo_stack;
    MvtPile redo_stack;

    bool is_test_play;
    bool score_saved;
    bool is_new_record;

    char *optimal_solution;
    int optimal_length;

    char *replay_moves;
    int replay_index;
    int replay_total;

    MoveAnimInfo last_move;

    /* Bumped on every change to `grid` (move, undo, redo, reset, load).
       Lets async work (e.g. a background hint search) detect stale results. */
    unsigned int state_version;
} GameState;

/**
 * Initialize a GameState to clean defaults.
 */
void game_init(GameState *gs);

/**
 * Release all dynamic memory held by GameState.
 */
void game_cleanup(GameState *gs);

/**
 * Set the active player profile info inside GameState.
 */
void game_set_profile(GameState *gs, int profile_id, const char *nom, const char *prenom);

/**
 * Start a level loaded from disk (`level_path`).
 */
bool game_start_level(GameState *gs, int level_id, const char *level_path, const char *level_name);

/**
 * Start a temporary test-play session from an in-memory editor grid.
 */
bool game_start_custom_grid(GameState *gs, const Grid *editor_grid, const char *name);

/**
 * Resume a saved game for `profile_id` from SQLite3 storage.
 */
bool game_resume_saved(GameState *gs, int profile_id);

/**
 * Persist the current in-progress game to SQLite3 storage.
 */
bool game_save_progress(const GameState *gs);

/**
 * Execute a player move in `dir`, updating counters, stacks, win/deadlock state,
 * and score persistence if won.
 * Returns true if the player moved.
 */
bool game_move(GameState *gs, Directions dir);

/**
 * Undo the last move if undo quota and undo stack permit.
 */
bool game_undo(GameState *gs);

/**
 * Redo a previously undone move.
 */
bool game_redo(GameState *gs);

/**
 * Reset the current level back to its initial state.
 * Undo/hint quotas are per game and are NOT refilled by a reset.
 */
void game_reset(GameState *gs);

/**
 * Compute and activate a BFS hint if hint quota permits.
 * Returns the suggested direction, or DIR_NONE if unavailable.
 */
Directions game_request_hint(GameState *gs);

/**
 * True if a hint may be requested now (playing, quota left).
 */
bool game_can_request_hint(const GameState *gs);

/**
 * Activate a hint computed elsewhere (e.g. on a background thread) and
 * consume one hint from the quota. Returns false if not allowed or dir is DIR_NONE.
 */
bool game_apply_hint(GameState *gs, Directions dir);

/**
 * Store an optimal solution computed elsewhere. Takes ownership of `moves`.
 */
void game_set_optimal_solution(GameState *gs, char *moves, int length);

/**
 * Compute (once, lazily) and return the optimal BFS move sequence after winning.
 * Returns NULL if level has not been won or BFS could not solve within limit.
 */
const char *game_get_optimal_solution(GameState *gs);

/**
 * Prepare replay playback for a level from `level_path` and a `moves` string.
 */
bool game_start_replay(GameState *gs, const char *level_path, const char *moves, const char *title);

/**
 * Advance replay by 1 step. Returns true if a step was executed, false at end.
 */
bool game_step_replay(GameState *gs);

/**
 * Reset replay playback back to step 0.
 */
void game_reset_replay(GameState *gs);

/**
 * Pause or resume gameplay.
 */
void game_set_paused(GameState *gs, bool paused);

/**
 * Advance elapsed timer by 1 second when in GAME_STATUS_PLAYING.
 */
void game_tick_second(GameState *gs);

/**
 * Return a newly allocated move history string from undo_stack. Caller frees.
 */
char *game_get_moves_string(const GameState *gs);

#endif /* SOKOBAN_CORE_GAME_H */
