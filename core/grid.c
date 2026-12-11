#include "core/grid.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

Grid *grid_create(int rows, int cols) {
    if (rows <= 0 || cols <= 0) {
        return NULL;
    }

    Grid *grid = (Grid *)malloc(sizeof(Grid));
    if (!grid) {
        return NULL;
    }

    grid->rows = rows;
    grid->cols = cols;
    grid->player_pos.row = -1;
    grid->player_pos.col = -1;

    grid->cells = (Cases **)malloc((size_t)rows * sizeof(Cases *));
    if (!grid->cells) {
        free(grid);
        return NULL;
    }

    for (int r = 0; r < rows; r++) {
        grid->cells[r] = (Cases *)malloc((size_t)cols * sizeof(Cases));
        if (!grid->cells[r]) {
            for (int i = 0; i < r; i++) {
                free(grid->cells[i]);
            }
            free(grid->cells);
            free(grid);
            return NULL;
        }
        for (int c = 0; c < cols; c++) {
            grid->cells[r][c] = CASE_FLOOR;
        }
    }

    return grid;
}

Grid *grid_clone(const Grid *src) {
    if (!src) {
        return NULL;
    }

    Grid *copy = grid_create(src->rows, src->cols);
    if (!copy) {
        return NULL;
    }

    for (int r = 0; r < src->rows; r++) {
        memcpy(copy->cells[r], src->cells[r], (size_t)src->cols * sizeof(Cases));
    }
    copy->player_pos = src->player_pos;
    return copy;
}

void grid_free(Grid *grid) {
    if (!grid) {
        return;
    }
    if (grid->cells) {
        for (int r = 0; r < grid->rows; r++) {
            free(grid->cells[r]);
        }
        free(grid->cells);
    }
    free(grid);
}

bool grid_in_bounds(const Grid *grid, int row, int col) {
    if (!grid) {
        return false;
    }
    return row >= 0 && row < grid->rows && col >= 0 && col < grid->cols;
}

Cases grid_get(const Grid *grid, int row, int col) {
    if (!grid_in_bounds(grid, row, col)) {
        return CASE_WALL;
    }
    return grid->cells[row][col];
}

bool grid_set(Grid *grid, int row, int col, Cases cell) {
    if (!grid_in_bounds(grid, row, col)) {
        return false;
    }
    grid->cells[row][col] = cell;
    if (cell == CASE_PLAYER || cell == CASE_PLAYER_ON_TARGET) {
        grid->player_pos.row = row;
        grid->player_pos.col = col;
    } else if (grid->player_pos.row == row && grid->player_pos.col == col) {
        grid->player_pos = grid_find_player(grid);
    }
    return true;
}

Position grid_find_player(const Grid *grid) {
    Position pos = {-1, -1};
    if (!grid) {
        return pos;
    }
    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            Cases cell = grid->cells[r][c];
            if (cell == CASE_PLAYER || cell == CASE_PLAYER_ON_TARGET) {
                pos.row = r;
                pos.col = c;
                return pos;
            }
        }
    }
    return pos;
}

int grid_count_boxes_off_target(const Grid *grid) {
    if (!grid) {
        return 0;
    }
    int count = 0;
    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            if (grid->cells[r][c] == CASE_BOX) {
                count++;
            }
        }
    }
    return count;
}

int grid_count_boxes(const Grid *grid) {
    if (!grid) {
        return 0;
    }
    int count = 0;
    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            Cases cell = grid->cells[r][c];
            if (cell == CASE_BOX || cell == CASE_BOX_ON_TARGET) {
                count++;
            }
        }
    }
    return count;
}

int grid_count_targets(const Grid *grid) {
    if (!grid) {
        return 0;
    }
    int count = 0;
    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            Cases cell = grid->cells[r][c];
            if (cell == CASE_TARGET || cell == CASE_BOX_ON_TARGET || cell == CASE_PLAYER_ON_TARGET) {
                count++;
            }
        }
    }
    return count;
}

int grid_count_boxes_on_targets(const Grid *grid) {
    if (!grid) {
        return 0;
    }
    int count = 0;
    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            if (grid->cells[r][c] == CASE_BOX_ON_TARGET) {
                count++;
            }
        }
    }
    return count;
}

char grid_case_to_char(Cases c) {
    switch (c) {
    case CASE_FLOOR:            return ' ';
    case CASE_WALL:             return '#';
    case CASE_TARGET:           return '.';
    case CASE_BOX:              return '$';
    case CASE_BOX_ON_TARGET:    return '*';
    case CASE_PLAYER:           return '@';
    case CASE_PLAYER_ON_TARGET: return '+';
    default:                    return ' ';
    }
}

Cases grid_char_to_case(char ch, bool *valid) {
    if (valid) {
        *valid = true;
    }
    switch (ch) {
    case ' ': return CASE_FLOOR;
    case '#': return CASE_WALL;
    case '.': return CASE_TARGET;
    case '$': return CASE_BOX;
    case '*': return CASE_BOX_ON_TARGET;
    case '@': return CASE_PLAYER;
    case '+': return CASE_PLAYER_ON_TARGET;
    default:
        if (valid) {
            *valid = false;
        }
        return CASE_FLOOR;
    }
}

char dir_to_char(Directions dir) {
    switch (dir) {
    case DIR_UP:    return 'U';
    case DIR_DOWN:  return 'D';
    case DIR_LEFT:  return 'L';
    case DIR_RIGHT: return 'R';
    default:        return '?';
    }
}

Directions char_to_dir(char ch) {
    switch (toupper((unsigned char)ch)) {
    case 'U': return DIR_UP;
    case 'D': return DIR_DOWN;
    case 'L': return DIR_LEFT;
    case 'R': return DIR_RIGHT;
    default:  return DIR_NONE;
    }
}

void dir_delta(Directions dir, int *drow, int *dcol) {
    int dr = 0;
    int dc = 0;
    switch (dir) {
    case DIR_UP:    dr = -1; break;
    case DIR_DOWN:  dr = 1;  break;
    case DIR_LEFT:  dc = -1; break;
    case DIR_RIGHT: dc = 1;  break;
    default: break;
    }
    if (drow) *drow = dr;
    if (dcol) *dcol = dc;
}

Directions dir_opposite(Directions dir) {
    switch (dir) {
    case DIR_UP:    return DIR_DOWN;
    case DIR_DOWN:  return DIR_UP;
    case DIR_LEFT:  return DIR_RIGHT;
    case DIR_RIGHT: return DIR_LEFT;
    default:        return DIR_NONE;
    }
}

char *grid_serialize(const Grid *grid) {
    if (!grid || grid->rows <= 0 || grid->cols <= 0) {
        return NULL;
    }
    size_t len = (size_t)grid->rows * (size_t)(grid->cols + 1) + 1;
    char *buf = (char *)malloc(len);
    if (!buf) {
        return NULL;
    }

    size_t pos = 0;
    for (int r = 0; r < grid->rows; r++) {
        for (int c = 0; c < grid->cols; c++) {
            buf[pos++] = grid_case_to_char(grid->cells[r][c]);
        }
        if (r + 1 < grid->rows) {
            buf[pos++] = '\n';
        }
    }
    buf[pos] = '\0';
    return buf;
}

Grid *grid_deserialize(const char *str) {
    if (!str || str[0] == '\0') {
        return NULL;
    }

    int rows = 0;
    int max_cols = 0;
    int cur_cols = 0;

    for (const char *p = str; *p != '\0'; p++) {
        if (*p == '\r') {
            continue;
        }
        if (*p == '\n') {
            if (cur_cols > max_cols) {
                max_cols = cur_cols;
            }
            rows++;
            cur_cols = 0;
        } else {
            cur_cols++;
        }
    }
    if (cur_cols > 0) {
        if (cur_cols > max_cols) {
            max_cols = cur_cols;
        }
        rows++;
    }

    if (rows <= 0 || max_cols <= 0) {
        return NULL;
    }

    Grid *grid = grid_create(rows, max_cols);
    if (!grid) {
        return NULL;
    }

    int r = 0;
    int c = 0;
    for (const char *p = str; *p != '\0'; p++) {
        if (*p == '\r') {
            continue;
        }
        if (*p == '\n') {
            r++;
            c = 0;
            continue;
        }
        if (r < rows && c < max_cols) {
            bool valid = false;
            Cases cell = grid_char_to_case(*p, &valid);
            if (!valid) {
                grid_free(grid);
                return NULL;
            }
            grid_set(grid, r, c, cell);
            c++;
        }
    }

    grid->player_pos = grid_find_player(grid);
    return grid;
}
