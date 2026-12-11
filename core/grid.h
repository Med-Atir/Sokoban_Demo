#ifndef SOKOBAN_CORE_GRID_H
#define SOKOBAN_CORE_GRID_H

#include <stdbool.h>

typedef enum {
    CASE_FLOOR = 0,
    CASE_WALL,
    CASE_TARGET,
    CASE_BOX,
    CASE_BOX_ON_TARGET,
    CASE_PLAYER,
    CASE_PLAYER_ON_TARGET
} Cases;

typedef enum {
    DIR_NONE = -1,
    DIR_UP = 0,
    DIR_DOWN = 1,
    DIR_LEFT = 2,
    DIR_RIGHT = 3
} Directions;

typedef struct {
    int row;
    int col;
} Position;

typedef struct {
    int rows;
    int cols;
    Cases **cells;
    Position player_pos;
} Grid;

/**
 * Allocate a new Grid initialized to CASE_FLOOR.
 * Returns NULL if dimensions are invalid or allocation fails.
 */
Grid *grid_create(int rows, int cols);

/**
 * Deep-copy an existing Grid.
 * Returns NULL if src is NULL or allocation fails.
 */
Grid *grid_clone(const Grid *src);

/**
 * Free all memory associated with a Grid. Safe to call with NULL.
 */
void grid_free(Grid *grid);

/**
 * Check whether (row, col) lies within [0, rows) x [0, cols).
 */
bool grid_in_bounds(const Grid *grid, int row, int col);

/**
 * Safely read a cell; returns CASE_WALL if out of bounds or grid is NULL.
 */
Cases grid_get(const Grid *grid, int row, int col);

/**
 * Safely set a cell and update player_pos if placing a player tile.
 * Returns false if out of bounds or grid is NULL.
 */
bool grid_set(Grid *grid, int row, int col, Cases cell);

/**
 * Locate the player tile in the grid and refresh grid->player_pos.
 * Returns {-1, -1} if no player is present.
 */
Position grid_find_player(const Grid *grid);

/**
 * Count boxes not yet on targets (CASE_BOX).
 */
int grid_count_boxes_off_target(const Grid *grid);

/**
 * Count total boxes (CASE_BOX + CASE_BOX_ON_TARGET).
 */
int grid_count_boxes(const Grid *grid);

/**
 * Count total targets (CASE_TARGET + CASE_BOX_ON_TARGET + CASE_PLAYER_ON_TARGET).
 */
int grid_count_targets(const Grid *grid);

/**
 * Count boxes currently resting on targets (CASE_BOX_ON_TARGET).
 */
int grid_count_boxes_on_targets(const Grid *grid);

/**
 * Convert between Cases enum and standard Sokoban ASCII characters.
 */
char grid_case_to_char(Cases c);
Cases grid_char_to_case(char ch, bool *valid);

/**
 * Convert between Directions enum and 'U', 'D', 'L', 'R'.
 */
char dir_to_char(Directions dir);
Directions char_to_dir(char ch);

/**
 * Return row/col deltas for a direction.
 */
void dir_delta(Directions dir, int *drow, int *dcol);

/**
 * Return the opposite direction (e.g., DIR_UP <-> DIR_DOWN).
 */
Directions dir_opposite(Directions dir);

/**
 * Serialize a Grid to a newly allocated '\n'-separated ASCII string.
 * Caller must free() the returned buffer.
 */
char *grid_serialize(const Grid *grid);

/**
 * Deserialize a '\n'-separated ASCII string back into a newly allocated Grid.
 * Returns NULL on invalid input.
 */
Grid *grid_deserialize(const char *str);

#endif /* SOKOBAN_CORE_GRID_H */
