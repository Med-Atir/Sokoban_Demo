#include "ui/ui_solver.h"

#include <string.h>

void ui_solver_init(SolverJob *job) {
    if (!job) {
        return;
    }
    memset(job, 0, sizeof(*job));
    atomic_init(&job->done, 0);
    atomic_init(&job->cancel, 0);
}

static int SDLCALL solver_thread_main(void *data) {
    SolverJob *job = (SolverJob *)data;
    job->result = bfs_solve_cancellable(job->grid, job->max_states, &job->cancel);
    atomic_store(&job->done, 1);
    return 0;
}

bool ui_solver_busy(const SolverJob *job) {
    return job && job->thread != NULL;
}

bool ui_solver_start(SolverJob *job, SolverJobKind kind, const Grid *grid,
                     int max_states, unsigned int state_version) {
    if (!job || !grid || ui_solver_busy(job)) {
        return false;
    }
    Grid *copy = grid_clone(grid);
    if (!copy) {
        return false;
    }
    job->kind = kind;
    job->state_version = state_version;
    job->grid = copy;
    job->max_states = max_states;
    memset(&job->result, 0, sizeof(job->result));
    atomic_store(&job->done, 0);
    atomic_store(&job->cancel, 0);
    job->thread = SDL_CreateThread(solver_thread_main, "bfs_solver", job);
    if (!job->thread) {
        grid_free(job->grid);
        job->grid = NULL;
        job->kind = SOLVER_JOB_NONE;
        return false;
    }
    return true;
}

static void join_job(SolverJob *job) {
    SDL_WaitThread(job->thread, NULL);
    job->thread = NULL;
    grid_free(job->grid);
    job->grid = NULL;
}

bool ui_solver_poll(SolverJob *job, SolverJobKind *out_kind,
                    unsigned int *out_version, BfsResult *out_result) {
    if (!ui_solver_busy(job) || !atomic_load(&job->done)) {
        return false;
    }
    join_job(job);
    if (out_kind) *out_kind = job->kind;
    if (out_version) *out_version = job->state_version;
    if (out_result) {
        *out_result = job->result;
    } else {
        bfs_result_free(&job->result);
    }
    memset(&job->result, 0, sizeof(job->result));
    job->kind = SOLVER_JOB_NONE;
    return true;
}

void ui_solver_cancel(SolverJob *job) {
    if (!ui_solver_busy(job)) {
        return;
    }
    atomic_store(&job->cancel, 1);
    join_job(job);
    bfs_result_free(&job->result);
    job->kind = SOLVER_JOB_NONE;
}
