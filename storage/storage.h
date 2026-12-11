#ifndef SOKOBAN_STORAGE_H
#define SOKOBAN_STORAGE_H

#include <stdbool.h>
#include "core/grid.h"

typedef struct {
    int id;
    char nom[64];
    char prenom[64];
    char created_at[32];
    int character_id; /* index into the UI's character list (0 = default) */
} Profile;

typedef struct {
    int profile_id;
    int level_id;
    char *grid_state;
    int steps;
    int pushes;
    int elapsed_time;
    int undo_remaining;
    int hint_remaining;
    char *moves; /* move history 'U','D','L','R' from the level start (may be "") */
} SavedGame;

typedef struct {
    int profile_id;
    int level_id;
    char nom[64];
    char prenom[64];
    int best_steps;
    int best_pushes;
    int best_time;
    char *replay_moves;
} ScoreEntry;

typedef struct {
    int level_id;
    char name[128];
    char path[512];
    bool is_custom;
} LevelInfo;

/**
 * Open (or create) the SQLite3 database at `db_path`, creating parent
 * directories if missing, and initialize Profile, Saved, and Score tables.
 */
bool storage_init_db(const char *db_path);

/**
 * Close the SQLite3 database connection cleanly.
 */
void storage_close_db(void);

/**
 * Find an existing profile by (nom, prenom) or insert a new one.
 */
bool storage_load_or_create_profile(const char *nom, const char *prenom, Profile *out_profile);

/**
 * Read a profile by id.
 */
bool storage_get_profile(int profile_id, Profile *out_profile);

/**
 * Rename a profile. Fails if the names are empty or another profile
 * already uses the same (nom, prenom).
 */
bool storage_rename_profile(int profile_id, const char *nom, const char *prenom);

/**
 * Store the profile's chosen character.
 */
bool storage_set_profile_character(int profile_id, int character_id);

/**
 * Delete a profile with its saved game and all its scores.
 */
bool storage_delete_profile(int profile_id);

/**
 * Number of distinct levels the profile has completed.
 */
int storage_count_completed_levels(int profile_id);

/**
 * Save or overwrite the in-progress game for save->profile_id.
 */
bool storage_save_game(const SavedGame *save);

/**
 * Load the saved game for `profile_id`. Caller must free with storage_free_saved_game().
 */
bool storage_load_game(int profile_id, SavedGame *out_save);
void storage_free_saved_game(SavedGame *save);

/**
 * Check if `profile_id` currently has a saved game.
 */
bool storage_has_saved_game(int profile_id, int *out_level_id);

/**
 * Delete the saved game for `profile_id` (e.g., once the level is won).
 */
bool storage_delete_saved_game(int profile_id);

/**
 * Insert or update a player's best score for `level_id`.
 * Sets `*out_new_record` to true if no prior score existed or the new run
 * beats the old record (fewer steps, or equal steps and lower time).
 */
bool storage_update_score(int profile_id, int level_id,
                          int steps, int pushes, int elapsed_time,
                          const char *replay_moves, bool *out_new_record);

/**
 * Return true if `profile_id` has a recorded completion for `level_id`.
 */
bool storage_is_level_completed(int profile_id, int level_id);

/**
 * Retrieve a player's personal best score for `level_id`.
 * Caller must free with storage_free_score_entries(out_entry, 1).
 */
bool storage_get_personal_best(int profile_id, int level_id, ScoreEntry *out_entry);

/**
 * Query top scores for `level_id` ordered by best_steps ASC, best_time ASC.
 * Returns number of entries populated (up to max_entries).
 * Caller must free with storage_free_score_entries(out_entries, count).
 */
int storage_get_top_scores(int level_id, ScoreEntry *out_entries, int max_entries);
void storage_free_score_entries(ScoreEntry *entries, int count);

/**
 * Load and parse a Sokoban .txt map file into a Grid.
 * Returns NULL if file cannot be read or contains invalid geometry.
 */
Grid *storage_load_level(const char *file_path);

/**
 * Scan `levels_dir` for .txt level maps, sorted cleanly (standard levels first,
 * then custom levels), assigning deterministic level_ids.
 */
int storage_list_levels(const char *levels_dir, LevelInfo *out_levels, int max_levels);

/**
 * Export a validated Grid to `levels_dir/custom_XX.txt` (or sanitized name).
 * Writes the resulting path into `out_path` if non-NULL.
 */
bool storage_save_custom_level(const char *levels_dir, const Grid *grid,
                               const char *custom_name, char *out_path, int out_path_size);

#endif /* SOKOBAN_STORAGE_H */
