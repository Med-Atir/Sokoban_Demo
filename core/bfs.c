#include "core/bfs.h"
#include "core/rules.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define BFS_DEFAULT_MAX_STATES 250000

void bfs_queue_init(BfsFile *q) {
    if (!q) {
        return;
    }
    q->front = NULL;
    q->rear = NULL;
    q->size = 0;
}

bool bfs_queue_enqueue(BfsFile *q, Grid *state, const char *path, int path_len, int pushes) {
    if (!q || !state) {
        return false;
    }
    BfsCellule *node = (BfsCellule *)malloc(sizeof(BfsCellule));
    if (!node) {
        return false;
    }
    node->path = (char *)malloc((size_t)path_len + 1);
    if (!node->path) {
        free(node);
        return false;
    }
    if (path && path_len > 0) {
        memcpy(node->path, path, (size_t)path_len);
    }
    node->path[path_len] = '\0';
    node->state = state;
    node->path_len = path_len;
    node->pushes = pushes;
    node->next = NULL;

    if (q->rear) {
        q->rear->next = node;
    } else {
        q->front = node;
    }
    q->rear = node;
    q->size++;
    return true;
}

BfsCellule *bfs_queue_dequeue(BfsFile *q) {
    if (!q || !q->front) {
        return NULL;
    }
    BfsCellule *node = q->front;
    q->front = node->next;
    if (!q->front) {
        q->rear = NULL;
    }
    q->size--;
    node->next = NULL;
    return node;
}

void bfs_queue_clear(BfsFile *q) {
    if (!q) {
        return;
    }
    BfsCellule *cur = q->front;
    while (cur) {
        BfsCellule *next = cur->next;
        grid_free(cur->state);
        free(cur->path);
        free(cur);
        cur = next;
    }
    q->front = NULL;
    q->rear = NULL;
    q->size = 0;
}

static void bfs_cellule_free(BfsCellule *node) {
    if (!node) {
        return;
    }
    grid_free(node->state);
    free(node->path);
    free(node);
}

/* ---- Compact State Key & Open-Addressing Hash Set ---- */

typedef struct {
    uint64_t hash;
    uint16_t *key; /* length = 1 (player) + num_boxes */
} HashSlot;

typedef struct {
    HashSlot *slots;
    size_t capacity;
    size_t count;
    int key_len;
} StateSet;

static uint64_t fnv1a_u16(const uint16_t *data, int len) {
    uint64_t h = 14695981039346656037ULL;
    const uint8_t *bytes = (const uint8_t *)data;
    size_t byte_len = (size_t)len * sizeof(uint16_t);
    for (size_t i = 0; i < byte_len; i++) {
        h ^= (uint64_t)bytes[i];
        h *= 1099511628211ULL;
    }
    return h ? h : 1ULL;
}

static bool encode_state(const Grid *g, uint16_t *out_key, int expected_boxes) {
    int p_idx = -1;
    int b_count = 0;
    for (int r = 0; r < g->rows; r++) {
        for (int c = 0; c < g->cols; c++) {
            Cases cell = g->cells[r][c];
            uint16_t pos = (uint16_t)(r * g->cols + c);
            if (cell == CASE_PLAYER || cell == CASE_PLAYER_ON_TARGET) {
                p_idx = (int)pos;
            } else if (cell == CASE_BOX || cell == CASE_BOX_ON_TARGET) {
                if (b_count < expected_boxes) {
                    out_key[1 + b_count] = pos;
                }
                b_count++;
            }
        }
    }
    if (p_idx < 0 || b_count != expected_boxes) {
        return false;
    }
    out_key[0] = (uint16_t)p_idx;
    return true;
}

static bool state_set_init(StateSet *set, int key_len, size_t initial_cap) {
    set->capacity = initial_cap;
    set->count = 0;
    set->key_len = key_len;
    set->slots = (HashSlot *)calloc(initial_cap, sizeof(HashSlot));
    return set->slots != NULL;
}

static void state_set_free(StateSet *set) {
    if (!set || !set->slots) {
        return;
    }
    for (size_t i = 0; i < set->capacity; i++) {
        free(set->slots[i].key);
    }
    free(set->slots);
    set->slots = NULL;
    set->capacity = 0;
    set->count = 0;
}

static bool state_set_rehash(StateSet *set) {
    size_t new_cap = set->capacity * 2;
    HashSlot *new_slots = (HashSlot *)calloc(new_cap, sizeof(HashSlot));
    if (!new_slots) {
        return false;
    }
    size_t mask = new_cap - 1;
    for (size_t i = 0; i < set->capacity; i++) {
        if (set->slots[i].key != NULL) {
            size_t idx = (size_t)(set->slots[i].hash & mask);
            while (new_slots[idx].key != NULL) {
                idx = (idx + 1) & mask;
            }
            new_slots[idx] = set->slots[i];
        }
    }
    free(set->slots);
    set->slots = new_slots;
    set->capacity = new_cap;
    return true;
}

/* Returns true if newly inserted, false if already present or OOM */
static bool state_set_insert(StateSet *set, const uint16_t *key, bool *oom) {
    *oom = false;
    if ((set->count + 1) * 10 >= set->capacity * 6) {
        if (!state_set_rehash(set)) {
            *oom = true;
            return false;
        }
    }

    uint64_t h = fnv1a_u16(key, set->key_len);
    size_t mask = set->capacity - 1;
    size_t idx = (size_t)(h & mask);
    size_t key_bytes = (size_t)set->key_len * sizeof(uint16_t);

    while (set->slots[idx].key != NULL) {
        if (set->slots[idx].hash == h &&
            memcmp(set->slots[idx].key, key, key_bytes) == 0) {
            return false;
        }
        idx = (idx + 1) & mask;
    }

    uint16_t *copy = (uint16_t *)malloc(key_bytes);
    if (!copy) {
        *oom = true;
        return false;
    }
    memcpy(copy, key, key_bytes);
    set->slots[idx].hash = h;
    set->slots[idx].key = copy;
    set->count++;
    return true;
}

BfsResult bfs_solve(const Grid *start_grid, int max_states) {
    return bfs_solve_cancellable(start_grid, max_states, NULL);
}

BfsResult bfs_solve_cancellable(const Grid *start_grid, int max_states,
                                const atomic_int *cancel) {
    BfsResult res = {
        .solved = false,
        .moves = NULL,
        .move_count = 0,
        .states_explored = 0
    };

    if (!start_grid) {
        return res;
    }

    if (max_states <= 0) {
        max_states = BFS_DEFAULT_MAX_STATES;
    }

    if (grid_won(start_grid)) {
        res.solved = true;
        res.moves = (char *)malloc(1);
        if (res.moves) {
            res.moves[0] = '\0';
        }
        res.move_count = 0;
        return res;
    }

    if (grid_lost(start_grid)) {
        return res;
    }

    int num_boxes = grid_count_boxes(start_grid);
    if (num_boxes <= 0 || num_boxes != grid_count_targets(start_grid)) {
        return res;
    }

    int key_len = 1 + num_boxes;
    uint16_t *scratch_key = (uint16_t *)malloc((size_t)key_len * sizeof(uint16_t));
    if (!scratch_key) {
        return res;
    }

    StateSet visited;
    if (!state_set_init(&visited, key_len, 4096)) {
        free(scratch_key);
        return res;
    }

    BfsFile q;
    bfs_queue_init(&q);

    Grid *root = grid_clone(start_grid);
    if (!root || !encode_state(root, scratch_key, num_boxes)) {
        grid_free(root);
        state_set_free(&visited);
        free(scratch_key);
        return res;
    }

    bool oom = false;
    state_set_insert(&visited, scratch_key, &oom);
    if (oom || !bfs_queue_enqueue(&q, root, "", 0, 0)) {
        grid_free(root);
        state_set_free(&visited);
        free(scratch_key);
        return res;
    }

    static const Directions all_dirs[4] = {DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT};
    BfsCellule *cur = NULL;
    bool stop = false;

    while (!stop && q.front != NULL && res.states_explored < max_states) {
        if (cancel && atomic_load(cancel)) {
            break;
        }
        cur = bfs_queue_dequeue(&q);
        res.states_explored++;

        for (int d = 0; d < 4; d++) {
            Directions dir = all_dirs[d];
            Grid *next = grid_clone(cur->state);
            if (!next) {
                continue;
            }

            MoveResult mr = rules_move(next, dir);
            if (!mr.moved) {
                grid_free(next);
                continue;
            }

            int next_len = cur->path_len + 1;
            if (grid_won(next)) {
                char *sol = (char *)malloc((size_t)next_len + 1);
                if (sol) {
                    if (cur->path_len > 0) {
                        memcpy(sol, cur->path, (size_t)cur->path_len);
                    }
                    sol[cur->path_len] = dir_to_char(dir);
                    sol[next_len] = '\0';
                    res.solved = true;
                    res.moves = sol;
                    res.move_count = next_len;
                }
                grid_free(next);
                stop = true;
                break;
            }

            if (grid_lost(next)) {
                grid_free(next);
                continue;
            }

            if (!encode_state(next, scratch_key, num_boxes)) {
                grid_free(next);
                continue;
            }

            bool inserted = state_set_insert(&visited, scratch_key, &oom);
            if (oom || !inserted) {
                grid_free(next);
                if (oom) {
                    stop = true;
                    break;
                }
                continue;
            }

            char *next_path = (char *)malloc((size_t)next_len + 1);
            if (!next_path) {
                grid_free(next);
                stop = true;
                break;
            }
            if (cur->path_len > 0) {
                memcpy(next_path, cur->path, (size_t)cur->path_len);
            }
            next_path[cur->path_len] = dir_to_char(dir);
            next_path[next_len] = '\0';

            bool enqueued = bfs_queue_enqueue(&q, next, next_path, next_len,
                                              cur->pushes + (mr.pushed_box ? 1 : 0));
            free(next_path);
            if (!enqueued) {
                grid_free(next);
                stop = true;
                break;
            }
        }

        bfs_cellule_free(cur);
        cur = NULL;
    }

    bfs_queue_clear(&q);
    state_set_free(&visited);
    free(scratch_key);
    return res;
}

Directions bfs_get_hint(const Grid *current_grid, int max_states) {
    BfsResult res = bfs_solve(current_grid, max_states);
    Directions hint = DIR_NONE;
    if (res.solved && res.moves && res.moves[0] != '\0') {
        hint = char_to_dir(res.moves[0]);
    }
    bfs_result_free(&res);
    return hint;
}

void bfs_result_free(BfsResult *res) {
    if (!res) {
        return;
    }
    free(res->moves);
    res->moves = NULL;
    res->move_count = 0;
    res->solved = false;
}
