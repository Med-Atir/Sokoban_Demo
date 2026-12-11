#include "ui/ui_menus.h"
#include "ui/ui_hud.h"
#include "ui/characters.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LEVELS_PER_PAGE 12

static void format_time_mmss(int total_sec, char *buf, size_t size) {
    if (total_sec < 0) total_sec = 0;
    snprintf(buf, size, "%02d:%02d", total_sec / 60, total_sec % 60);
}

void ui_menus_init(MenuContext *mc) {
    if (!mc) {
        return;
    }
    memset(mc, 0, sizeof(MenuContext));
    mc->screen = SCREEN_LOGIN;
    mc->replay_return_screen = SCREEN_MAIN_MENU;
    mc->replay_speed = 1;
    mc->characters_return_screen = SCREEN_MAIN_MENU;
    ui_editor_init(&mc->editor);
    ui_solver_init(&mc->solver);
}

void ui_menus_free(MenuContext *mc) {
    if (!mc) {
        return;
    }
    ui_solver_cancel(&mc->solver);
    storage_free_score_entries(mc->top_scores, mc->top_score_count);
    mc->top_score_count = 0;
    ui_editor_free(&mc->editor);
}

/* ---- Background solver helpers ---- */

static void request_hint(MenuContext *mc, GameState *gs) {
    if (!game_can_request_hint(gs)) {
        if (gs->status == GAME_STATUS_PLAYING && gs->hint_remaining <= 0) {
            ui_menus_show_toast(mc, "No hint left (1 per game).");
        }
        return;
    }
    if (ui_solver_busy(&mc->solver)) {
        if (mc->solver.kind == SOLVER_JOB_HINT && mc->solver.state_version == gs->state_version) {
            return; /* already thinking about this exact position */
        }
        ui_solver_cancel(&mc->solver);
        mc->optimal_pending = false;
    }
    if (ui_solver_start(&mc->solver, SOLVER_JOB_HINT, gs->grid, GAME_BFS_MAX_STATES,
                        gs->state_version)) {
        ui_menus_show_toast(mc, "Thinking...");
    }
}

static void start_replay_screen(MenuContext *mc, GameState *gs, BoardViewState *bv,
                                const char *level_path, const char *moves,
                                const char *title, UIScreen return_to) {
    if (game_start_replay(gs, level_path, moves, title)) {
        snprintf(mc->replay_title, sizeof(mc->replay_title), "%s", title);
        mc->replay_return_screen = return_to;
        mc->replay_playing = true;
        mc->last_replay_step_ms = SDL_GetTicks();
        ui_board_init(bv);
        mc->screen = SCREEN_REPLAY;
    }
}

static void watch_optimal(MenuContext *mc, GameState *gs, BoardViewState *bv) {
    char title[160];
    snprintf(title, sizeof(title), "BFS OPTIMAL (%d steps): %s",
             gs->optimal_length, gs->level_name);
    /* game_start_replay copies the moves before freeing the old buffers */
    start_replay_screen(mc, gs, bv, gs->level_path, gs->optimal_solution, title, SCREEN_MAIN_MENU);
}

static void poll_solver(MenuContext *mc, GameState *gs, BoardViewState *bv, AudioContext *audio) {
    SolverJobKind kind = SOLVER_JOB_NONE;
    unsigned int version = 0;
    BfsResult res;
    if (!ui_solver_poll(&mc->solver, &kind, &version, &res)) {
        return;
    }
    bool fresh = (version == gs->state_version);

    if (kind == SOLVER_JOB_HINT) {
        mc->toast_until_ms = 0; /* hide "Thinking..." */
        if (fresh) {
            Directions d = (res.solved && res.moves && res.moves[0]) ? char_to_dir(res.moves[0]) : DIR_NONE;
            if (d == DIR_NONE) {
                ui_menus_show_toast(mc, "No solution from here: try Undo or Reset.");
            } else if (game_apply_hint(gs, d) && audio) {
                ui_audio_play(audio, SFX_CLICK);
            }
        }
        bfs_result_free(&res);
        return;
    }

    if (kind == SOLVER_JOB_OPTIMAL) {
        bool was_pending = mc->optimal_pending;
        mc->optimal_pending = false;
        mc->toast_until_ms = 0;
        if (fresh && res.solved && res.moves) {
            game_set_optimal_solution(gs, res.moves, res.move_count);
            res.moves = NULL;
            if (was_pending && mc->screen == SCREEN_VICTORY) {
                watch_optimal(mc, gs, bv);
            }
        } else if (fresh && was_pending) {
            ui_menus_show_toast(mc, "BFS solver exceeded state limit on this map.");
        }
        bfs_result_free(&res);
    }
}

void ui_menus_refresh_levels(MenuContext *mc, int profile_id) {
    if (!mc) {
        return;
    }
    mc->level_count = storage_list_levels("assets/levels", mc->levels, UI_MAX_LEVELS);
    int max_page = (mc->level_count > 0) ? ((mc->level_count - 1) / LEVELS_PER_PAGE) : 0;
    if (mc->level_page > max_page) {
        mc->level_page = max_page;
    }
    mc->has_saved_game = (profile_id > 0) ? storage_has_saved_game(profile_id, &mc->saved_level_id) : false;
}

void ui_menus_load_top_scores(MenuContext *mc, int level_idx) {
    if (!mc) {
        return;
    }
    storage_free_score_entries(mc->top_scores, mc->top_score_count);
    mc->top_score_count = 0;
    if (mc->level_count <= 0) {
        return;
    }
    if (level_idx < 0) level_idx = 0;
    if (level_idx >= mc->level_count) level_idx = mc->level_count - 1;
    mc->scores_level_idx = level_idx;
    mc->top_score_count = storage_get_top_scores(mc->levels[level_idx].level_id,
                                                 mc->top_scores, UI_MAX_SCORES);
}

void ui_menus_show_toast(MenuContext *mc, const char *msg) {
    if (!mc || !msg) {
        return;
    }
    snprintf(mc->toast_msg, sizeof(mc->toast_msg), "%s", msg);
    mc->toast_until_ms = SDL_GetTicks() + 2600ULL;
}

static void submit_login(MenuContext *mc, GameState *gs, AssetsContext *assets,
                         AudioContext *audio, SDL_Window *window) {
    Profile prof;
    if (!storage_load_or_create_profile(mc->input_nom, mc->input_prenom, &prof)) {
        snprintf(mc->login_error, sizeof(mc->login_error),
                 "Please enter both Last Name and First Name.");
        if (audio) ui_audio_play(audio, SFX_DEADLOCK);
        return;
    }
    mc->login_error[0] = '\0';
    game_set_profile(gs, prof.id, prof.nom, prof.prenom);
    if (assets) {
        assets_set_character(assets, characters_sanitize(prof.character_id));
    }
    ui_menus_refresh_levels(mc, prof.id);
    if (window) {
        SDL_StopTextInput(window);
    }
    mc->screen = SCREEN_MAIN_MENU;
    gs->status = GAME_STATUS_MENU;
    if (audio) ui_audio_play(audio, SFX_TARGET);
}

static void start_level_index(MenuContext *mc, GameState *gs, BoardViewState *bv,
                              AudioContext *audio, int idx) {
    if (idx < 0 || idx >= mc->level_count) {
        return;
    }
    const LevelInfo *lvl = &mc->levels[idx];
    ui_solver_cancel(&mc->solver);
    mc->optimal_pending = false;
    if (game_start_level(gs, lvl->level_id, lvl->path, lvl->name)) {
        ui_board_init(bv);
        mc->screen = SCREEN_PLAYING;
        if (audio) ui_audio_play(audio, SFX_CLICK);
    } else {
        ui_menus_show_toast(mc, "Failed to load level file.");
    }
}

/* ---- Geometry Helpers (Shared by Render and Click Handling) ---- */

typedef struct {
    SDL_FRect card;
    SDL_FRect nom_box;
    SDL_FRect prenom_box;
    SDL_FRect submit_btn;
} LoginLayout;

static LoginLayout get_login_layout(float win_w, float win_h) {
    float cw = 480.0f;
    float ch = 360.0f;
    float cx = (win_w - cw) * 0.5f;
    float cy = (win_h - ch) * 0.5f;
    return (LoginLayout){
        .card = {cx, cy, cw, ch},
        .nom_box = {cx + 40.0f, cy + 126.0f, cw - 80.0f, 38.0f},
        .prenom_box = {cx + 40.0f, cy + 206.0f, cw - 80.0f, 38.0f},
        .submit_btn = {cx + 110.0f, cy + 276.0f, cw - 220.0f, 44.0f}
    };
}

typedef struct {
    SDL_FRect btn_switch_user;
    SDL_FRect btn_character;
    SDL_FRect chip_profile;
    SDL_FRect btn_resume;
    SDL_FRect btn_scores;
    SDL_FRect btn_editor;
    SDL_FRect btn_theme;
    SDL_FRect btn_sound;
    SDL_FRect btn_help;
    SDL_FRect btn_prev_page;
    SDL_FRect btn_next_page;
    SDL_FRect cards[LEVELS_PER_PAGE];
    int card_count;
} MainMenuLayout;

static MainMenuLayout get_main_menu_layout(const MenuContext *mc, float win_w, float win_h) {
    MainMenuLayout l;
    memset(&l, 0, sizeof(l));

    float top_y = 14.0f;
    l.btn_switch_user = (SDL_FRect){win_w - 170.0f, top_y, 150.0f, 36.0f};
    l.btn_character = (SDL_FRect){win_w - 310.0f, top_y, 130.0f, 36.0f};
    float chip_w = fminf(320.0f, l.btn_character.x - 200.0f - 12.0f);
    l.chip_profile = (SDL_FRect){196.0f, 8.0f, chip_w, 48.0f};

    float bar_y = 78.0f;
    float x = 20.0f;
    float bw = 142.0f;
    float bh = 36.0f;
    float gap = 10.0f;
    if (mc->has_saved_game) {
        l.btn_resume = (SDL_FRect){x, bar_y, 165.0f, bh};
        x += 175.0f;
    }
    l.btn_scores = (SDL_FRect){x, bar_y, bw, bh}; x += bw + gap;
    l.btn_editor = (SDL_FRect){x, bar_y, bw, bh}; x += bw + gap;
    l.btn_theme  = (SDL_FRect){x, bar_y, 195.0f, bh}; x += 205.0f;
    l.btn_sound  = (SDL_FRect){x, bar_y, 120.0f, bh}; x += 130.0f;
    l.btn_help   = (SDL_FRect){x, bar_y, 110.0f, bh};

    float grid_top = 136.0f;
    float grid_bot = win_h - 60.0f;
    float grid_w = win_w - 40.0f;
    float grid_h = grid_bot - grid_top;
    int cols = 4;
    int rows = 3;
    float cgap = 14.0f;
    float rgap = 14.0f;
    float card_w = (grid_w - cgap * (float)(cols - 1)) / (float)cols;
    float card_h = (grid_h - rgap * (float)(rows - 1)) / (float)rows;
    if (card_h < 76.0f) card_h = 76.0f;

    int start = mc->level_page * LEVELS_PER_PAGE;
    for (int i = 0; i < LEVELS_PER_PAGE && (start + i) < mc->level_count; i++) {
        int r = i / cols;
        int c = i % cols;
        l.cards[i] = (SDL_FRect){
            20.0f + (float)c * (card_w + cgap),
            grid_top + (float)r * (card_h + rgap),
            card_w,
            card_h
        };
        l.card_count++;
    }

    l.btn_prev_page = (SDL_FRect){win_w * 0.5f - 150.0f, win_h - 46.0f, 110.0f, 32.0f};
    l.btn_next_page = (SDL_FRect){win_w * 0.5f + 40.0f,  win_h - 46.0f, 110.0f, 32.0f};
    return l;
}

typedef struct {
    SDL_FRect modal;
    SDL_FRect btns[6];
} ModalLayout;

static ModalLayout get_pause_layout(float win_w, float win_h) {
    float mw = 360.0f;
    float mh = 360.0f;
    float mx = (win_w - mw) * 0.5f;
    float my = (win_h - mh) * 0.5f;
    ModalLayout l;
    l.modal = (SDL_FRect){mx, my, mw, mh};
    float y = my + 72.0f;
    for (int i = 0; i < 6; i++) {
        l.btns[i] = (SDL_FRect){mx + 40.0f, y, mw - 80.0f, 38.0f};
        y += 46.0f;
    }
    return l;
}

static ModalLayout get_victory_layout(float win_w, float win_h) {
    float mw = 460.0f;
    float mh = 420.0f;
    float mx = (win_w - mw) * 0.5f;
    float my = (win_h - mh) * 0.5f;
    ModalLayout l;
    l.modal = (SDL_FRect){mx, my, mw, mh};
    float y = my + 186.0f;
    for (int i = 0; i < 4; i++) {
        l.btns[i] = (SDL_FRect){mx + 48.0f, y, mw - 96.0f, 40.0f};
        y += 50.0f;
    }
    return l;
}

typedef struct {
    SDL_FRect btn_play_pause;
    SDL_FRect btn_step;
    SDL_FRect btn_restart;
    SDL_FRect btn_speed;
    SDL_FRect btn_back;
} ReplayLayout;

static ReplayLayout get_replay_layout(float win_w, float win_h) {
    float bh = 36.0f;
    float y = win_h - UI_HUD_BOTTOM_HEIGHT + (UI_HUD_BOTTOM_HEIGHT - bh) * 0.5f;
    float bw = 122.0f;
    float gap = 12.0f;
    float total = 5.0f * bw + 4.0f * gap;
    float x = (win_w - total) * 0.5f;
    return (ReplayLayout){
        .btn_play_pause = {x + 0 * (bw + gap), y, bw, bh},
        .btn_step       = {x + 1 * (bw + gap), y, bw, bh},
        .btn_restart    = {x + 2 * (bw + gap), y, bw, bh},
        .btn_speed      = {x + 3 * (bw + gap), y, bw, bh},
        .btn_back       = {x + 4 * (bw + gap), y, bw, bh}
    };
}

typedef struct {
    SDL_FRect btn_prev_lvl;
    SDL_FRect btn_next_lvl;
    SDL_FRect btn_back;
    SDL_FRect watch_btns[UI_MAX_SCORES];
} ScoresLayout;

static ScoresLayout get_scores_layout(const MenuContext *mc, float win_w, float win_h) {
    ScoresLayout l;
    memset(&l, 0, sizeof(l));
    l.btn_prev_lvl = (SDL_FRect){24.0f, 76.0f, 110.0f, 34.0f};
    l.btn_next_lvl = (SDL_FRect){win_w - 134.0f, 76.0f, 110.0f, 34.0f};
    l.btn_back     = (SDL_FRect){win_w * 0.5f - 100.0f, win_h - 52.0f, 200.0f, 36.0f};

    float table_y = 172.0f;
    float row_h = 34.0f;
    for (int i = 0; i < mc->top_score_count; i++) {
        l.watch_btns[i] = (SDL_FRect){win_w - 140.0f, table_y + (float)i * row_h + 3.0f, 100.0f, 26.0f};
    }
    return l;
}

typedef struct {
    SDL_FRect card;
    SDL_FRect avatar;
    SDL_FRect nom_box;
    SDL_FRect prenom_box;
    SDL_FRect btn_edit;
    SDL_FRect btn_character;
    SDL_FRect btn_delete;
    SDL_FRect btn_back;
    SDL_FRect btn_confirm; /* Save (editing) / Yes, delete (confirm) */
    SDL_FRect btn_cancel;
} ProfileLayout;

static ProfileLayout get_profile_layout(float win_w, float win_h) {
    float cw = 620.0f, ch = 440.0f;
    float cx = (win_w - cw) * 0.5f, cy = (win_h - ch) * 0.5f;
    ProfileLayout l;
    l.card = (SDL_FRect){cx, cy, cw, ch};
    l.avatar = (SDL_FRect){cx + 36.0f, cy + 84.0f, 150.0f, 150.0f};
    l.nom_box = (SDL_FRect){cx + 220.0f, cy + 110.0f, cw - 256.0f, 38.0f};
    l.prenom_box = (SDL_FRect){cx + 220.0f, cy + 190.0f, cw - 256.0f, 38.0f};
    float bw = 172.0f, gap = 14.0f;
    float bx = cx + (cw - 3.0f * bw - 2.0f * gap) * 0.5f;
    float by = cy + ch - 116.0f;
    l.btn_edit = (SDL_FRect){bx, by, bw, 40.0f};
    l.btn_character = (SDL_FRect){bx + bw + gap, by, bw, 40.0f};
    l.btn_delete = (SDL_FRect){bx + 2.0f * (bw + gap), by, bw, 40.0f};
    l.btn_back = (SDL_FRect){cx + cw * 0.5f - 100.0f, cy + ch - 60.0f, 200.0f, 38.0f};
    l.btn_confirm = (SDL_FRect){cx + cw * 0.5f - 200.0f, by, 186.0f, 40.0f};
    l.btn_cancel = (SDL_FRect){cx + cw * 0.5f + 14.0f, by, 186.0f, 40.0f};
    return l;
}

/* Card rectangle for character `i`; works for any number of characters. */
static SDL_FRect get_character_card(int i, float win_w, float win_h) {
    int count = characters_count();
    int cols = (count <= 6) ? 3 : 4;
    int rows = (count + cols - 1) / cols;
    float top = 96.0f, bottom = win_h - 70.0f;
    float gap = 18.0f;
    float cw = fminf(260.0f, (win_w - 40.0f - gap * (float)(cols - 1)) / (float)cols);
    float ch = fminf(270.0f, (bottom - top - gap * (float)(rows - 1)) / (float)rows);
    float total_w = cw * (float)cols + gap * (float)(cols - 1);
    float x0 = (win_w - total_w) * 0.5f;
    return (SDL_FRect){x0 + (float)(i % cols) * (cw + gap),
                       top + (float)(i / cols) * (ch + gap), cw, ch};
}

static SDL_FRect get_characters_back_btn(float win_w, float win_h) {
    return (SDL_FRect){win_w * 0.5f - 100.0f, win_h - 56.0f, 200.0f, 38.0f};
}

/* ---- Profile helpers ---- */

static void open_profile_screen(MenuContext *mc, const GameState *gs) {
    mc->profile_editing = false;
    mc->profile_confirm_delete = false;
    mc->profile_msg[0] = '\0';
    if (!storage_get_profile(gs->profile_id, &mc->profile_view)) {
        memset(&mc->profile_view, 0, sizeof(mc->profile_view));
    }
    mc->profile_completed = storage_count_completed_levels(gs->profile_id);
    mc->screen = SCREEN_PROFILE;
}

static void set_profile_msg(MenuContext *mc, const char *msg, bool is_error) {
    snprintf(mc->profile_msg, sizeof(mc->profile_msg), "%s", msg);
    mc->profile_msg_is_error = is_error;
}

static void append_name_text(char *target, size_t cap, const char *text) {
    for (size_t i = 0; text[i] != '\0'; i++) {
        size_t len = strlen(target);
        unsigned char ch = (unsigned char)text[i];
        if (len + 1 < cap && (isalnum(ch) || ch == ' ' || ch == '-' || ch == '\'')) {
            target[len] = (char)ch;
            target[len + 1] = '\0';
        }
    }
}

/* Shorten `text` with "..." so it fits `max_w` pixels at `scale`. */
static void fit_text(const char *text, float max_w, float scale, char *out, size_t out_size) {
    snprintf(out, out_size, "%s", text);
    size_t len = strlen(out);
    while (len > 3 && assets_measure_text_width(out, scale) > max_w) {
        len--;
        out[len] = '\0';
        if (len > 3) {
            memcpy(out + len - 3, "...", 3);
        }
    }
}

/* ---- Update (Replay Timer + Toasts) ---- */

void ui_menus_update(MenuContext *mc, GameState *gs, BoardViewState *bv, AudioContext *audio) {
    if (!mc || !gs) {
        return;
    }
    poll_solver(mc, gs, bv, audio);
    if (mc->screen == SCREEN_REPLAY && mc->replay_playing) {
        Uint64 now = SDL_GetTicks();
        Uint64 interval = (Uint64)(420 / (mc->replay_speed > 0 ? mc->replay_speed : 1));
        if (now - mc->last_replay_step_ms >= interval) {
            mc->last_replay_step_ms = now;
            if (game_step_replay(gs)) {
                if (bv && gs->last_move.active) {
                    ui_board_trigger_anim(bv, &gs->last_move);
                }
                if (audio) {
                    if (grid_won(gs->grid)) {
                        ui_audio_play(audio, SFX_VICTORY);
                    } else if (gs->last_move.pushed_box) {
                        ui_audio_play(audio, SFX_PUSH);
                    } else {
                        ui_audio_play(audio, SFX_STEP);
                    }
                }
            } else {
                mc->replay_playing = false;
            }
        }
    }
}

/* ---- Render Screens ---- */

static void render_login(SDL_Renderer *r, const AssetsContext *assets,
                         const MenuContext *mc, float win_w, float win_h, float mx, float my) {
    const ThemePalette *p = assets_palette(assets);
    LoginLayout l = get_login_layout(win_w, win_h);

    assets_draw_text_centered(r, "SOKOBAN",
                              (SDL_FRect){0.0f, l.card.y - 74.0f, win_w, 50.0f},
                              5.5f, p->accent);

    assets_draw_panel(r, l.card, p->panel_bg, p->panel_border);
    assets_draw_text_centered(r, "PLAYER PROFILE",
                              (SDL_FRect){l.card.x, l.card.y + 20.0f, l.card.w, 34.0f},
                              2.8f, p->text_primary);
    assets_draw_text_centered(r, "Enter your Last & First Name to load or create profile",
                              (SDL_FRect){l.card.x, l.card.y + 58.0f, l.card.w, 22.0f},
                              1.4f, p->text_muted);

    assets_draw_text(r, "LAST NAME (NOM):", l.nom_box.x, l.nom_box.y - 20.0f, 1.6f, p->text_muted);
    assets_draw_panel(r, l.nom_box, p->bg_board,
                      mc->active_login_field == 0 ? p->accent : p->panel_border);
    char buf[64];
    snprintf(buf, sizeof(buf), "%s%s", mc->input_nom, (mc->active_login_field == 0) ? "_" : "");
    assets_draw_text(r, buf, l.nom_box.x + 12.0f, l.nom_box.y + 11.0f, 2.0f, p->text_primary);

    assets_draw_text(r, "FIRST NAME (PRENOM):", l.prenom_box.x, l.prenom_box.y - 20.0f, 1.6f, p->text_muted);
    assets_draw_panel(r, l.prenom_box, p->bg_board,
                      mc->active_login_field == 1 ? p->accent : p->panel_border);
    snprintf(buf, sizeof(buf), "%s%s", mc->input_prenom, (mc->active_login_field == 1) ? "_" : "");
    assets_draw_text(r, buf, l.prenom_box.x + 12.0f, l.prenom_box.y + 11.0f, 2.0f, p->text_primary);

    if (mc->login_error[0] != '\0') {
        assets_draw_text_centered(r, mc->login_error,
                                  (SDL_FRect){l.card.x, l.prenom_box.y + 44.0f, l.card.w, 22.0f},
                                  1.5f, p->danger);
    }

    assets_draw_button(r, assets, l.submit_btn, "Enter Warehouse", 2.0f, mx, my, true, false);
}

static void render_main_menu(SDL_Renderer *r, const AssetsContext *assets,
                             const MenuContext *mc, const GameState *gs,
                             const AudioContext *audio, float win_w, float win_h,
                             float mx, float my) {
    const ThemePalette *p = assets_palette(assets);
    MainMenuLayout l = get_main_menu_layout(mc, win_w, win_h);

    /* Top Header */
    SDL_FRect hdr = {0.0f, 0.0f, win_w, 64.0f};
    assets_draw_panel(r, hdr, p->hud_bg, p->panel_border);
    assets_draw_text(r, "SOKOBAN", 20.0f, 14.0f, 3.4f, p->accent);

    /* Profile chip: avatar + name, opens the profile screen */
    if (l.chip_profile.w > 80.0f) {
        bool hov = assets_point_in_rect(mx, my, l.chip_profile);
        assets_draw_panel(r, l.chip_profile, hov ? p->button_hover : p->panel_bg,
                          hov ? p->accent : p->panel_border);
        characters_draw(r, characters_sanitize(assets->character_id), p,
                        l.chip_profile.x + 4.0f, l.chip_profile.y + 4.0f, 40.0f, DIR_DOWN,
                        (float)SDL_GetTicks() / 1000.0f);
        char full[140], shown[140];
        snprintf(full, sizeof(full), "%s %s", gs->profile_prenom, gs->profile_nom);
        fit_text(full, l.chip_profile.w - 60.0f, 1.8f, shown, sizeof(shown));
        assets_draw_text(r, shown, l.chip_profile.x + 52.0f, l.chip_profile.y + 10.0f, 1.8f, p->text_primary);
        assets_draw_text(r, "My Profile >", l.chip_profile.x + 52.0f, l.chip_profile.y + 30.0f, 1.2f, p->text_muted);
    }

    assets_draw_button(r, assets, l.btn_character, "Character", 1.5f, mx, my, false, false);
    assets_draw_button(r, assets, l.btn_switch_user, "Switch Profile", 1.5f, mx, my, false, false);

    /* Action Toolbar */
    if (mc->has_saved_game) {
        char res_lbl[48];
        snprintf(res_lbl, sizeof(res_lbl), "Resume (Lvl %d)", mc->saved_level_id);
        assets_draw_button(r, assets, l.btn_resume, res_lbl, 1.5f, mx, my, true, false);
    }
    assets_draw_button(r, assets, l.btn_scores, "Top Scores", 1.5f, mx, my, false, false);
    assets_draw_button(r, assets, l.btn_editor, "Level Editor", 1.5f, mx, my, false, false);

    char theme_lbl[48];
    snprintf(theme_lbl, sizeof(theme_lbl), "Theme: %s", assets_theme_name(assets_get_theme(assets)));
    assets_draw_button(r, assets, l.btn_theme, theme_lbl, 1.4f, mx, my, false, false);
    assets_draw_button(r, assets, l.btn_sound, (audio && audio->muted) ? "Sound: OFF" : "Sound: ON", 1.5f, mx, my, false, false);
    assets_draw_button(r, assets, l.btn_help, "Controls", 1.5f, mx, my, false, false);

    /* Level Cards */
    int start = mc->level_page * LEVELS_PER_PAGE;
    for (int i = 0; i < l.card_count; i++) {
        const LevelInfo *lvl = &mc->levels[start + i];
        SDL_FRect c = l.cards[i];
        bool hovered = assets_point_in_rect(mx, my, c);
        bool done = storage_is_level_completed(gs->profile_id, lvl->level_id);

        SDL_Color border = hovered ? p->accent : (done ? p->success : p->panel_border);
        SDL_Color bg = hovered ? p->button_hover : p->panel_bg;
        assets_draw_panel(r, c, bg, border);

        assets_draw_text(r, lvl->name, c.x + 14.0f, c.y + 14.0f, 2.0f, p->text_primary);
        if (done) {
            SDL_FRect badge = {c.x + c.w - 72.0f, c.y + 12.0f, 60.0f, 22.0f};
            assets_draw_panel(r, badge, (SDL_Color){20, 88, 52, 230}, p->success);
            assets_draw_text_centered(r, "DONE", badge, 1.3f, p->text_primary);
        } else if (lvl->is_custom) {
            assets_draw_text(r, "CUSTOM", c.x + c.w - 68.0f, c.y + 16.0f, 1.3f, p->warning);
        }

        ScoreEntry pb;
        if (storage_get_personal_best(gs->profile_id, lvl->level_id, &pb)) {
            char pb_str[64];
            char tbuf[16];
            format_time_mmss(pb.best_time, tbuf, sizeof(tbuf));
            snprintf(pb_str, sizeof(pb_str), "Best: %d steps  %s", pb.best_steps, tbuf);
            assets_draw_text(r, pb_str, c.x + 14.0f, c.y + c.h - 28.0f, 1.4f, p->success);
            storage_free_score_entries(&pb, 1);
        } else {
            assets_draw_text(r, "Click to play", c.x + 14.0f, c.y + c.h - 28.0f, 1.4f, p->text_muted);
        }
    }

    int total_pages = (mc->level_count > 0) ? ((mc->level_count + LEVELS_PER_PAGE - 1) / LEVELS_PER_PAGE) : 1;
    assets_draw_button(r, assets, l.btn_prev_page, "< Prev", 1.6f, mx, my, false, mc->level_page <= 0);
    char pg[32];
    snprintf(pg, sizeof(pg), "%d / %d", mc->level_page + 1, total_pages);
    assets_draw_text_centered(r, pg, (SDL_FRect){win_w * 0.5f - 40.0f, win_h - 46.0f, 80.0f, 32.0f}, 1.8f, p->text_primary);
    assets_draw_button(r, assets, l.btn_next_page, "Next >", 1.6f, mx, my, false, mc->level_page + 1 >= total_pages);
}

static void render_pause_modal(SDL_Renderer *r, const AssetsContext *assets,
                               const GameState *gs, const AudioContext *audio,
                               float win_w, float win_h, float mx, float my) {
    const ThemePalette *p = assets_palette(assets);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 155);
    SDL_FRect full = {0, 0, win_w, win_h};
    SDL_RenderFillRect(r, &full);

    ModalLayout l = get_pause_layout(win_w, win_h);
    assets_draw_panel(r, l.modal, p->panel_bg, p->accent);
    assets_draw_text_centered(r, "PAUSED",
                              (SDL_FRect){l.modal.x, l.modal.y + 18.0f, l.modal.w, 38.0f},
                              3.0f, p->accent);

    char theme_lbl[48];
    snprintf(theme_lbl, sizeof(theme_lbl), "Theme: %s", assets_theme_name(assets_get_theme(assets)));
    const char *labels[6] = {
        "Resume Game",
        "Restart Level",
        theme_lbl,
        (audio && audio->muted) ? "Sound: OFF" : "Sound: ON",
        gs->is_test_play ? "Back to Editor" : "Save & Quit to Menu",
        "Quit to Menu (No Save)"
    };
    for (int i = 0; i < 6; i++) {
        assets_draw_button(r, assets, l.btns[i], labels[i], 1.6f, mx, my, i == 0, false);
    }
}

static void render_victory_modal(SDL_Renderer *r, const AssetsContext *assets,
                                 const MenuContext *mc, const GameState *gs,
                                 float win_w, float win_h, float mx, float my) {
    const ThemePalette *p = assets_palette(assets);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 165);
    SDL_FRect full = {0, 0, win_w, win_h};
    SDL_RenderFillRect(r, &full);

    ModalLayout l = get_victory_layout(win_w, win_h);
    assets_draw_panel(r, l.modal, p->panel_bg, p->success);

    assets_draw_text_centered(r, "LEVEL COMPLETE!",
                              (SDL_FRect){l.modal.x, l.modal.y + 18.0f, l.modal.w, 38.0f},
                              3.0f, p->success);

    if (gs->is_new_record) {
        SDL_FRect rec = {l.modal.x + 95.0f, l.modal.y + 62.0f, l.modal.w - 190.0f, 28.0f};
        assets_draw_panel(r, rec, (SDL_Color){115, 84, 18, 235}, p->warning);
        assets_draw_text_centered(r, "NEW PERSONAL RECORD!", rec, 1.5f, p->warning);
    }

    char tbuf[16], stat_line[96];
    format_time_mmss(gs->elapsed_seconds, tbuf, sizeof(tbuf));
    snprintf(stat_line, sizeof(stat_line), "Steps: %d   |   Pushes: %d   |   Time: %s",
             gs->steps, gs->pushes, tbuf);
    assets_draw_text_centered(r, stat_line,
                              (SDL_FRect){l.modal.x, l.modal.y + 108.0f, l.modal.w, 28.0f},
                              1.8f, p->text_primary);

    if (gs->optimal_solution) {
        char opt_line[64];
        snprintf(opt_line, sizeof(opt_line), "BFS Optimal Length: %d steps", gs->optimal_length);
        assets_draw_text_centered(r, opt_line,
                                  (SDL_FRect){l.modal.x, l.modal.y + 142.0f, l.modal.w, 24.0f},
                                  1.5f, p->accent);
    } else {
        assets_draw_text_centered(r, "Optimal Solution (BFS) unlocked!",
                                  (SDL_FRect){l.modal.x, l.modal.y + 142.0f, l.modal.w, 24.0f},
                                  1.5f, p->text_muted);
    }

    bool has_next = false;
    if (!gs->is_test_play) {
        for (int i = 0; i + 1 < mc->level_count; i++) {
            if (mc->levels[i].level_id == gs->level_id) {
                has_next = true;
                break;
            }
        }
    }

    assets_draw_button(r, assets, l.btns[0], "Watch My Replay", 1.7f, mx, my, false, gs->steps == 0);
    assets_draw_button(r, assets, l.btns[1],
                       mc->optimal_pending ? "Computing Optimal..." : "Watch Optimal Solution (BFS)",
                       1.7f, mx, my, true, mc->optimal_pending);
    assets_draw_button(r, assets, l.btns[2],
                       gs->is_test_play ? "Back to Editor" : (has_next ? "Next Level" : "Last Level Done!"),
                       1.7f, mx, my, false, !gs->is_test_play && !has_next);
    assets_draw_button(r, assets, l.btns[3], "Main Menu", 1.7f, mx, my, false, false);
}

static void render_replay_screen(SDL_Renderer *r, const AssetsContext *assets,
                                 const MenuContext *mc, GameState *gs, BoardViewState *bv,
                                 float win_w, float win_h, float mx, float my) {
    const ThemePalette *p = assets_palette(assets);

    SDL_FRect top = {0.0f, 0.0f, win_w, UI_HUD_TOP_HEIGHT};
    assets_draw_panel(r, top, p->hud_bg, p->panel_border);
    assets_draw_text(r, mc->replay_title[0] ? mc->replay_title : "REPLAY PLAYER",
                     20.0f, 14.0f, 2.3f, p->accent);

    char prog[96];
    snprintf(prog, sizeof(prog), "Step %d / %d   |   Pushes: %d",
             gs->replay_index, gs->replay_total, gs->pushes);
    assets_draw_text(r, prog, 20.0f, 42.0f, 1.7f, p->text_primary);

    SDL_FRect vp = ui_hud_board_viewport(win_w, win_h);
    ui_board_render(r, assets, bv, gs, vp);

    SDL_FRect bot = {0.0f, win_h - UI_HUD_BOTTOM_HEIGHT, win_w, UI_HUD_BOTTOM_HEIGHT};
    assets_draw_panel(r, bot, p->hud_bg, p->panel_border);

    ReplayLayout l = get_replay_layout(win_w, win_h);
    char spd_lbl[32];
    snprintf(spd_lbl, sizeof(spd_lbl), "Speed: %dx", mc->replay_speed);
    assets_draw_button(r, assets, l.btn_play_pause, mc->replay_playing ? "Pause" : "Play", 1.6f, mx, my, mc->replay_playing, false);
    assets_draw_button(r, assets, l.btn_step, "Step >", 1.6f, mx, my, false, gs->replay_index >= gs->replay_total);
    assets_draw_button(r, assets, l.btn_restart, "Restart", 1.6f, mx, my, false, false);
    assets_draw_button(r, assets, l.btn_speed, spd_lbl, 1.6f, mx, my, false, false);
    assets_draw_button(r, assets, l.btn_back, "Back", 1.6f, mx, my, false, false);
}

static void render_top_scores(SDL_Renderer *r, const AssetsContext *assets,
                              const MenuContext *mc, float win_w, float win_h,
                              float mx, float my) {
    const ThemePalette *p = assets_palette(assets);
    ScoresLayout l = get_scores_layout(mc, win_w, win_h);

    SDL_FRect hdr = {0.0f, 0.0f, win_w, 60.0f};
    assets_draw_panel(r, hdr, p->hud_bg, p->panel_border);
    assets_draw_text_centered(r, "TOP SCORES LEADERBOARD", hdr, 2.8f, p->accent);

    assets_draw_button(r, assets, l.btn_prev_lvl, "< Prev", 1.6f, mx, my, false, mc->scores_level_idx <= 0);
    assets_draw_button(r, assets, l.btn_next_lvl, "Next >", 1.6f, mx, my, false, mc->scores_level_idx + 1 >= mc->level_count);

    const char *lname = (mc->level_count > 0) ? mc->levels[mc->scores_level_idx].name : "No Levels";
    assets_draw_text_centered(r, lname, (SDL_FRect){150.0f, 76.0f, win_w - 300.0f, 34.0f}, 2.3f, p->text_primary);

    SDL_FRect tbl = {24.0f, 124.0f, win_w - 48.0f, win_h - 190.0f};
    assets_draw_panel(r, tbl, p->panel_bg, p->panel_border);

    assets_draw_text(r, "RANK", 44.0f, 140.0f, 1.6f, p->text_muted);
    assets_draw_text(r, "PLAYER", 130.0f, 140.0f, 1.6f, p->text_muted);
    assets_draw_text(r, "STEPS", win_w * 0.50f, 140.0f, 1.6f, p->text_muted);
    assets_draw_text(r, "PUSHES", win_w * 0.62f, 140.0f, 1.6f, p->text_muted);
    assets_draw_text(r, "TIME", win_w * 0.74f, 140.0f, 1.6f, p->text_muted);
    assets_draw_text(r, "REPLAY", win_w - 122.0f, 140.0f, 1.6f, p->text_muted);

    if (mc->top_score_count == 0) {
        assets_draw_text_centered(r, "No recorded victories for this level yet.",
                                  tbl, 1.8f, p->text_muted);
    } else {
        float y = 172.0f;
        for (int i = 0; i < mc->top_score_count; i++) {
            const ScoreEntry *e = &mc->top_scores[i];
            char rank[12], player[140], steps[24], pushes[24], tbuf[16];
            snprintf(rank, sizeof(rank), "#%d", i + 1);
            snprintf(player, sizeof(player), "%s %s", e->prenom, e->nom);
            snprintf(steps, sizeof(steps), "%d", e->best_steps);
            snprintf(pushes, sizeof(pushes), "%d", e->best_pushes);
            format_time_mmss(e->best_time, tbuf, sizeof(tbuf));

            SDL_Color row_c = (i == 0) ? p->warning : p->text_primary;
            assets_draw_text(r, rank, 48.0f, y + 8.0f, 1.7f, row_c);
            assets_draw_text(r, player, 130.0f, y + 8.0f, 1.7f, row_c);
            assets_draw_text(r, steps, win_w * 0.50f, y + 8.0f, 1.7f, row_c);
            assets_draw_text(r, pushes, win_w * 0.62f, y + 8.0f, 1.7f, row_c);
            assets_draw_text(r, tbuf, win_w * 0.74f, y + 8.0f, 1.7f, row_c);

            bool has_rep = e->replay_moves && e->replay_moves[0] != '\0';
            assets_draw_button(r, assets, l.watch_btns[i], "Watch", 1.4f, mx, my, false, !has_rep);
            y += 34.0f;
        }
    }

    assets_draw_button(r, assets, l.btn_back, "Back to Menu", 1.7f, mx, my, false, false);
}

static void render_controls(SDL_Renderer *r, const AssetsContext *assets,
                            float win_w, float win_h, float mx, float my) {
    const ThemePalette *p = assets_palette(assets);
    SDL_FRect card = {win_w * 0.5f - 320.0f, win_h * 0.5f - 220.0f, 640.0f, 440.0f};
    assets_draw_panel(r, card, p->panel_bg, p->accent);
    assets_draw_text_centered(r, "CONTROLS & FEATURES",
                              (SDL_FRect){card.x, card.y + 18.0f, card.w, 34.0f},
                              2.6f, p->accent);

    static const char *lines[] = {
        "Move Player        : Arrows / WASD (ZQSD on AZERTY)",
        "Undo Last Move     : U / Backspace / Ctrl+Z (3 per game)",
        "Redo Undone Move   : Y / Ctrl+Y",
        "Reset Level        : R (quotas are not refilled)",
        "BFS Optimal Hint   : H (1 per game)",
        "Toggle Sound Mute  : M",
        "Pause / Save Menu  : Esc or P",
        "Deadlock Warning   : Auto-detects corner, wall & 2x2 traps",
        "Optimal Solution   : Unlocked in Victory screen via BFS",
        "Level Editor       : Paint maps, validate walls & export .txt"
    };

    float y = card.y + 76.0f;
    for (int i = 0; i < 10; i++) {
        assets_draw_text(r, lines[i], card.x + 36.0f, y, 1.6f, p->text_primary);
        y += 28.0f;
    }

    SDL_FRect back_btn = {card.x + card.w * 0.5f - 100.0f, card.y + card.h - 56.0f, 200.0f, 38.0f};
    assets_draw_button(r, assets, back_btn, "Back to Menu", 1.7f, mx, my, true, false);
}

static void draw_text_field(SDL_Renderer *r, const ThemePalette *p, const char *label,
                            SDL_FRect box, const char *value, bool active) {
    assets_draw_text(r, label, box.x, box.y - 20.0f, 1.6f, p->text_muted);
    assets_draw_panel(r, box, p->bg_board, active ? p->accent : p->panel_border);
    char buf[64];
    snprintf(buf, sizeof(buf), "%s%s", value, active ? "_" : "");
    assets_draw_text(r, buf, box.x + 12.0f, box.y + 11.0f, 2.0f, p->text_primary);
}

static void render_profile(SDL_Renderer *r, const AssetsContext *assets,
                           const MenuContext *mc, float win_w, float win_h,
                           float mx, float my) {
    const ThemePalette *p = assets_palette(assets);
    ProfileLayout l = get_profile_layout(win_w, win_h);
    assets_draw_panel(r, l.card, p->panel_bg, p->accent);
    assets_draw_text_centered(r, "MY PROFILE",
                              (SDL_FRect){l.card.x, l.card.y + 20.0f, l.card.w, 34.0f}, 2.8f, p->accent);

    assets_draw_panel(r, l.avatar, p->bg_board, p->panel_border);
    characters_draw(r, characters_sanitize(assets->character_id), p,
                    l.avatar.x + 10.0f, l.avatar.y + 10.0f, l.avatar.w - 20.0f, DIR_DOWN,
                    (float)SDL_GetTicks() / 1000.0f);
    assets_draw_text_centered(r, characters_name(characters_sanitize(assets->character_id)),
                              (SDL_FRect){l.avatar.x, l.avatar.y + l.avatar.h + 6.0f, l.avatar.w, 20.0f},
                              1.7f, p->text_primary);

    float tx = l.nom_box.x;
    if (mc->profile_editing) {
        draw_text_field(r, p, "LAST NAME (NOM):", l.nom_box, mc->edit_nom, mc->edit_field == 0);
        draw_text_field(r, p, "FIRST NAME (PRENOM):", l.prenom_box, mc->edit_prenom, mc->edit_field == 1);
        assets_draw_button(r, assets, l.btn_confirm, "Save", 1.8f, mx, my, true, false);
        assets_draw_button(r, assets, l.btn_cancel, "Cancel", 1.8f, mx, my, false, false);
    } else if (mc->profile_confirm_delete) {
        assets_draw_text(r, "Delete this profile?", tx, l.card.y + 100.0f, 2.2f, p->danger);
        assets_draw_text(r, "Its saved game and all its scores", tx, l.card.y + 140.0f, 1.6f, p->text_primary);
        assets_draw_text(r, "will be erased. This can't be undone.", tx, l.card.y + 164.0f, 1.6f, p->text_primary);
        assets_draw_button(r, assets, l.btn_confirm, "Yes, delete", 1.8f, mx, my, false, false);
        assets_draw_button(r, assets, l.btn_cancel, "Cancel", 1.8f, mx, my, true, false);
    } else {
        const Profile *pf = &mc->profile_view;
        char line[160], shown[160];
        float maxw = l.card.x + l.card.w - tx - 24.0f;
        snprintf(line, sizeof(line), "%s %s", pf->prenom, pf->nom);
        fit_text(line, maxw, 2.4f, shown, sizeof(shown));
        assets_draw_text(r, shown, tx, l.card.y + 96.0f, 2.4f, p->text_primary);
        snprintf(line, sizeof(line), "Member since: %.10s", pf->created_at[0] ? pf->created_at : "-");
        assets_draw_text(r, line, tx, l.card.y + 140.0f, 1.6f, p->text_muted);
        snprintf(line, sizeof(line), "Levels completed: %d / %d", mc->profile_completed, mc->level_count);
        assets_draw_text(r, line, tx, l.card.y + 168.0f, 1.6f, p->text_muted);
        if (mc->has_saved_game) {
            snprintf(line, sizeof(line), "Saved game: level %d", mc->saved_level_id);
        } else {
            snprintf(line, sizeof(line), "Saved game: none");
        }
        assets_draw_text(r, line, tx, l.card.y + 196.0f, 1.6f, p->text_muted);

        assets_draw_button(r, assets, l.btn_edit, "Edit Name", 1.6f, mx, my, false, false);
        assets_draw_button(r, assets, l.btn_character, "Change Character", 1.5f, mx, my, true, false);
        assets_draw_button(r, assets, l.btn_delete, "Delete Profile", 1.6f, mx, my, false, false);
        assets_draw_button(r, assets, l.btn_back, "Back to Menu", 1.7f, mx, my, false, false);
    }

    if (mc->profile_msg[0] != '\0') {
        assets_draw_text_centered(r, mc->profile_msg,
                                  (SDL_FRect){l.card.x, l.card.y + l.card.h - 160.0f, l.card.w, 22.0f},
                                  1.5f, mc->profile_msg_is_error ? p->danger : p->success);
    }
}

static void render_characters(SDL_Renderer *r, const AssetsContext *assets,
                              float win_w, float win_h, float mx, float my) {
    const ThemePalette *p = assets_palette(assets);
    SDL_FRect hdr = {0.0f, 0.0f, win_w, 64.0f};
    assets_draw_panel(r, hdr, p->hud_bg, p->panel_border);
    assets_draw_text_centered(r, "CHOOSE YOUR CHARACTER", hdr, 2.8f, p->accent);

    float t = (float)SDL_GetTicks() / 1000.0f;
    int current = characters_sanitize(assets->character_id);
    for (int i = 0; i < characters_count(); i++) {
        SDL_FRect c = get_character_card(i, win_w, win_h);
        bool hov = assets_point_in_rect(mx, my, c);
        bool sel = (current == i);
        assets_draw_panel(r, c, hov ? p->button_hover : p->panel_bg,
                          sel ? p->success : (hov ? p->accent : p->panel_border));

        float art = fminf(c.w - 40.0f, c.h - 90.0f);
        /* hovered character looks around: down, right, up, left */
        Directions look = DIR_DOWN;
        if (hov) {
            static const Directions cycle[4] = {DIR_DOWN, DIR_RIGHT, DIR_UP, DIR_LEFT};
            look = cycle[(int)(t * 1.5f) % 4];
        }
        characters_draw(r, i, p, c.x + (c.w - art) * 0.5f, c.y + 12.0f, art, look, t + (float)i);

        assets_draw_text_centered(r, characters_name(i),
                                  (SDL_FRect){c.x, c.y + c.h - 70.0f, c.w, 24.0f}, 2.2f, p->text_primary);
        assets_draw_text_centered(r, characters_tagline(i),
                                  (SDL_FRect){c.x, c.y + c.h - 44.0f, c.w, 18.0f}, 1.3f, p->text_muted);
        if (sel) {
            SDL_FRect badge = {c.x + c.w - 92.0f, c.y + 10.0f, 82.0f, 22.0f};
            assets_draw_panel(r, badge, (SDL_Color){20, 88, 52, 230}, p->success);
            assets_draw_text_centered(r, "SELECTED", badge, 1.3f, p->text_primary);
        }
    }
    assets_draw_button(r, assets, get_characters_back_btn(win_w, win_h), "Back", 1.7f, mx, my, false, false);
}

void ui_menus_render(SDL_Renderer *r, const AssetsContext *assets,
                     MenuContext *mc, GameState *gs, BoardViewState *bv,
                     const AudioContext *audio,
                     float win_w, float win_h, float mx, float my) {
    if (!r || !assets || !mc || !gs) {
        return;
    }
    const ThemePalette *p = assets_palette(assets);

    switch (mc->screen) {
    case SCREEN_LOGIN:
        render_login(r, assets, mc, win_w, win_h, mx, my);
        break;
    case SCREEN_MAIN_MENU:
        render_main_menu(r, assets, mc, gs, audio, win_w, win_h, mx, my);
        break;
    case SCREEN_PLAYING:
    case SCREEN_PAUSED:
    case SCREEN_VICTORY: {
        SDL_FRect vp = ui_hud_board_viewport(win_w, win_h);
        ui_board_render(r, assets, bv, gs, vp);
        ui_hud_render(r, assets, gs, audio, win_w, win_h, mx, my);
        if (mc->screen == SCREEN_PAUSED) {
            render_pause_modal(r, assets, gs, audio, win_w, win_h, mx, my);
        } else if (mc->screen == SCREEN_VICTORY) {
            render_victory_modal(r, assets, mc, gs, win_w, win_h, mx, my);
        }
        break;
    }
    case SCREEN_REPLAY:
        render_replay_screen(r, assets, mc, gs, bv, win_w, win_h, mx, my);
        break;
    case SCREEN_TOP_SCORES:
        render_top_scores(r, assets, mc, win_w, win_h, mx, my);
        break;
    case SCREEN_CONTROLS:
        render_controls(r, assets, win_w, win_h, mx, my);
        break;
    case SCREEN_EDITOR:
        ui_editor_render(r, assets, &mc->editor, win_w, win_h, mx, my);
        break;
    case SCREEN_PROFILE:
        render_profile(r, assets, mc, win_w, win_h, mx, my);
        break;
    case SCREEN_CHARACTERS:
        render_characters(r, assets, win_w, win_h, mx, my);
        break;
    }

    if (mc->toast_msg[0] != '\0' && SDL_GetTicks() < mc->toast_until_ms) {
        SDL_FRect toast = {win_w * 0.5f - 210.0f, 74.0f, 420.0f, 34.0f};
        assets_draw_panel(r, toast, p->hud_bg, p->accent);
        assets_draw_text_centered(r, mc->toast_msg, toast, 1.6f, p->text_primary);
    }
}

/* ---- Event Handling ---- */

static void handle_hud_action(MenuContext *mc, GameState *gs, BoardViewState *bv,
                              AudioContext *audio, HudAction act) {
    switch (act) {
    case HUD_ACTION_UNDO:
        if (game_undo(gs) && audio) ui_audio_play(audio, SFX_UNDO);
        break;
    case HUD_ACTION_REDO:
        if (game_redo(gs)) {
            if (bv && gs->last_move.active) ui_board_trigger_anim(bv, &gs->last_move);
            if (audio) ui_audio_play(audio, gs->last_move.pushed_box ? SFX_PUSH : SFX_STEP);
            if (gs->status == GAME_STATUS_WON) {
                mc->screen = SCREEN_VICTORY;
                if (audio) ui_audio_play(audio, SFX_VICTORY);
            }
        }
        break;
    case HUD_ACTION_RESET:
        game_reset(gs);
        ui_board_init(bv);
        if (audio) ui_audio_play(audio, SFX_RESET);
        break;
    case HUD_ACTION_HINT:
        request_hint(mc, gs);
        break;
    case HUD_ACTION_SAVE:
        if (game_save_progress(gs)) {
            ui_menus_refresh_levels(mc, gs->profile_id);
            ui_menus_show_toast(mc, "Game progress saved!");
            if (audio) ui_audio_play(audio, SFX_TARGET);
        } else {
            ui_menus_show_toast(mc, "Cannot save this mode.");
        }
        break;
    case HUD_ACTION_MUTE:
        if (audio) ui_audio_toggle_mute(audio);
        break;
    case HUD_ACTION_PAUSE:
        game_set_paused(gs, true);
        mc->screen = SCREEN_PAUSED;
        if (audio) ui_audio_play(audio, SFX_CLICK);
        break;
    case HUD_ACTION_BACK_EDITOR:
        gs->status = GAME_STATUS_EDITOR;
        mc->screen = SCREEN_EDITOR;
        if (audio) ui_audio_play(audio, SFX_CLICK);
        break;
    default:
        break;
    }
}

void ui_menus_handle_event(MenuContext *mc, AssetsContext *assets,
                           GameState *gs, BoardViewState *bv,
                           AudioContext *audio, SDL_Window *window,
                           const SDL_Event *ev, float win_w, float win_h,
                           bool *out_quit) {
    if (out_quit) *out_quit = false;
    if (!mc || !gs || !ev) {
        return;
    }

    if (mc->screen == SCREEN_EDITOR) {
        bool back = false, test_play = false, saved = false;
        ui_editor_handle_event(&mc->editor, gs, audio, window, ev, win_w, win_h,
                               &back, &test_play, &saved);
        if (saved) {
            ui_menus_refresh_levels(mc, gs->profile_id);
        }
        if (test_play) {
            ui_board_init(bv);
            mc->screen = SCREEN_PLAYING;
        } else if (back) {
            ui_menus_refresh_levels(mc, gs->profile_id);
            mc->screen = SCREEN_MAIN_MENU;
            gs->status = GAME_STATUS_MENU;
        }
        return;
    }

    if (mc->screen == SCREEN_CHARACTERS) {
        if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_ESCAPE) {
            mc->screen = mc->characters_return_screen;
            return;
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            float mx = ev->button.x, my = ev->button.y;
            for (int i = 0; i < characters_count(); i++) {
                if (assets_point_in_rect(mx, my, get_character_card(i, win_w, win_h))) {
                    assets_set_character(assets, i);
                    if (!storage_set_profile_character(gs->profile_id, i)) {
                        ui_menus_show_toast(mc, "Could not save your character.");
                    } else {
                        char msg[96];
                        snprintf(msg, sizeof(msg), "%s is ready to push boxes!",
                                 characters_name(i));
                        ui_menus_show_toast(mc, msg);
                    }
                    if (audio) ui_audio_play(audio, SFX_TARGET);
                    return;
                }
            }
            if (assets_point_in_rect(mx, my, get_characters_back_btn(win_w, win_h))) {
                mc->screen = mc->characters_return_screen;
                if (audio) ui_audio_play(audio, SFX_CLICK);
            }
        }
        return;
    }

    if (mc->screen == SCREEN_PROFILE) {
        ProfileLayout l = get_profile_layout(win_w, win_h);
        if (mc->profile_editing) {
            char *target = (mc->edit_field == 0) ? mc->edit_nom : mc->edit_prenom;
            bool save = false, cancel = false;
            if (ev->type == SDL_EVENT_TEXT_INPUT) {
                append_name_text(target, sizeof(mc->edit_nom), ev->text.text);
                return;
            }
            if (ev->type == SDL_EVENT_KEY_DOWN) {
                if (ev->key.key == SDLK_TAB || ev->key.key == SDLK_UP || ev->key.key == SDLK_DOWN) {
                    mc->edit_field = 1 - mc->edit_field;
                } else if (ev->key.key == SDLK_BACKSPACE) {
                    size_t len = strlen(target);
                    if (len > 0) target[len - 1] = '\0';
                } else if (ev->key.key == SDLK_RETURN) {
                    save = true;
                } else if (ev->key.key == SDLK_ESCAPE) {
                    cancel = true;
                }
            }
            if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
                float mx = ev->button.x, my = ev->button.y;
                if (assets_point_in_rect(mx, my, l.nom_box)) mc->edit_field = 0;
                else if (assets_point_in_rect(mx, my, l.prenom_box)) mc->edit_field = 1;
                else if (assets_point_in_rect(mx, my, l.btn_confirm)) save = true;
                else if (assets_point_in_rect(mx, my, l.btn_cancel)) cancel = true;
            }
            if (save) {
                if (storage_rename_profile(gs->profile_id, mc->edit_nom, mc->edit_prenom)) {
                    storage_get_profile(gs->profile_id, &mc->profile_view);
                    game_set_profile(gs, gs->profile_id, mc->profile_view.nom, mc->profile_view.prenom);
                    snprintf(mc->input_nom, sizeof(mc->input_nom), "%.47s", mc->profile_view.nom);
                    snprintf(mc->input_prenom, sizeof(mc->input_prenom), "%.47s", mc->profile_view.prenom);
                    mc->profile_editing = false;
                    if (window) SDL_StopTextInput(window);
                    set_profile_msg(mc, "Name updated.", false);
                    if (audio) ui_audio_play(audio, SFX_TARGET);
                } else {
                    set_profile_msg(mc, "Name empty or already used by another profile.", true);
                    if (audio) ui_audio_play(audio, SFX_DEADLOCK);
                }
            } else if (cancel) {
                mc->profile_editing = false;
                mc->profile_msg[0] = '\0';
                if (window) SDL_StopTextInput(window);
            }
            return;
        }

        if (mc->profile_confirm_delete) {
            bool yes = false, no = false;
            if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_ESCAPE) no = true;
            if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
                if (assets_point_in_rect(ev->button.x, ev->button.y, l.btn_confirm)) yes = true;
                else if (assets_point_in_rect(ev->button.x, ev->button.y, l.btn_cancel)) no = true;
            }
            if (yes) {
                if (storage_delete_profile(gs->profile_id)) {
                    game_set_profile(gs, 0, "", "");
                    assets_set_character(assets, CHARACTER_DEFAULT);
                    mc->input_nom[0] = '\0';
                    mc->input_prenom[0] = '\0';
                    mc->active_login_field = 0;
                    mc->has_saved_game = false;
                    snprintf(mc->login_error, sizeof(mc->login_error), "Profile deleted.");
                    mc->profile_confirm_delete = false;
                    mc->screen = SCREEN_LOGIN;
                    if (window) SDL_StartTextInput(window);
                    if (audio) ui_audio_play(audio, SFX_RESET);
                } else {
                    mc->profile_confirm_delete = false;
                    set_profile_msg(mc, "Could not delete the profile.", true);
                }
            } else if (no) {
                mc->profile_confirm_delete = false;
            }
            return;
        }

        if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_ESCAPE) {
            mc->screen = SCREEN_MAIN_MENU;
            return;
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            float mx = ev->button.x, my = ev->button.y;
            if (assets_point_in_rect(mx, my, l.btn_edit)) {
                snprintf(mc->edit_nom, sizeof(mc->edit_nom), "%.47s", mc->profile_view.nom);
                snprintf(mc->edit_prenom, sizeof(mc->edit_prenom), "%.47s", mc->profile_view.prenom);
                mc->edit_field = 0;
                mc->profile_editing = true;
                mc->profile_msg[0] = '\0';
                if (window) SDL_StartTextInput(window);
            } else if (assets_point_in_rect(mx, my, l.btn_character)) {
                mc->characters_return_screen = SCREEN_PROFILE;
                mc->screen = SCREEN_CHARACTERS;
            } else if (assets_point_in_rect(mx, my, l.btn_delete)) {
                mc->profile_confirm_delete = true;
                mc->profile_msg[0] = '\0';
            } else if (assets_point_in_rect(mx, my, l.btn_back)) {
                mc->screen = SCREEN_MAIN_MENU;
            } else {
                return;
            }
            if (audio) ui_audio_play(audio, SFX_CLICK);
        }
        return;
    }

    if (mc->screen == SCREEN_LOGIN) {
        if (ev->type == SDL_EVENT_TEXT_INPUT) {
            char *target = (mc->active_login_field == 0) ? mc->input_nom : mc->input_prenom;
            size_t cap = sizeof(mc->input_nom);
            for (size_t i = 0; ev->text.text[i] != '\0'; i++) {
                size_t len = strlen(target);
                unsigned char ch = (unsigned char)ev->text.text[i];
                if (len + 1 < cap && (isalnum(ch) || ch == ' ' || ch == '-' || ch == '\'')) {
                    target[len] = (char)ch;
                    target[len + 1] = '\0';
                }
            }
            return;
        }
        if (ev->type == SDL_EVENT_KEY_DOWN) {
            if (ev->key.key == SDLK_TAB || ev->key.key == SDLK_UP || ev->key.key == SDLK_DOWN) {
                mc->active_login_field = 1 - mc->active_login_field;
                return;
            }
            if (ev->key.key == SDLK_BACKSPACE) {
                char *target = (mc->active_login_field == 0) ? mc->input_nom : mc->input_prenom;
                size_t len = strlen(target);
                if (len > 0) target[len - 1] = '\0';
                return;
            }
            if (ev->key.key == SDLK_RETURN) {
                if (mc->active_login_field == 0 && mc->input_prenom[0] == '\0') {
                    mc->active_login_field = 1;
                } else {
                    submit_login(mc, gs, assets, audio, window);
                }
                return;
            }
            if (ev->key.key == SDLK_ESCAPE && out_quit) {
                *out_quit = true;
                return;
            }
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            LoginLayout l = get_login_layout(win_w, win_h);
            if (assets_point_in_rect(ev->button.x, ev->button.y, l.nom_box)) {
                mc->active_login_field = 0;
                if (window) SDL_StartTextInput(window);
            } else if (assets_point_in_rect(ev->button.x, ev->button.y, l.prenom_box)) {
                mc->active_login_field = 1;
                if (window) SDL_StartTextInput(window);
            } else if (assets_point_in_rect(ev->button.x, ev->button.y, l.submit_btn)) {
                submit_login(mc, gs, assets, audio, window);
            }
        }
        return;
    }

    if (mc->screen == SCREEN_MAIN_MENU) {
        if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_M) {
            if (audio) ui_audio_toggle_mute(audio);
            return;
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            float mx = ev->button.x;
            float my = ev->button.y;
            MainMenuLayout l = get_main_menu_layout(mc, win_w, win_h);

            if (l.chip_profile.w > 80.0f && assets_point_in_rect(mx, my, l.chip_profile)) {
                open_profile_screen(mc, gs);
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (assets_point_in_rect(mx, my, l.btn_character)) {
                mc->characters_return_screen = SCREEN_MAIN_MENU;
                mc->screen = SCREEN_CHARACTERS;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (assets_point_in_rect(mx, my, l.btn_switch_user)) {
                mc->screen = SCREEN_LOGIN;
                mc->active_login_field = 0;
                if (window) SDL_StartTextInput(window);
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (mc->has_saved_game && assets_point_in_rect(mx, my, l.btn_resume)) {
                ui_solver_cancel(&mc->solver);
                mc->optimal_pending = false;
                if (game_resume_saved(gs, gs->profile_id)) {
                    ui_board_init(bv);
                    mc->screen = SCREEN_PLAYING;
                    if (audio) ui_audio_play(audio, SFX_TARGET);
                }
                return;
            }
            if (assets_point_in_rect(mx, my, l.btn_scores)) {
                ui_menus_load_top_scores(mc, 0);
                mc->screen = SCREEN_TOP_SCORES;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (assets_point_in_rect(mx, my, l.btn_editor)) {
                mc->screen = SCREEN_EDITOR;
                gs->status = GAME_STATUS_EDITOR;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (assets_point_in_rect(mx, my, l.btn_theme)) {
                assets_next_theme(assets);
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (assets_point_in_rect(mx, my, l.btn_sound)) {
                if (audio) ui_audio_toggle_mute(audio);
                return;
            }
            if (assets_point_in_rect(mx, my, l.btn_help)) {
                mc->screen = SCREEN_CONTROLS;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (mc->level_page > 0 && assets_point_in_rect(mx, my, l.btn_prev_page)) {
                mc->level_page--;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            int total_pages = (mc->level_count > 0) ? ((mc->level_count + LEVELS_PER_PAGE - 1) / LEVELS_PER_PAGE) : 1;
            if (mc->level_page + 1 < total_pages && assets_point_in_rect(mx, my, l.btn_next_page)) {
                mc->level_page++;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }

            int start = mc->level_page * LEVELS_PER_PAGE;
            for (int i = 0; i < l.card_count; i++) {
                if (assets_point_in_rect(mx, my, l.cards[i])) {
                    start_level_index(mc, gs, bv, audio, start + i);
                    return;
                }
            }
        }
        return;
    }

    if (mc->screen == SCREEN_PLAYING) {
        if (ev->type == SDL_EVENT_KEY_DOWN) {
            bool open_pause = false;
            bool want_hint = false;
            ui_board_handle_key(gs, bv, audio, &ev->key, &open_pause, &want_hint);
            if (want_hint) {
                request_hint(mc, gs);
            }
            if (open_pause) {
                if (gs->is_test_play) {
                    gs->status = GAME_STATUS_EDITOR;
                    mc->screen = SCREEN_EDITOR;
                } else {
                    game_set_paused(gs, true);
                    mc->screen = SCREEN_PAUSED;
                }
                return;
            }
            if (gs->status == GAME_STATUS_WON) {
                ui_menus_refresh_levels(mc, gs->profile_id);
                mc->screen = SCREEN_VICTORY;
            }
        } else if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            HudAction act = ui_hud_handle_click(gs, win_w, win_h, ev->button.x, ev->button.y);
            handle_hud_action(mc, gs, bv, audio, act);
        }
        return;
    }

    if (mc->screen == SCREEN_PAUSED) {
        if (ev->type == SDL_EVENT_KEY_DOWN &&
            (ev->key.key == SDLK_ESCAPE || ev->key.key == SDLK_P)) {
            game_set_paused(gs, false);
            mc->screen = SCREEN_PLAYING;
            return;
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            ModalLayout l = get_pause_layout(win_w, win_h);
            float mx = ev->button.x, my = ev->button.y;
            if (assets_point_in_rect(mx, my, l.btns[0])) {
                game_set_paused(gs, false);
                mc->screen = SCREEN_PLAYING;
                if (audio) ui_audio_play(audio, SFX_CLICK);
            } else if (assets_point_in_rect(mx, my, l.btns[1])) {
                game_reset(gs);
                ui_board_init(bv);
                mc->screen = SCREEN_PLAYING;
                if (audio) ui_audio_play(audio, SFX_RESET);
            } else if (assets_point_in_rect(mx, my, l.btns[2])) {
                assets_next_theme(assets);
                if (audio) ui_audio_play(audio, SFX_CLICK);
            } else if (assets_point_in_rect(mx, my, l.btns[3])) {
                if (audio) ui_audio_toggle_mute(audio);
            } else if (assets_point_in_rect(mx, my, l.btns[4])) {
                if (gs->is_test_play) {
                    gs->status = GAME_STATUS_EDITOR;
                    mc->screen = SCREEN_EDITOR;
                } else {
                    game_save_progress(gs);
                    ui_menus_refresh_levels(mc, gs->profile_id);
                    gs->status = GAME_STATUS_MENU;
                    mc->screen = SCREEN_MAIN_MENU;
                }
                if (audio) ui_audio_play(audio, SFX_TARGET);
            } else if (assets_point_in_rect(mx, my, l.btns[5])) {
                ui_menus_refresh_levels(mc, gs->profile_id);
                gs->status = GAME_STATUS_MENU;
                mc->screen = SCREEN_MAIN_MENU;
                if (audio) ui_audio_play(audio, SFX_CLICK);
            }
        }
        return;
    }

    if (mc->screen == SCREEN_VICTORY) {
        if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_ESCAPE) {
            mc->screen = gs->is_test_play ? SCREEN_EDITOR : SCREEN_MAIN_MENU;
            gs->status = gs->is_test_play ? GAME_STATUS_EDITOR : GAME_STATUS_MENU;
            return;
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            ModalLayout l = get_victory_layout(win_w, win_h);
            float mx = ev->button.x, my = ev->button.y;

            if (assets_point_in_rect(mx, my, l.btns[0]) && gs->steps > 0) {
                char *moves = game_get_moves_string(gs);
                if (moves && moves[0] != '\0') {
                    char title[160];
                    snprintf(title, sizeof(title), "REPLAY: %s (Your Run)", gs->level_name);
                    ui_solver_cancel(&mc->solver);
                    mc->optimal_pending = false;
                    start_replay_screen(mc, gs, bv, gs->level_path, moves, title, SCREEN_MAIN_MENU);
                }
                free(moves);
                return;
            }

            if (assets_point_in_rect(mx, my, l.btns[1]) && !mc->optimal_pending) {
                if (gs->optimal_solution && gs->optimal_solution[0] != '\0') {
                    watch_optimal(mc, gs, bv);
                } else if (gs->initial_grid) {
                    ui_solver_cancel(&mc->solver);
                    if (ui_solver_start(&mc->solver, SOLVER_JOB_OPTIMAL, gs->initial_grid,
                                        GAME_BFS_MAX_STATES, gs->state_version)) {
                        mc->optimal_pending = true;
                        ui_menus_show_toast(mc, "Computing optimal solution...");
                    }
                }
                return;
            }

            if (assets_point_in_rect(mx, my, l.btns[2])) {
                if (gs->is_test_play) {
                    gs->status = GAME_STATUS_EDITOR;
                    mc->screen = SCREEN_EDITOR;
                } else {
                    for (int i = 0; i + 1 < mc->level_count; i++) {
                        if (mc->levels[i].level_id == gs->level_id) {
                            start_level_index(mc, gs, bv, audio, i + 1);
                            return;
                        }
                    }
                }
                return;
            }

            if (assets_point_in_rect(mx, my, l.btns[3])) {
                ui_menus_refresh_levels(mc, gs->profile_id);
                gs->status = GAME_STATUS_MENU;
                mc->screen = SCREEN_MAIN_MENU;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
        }
        return;
    }

    if (mc->screen == SCREEN_REPLAY) {
        if (ev->type == SDL_EVENT_KEY_DOWN) {
            switch (ev->key.key) {
            case SDLK_SPACE:
                mc->replay_playing = !mc->replay_playing;
                mc->last_replay_step_ms = SDL_GetTicks();
                break;
            case SDLK_RIGHT:
            case SDLK_PERIOD:
                mc->replay_playing = false;
                if (game_step_replay(gs) && bv && gs->last_move.active) {
                    ui_board_trigger_anim(bv, &gs->last_move);
                }
                break;
            case SDLK_R:
                mc->replay_playing = false;
                game_reset_replay(gs);
                ui_board_init(bv);
                break;
            case SDLK_S:
                mc->replay_speed = (mc->replay_speed == 1) ? 2 : ((mc->replay_speed == 2) ? 4 : 1);
                break;
            case SDLK_ESCAPE:
                mc->replay_playing = false;
                gs->status = GAME_STATUS_MENU;
                mc->screen = mc->replay_return_screen;
                break;
            default:
                break;
            }
            return;
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            ReplayLayout l = get_replay_layout(win_w, win_h);
            float mx = ev->button.x, my = ev->button.y;
            if (assets_point_in_rect(mx, my, l.btn_play_pause)) {
                if (gs->replay_index >= gs->replay_total) {
                    game_reset_replay(gs);
                    ui_board_init(bv);
                }
                mc->replay_playing = !mc->replay_playing;
                mc->last_replay_step_ms = SDL_GetTicks();
            } else if (assets_point_in_rect(mx, my, l.btn_step)) {
                mc->replay_playing = false;
                if (game_step_replay(gs) && bv && gs->last_move.active) {
                    ui_board_trigger_anim(bv, &gs->last_move);
                    if (audio) ui_audio_play(audio, gs->last_move.pushed_box ? SFX_PUSH : SFX_STEP);
                }
            } else if (assets_point_in_rect(mx, my, l.btn_restart)) {
                mc->replay_playing = false;
                game_reset_replay(gs);
                ui_board_init(bv);
                if (audio) ui_audio_play(audio, SFX_RESET);
            } else if (assets_point_in_rect(mx, my, l.btn_speed)) {
                mc->replay_speed = (mc->replay_speed == 1) ? 2 : ((mc->replay_speed == 2) ? 4 : 1);
                if (audio) ui_audio_play(audio, SFX_CLICK);
            } else if (assets_point_in_rect(mx, my, l.btn_back)) {
                mc->replay_playing = false;
                gs->status = GAME_STATUS_MENU;
                mc->screen = mc->replay_return_screen;
                if (audio) ui_audio_play(audio, SFX_CLICK);
            }
        }
        return;
    }

    if (mc->screen == SCREEN_TOP_SCORES) {
        if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_ESCAPE) {
            mc->screen = SCREEN_MAIN_MENU;
            return;
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            ScoresLayout l = get_scores_layout(mc, win_w, win_h);
            float mx = ev->button.x, my = ev->button.y;
            if (mc->scores_level_idx > 0 && assets_point_in_rect(mx, my, l.btn_prev_lvl)) {
                ui_menus_load_top_scores(mc, mc->scores_level_idx - 1);
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (mc->scores_level_idx + 1 < mc->level_count && assets_point_in_rect(mx, my, l.btn_next_lvl)) {
                ui_menus_load_top_scores(mc, mc->scores_level_idx + 1);
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            if (assets_point_in_rect(mx, my, l.btn_back)) {
                mc->screen = SCREEN_MAIN_MENU;
                if (audio) ui_audio_play(audio, SFX_CLICK);
                return;
            }
            for (int i = 0; i < mc->top_score_count; i++) {
                const ScoreEntry *e = &mc->top_scores[i];
                if (e->replay_moves && e->replay_moves[0] != '\0' &&
                    assets_point_in_rect(mx, my, l.watch_btns[i])) {
                    const LevelInfo *lvl = &mc->levels[mc->scores_level_idx];
                    char title[160];
                    snprintf(title, sizeof(title), "REPLAY: %.56s - %.40s %.40s",
                             lvl->name, e->prenom, e->nom);
                    start_replay_screen(mc, gs, bv, lvl->path, e->replay_moves, title, SCREEN_TOP_SCORES);
                    return;
                }
            }
        }
        return;
    }

    if (mc->screen == SCREEN_CONTROLS) {
        if (ev->type == SDL_EVENT_KEY_DOWN &&
            (ev->key.key == SDLK_ESCAPE || ev->key.key == SDLK_RETURN)) {
            mc->screen = SCREEN_MAIN_MENU;
            return;
        }
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev->button.button == SDL_BUTTON_LEFT) {
            SDL_FRect card = {win_w * 0.5f - 320.0f, win_h * 0.5f - 220.0f, 640.0f, 440.0f};
            SDL_FRect back_btn = {card.x + card.w * 0.5f - 100.0f, card.y + card.h - 56.0f, 200.0f, 38.0f};
            if (assets_point_in_rect(ev->button.x, ev->button.y, back_btn)) {
                mc->screen = SCREEN_MAIN_MENU;
                if (audio) ui_audio_play(audio, SFX_CLICK);
            }
        }
    }
}
