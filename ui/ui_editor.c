#include "ui/ui_editor.h"
#include "storage/storage.h"
#include "ui/ui_board.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define EDITOR_SIDEBAR_W 276.0f
#define EDITOR_MIN_DIM 5
#define EDITOR_MAX_ROWS 20
#define EDITOR_MAX_COLS 24

typedef struct {
    Cases cell;
    const char *label;
} BrushOption;

static const BrushOption BRUSHES[] = {
    {CASE_WALL,             "Wall (#)"},
    {CASE_FLOOR,            "Floor ( )"},
    {CASE_PLAYER,           "Player (@)"},
    {CASE_BOX,              "Box ($)"},
    {CASE_TARGET,           "Target (.)"},
    {CASE_BOX_ON_TARGET,    "Box+Target (*)"},
    {CASE_PLAYER_ON_TARGET, "Player+Tgt (+)"}
};
static const int NUM_BRUSHES = (int)(sizeof(BRUSHES) / sizeof(BRUSHES[0]));

static void init_blank_walled_grid(Grid *g) {
    if (!g) {
        return;
    }
    for (int r = 0; r < g->rows; r++) {
        for (int c = 0; c < g->cols; c++) {
            bool edge = (r == 0 || r == g->rows - 1 || c == 0 || c == g->cols - 1);
            grid_set(g, r, c, edge ? CASE_WALL : CASE_FLOOR);
        }
    }
}

static void refresh_validation(EditorContext *ed) {
    ed->last_validation = rules_validate_grid(ed->grid);
}

void ui_editor_init(EditorContext *ed) {
    if (!ed) {
        return;
    }
    memset(ed, 0, sizeof(EditorContext));
    ed->rows = 8;
    ed->cols = 10;
    ed->active_brush = CASE_WALL;
    snprintf(ed->level_name, sizeof(ed->level_name), "Custom Map");
    ed->grid = grid_create(ed->rows, ed->cols);
    init_blank_walled_grid(ed->grid);
    /* Place a starter player, box, and target so user immediately sees layout */
    grid_set(ed->grid, 2, 2, CASE_PLAYER);
    grid_set(ed->grid, 2, 4, CASE_BOX);
    grid_set(ed->grid, 2, 7, CASE_TARGET);
    refresh_validation(ed);
}

void ui_editor_free(EditorContext *ed) {
    if (!ed) {
        return;
    }
    grid_free(ed->grid);
    ed->grid = NULL;
}

static void resize_editor_grid(EditorContext *ed, int new_rows, int new_cols) {
    if (new_rows < EDITOR_MIN_DIM) new_rows = EDITOR_MIN_DIM;
    if (new_rows > EDITOR_MAX_ROWS) new_rows = EDITOR_MAX_ROWS;
    if (new_cols < EDITOR_MIN_DIM) new_cols = EDITOR_MIN_DIM;
    if (new_cols > EDITOR_MAX_COLS) new_cols = EDITOR_MAX_COLS;
    if (new_rows == ed->rows && new_cols == ed->cols) {
        return;
    }

    Grid *ng = grid_create(new_rows, new_cols);
    if (!ng) {
        return;
    }
    init_blank_walled_grid(ng);

    int copy_r = (ed->rows < new_rows) ? ed->rows : new_rows;
    int copy_c = (ed->cols < new_cols) ? ed->cols : new_cols;
    for (int r = 1; r < copy_r - 1; r++) {
        for (int c = 1; c < copy_c - 1; c++) {
            grid_set(ng, r, c, grid_get(ed->grid, r, c));
        }
    }
    ng->player_pos = grid_find_player(ng);

    grid_free(ed->grid);
    ed->grid = ng;
    ed->rows = new_rows;
    ed->cols = new_cols;
    refresh_validation(ed);
}

static void paint_cell(EditorContext *ed, int row, int col, Cases brush) {
    if (!ed || !ed->grid || !grid_in_bounds(ed->grid, row, col)) {
        return;
    }
    /* Ensure only 1 player exists while painting player brushes */
    if (brush == CASE_PLAYER || brush == CASE_PLAYER_ON_TARGET) {
        for (int r = 0; r < ed->grid->rows; r++) {
            for (int c = 0; c < ed->grid->cols; c++) {
                if (r == row && c == col) {
                    continue;
                }
                Cases old = ed->grid->cells[r][c];
                if (old == CASE_PLAYER) {
                    grid_set(ed->grid, r, c, CASE_FLOOR);
                } else if (old == CASE_PLAYER_ON_TARGET) {
                    grid_set(ed->grid, r, c, CASE_TARGET);
                }
            }
        }
    }
    grid_set(ed->grid, row, col, brush);
    refresh_validation(ed);
}

static SDL_FRect editor_viewport(float win_w, float win_h) {
    return (SDL_FRect){
        EDITOR_SIDEBAR_W + 14.0f,
        68.0f,
        win_w - EDITOR_SIDEBAR_W - 28.0f,
        win_h - 120.0f
    };
}

void ui_editor_render(SDL_Renderer *r, const AssetsContext *assets,
                      EditorContext *ed, float win_w, float win_h, float mx, float my) {
    if (!r || !assets || !ed || !ed->grid) {
        return;
    }
    const ThemePalette *p = assets_palette(assets);

    /* Top header */
    SDL_FRect top = {0.0f, 0.0f, win_w, 56.0f};
    assets_draw_panel(r, top, p->hud_bg, p->panel_border);
    assets_draw_text(r, "LEVEL EDITOR", 20.0f, 16.0f, 2.8f, p->accent);
    assets_draw_text(r, "Left-click/drag: Paint   Right-click: Erase to Floor",
                     270.0f, 21.0f, 1.7f, p->text_muted);

    /* Left Sidebar */
    SDL_FRect sidebar = {8.0f, 64.0f, EDITOR_SIDEBAR_W - 12.0f, win_h - 72.0f};
    assets_draw_panel(r, sidebar, p->panel_bg, p->panel_border);

    float sx = sidebar.x + 12.0f;
    float sw = sidebar.w - 24.0f;
    float sy = sidebar.y + 12.0f;

    /* Name input */
    assets_draw_text(r, "LEVEL NAME:", sx, sy, 1.6f, p->text_muted);
    sy += 18.0f;
    SDL_FRect name_box = {sx, sy, sw, 30.0f};
    assets_draw_panel(r, name_box, p->bg_board,
                      ed->editing_name ? p->accent : p->panel_border);
    char name_disp[72];
    snprintf(name_disp, sizeof(name_disp), "%s%s",
             ed->level_name, ed->editing_name ? "_" : "");
    assets_draw_text(r, name_disp, name_box.x + 8.0f, name_box.y + 8.0f, 1.8f, p->text_primary);
    sy += 40.0f;

    /* Dimensions */
    char dim_buf[48];
    snprintf(dim_buf, sizeof(dim_buf), "ROWS: %d", ed->rows);
    assets_draw_text(r, dim_buf, sx, sy + 7.0f, 1.7f, p->text_primary);
    assets_draw_button(r, assets, (SDL_FRect){sx + sw - 74.0f, sy, 34.0f, 28.0f}, "-", 2.0f, mx, my, false, ed->rows <= EDITOR_MIN_DIM);
    assets_draw_button(r, assets, (SDL_FRect){sx + sw - 34.0f, sy, 34.0f, 28.0f}, "+", 2.0f, mx, my, false, ed->rows >= EDITOR_MAX_ROWS);
    sy += 34.0f;

    snprintf(dim_buf, sizeof(dim_buf), "COLS: %d", ed->cols);
    assets_draw_text(r, dim_buf, sx, sy + 7.0f, 1.7f, p->text_primary);
    assets_draw_button(r, assets, (SDL_FRect){sx + sw - 74.0f, sy, 34.0f, 28.0f}, "-", 2.0f, mx, my, false, ed->cols <= EDITOR_MIN_DIM);
    assets_draw_button(r, assets, (SDL_FRect){sx + sw - 34.0f, sy, 34.0f, 28.0f}, "+", 2.0f, mx, my, false, ed->cols >= EDITOR_MAX_COLS);
    sy += 42.0f;

    /* Palette */
    assets_draw_text(r, "TILE PALETTE:", sx, sy, 1.6f, p->text_muted);
    sy += 18.0f;
    for (int i = 0; i < NUM_BRUSHES; i++) {
        SDL_FRect b_rect = {sx, sy, sw, 28.0f};
        bool active = (ed->active_brush == BRUSHES[i].cell);
        assets_draw_button(r, assets, b_rect, BRUSHES[i].label, 1.6f, mx, my, active, false);
        sy += 32.0f;
    }

    sy += 8.0f;
    assets_draw_button(r, assets, (SDL_FRect){sx, sy, sw, 30.0f}, "Reset Perimeter", 1.6f, mx, my, false, false);
    sy += 36.0f;

    bool valid = (ed->last_validation == VALID_OK);
    assets_draw_button(r, assets, (SDL_FRect){sx, sy, sw, 32.0f}, "Test Play", 1.7f, mx, my, valid, !valid);
    sy += 38.0f;
    assets_draw_button(r, assets, (SDL_FRect){sx, sy, sw, 32.0f}, "Save Level", 1.7f, mx, my, valid, !valid);
    sy += 38.0f;
    assets_draw_button(r, assets, (SDL_FRect){sx, sy, sw, 30.0f}, "Back to Menu", 1.6f, mx, my, false, false);

    /* Right Board Canvas */
    SDL_FRect vp = editor_viewport(win_w, win_h);
    int hover_r = -1, hover_c = -1;
    ui_board_screen_to_cell(ed->grid, vp, mx, my, &hover_r, &hover_c);
    ui_board_render_grid_preview(r, assets, ed->grid, DIR_DOWN, vp, hover_r, hover_c, NULL, NULL);

    /* Bottom Validation & Status Strip */
    SDL_FRect status_bar = {EDITOR_SIDEBAR_W + 14.0f, win_h - 46.0f, win_w - EDITOR_SIDEBAR_W - 28.0f, 38.0f};
    SDL_Color border_c = valid ? p->success : p->danger;
    assets_draw_panel(r, status_bar, p->hud_bg, border_c);

    const char *msg = ed->status_msg[0] != '\0' ? ed->status_msg : rules_validation_message(ed->last_validation);
    SDL_Color msg_c = ed->status_msg[0] != '\0'
                          ? (ed->status_is_error ? p->danger : p->success)
                          : (valid ? p->success : p->warning);
    assets_draw_text_centered(r, msg, status_bar, 1.7f, msg_c);
}

void ui_editor_handle_event(EditorContext *ed, GameState *gs, AudioContext *audio,
                            SDL_Window *window, const SDL_Event *ev,
                            float win_w, float win_h,
                            bool *out_back_to_menu, bool *out_start_test_play,
                            bool *out_level_saved) {
    if (out_back_to_menu) *out_back_to_menu = false;
    if (out_start_test_play) *out_start_test_play = false;
    if (out_level_saved) *out_level_saved = false;
    if (!ed || !ev || !ed->grid) {
        return;
    }

    if (ev->type == SDL_EVENT_TEXT_INPUT && ed->editing_name) {
        const char *txt = ev->text.text;
        for (size_t i = 0; txt[i] != '\0'; i++) {
            size_t len = strlen(ed->level_name);
            unsigned char ch = (unsigned char)txt[i];
            if (len + 1 < sizeof(ed->level_name) && (isalnum(ch) || ch == ' ' || ch == '_' || ch == '-')) {
                ed->level_name[len] = (char)ch;
                ed->level_name[len + 1] = '\0';
            }
        }
        return;
    }

    if (ev->type == SDL_EVENT_KEY_DOWN) {
        if (ed->editing_name) {
            if (ev->key.key == SDLK_BACKSPACE) {
                size_t len = strlen(ed->level_name);
                if (len > 0) {
                    ed->level_name[len - 1] = '\0';
                }
                return;
            }
            if (ev->key.key == SDLK_RETURN || ev->key.key == SDLK_ESCAPE) {
                ed->editing_name = false;
                if (window) SDL_StopTextInput(window);
                return;
            }
        } else if (ev->key.key == SDLK_ESCAPE) {
            if (out_back_to_menu) *out_back_to_menu = true;
            return;
        }
    }

    if (ev->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        ed->painting = false;
        ed->erasing = false;
        return;
    }

    if (ev->type == SDL_EVENT_MOUSE_MOTION && (ed->painting || ed->erasing)) {
        SDL_FRect vp = editor_viewport(win_w, win_h);
        int row = -1, col = -1;
        if (ui_board_screen_to_cell(ed->grid, vp, ev->motion.x, ev->motion.y, &row, &col)) {
            paint_cell(ed, row, col, ed->erasing ? CASE_FLOOR : ed->active_brush);
            ed->status_msg[0] = '\0';
        }
        return;
    }

    if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        float mx = ev->button.x;
        float my = ev->button.y;

        SDL_FRect vp = editor_viewport(win_w, win_h);
        int row = -1, col = -1;
        if (ui_board_screen_to_cell(ed->grid, vp, mx, my, &row, &col)) {
            ed->editing_name = false;
            if (window) SDL_StopTextInput(window);
            if (ev->button.button == SDL_BUTTON_RIGHT) {
                ed->erasing = true;
                paint_cell(ed, row, col, CASE_FLOOR);
            } else if (ev->button.button == SDL_BUTTON_LEFT) {
                ed->painting = true;
                paint_cell(ed, row, col, ed->active_brush);
            }
            ed->status_msg[0] = '\0';
            return;
        }

        if (ev->button.button != SDL_BUTTON_LEFT) {
            return;
        }

        /* Hit-test sidebar controls matching exact render geometry */
        float sx = 8.0f + 12.0f;
        float sw = (EDITOR_SIDEBAR_W - 12.0f) - 24.0f;
        float sy = 64.0f + 12.0f + 18.0f;

        SDL_FRect name_box = {sx, sy, sw, 30.0f};
        if (assets_point_in_rect(mx, my, name_box)) {
            ed->editing_name = true;
            if (window) SDL_StartTextInput(window);
            if (audio) ui_audio_play(audio, SFX_CLICK);
            return;
        }
        ed->editing_name = false;
        if (window) SDL_StopTextInput(window);
        sy += 40.0f;

        if (assets_point_in_rect(mx, my, (SDL_FRect){sx + sw - 74.0f, sy, 34.0f, 28.0f})) {
            resize_editor_grid(ed, ed->rows - 1, ed->cols);
            if (audio) ui_audio_play(audio, SFX_CLICK);
            return;
        }
        if (assets_point_in_rect(mx, my, (SDL_FRect){sx + sw - 34.0f, sy, 34.0f, 28.0f})) {
            resize_editor_grid(ed, ed->rows + 1, ed->cols);
            if (audio) ui_audio_play(audio, SFX_CLICK);
            return;
        }
        sy += 34.0f;

        if (assets_point_in_rect(mx, my, (SDL_FRect){sx + sw - 74.0f, sy, 34.0f, 28.0f})) {
            resize_editor_grid(ed, ed->rows, ed->cols - 1);
            if (audio) ui_audio_play(audio, SFX_CLICK);
            return;
        }
        if (assets_point_in_rect(mx, my, (SDL_FRect){sx + sw - 34.0f, sy, 34.0f, 28.0f})) {
            resize_editor_grid(ed, ed->rows, ed->cols + 1);
            if (audio) ui_audio_play(audio, SFX_CLICK);
            return;
        }
        sy += 42.0f + 18.0f;

        for (int i = 0; i < NUM_BRUSHES; i++) {
            SDL_FRect b_rect = {sx, sy, sw, 28.0f};
            if (assets_point_in_rect(mx, my, b_rect)) {
                ed->active_brush = BRUSHES[i].cell;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            sy += 32.0f;
        }
        sy += 8.0f;

        if (assets_point_in_rect(mx, my, (SDL_FRect){sx, sy, sw, 30.0f})) {
            init_blank_walled_grid(ed->grid);
            refresh_validation(ed);
            snprintf(ed->status_msg, sizeof(ed->status_msg), "Cleared interior with closed walls.");
            ed->status_is_error = false;
            if (audio) ui_audio_play(audio, SFX_RESET);
            return;
        }
        sy += 36.0f;

        if (assets_point_in_rect(mx, my, (SDL_FRect){sx, sy, sw, 32.0f})) {
            refresh_validation(ed);
            if (ed->last_validation == VALID_OK && gs) {
                if (game_start_custom_grid(gs, ed->grid, ed->level_name)) {
                    if (audio) ui_audio_play(audio, SFX_CLICK);
                    if (out_start_test_play) *out_start_test_play = true;
                }
            } else {
                snprintf(ed->status_msg, sizeof(ed->status_msg), "%s",
                         rules_validation_message(ed->last_validation));
                ed->status_is_error = true;
                if (audio) ui_audio_play(audio, SFX_DEADLOCK);
            }
            return;
        }
        sy += 38.0f;

        if (assets_point_in_rect(mx, my, (SDL_FRect){sx, sy, sw, 32.0f})) {
            refresh_validation(ed);
            if (ed->last_validation == VALID_OK) {
                char saved_path[512] = "";
                if (storage_save_custom_level("assets/levels", ed->grid, ed->level_name,
                                              saved_path, sizeof(saved_path))) {
                    snprintf(ed->status_msg, sizeof(ed->status_msg), "Saved: %.145s", saved_path);
                    ed->status_is_error = false;
                    if (audio) ui_audio_play(audio, SFX_TARGET);
                    if (out_level_saved) *out_level_saved = true;
                } else {
                    snprintf(ed->status_msg, sizeof(ed->status_msg), "Failed to write custom level file.");
                    ed->status_is_error = true;
                }
            } else {
                snprintf(ed->status_msg, sizeof(ed->status_msg), "%s",
                         rules_validation_message(ed->last_validation));
                ed->status_is_error = true;
                if (audio) ui_audio_play(audio, SFX_DEADLOCK);
            }
            return;
        }
        sy += 38.0f;

        if (assets_point_in_rect(mx, my, (SDL_FRect){sx, sy, sw, 30.0f})) {
            if (audio) ui_audio_play(audio, SFX_CLICK);
            if (out_back_to_menu) *out_back_to_menu = true;
            return;
        }
    }
}
