#ifndef SOKOBAN_UI_SOLVER_H
#define SOKOBAN_UI_SOLVER_H

#include <stdatomic.h>
#include <stdbool.h>
#include <SDL3/SDL.h>
#include "core/bfs.h"
#include "core/grid.h"

/* Runs the BFS solver on a background thread so the window keeps
   responding while a hint or the optimal solution is computed. */

typedef enum {
    SOLVER_JOB_NONE = 0,
    SOLVER_JOB_HINT,
    SOLVER_JOB_OPTIMAL
} SolverJobKind;

typedef struct {
    SDL_Thread *thread;
    SolverJobKind kind;
    unsigned int state_version; /* GameState.state_version when the job started */
    Grid *grid;                 /* private copy owned by the job */
    int max_states;
    BfsResult result;
    atomic_int done;
    atomic_int cancel;
} SolverJob;

void ui_solver_init(SolverJob *job);

/* Start a job on a copy of `grid`. Fails if a job is already running. */
bool ui_solver_start(SolverJob *job, SolverJobKind kind, const Grid *grid,
                     int max_states, unsigned int state_version);

bool ui_solver_busy(const SolverJob *job);

/* If the running job finished, join it and hand over its result (caller
   frees it with bfs_result_free). Returns false while still running. */
bool ui_solver_poll(SolverJob *job, SolverJobKind *out_kind,
                    unsigned int *out_version, BfsResult *out_result);

/* Ask the job to stop, wait for it, and drop its result. */
void ui_solver_cancel(SolverJob *job);

#endif /* SOKOBAN_UI_SOLVER_H */
