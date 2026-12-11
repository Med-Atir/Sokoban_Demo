#include "core/rules.h"

#include <stdlib.h>

static bool is_target_like(Cases c) {
    return c == CASE_TARGET || c == CASE_BOX_ON_TARGET || c == CASE_PLAYER_ON_TARGET;
}

static bool is_wall_like(const Grid *grid, int r, int c) {
    return !grid_in_bounds(grid, r, c) || grid->cells[r][c] == CASE_WALL;
}

static bool is_box_or_wall(const Grid *grid, int r, int c) {
    Cases cell = grid_get(grid, r, c);
    return cell == CASE_WALL || cell == CASE_BOX || cell == CASE_BOX_ON_TARGET;
}

MoveResult rules_move(Grid *grid, Directions dir) {
    MoveResult res = {
        .moved = false,
        .pushed_box = false,
        .box_placed_on_target = false,
        .prev_player = {-1, -1},
        .new_player = {-1, -1},
        .prev_box = {-1, -1},
        .new_box = {-1, -1}
    };

    if (!grid || dir == DIR_NONE) {
        return res;
    }

    Position p = grid->player_pos;
    if (!grid_in_bounds(grid, p.row, p.col)) {
        p = grid_find_player(grid);
        grid->player_pos = p;
        if (!grid_in_bounds(grid, p.row, p.col)) {
            return res;
        }
    }

    int dr = 0;
    int dc = 0;
    dir_delta(dir, &dr, &dc);
    if (dr == 0 && dc == 0) {
        return res;
    }

    int nr = p.row + dr;
    int nc = p.col + dc;
    if (!grid_in_bounds(grid, nr, nc)) {
        return res;
    }

    Cases next = grid->cells[nr][nc];
    if (next == CASE_WALL) {
        return res;
    }

    if (next == CASE_BOX || next == CASE_BOX_ON_TARGET) {
        int br = nr + dr;
        int bc = nc + dc;
        if (!grid_in_bounds(grid, br, bc)) {
            return res;
        }
        Cases beyond = grid->cells[br][bc];
        if (beyond != CASE_FLOOR && beyond != CASE_TARGET) {
            return res;
        }

        res.pushed_box = true;
        res.prev_box = (Position){nr, nc};
        res.new_box = (Position){br, bc};
        res.box_placed_on_target = (beyond == CASE_TARGET);

        grid->cells[br][bc] = (beyond == CASE_TARGET) ? CASE_BOX_ON_TARGET : CASE_BOX;
        grid->cells[nr][nc] = (next == CASE_BOX_ON_TARGET) ? CASE_TARGET : CASE_FLOOR;
    }

    Cases target_under_next = grid->cells[nr][nc];
    grid->cells[nr][nc] = (target_under_next == CASE_TARGET) ? CASE_PLAYER_ON_TARGET : CASE_PLAYER;

    Cases curr_player_cell = grid->cells[p.row][p.col];
    grid->cells[p.row][p.col] = (curr_player_cell == CASE_PLAYER_ON_TARGET) ? CASE_TARGET : CASE_FLOOR;

    grid->player_pos = (Position){nr, nc};
    res.moved = true;
    res.prev_player = p;
    res.new_player = grid->player_pos;

    return res;
}

bool rules_unmove(Grid *grid, Directions dir, bool was_push) {
    if (!grid || dir == DIR_NONE) {
        return false;
    }

    Position p = grid->player_pos;
    if (!grid_in_bounds(grid, p.row, p.col)) {
        p = grid_find_player(grid);
        if (!grid_in_bounds(grid, p.row, p.col)) {
            return false;
        }
    }

    int dr = 0;
    int dc = 0;
    dir_delta(dir, &dr, &dc);

    int prev_r = p.row - dr;
    int prev_c = p.col - dc;
    if (!grid_in_bounds(grid, prev_r, prev_c)) {
        return false;
    }
    Cases prev_cell = grid->cells[prev_r][prev_c];
    if (prev_cell != CASE_FLOOR && prev_cell != CASE_TARGET) {
        return false;
    }

    /* Vacate current player position */
    Cases curr_cell = grid->cells[p.row][p.col];
    if (curr_cell != CASE_PLAYER && curr_cell != CASE_PLAYER_ON_TARGET) {
        return false;
    }
    grid->cells[p.row][p.col] = (curr_cell == CASE_PLAYER_ON_TARGET) ? CASE_TARGET : CASE_FLOOR;

    /* Move player back */
    grid->cells[prev_r][prev_c] = (prev_cell == CASE_TARGET) ? CASE_PLAYER_ON_TARGET : CASE_PLAYER;
    grid->player_pos = (Position){prev_r, prev_c};

    if (was_push) {
        int box_r = p.row + dr;
        int box_c = p.col + dc;
        if (!grid_in_bounds(grid, box_r, box_c)) {
            return false;
        }
        Cases box_cell = grid->cells[box_r][box_c];
        if (box_cell != CASE_BOX && box_cell != CASE_BOX_ON_TARGET) {
            return false;
        }
        grid->cells[box_r][box_c] = (box_cell == CASE_BOX_ON_TARGET) ? CASE_TARGET : CASE_FLOOR;

        Cases under_p = grid->cells[p.row][p.col];
        grid->cells[p.row][p.col] = (under_p == CASE_TARGET) ? CASE_BOX_ON_TARGET : CASE_BOX;
    }

    return true;
}

bool rules_apply_sequence(Grid *grid, const char *moves, int max_steps,
                          int *out_steps, int *out_pushes) {
    int steps = 0;
    int pushes = 0;
    if (out_steps) *out_steps = 0;
    if (out_pushes) *out_pushes = 0;

    if (!grid || !moves) {
        return false;
    }

    for (int i = 0; moves[i] != '\0'; i++) {
        if (max_steps >= 0 && steps >= max_steps) {
            break;
        }
        Directions dir = char_to_dir(moves[i]);
        if (dir == DIR_NONE) {
            continue;
        }
        MoveResult mr = rules_move(grid, dir);
        if (!mr.moved) {
            if (out_steps) *out_steps = steps;
            if (out_pushes) *out_pushes = pushes;
            return false;
        }
        steps++;
        if (mr.pushed_box) {
            pushes++;
        }
    }

    if (out_steps) *out_steps = steps;
    if (out_pushes) *out_pushes = pushes;
    return true;
}

bool grid_won(const Grid *grid) {
    if (!grid) {
        return false;
    }
    int targets = 0;
    int boxes_off = 0;
    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            Cases cell = grid->cells[r][c];
            if (cell == CASE_BOX) {
                boxes_off++;
            }
            if (is_target_like(cell)) {
                targets++;
            }
        }
    }
    return targets > 0 && boxes_off == 0;
}

static bool check_horizontal_wall_deadlock(const Grid *grid, int r, int c, int wall_r) {
    if (!is_wall_like(grid, wall_r, c)) {
        return false;
    }

    /* Scan left until hitting an end wall or a break in the supporting wall */
    int lc = c;
    while (lc > 0 && !is_wall_like(grid, r, lc - 1)) {
        if (!is_wall_like(grid, wall_r, lc - 1)) {
            return false;
        }
        lc--;
    }

    /* Scan right until hitting an end wall or a break in the supporting wall */
    int rc = c;
    while (rc + 1 < grid->cols && !is_wall_like(grid, r, rc + 1)) {
        if (!is_wall_like(grid, wall_r, rc + 1)) {
            return false;
        }
        rc++;
    }

    /* Entire segment [lc..rc] has wall at wall_r and end walls at lc-1, rc+1.
       If there is no target anywhere along [lc..rc], the box can never escape. */
    for (int k = lc; k <= rc; k++) {
        if (is_target_like(grid->cells[r][k])) {
            return false;
        }
    }
    return true;
}

static bool check_vertical_wall_deadlock(const Grid *grid, int r, int c, int wall_c) {
    if (!is_wall_like(grid, r, wall_c)) {
        return false;
    }

    int tr = r;
    while (tr > 0 && !is_wall_like(grid, tr - 1, c)) {
        if (!is_wall_like(grid, tr - 1, wall_c)) {
            return false;
        }
        tr--;
    }

    int br = r;
    while (br + 1 < grid->rows && !is_wall_like(grid, br + 1, c)) {
        if (!is_wall_like(grid, br + 1, wall_c)) {
            return false;
        }
        br++;
    }

    for (int k = tr; k <= br; k++) {
        if (is_target_like(grid->cells[k][c])) {
            return false;
        }
    }
    return true;
}

static bool check_2x2_frozen_deadlock(const Grid *grid, int r, int c) {
    for (int dr = -1; dr <= 0; dr++) {
        for (int dc = -1; dc <= 0; dc++) {
            int r0 = r + dr;
            int c0 = c + dc;
            if (is_box_or_wall(grid, r0, c0) &&
                is_box_or_wall(grid, r0, c0 + 1) &&
                is_box_or_wall(grid, r0 + 1, c0) &&
                is_box_or_wall(grid, r0 + 1, c0 + 1)) {
                return true;
            }
        }
    }
    return false;
}

bool grid_lost(const Grid *grid) {
    if (!grid) {
        return false;
    }

    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            if (grid->cells[r][c] != CASE_BOX) {
                continue;
            }

            /* 1. Corner deadlock */
            bool wall_v = is_wall_like(grid, r - 1, c) || is_wall_like(grid, r + 1, c);
            bool wall_h = is_wall_like(grid, r, c - 1) || is_wall_like(grid, r, c + 1);
            if (wall_v && wall_h) {
                return true;
            }

            /* 2. Wall-line deadlock */
            if (check_horizontal_wall_deadlock(grid, r, c, r - 1) ||
                check_horizontal_wall_deadlock(grid, r, c, r + 1) ||
                check_vertical_wall_deadlock(grid, r, c, c - 1) ||
                check_vertical_wall_deadlock(grid, r, c, c + 1)) {
                return true;
            }

            /* 3. Frozen 2x2 block of boxes/walls containing a non-target box */
            if (check_2x2_frozen_deadlock(grid, r, c)) {
                return true;
            }
        }
    }

    return false;
}

static bool check_closed_walls(const Grid *grid) {
    int total = grid->rows * grid->cols;
    bool *visited = (bool *)calloc((size_t)total, sizeof(bool));
    Position *queue = (Position *)malloc((size_t)total * sizeof(Position));
    if (!visited || !queue) {
        free(visited);
        free(queue);
        return false;
    }

    int head = 0;
    int tail = 0;

    /* Flood-fill from all non-wall cells along the grid perimeter */
    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            bool on_edge = (r == 0 || r == grid->rows - 1 || c == 0 || c == grid->cols - 1);
            if (!on_edge) {
                continue;
            }
            if (grid->cells[r][c] != CASE_WALL) {
                int idx = r * grid->cols + c;
                if (!visited[idx]) {
                    visited[idx] = true;
                    queue[tail++] = (Position){r, c};
                }
            }
        }
    }

    static const int dirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    bool leaked = false;

    while (head < tail) {
        Position cur = queue[head++];
        Cases cell = grid->cells[cur.row][cur.col];
        if (cell != CASE_FLOOR && cell != CASE_WALL) {
            /* Player, box, or target is exposed outside closed walls */
            leaked = true;
            break;
        }
        for (int d = 0; d < 4; d++) {
            int nr = cur.row + dirs[d][0];
            int nc = cur.col + dirs[d][1];
            if (!grid_in_bounds(grid, nr, nc)) {
                continue;
            }
            if (grid->cells[nr][nc] == CASE_WALL) {
                continue;
            }
            int idx = nr * grid->cols + nc;
            if (!visited[idx]) {
                visited[idx] = true;
                queue[tail++] = (Position){nr, nc};
            }
        }
    }

    free(visited);
    free(queue);
    return !leaked;
}

ValidationResult rules_validate_grid(const Grid *grid) {
    if (!grid || !grid->cells) {
        return VALID_ERR_NULL;
    }
    if (grid->rows < 3 || grid->cols < 3 || grid->rows > 40 || grid->cols > 40) {
        return VALID_ERR_DIMENSIONS;
    }

    int players = 0;
    int boxes = 0;
    int targets = 0;

    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            Cases cell = grid->cells[r][c];
            if (cell == CASE_PLAYER || cell == CASE_PLAYER_ON_TARGET) {
                players++;
            }
            if (cell == CASE_BOX || cell == CASE_BOX_ON_TARGET) {
                boxes++;
            }
            if (cell == CASE_TARGET || cell == CASE_BOX_ON_TARGET || cell == CASE_PLAYER_ON_TARGET) {
                targets++;
            }
        }
    }

    if (players == 0) {
        return VALID_ERR_NO_PLAYER;
    }
    if (players > 1) {
        return VALID_ERR_MULTIPLE_PLAYERS;
    }
    if (boxes == 0) {
        return VALID_ERR_NO_BOXES;
    }
    if (boxes != targets) {
        return VALID_ERR_BOX_TARGET_MISMATCH;
    }
    if (!check_closed_walls(grid)) {
        return VALID_ERR_UNCLOSED_WALLS;
    }
    if (grid_won(grid)) {
        return VALID_ERR_ALREADY_WON;
    }
    if (grid_lost(grid)) {
        return VALID_ERR_ALREADY_DEADLOCK;
    }

    return VALID_OK;
}

const char *rules_validation_message(ValidationResult res) {
    switch (res) {
    case VALID_OK:                    return "Valid level layout!";
    case VALID_ERR_NULL:              return "Internal error: empty grid.";
    case VALID_ERR_DIMENSIONS:        return "Grid dimensions must be between 3x3 and 40x40.";
    case VALID_ERR_NO_PLAYER:         return "Place exactly 1 player (@ or +) on the board.";
    case VALID_ERR_MULTIPLE_PLAYERS:  return "Only 1 player is allowed on the board.";
    case VALID_ERR_NO_BOXES:          return "Place at least 1 box ($) and 1 target (.).";
    case VALID_ERR_BOX_TARGET_MISMATCH: return "Number of boxes must equal number of targets.";
    case VALID_ERR_UNCLOSED_WALLS:    return "Playable area must be fully enclosed by walls (#).";
    case VALID_ERR_ALREADY_WON:       return "Level is already solved (all boxes on targets).";
    case VALID_ERR_ALREADY_DEADLOCK:  return "A box starts in an irreversible deadlock.";
    default:                          return "Unknown validation error.";
    }
}
