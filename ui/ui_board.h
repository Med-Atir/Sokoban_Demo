#ifndef SOKOBAN_UI_BOARD_H
#define SOKOBAN_UI_BOARD_H

#include <stdbool.h>
#include <SDL3/SDL.h>
#include "core/game.h"
#include "ui/assets.h"
#include "ui/ui_audio.h"

#define UI_BOARD_ANIM_MS 110.0f

typedef struct {
    bool anim_active;
    Uint64 anim_start_ms;
    float anim_duration_ms;
    Position player_from;
    Position player_to;
    bool pushed_box;
    Position box_from;
    Position box_to;

    /* Visual start points (in tile units). When a new move arrives before the
       previous slide ended, the slide continues from where the sprite is drawn
       instead of snapping back to the tile. */
    float pstart_row, pstart_col;
    float bstart_row, bstart_col;

    SDL_FRect last_board_rect;
    float last_tile_size;
} BoardViewState;

/**
 * Initialize board animation & layout state.
 */
void ui_board_init(BoardViewState *bv);

/**
 * Start a smooth sub-tile interpolation animation from a MoveAnimInfo.
 */
void ui_board_trigger_anim(BoardViewState *bv, const MoveAnimInfo *info);

/**
 * Render the active GameState grid centered and scaled inside `viewport`,
 * with smooth movement interpolation, directional player eyes/visor,
 * hint arrow indicator, and deadlock/victory visual accents.
 */
void ui_board_render(SDL_Renderer *r, const AssetsContext *assets,
                     BoardViewState *bv, const GameState *gs, SDL_FRect viewport);

/**
 * Render an arbitrary Grid (used by the Level Editor) inside `viewport`,
 * optionally highlighting a hovered cell.
 */
void ui_board_render_grid_preview(SDL_Renderer *r, const AssetsContext *assets,
                                  const Grid *grid, Directions player_dir,
                                  SDL_FRect viewport, int hover_row, int hover_col,
                                  SDL_FRect *out_board_rect, float *out_tile_size);

/**
 * Map screen coordinates (mx, my) to grid cell (out_row, out_col) inside `viewport`.
 */
bool ui_board_screen_to_cell(const Grid *grid, SDL_FRect viewport,
                             float mx, float my, int *out_row, int *out_col);

/**
 * Process in-game keyboard shortcuts.
 * Movement: arrow keys, or the W/A/S/D key *positions* (so it is WASD on
 * QWERTY and ZQSD on AZERTY). Undo: U, Backspace or Ctrl+Z. Redo: Y or Ctrl+Y.
 * R Reset, H Hint, M Mute, Esc/P Pause.
 * Hints are not computed here: `out_want_hint` is set so the caller can run
 * the solver in the background.
 * Returns true if the input triggered an engine action.
 */
bool ui_board_handle_key(GameState *gs, BoardViewState *bv, AudioContext *audio,
                         const SDL_KeyboardEvent *key, bool *out_open_pause,
                         bool *out_want_hint);

#endif /* SOKOBAN_UI_BOARD_H */
