#ifndef SOKOBAN_UI_EDITOR_H
#define SOKOBAN_UI_EDITOR_H

#include <stdbool.h>
#include <SDL3/SDL.h>
#include "core/grid.h"
#include "core/rules.h"
#include "core/game.h"
#include "ui/assets.h"
#include "ui/ui_audio.h"

typedef struct {
    Grid *grid;
    int rows;
    int cols;
    Cases active_brush;
    bool painting;
    bool erasing;
    char level_name[64];
    bool editing_name;
    ValidationResult last_validation;
    char status_msg[160];
    bool status_is_error;
} EditorContext;

void ui_editor_init(EditorContext *ed);
void ui_editor_free(EditorContext *ed);

void ui_editor_render(SDL_Renderer *r, const AssetsContext *assets,
                      EditorContext *ed, float win_w, float win_h, float mx, float my);

void ui_editor_handle_event(EditorContext *ed, GameState *gs, AudioContext *audio,
                            SDL_Window *window, const SDL_Event *ev,
                            float win_w, float win_h,
                            bool *out_back_to_menu, bool *out_start_test_play,
                            bool *out_level_saved);

#endif /* SOKOBAN_UI_EDITOR_H */
