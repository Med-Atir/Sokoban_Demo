#include "ui/ui_board.h"

#include <math.h>
#include <string.h>

void ui_board_init(BoardViewState *bv) {
    if (!bv) {
        return;
    }
    memset(bv, 0, sizeof(BoardViewState));
    bv->anim_duration_ms = UI_BOARD_ANIM_MS;
}

void ui_board_trigger_anim(BoardViewState *bv, const MoveAnimInfo *info) {
    if (!bv || !info || !info->active) {
        return;
    }
    bv->anim_active = true;
    bv->anim_start_ms = SDL_GetTicks();
    bv->anim_duration_ms = UI_BOARD_ANIM_MS;
    bv->player_from = info->player_from;
    bv->player_to = info->player_to;
    bv->pushed_box = info->pushed_box;
    bv->box_from = info->box_from;
    bv->box_to = info->box_to;
}

static void compute_board_layout(const Grid *grid, SDL_FRect viewport,
                                 SDL_FRect *out_rect, float *out_tile) {
    float pad = 18.0f;
    float avail_w = fmaxf(32.0f, viewport.w - 2.0f * pad);
    float avail_h = fmaxf(32.0f, viewport.h - 2.0f * pad);

    float tile_w = avail_w / (float)grid->cols;
    float tile_h = avail_h / (float)grid->rows;
    float tile = floorf(fminf(tile_w, tile_h));
    if (tile < 10.0f) {
        tile = 10.0f;
    }

    float bw = tile * (float)grid->cols;
    float bh = tile * (float)grid->rows;
    float bx = floorf(viewport.x + (viewport.w - bw) * 0.5f);
    float by = floorf(viewport.y + (viewport.h - bh) * 0.5f);

    if (out_rect) {
        *out_rect = (SDL_FRect){bx, by, bw, bh};
    }
    if (out_tile) {
        *out_tile = tile;
    }
}

static void draw_player_sprite(SDL_Renderer *r, const ThemePalette *p,
                               float x, float y, float tile, Directions dir) {
    /* Soft drop shadow */
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 95);
    SDL_FRect shadow = {
        x + tile * 0.16f,
        y + tile * 0.22f,
        tile * 0.72f,
        tile * 0.68f
    };
    SDL_RenderFillRect(r, &shadow);

    /* Outer dark rim */
    SDL_SetRenderDrawColor(r, 18, 22, 30, 255);
    SDL_FRect rim = {
        x + tile * 0.13f,
        y + tile * 0.13f,
        tile * 0.74f,
        tile * 0.74f
    };
    SDL_RenderFillRect(r, &rim);

    /* Body */
    SDL_SetRenderDrawColor(r, p->player_body.r, p->player_body.g, p->player_body.b, 255);
    SDL_FRect body = {
        x + tile * 0.18f,
        y + tile * 0.18f,
        tile * 0.64f,
        tile * 0.64f
    };
    SDL_RenderFillRect(r, &body);

    /* Top cap highlight */
    SDL_SetRenderDrawColor(r, 255, 255, 255, 70);
    SDL_FRect cap = {
        body.x + tile * 0.06f,
        body.y + tile * 0.04f,
        body.w - tile * 0.12f,
        tile * 0.12f
    };
    SDL_RenderFillRect(r, &cap);

    /* Directional visor / eyes */
    SDL_FRect visor;
    SDL_FRect eye1, eye2;
    switch (dir) {
    case DIR_UP:
        visor = (SDL_FRect){body.x + body.w * 0.18f, body.y + body.h * 0.10f, body.w * 0.64f, body.h * 0.24f};
        eye1  = (SDL_FRect){visor.x + visor.w * 0.16f, visor.y + visor.h * 0.25f, visor.w * 0.20f, visor.h * 0.50f};
        eye2  = (SDL_FRect){visor.x + visor.w * 0.64f, visor.y + visor.h * 0.25f, visor.w * 0.20f, visor.h * 0.50f};
        break;
    case DIR_LEFT:
        visor = (SDL_FRect){body.x + body.w * 0.10f, body.y + body.h * 0.20f, body.w * 0.26f, body.h * 0.60f};
        eye1  = (SDL_FRect){visor.x + visor.w * 0.25f, visor.y + visor.h * 0.16f, visor.w * 0.50f, visor.h * 0.20f};
        eye2  = (SDL_FRect){visor.x + visor.w * 0.25f, visor.y + visor.h * 0.64f, visor.w * 0.50f, visor.h * 0.20f};
        break;
    case DIR_RIGHT:
        visor = (SDL_FRect){body.x + body.w * 0.64f, body.y + body.h * 0.20f, body.w * 0.26f, body.h * 0.60f};
        eye1  = (SDL_FRect){visor.x + visor.w * 0.25f, visor.y + visor.h * 0.16f, visor.w * 0.50f, visor.h * 0.20f};
        eye2  = (SDL_FRect){visor.x + visor.w * 0.25f, visor.y + visor.h * 0.64f, visor.w * 0.50f, visor.h * 0.20f};
        break;
    case DIR_DOWN:
    default:
        visor = (SDL_FRect){body.x + body.w * 0.18f, body.y + body.h * 0.64f, body.w * 0.64f, body.h * 0.24f};
        eye1  = (SDL_FRect){visor.x + visor.w * 0.16f, visor.y + visor.h * 0.25f, visor.w * 0.20f, visor.h * 0.50f};
        eye2  = (SDL_FRect){visor.x + visor.w * 0.64f, visor.y + visor.h * 0.25f, visor.w * 0.20f, visor.h * 0.50f};
        break;
    }

    SDL_SetRenderDrawColor(r, 24, 30, 42, 235);
    SDL_RenderFillRect(r, &visor);
    SDL_SetRenderDrawColor(r, p->player_visor.r, p->player_visor.g, p->player_visor.b, 255);
    SDL_RenderFillRect(r, &eye1);
    SDL_RenderFillRect(r, &eye2);
}

static void draw_hint_indicator(SDL_Renderer *r, const ThemePalette *p,
                                float bx, float by, float tile,
                                Position ppos, Directions hint_dir) {
    if (hint_dir == DIR_NONE) {
        return;
    }
    int dr = 0, dc = 0;
    dir_delta(hint_dir, &dr, &dc);

    Uint64 ms = SDL_GetTicks();
    float pulse = 0.55f + 0.45f * sinf((float)ms * 0.008f);
    Uint8 alpha = (Uint8)(140.0f + 110.0f * pulse);

    /* Highlight destination tile */
    SDL_FRect dest_rect = {
        bx + (float)(ppos.col + dc) * tile + 2.0f,
        by + (float)(ppos.row + dr) * tile + 2.0f,
        tile - 4.0f,
        tile - 4.0f
    };
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, p->accent.r, p->accent.g, p->accent.b, (Uint8)(alpha / 3));
    SDL_RenderFillRect(r, &dest_rect);
    SDL_SetRenderDrawColor(r, p->warning.r, p->warning.g, p->warning.b, alpha);
    SDL_RenderRect(r, &dest_rect);

    /* Arrow between player and destination tile */
    float cx = bx + ((float)ppos.col + 0.5f + (float)dc * 0.55f) * tile;
    float cy = by + ((float)ppos.row + 0.5f + (float)dr * 0.55f) * tile;
    float arm = tile * 0.22f;

    SDL_SetRenderDrawColor(r, p->warning.r, p->warning.g, p->warning.b, 255);
    float shaft_x = cx - (float)dc * arm * 0.6f;
    float shaft_y = cy - (float)dr * arm * 0.6f;
    float tip_x = cx + (float)dc * arm * 0.6f;
    float tip_y = cy + (float)dr * arm * 0.6f;

    for (int off = -2; off <= 2; off++) {
        float ox = (dc == 0) ? (float)off : 0.0f;
        float oy = (dr == 0) ? (float)off : 0.0f;
        SDL_RenderLine(r, shaft_x + ox, shaft_y + oy, tip_x + ox, tip_y + oy);
    }

    /* Arrowhead wings */
    float wing1_x = tip_x - (float)dc * arm * 0.7f + (float)dr * arm * 0.6f;
    float wing1_y = tip_y - (float)dr * arm * 0.7f + (float)dc * arm * 0.6f;
    float wing2_x = tip_x - (float)dc * arm * 0.7f - (float)dr * arm * 0.6f;
    float wing2_y = tip_y - (float)dr * arm * 0.7f - (float)dc * arm * 0.6f;
    for (int off = -1; off <= 1; off++) {
        SDL_RenderLine(r, tip_x + (float)off, tip_y, wing1_x + (float)off, wing1_y);
        SDL_RenderLine(r, tip_x + (float)off, tip_y, wing2_x + (float)off, wing2_y);
    }
}

static void draw_board_tiles(SDL_Renderer *r, const AssetsContext *assets,
                             const Grid *grid, SDL_FRect board_rect, float tile,
                             bool skip_anim_box, Position anim_box_to) {
    for (int row = 0; row < grid->rows; row++) {
        for (int col = 0; col < grid->cols; col++) {
            Cases cell = grid->cells[row][col];
            SDL_FRect dst = {
                board_rect.x + (float)col * tile,
                board_rect.y + (float)row * tile,
                tile,
                tile
            };

            if (cell == CASE_WALL) {
                if (assets->tex_wall) {
                    SDL_RenderTexture(r, assets->tex_wall, NULL, &dst);
                }
                continue;
            }

            SDL_Texture *floor_tex = ((row + col) % 2 == 0) ? assets->tex_floor_a : assets->tex_floor_b;
            if (floor_tex) {
                SDL_RenderTexture(r, floor_tex, NULL, &dst);
            }

            if (cell == CASE_TARGET || cell == CASE_BOX_ON_TARGET || cell == CASE_PLAYER_ON_TARGET) {
                if (assets->tex_target) {
                    SDL_RenderTexture(r, assets->tex_target, NULL, &dst);
                }
            }

            if (cell == CASE_BOX || cell == CASE_BOX_ON_TARGET) {
                if (skip_anim_box && row == anim_box_to.row && col == anim_box_to.col) {
                    continue;
                }
                SDL_Texture *box_tex = (cell == CASE_BOX_ON_TARGET) ? assets->tex_box_on_target : assets->tex_box;
                if (box_tex) {
                    SDL_RenderTexture(r, box_tex, NULL, &dst);
                }
            }
        }
    }
}

void ui_board_render(SDL_Renderer *r, const AssetsContext *assets,
                     BoardViewState *bv, const GameState *gs, SDL_FRect viewport) {
    if (!r || !assets || !gs || !gs->grid) {
        return;
    }

    const ThemePalette *p = assets_palette(assets);
    const Grid *grid = gs->grid;

    SDL_FRect board_rect;
    float tile = 32.0f;
    compute_board_layout(grid, viewport, &board_rect, &tile);

    if (bv) {
        bv->last_board_rect = board_rect;
        bv->last_tile_size = tile;
    }

    /* Board frame backdrop */
    SDL_FRect frame = {board_rect.x - 6.0f, board_rect.y - 6.0f, board_rect.w + 12.0f, board_rect.h + 12.0f};
    SDL_Color frame_border = p->panel_border;
    if (gs->status == GAME_STATUS_DEADLOCK) {
        frame_border = p->danger;
    } else if (gs->status == GAME_STATUS_WON) {
        frame_border = p->success;
    }
    assets_draw_panel(r, frame, p->bg_board, frame_border);

    float anim_t = 1.0f;
    bool anim_on = false;
    if (bv && bv->anim_active) {
        Uint64 elapsed = SDL_GetTicks() - bv->anim_start_ms;
        if ((float)elapsed >= bv->anim_duration_ms) {
            bv->anim_active = false;
        } else {
            float raw = (float)elapsed / bv->anim_duration_ms;
            anim_t = 1.0f - (1.0f - raw) * (1.0f - raw);
            anim_on = true;
        }
    }

    bool skip_box = anim_on && bv->pushed_box;
    draw_board_tiles(r, assets, grid, board_rect, tile, skip_box,
                     bv ? bv->box_to : (Position){-1, -1});

    /* Animated box */
    if (skip_box) {
        float br = (float)bv->box_from.row + ((float)bv->box_to.row - (float)bv->box_from.row) * anim_t;
        float bc = (float)bv->box_from.col + ((float)bv->box_to.col - (float)bv->box_from.col) * anim_t;
        SDL_FRect bdst = {
            board_rect.x + bc * tile,
            board_rect.y + br * tile,
            tile,
            tile
        };
        Cases dest_cell = grid_get(grid, bv->box_to.row, bv->box_to.col);
        SDL_Texture *btex = (dest_cell == CASE_BOX_ON_TARGET) ? assets->tex_box_on_target : assets->tex_box;
        if (btex) {
            SDL_RenderTexture(r, btex, NULL, &bdst);
        }
    }

    /* Player sprite (interpolated if animating) */
    Position ppos = grid->player_pos;
    if (!grid_in_bounds(grid, ppos.row, ppos.col)) {
        ppos = grid_find_player(grid);
    }
    if (grid_in_bounds(grid, ppos.row, ppos.col)) {
        float pr = (float)ppos.row;
        float pc = (float)ppos.col;
        if (anim_on) {
            pr = (float)bv->player_from.row + ((float)bv->player_to.row - (float)bv->player_from.row) * anim_t;
            pc = (float)bv->player_from.col + ((float)bv->player_to.col - (float)bv->player_from.col) * anim_t;
        }
        draw_player_sprite(r, p, board_rect.x + pc * tile, board_rect.y + pr * tile, tile, gs->player_dir);
    }

    /* Hint directional arrow */
    if (gs->hint_active && gs->hint_dir != DIR_NONE && grid_in_bounds(grid, ppos.row, ppos.col)) {
        draw_hint_indicator(r, p, board_rect.x, board_rect.y, tile, ppos, gs->hint_dir);
    }

    /* Deadlock subtle red cell marker on off-target boxes */
    if (gs->status == GAME_STATUS_DEADLOCK) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        for (int row = 0; row < grid->rows; row++) {
            for (int col = 0; col < grid->cols; col++) {
                if (grid->cells[row][col] == CASE_BOX) {
                    SDL_FRect box_r = {
                        board_rect.x + (float)col * tile + 2.0f,
                        board_rect.y + (float)row * tile + 2.0f,
                        tile - 4.0f,
                        tile - 4.0f
                    };
                    SDL_SetRenderDrawColor(r, p->danger.r, p->danger.g, p->danger.b, 75);
                    SDL_RenderFillRect(r, &box_r);
                    SDL_SetRenderDrawColor(r, p->danger.r, p->danger.g, p->danger.b, 220);
                    SDL_RenderRect(r, &box_r);
                }
            }
        }
    }
}

void ui_board_render_grid_preview(SDL_Renderer *r, const AssetsContext *assets,
                                  const Grid *grid, Directions player_dir,
                                  SDL_FRect viewport, int hover_row, int hover_col,
                                  SDL_FRect *out_board_rect, float *out_tile_size) {
    if (!r || !assets || !grid) {
        return;
    }
    const ThemePalette *p = assets_palette(assets);
    SDL_FRect board_rect;
    float tile = 32.0f;
    compute_board_layout(grid, viewport, &board_rect, &tile);

    if (out_board_rect) *out_board_rect = board_rect;
    if (out_tile_size) *out_tile_size = tile;

    SDL_FRect frame = {board_rect.x - 5.0f, board_rect.y - 5.0f, board_rect.w + 10.0f, board_rect.h + 10.0f};
    assets_draw_panel(r, frame, p->bg_board, p->panel_border);

    draw_board_tiles(r, assets, grid, board_rect, tile, false, (Position){-1, -1});

    for (int row = 0; row < grid->rows; row++) {
        for (int col = 0; col < grid->cols; col++) {
            Cases cell = grid->cells[row][col];
            if (cell == CASE_PLAYER || cell == CASE_PLAYER_ON_TARGET) {
                draw_player_sprite(r, p,
                                   board_rect.x + (float)col * tile,
                                   board_rect.y + (float)row * tile,
                                   tile, player_dir);
            }
        }
    }

    if (grid_in_bounds(grid, hover_row, hover_col)) {
        SDL_FRect hrect = {
            board_rect.x + (float)hover_col * tile,
            board_rect.y + (float)hover_row * tile,
            tile,
            tile
        };
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, p->accent.r, p->accent.g, p->accent.b, 230);
        SDL_RenderRect(r, &hrect);
        SDL_FRect hinner = {hrect.x + 1.0f, hrect.y + 1.0f, hrect.w - 2.0f, hrect.h - 2.0f};
        SDL_RenderRect(r, &hinner);
    }
}

bool ui_board_screen_to_cell(const Grid *grid, SDL_FRect viewport,
                             float mx, float my, int *out_row, int *out_col) {
    if (!grid) {
        return false;
    }
    SDL_FRect board_rect;
    float tile = 32.0f;
    compute_board_layout(grid, viewport, &board_rect, &tile);

    if (!assets_point_in_rect(mx, my, board_rect)) {
        return false;
    }
    int col = (int)((mx - board_rect.x) / tile);
    int row = (int)((my - board_rect.y) / tile);
    if (!grid_in_bounds(grid, row, col)) {
        return false;
    }
    if (out_row) *out_row = row;
    if (out_col) *out_col = col;
    return true;
}

bool ui_board_handle_key(GameState *gs, BoardViewState *bv, AudioContext *audio,
                         SDL_Keycode key, bool *out_open_pause) {
    if (out_open_pause) {
        *out_open_pause = false;
    }
    if (!gs) {
        return false;
    }

    Directions dir = DIR_NONE;
    switch (key) {
    case SDLK_UP:
    case SDLK_W:
        dir = DIR_UP;
        break;
    case SDLK_DOWN:
    case SDLK_S:
        dir = DIR_DOWN;
        break;
    case SDLK_LEFT:
    case SDLK_A:
    case SDLK_Q:
        dir = DIR_LEFT;
        break;
    case SDLK_RIGHT:
    case SDLK_D:
        dir = DIR_RIGHT;
        break;
    case SDLK_Z:
    case SDLK_U:
    case SDLK_BACKSPACE:
        if (game_undo(gs)) {
            if (audio) ui_audio_play(audio, SFX_UNDO);
            return true;
        }
        return false;
    case SDLK_Y:
        if (game_redo(gs)) {
            if (bv && gs->last_move.active) {
                ui_board_trigger_anim(bv, &gs->last_move);
            }
            if (audio) {
                if (gs->status == GAME_STATUS_WON) {
                    ui_audio_play(audio, SFX_VICTORY);
                } else if (gs->status == GAME_STATUS_DEADLOCK) {
                    ui_audio_play(audio, SFX_DEADLOCK);
                } else {
                    ui_audio_play(audio, gs->last_move.pushed_box ? SFX_PUSH : SFX_STEP);
                }
            }
            return true;
        }
        return false;
    case SDLK_R:
        game_reset(gs);
        if (bv) ui_board_init(bv);
        if (audio) ui_audio_play(audio, SFX_RESET);
        return true;
    case SDLK_H:
        if (game_request_hint(gs) != DIR_NONE) {
            if (audio) ui_audio_play(audio, SFX_CLICK);
            return true;
        }
        return false;
    case SDLK_M:
        if (audio) ui_audio_toggle_mute(audio);
        return true;
    case SDLK_ESCAPE:
    case SDLK_P:
        if (out_open_pause) {
            *out_open_pause = true;
        }
        return true;
    default:
        break;
    }

    if (dir != DIR_NONE) {
        if (game_move(gs, dir)) {
            if (bv && gs->last_move.active) {
                ui_board_trigger_anim(bv, &gs->last_move);
            }
            if (audio) {
                if (gs->status == GAME_STATUS_WON) {
                    ui_audio_play(audio, SFX_VICTORY);
                } else if (gs->status == GAME_STATUS_DEADLOCK) {
                    ui_audio_play(audio, SFX_DEADLOCK);
                } else if (gs->last_move.pushed_box) {
                    Cases dest = grid_get(gs->grid, gs->last_move.box_to.row, gs->last_move.box_to.col);
                    ui_audio_play(audio, (dest == CASE_BOX_ON_TARGET) ? SFX_TARGET : SFX_PUSH);
                } else {
                    ui_audio_play(audio, SFX_STEP);
                }
            }
            return true;
        }
    }

    return false;
}
