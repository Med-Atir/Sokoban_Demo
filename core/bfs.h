#ifndef SOKOBAN_CORE_BFS_H
#define SOKOBAN_CORE_BFS_H

#include <stdatomic.h>
#include <stdbool.h>
#include "core/grid.h"

typedef struct BfsCellule {
    Grid *state;
    char *path;
    int path_len;
    int pushes;
    struct BfsCellule *next;
} BfsCellule;

typedef struct {
    BfsCellule *front;
    BfsCellule *rear;
    int size;
} BfsFile;

typedef struct {
    bool solved;
    char *moves;
    int move_count;
    int states_explored;
} BfsResult;

/**
 * Dynamic queue primitives for BFS.
 */
void bfs_queue_init(BfsFile *q);
bool bfs_queue_enqueue(BfsFile *q, Grid *state, const char *path, int path_len, int pushes);
BfsCellule *bfs_queue_dequeue(BfsFile *q);
void bfs_queue_clear(BfsFile *q);

/**
 * Run Breadth-First Search from `start_grid` to find a shortest-step solution,
 * pruning deadlocked states via grid_lost() and avoiding revisited states.
 * `max_states` limits explored states (pass <= 0 for default cap, e.g. 200000).
 */
BfsResult bfs_solve(const Grid *start_grid, int max_states);

/**
 * Same as bfs_solve(), but stops early (unsolved) as soon as `*cancel`
 * becomes non-zero. Lets a UI thread abort a background search.
 * `cancel` may be NULL.
 */
BfsResult bfs_solve_cancellable(const Grid *start_grid, int max_states,
                                const atomic_int *cancel);

/**
 * Compute the immediate next optimal direction from `current_grid`.
 * Returns DIR_NONE if unsolvable or state limit exceeded.
 */
Directions bfs_get_hint(const Grid *current_grid, int max_states);

/**
 * Free resources owned by a BfsResult.
 */
void bfs_result_free(BfsResult *res);

#endif /* SOKOBAN_CORE_BFS_H */
