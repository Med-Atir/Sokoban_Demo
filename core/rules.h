#ifndef SOKOBAN_CORE_RULES_H
#define SOKOBAN_CORE_RULES_H

#include <stdbool.h>
#include "core/grid.h"

typedef struct {
    bool moved;
    bool pushed_box;
    bool box_placed_on_target;
    Position prev_player;
    Position new_player;
    Position prev_box;
    Position new_box;
} MoveResult;

typedef enum {
    VALID_OK = 0,
    VALID_ERR_NULL,
    VALID_ERR_DIMENSIONS,
    VALID_ERR_NO_PLAYER,
    VALID_ERR_MULTIPLE_PLAYERS,
    VALID_ERR_NO_BOXES,
    VALID_ERR_BOX_TARGET_MISMATCH,
    VALID_ERR_UNCLOSED_WALLS,
    VALID_ERR_ALREADY_WON,
    VALID_ERR_ALREADY_DEADLOCK
} ValidationResult;

/**
 * Attempt to move the player in direction `dir` on `grid`.
 * Handles wall collisions, single-box pushes, and target overlap transitions.
 */
MoveResult rules_move(Grid *grid, Directions dir);

/**
 * Undo a single move previously executed on `grid` (used for Undo stack).
 * Moves the player back in the opposite direction and pulls the box if `was_push` is true.
 */
bool rules_unmove(Grid *grid, Directions dir, bool was_push);

/**
 * Apply a string of direction chars ('U','D','L','R') up to `max_steps`
 * (or the entire string if max_steps < 0).
 * Returns true if every step in the range succeeded.
 */
bool rules_apply_sequence(Grid *grid, const char *moves, int max_steps,
                          int *out_steps, int *out_pushes);

/**
 * Return true if the puzzle is won (at least one target and zero boxes off target).
 */
bool grid_won(const Grid *grid);

/**
 * Return true if any non-target box is in an irreversible deadlock state:
 *   1) Corner deadlock (adjacent orthogonal walls)
 *   2) Wall-line deadlock (trapped against a wall segment with no target)
 *   3) Frozen 2x2 wall/box cluster containing a non-target box
 */
bool grid_lost(const Grid *grid);

/**
 * Validate structural integrity of a level grid (for editor & file loading).
 */
ValidationResult rules_validate_grid(const Grid *grid);

/**
 * Return a human-readable diagnostic string for a ValidationResult.
 */
const char *rules_validation_message(ValidationResult res);

#endif /* SOKOBAN_CORE_RULES_H */
