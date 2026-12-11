#ifndef SOKOBAN_UI_MENUS_H
#define SOKOBAN_UI_MENUS_H

#include <stdbool.h>
#include <SDL3/SDL.h>
#include "core/game.h"
#include "storage/storage.h"
#include "ui/assets.h"
#include "ui/ui_audio.h"
#include "ui/ui_board.h"
#include "ui/ui_editor.h"
#include "ui/ui_solver.h"

#define UI_MAX_LEVELS 64
#define UI_MAX_SCORES 12

typedef enum {
    SCREEN_LOGIN = 0,
    SCREEN_MAIN_MENU,
    SCREEN_PLAYING,
    SCREEN_PAUSED,
    SCREEN_VICTORY,
    SCREEN_TOP_SCORES,
    SCREEN_REPLAY,
    SCREEN_CONTROLS,
    SCREEN_EDITOR,
    SCREEN_PROFILE,
    SCREEN_CHARACTERS
} UIScreen;

typedef struct {
    UIScreen screen;
    UIScreen replay_return_screen;

    /* Profile login form */
    char input_nom[48];
    char input_prenom[48];
    int active_login_field; /* 0 = nom, 1 = prenom */
    char login_error[128];

    /* Level catalog & completion cache */
    LevelInfo levels[UI_MAX_LEVELS];
    int level_count;
    int level_page;
    bool has_saved_game;
    int saved_level_id;

    /* Top scores view */
    int scores_level_idx;
    ScoreEntry top_scores[UI_MAX_SCORES];
    int top_score_count;

    /* Replay player controls */
    bool replay_playing;
    int replay_speed; /* 1, 2, or 4 */
    Uint64 last_replay_step_ms;
    char replay_title[160];

    /* Toast feedback */
    char toast_msg[160];
    Uint64 toast_until_ms;

    /* Sub-controller for editor */
    EditorContext editor;

    /* Background BFS (hints & optimal solution) */
    SolverJob solver;
    bool optimal_pending;

    /* Profile screen (view / edit name / delete) */
    Profile profile_view;
    int profile_completed;
    bool profile_editing;
    bool profile_confirm_delete;
    char edit_nom[48];
    char edit_prenom[48];
    int edit_field; /* 0 = nom, 1 = prenom */
    char profile_msg[128];
    bool profile_msg_is_error;

    /* Character selection */
    UIScreen characters_return_screen;
} MenuContext;

void ui_menus_init(MenuContext *mc);
void ui_menus_free(MenuContext *mc);
void ui_menus_refresh_levels(MenuContext *mc, int profile_id);
void ui_menus_load_top_scores(MenuContext *mc, int level_idx);
void ui_menus_show_toast(MenuContext *mc, const char *msg);

void ui_menus_update(MenuContext *mc, GameState *gs, BoardViewState *bv, AudioContext *audio);

void ui_menus_render(SDL_Renderer *r, const AssetsContext *assets,
                     MenuContext *mc, GameState *gs, BoardViewState *bv,
                     const AudioContext *audio,
                     float win_w, float win_h, float mx, float my);

void ui_menus_handle_event(MenuContext *mc, AssetsContext *assets,
                           GameState *gs, BoardViewState *bv,
                           AudioContext *audio, SDL_Window *window,
                           const SDL_Event *ev, float win_w, float win_h,
                           bool *out_quit);

#endif /* SOKOBAN_UI_MENUS_H */
