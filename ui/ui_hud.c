#include "ui/ui_hud.h"

#include <stdio.h>

typedef struct {
    HudAction action;
    SDL_FRect rect;
    const char *label;
    bool disabled;
} HudButton;

static int compute_bottom_buttons(const GameState *gs, const AudioContext *audio,
                                  float win_w, float win_h, HudButton *out_btns) {
    float btn_h = 34.0f;
    float y = win_h - UI_HUD_BOTTOM_HEIGHT + (UI_HUD_BOTTOM_HEIGHT - btn_h) * 0.5f;
    float gap = 10.0f;
    float btn_w = (win_w < 840.0f) ? 88.0f : 110.0f;

    bool is_test = gs && gs->is_test_play;
    int n = 0;

    if (is_test) {
        float total_w = 5.0f * btn_w + 4.0f * gap;
        float x = (win_w - total_w) * 0.5f;
        out_btns[n++] = (HudButton){HUD_ACTION_UNDO,        {x, y, btn_w, btn_h}, "Undo [U]",   !gs || gs->undo_remaining <= 0 || stack_is_empty(&gs->undo_stack)}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_REDO,        {x, y, btn_w, btn_h}, "Redo [Y]",   !gs || stack_is_empty(&gs->redo_stack)}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_RESET,       {x, y, btn_w, btn_h}, "Reset [R]",  false}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_HINT,        {x, y, btn_w, btn_h}, "Hint [H]",   !gs || gs->hint_remaining <= 0}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_BACK_EDITOR, {x, y, btn_w + 26.0f, btn_h}, "Back Editor", false};
    } else {
        float total_w = 7.0f * btn_w + 6.0f * gap;
        float x = (win_w - total_w) * 0.5f;
        if (x < 12.0f) {
            btn_w = (win_w - 24.0f - 6.0f * gap) / 7.0f;
            x = 12.0f;
        }
        out_btns[n++] = (HudButton){HUD_ACTION_UNDO,  {x, y, btn_w, btn_h}, "Undo [U]",  !gs || gs->undo_remaining <= 0 || stack_is_empty(&gs->undo_stack)}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_REDO,  {x, y, btn_w, btn_h}, "Redo [Y]",  !gs || stack_is_empty(&gs->redo_stack)}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_RESET, {x, y, btn_w, btn_h}, "Reset [R]", false}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_HINT,  {x, y, btn_w, btn_h}, "Hint [H]",  !gs || gs->hint_remaining <= 0}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_SAVE,  {x, y, btn_w, btn_h}, "Save",      false}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_MUTE,  {x, y, btn_w, btn_h}, (audio && audio->muted) ? "Sound Off" : "Sound On", false}; x += btn_w + gap;
        out_btns[n++] = (HudButton){HUD_ACTION_PAUSE, {x, y, btn_w, btn_h}, "Menu [Esc]", false};
    }
    return n;
}

SDL_FRect ui_hud_board_viewport(float win_w, float win_h) {
    float top = UI_HUD_TOP_HEIGHT;
    float bottom = UI_HUD_BOTTOM_HEIGHT;
    return (SDL_FRect){
        12.0f,
        top + 8.0f,
        win_w - 24.0f,
        win_h - top - bottom - 16.0f
    };
}

void ui_hud_render(SDL_Renderer *r, const AssetsContext *assets,
                   const GameState *gs, const AudioContext *audio,
                   float win_w, float win_h, float mx, float my) {
    if (!r || !assets || !gs) {
        return;
    }
    const ThemePalette *p = assets_palette(assets);

    /* Top HUD bar */
    SDL_FRect top_bar = {0.0f, 0.0f, win_w, UI_HUD_TOP_HEIGHT};
    assets_draw_panel(r, top_bar, p->hud_bg, p->panel_border);

    char player_label[140];
    if (gs->profile_prenom[0] != '\0' || gs->profile_nom[0] != '\0') {
        snprintf(player_label, sizeof(player_label), "%s %s", gs->profile_prenom, gs->profile_nom);
    } else {
        snprintf(player_label, sizeof(player_label), "Guest");
    }

    assets_draw_text(r, gs->level_name, 18.0f, 12.0f, 2.5f, p->accent);
    assets_draw_text(r, player_label, 18.0f, 40.0f, 1.8f, p->text_muted);

    /* Stat pills on right / center */
    int mins = gs->elapsed_seconds / 60;
    int secs = gs->elapsed_seconds % 60;
    char stats_str[160];
    snprintf(stats_str, sizeof(stats_str),
             "STEPS:%d   PUSHES:%d   TIME:%02d:%02d",
             gs->steps, gs->pushes, mins, secs);
    float stats_w = assets_measure_text_width(stats_str, 2.0f);
    assets_draw_text(r, stats_str, win_w - stats_w - 20.0f, 14.0f, 2.0f, p->text_primary);

    char quotas_str[128];
    int on_targets = gs->grid ? grid_count_boxes_on_targets(gs->grid) : 0;
    int total_targets = gs->grid ? grid_count_targets(gs->grid) : 0;
    snprintf(quotas_str, sizeof(quotas_str),
             "BOXES:%d/%d   UNDO:%d   HINTS:%d",
             on_targets, total_targets, gs->undo_remaining, gs->hint_remaining);
    float q_w = assets_measure_text_width(quotas_str, 1.8f);
    assets_draw_text(r, quotas_str, win_w - q_w - 20.0f, 40.0f, 1.8f, p->text_muted);

    /* Deadlock Warning Banner */
    if (gs->status == GAME_STATUS_DEADLOCK) {
        SDL_FRect banner = {win_w * 0.5f - 280.0f, UI_HUD_TOP_HEIGHT + 8.0f, 560.0f, 36.0f};
        if (banner.x < 12.0f) {
            banner.x = 12.0f;
            banner.w = win_w - 24.0f;
        }
        assets_draw_panel(r, banner, (SDL_Color){95, 22, 28, 235}, p->danger);
        assets_draw_text_centered(r,
                                  "DEADLOCK DETECTED! Press [U] Undo or [R] Reset",
                                  banner, 1.8f, p->text_primary);
    }

    /* Bottom Control Bar */
    SDL_FRect bot_bar = {0.0f, win_h - UI_HUD_BOTTOM_HEIGHT, win_w, UI_HUD_BOTTOM_HEIGHT};
    assets_draw_panel(r, bot_bar, p->hud_bg, p->panel_border);

    HudButton btns[8];
    int count = compute_bottom_buttons(gs, audio, win_w, win_h, btns);
    for (int i = 0; i < count; i++) {
        bool hi = (btns[i].action == HUD_ACTION_UNDO && gs->status == GAME_STATUS_DEADLOCK) ||
                  (btns[i].action == HUD_ACTION_RESET && gs->status == GAME_STATUS_DEADLOCK);
        assets_draw_button(r, assets, btns[i].rect, btns[i].label, 1.6f,
                           mx, my, hi, btns[i].disabled);
    }
}

HudAction ui_hud_handle_click(const GameState *gs, float win_w, float win_h, float mx, float my) {
    HudButton btns[8];
    int count = compute_bottom_buttons(gs, NULL, win_w, win_h, btns);
    for (int i = 0; i < count; i++) {
        if (!btns[i].disabled && assets_point_in_rect(mx, my, btns[i].rect)) {
            return btns[i].action;
        }
    }
    return HUD_ACTION_NONE;
}
