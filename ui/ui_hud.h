#ifndef SOKOBAN_UI_HUD_H
#define SOKOBAN_UI_HUD_H

#include <SDL3/SDL.h>
#include "core/game.h"
#include "ui/assets.h"
#include "ui/ui_audio.h"

#define UI_HUD_TOP_HEIGHT 68.0f
#define UI_HUD_BOTTOM_HEIGHT 54.0f

typedef enum {
    HUD_ACTION_NONE = 0,
    HUD_ACTION_UNDO,
    HUD_ACTION_REDO,
    HUD_ACTION_RESET,
    HUD_ACTION_HINT,
    HUD_ACTION_SAVE,
    HUD_ACTION_PAUSE,
    HUD_ACTION_MUTE,
    HUD_ACTION_BACK_EDITOR
} HudAction;

/**
 * Compute the board viewport rectangle excluding the HUD bars.
 */
SDL_FRect ui_hud_board_viewport(float win_w, float win_h);

/**
 * Render the top status bar (player, level, steps, pushes, timer, quotas),
 * deadlock warning banner when gs->status == GAME_STATUS_DEADLOCK,
 * and bottom clickable control bar.
 */
void ui_hud_render(SDL_Renderer *r, const AssetsContext *assets,
                   const GameState *gs, const AudioContext *audio,
                   float win_w, float win_h, float mx, float my);

/**
 * Handle mouse clicks on HUD action buttons.
 */
HudAction ui_hud_handle_click(const GameState *gs, float win_w, float win_h, float mx, float my);

#endif /* SOKOBAN_UI_HUD_H */
