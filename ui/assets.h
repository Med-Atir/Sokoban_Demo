#ifndef SOKOBAN_UI_ASSETS_H
#define SOKOBAN_UI_ASSETS_H

#include <stdbool.h>
#include <SDL3/SDL.h>

typedef enum {
    THEME_CLASSIC_WAREHOUSE = 0,
    THEME_NEON_CYBER,
    THEME_WARM_TIMBER,
    THEME_COUNT
} ThemeId;

typedef struct {
    SDL_Color bg_window;
    SDL_Color bg_board;
    SDL_Color floor_even;
    SDL_Color floor_odd;
    SDL_Color wall_base;
    SDL_Color wall_highlight;
    SDL_Color wall_shadow;
    SDL_Color target_ring;
    SDL_Color target_glow;
    SDL_Color box_fill;
    SDL_Color box_border;
    SDL_Color box_on_target_fill;
    SDL_Color box_on_target_border;
    SDL_Color player_body;
    SDL_Color player_visor;
    SDL_Color hud_bg;
    SDL_Color panel_bg;
    SDL_Color panel_border;
    SDL_Color button_bg;
    SDL_Color button_hover;
    SDL_Color button_active;
    SDL_Color accent;
    SDL_Color text_primary;
    SDL_Color text_muted;
    SDL_Color danger;
    SDL_Color success;
    SDL_Color warning;
} ThemePalette;

typedef struct {
    SDL_Renderer *renderer;
    ThemeId active_theme;
    ThemePalette palette;
    SDL_Texture *tex_wall;
    SDL_Texture *tex_floor_a;
    SDL_Texture *tex_floor_b;
    SDL_Texture *tex_target;
    SDL_Texture *tex_box;
    SDL_Texture *tex_box_on_target;
    int character_id; /* active playable character (see ui/characters.h) */
} AssetsContext;

/**
 * Initialize graphical assets and build initial procedural tile textures.
 */
bool assets_init(AssetsContext *assets, SDL_Renderer *renderer);

/**
 * Destroy all textures managed by AssetsContext.
 */
void assets_free(AssetsContext *assets);

/**
 * Switch visual theme and regenerate procedural tile textures.
 */
void assets_set_theme(AssetsContext *assets, ThemeId theme);

/**
 * Cycle to the next theme.
 */
void assets_next_theme(AssetsContext *assets);

/**
 * Query active theme ID and human-readable name.
 */
ThemeId assets_get_theme(const AssetsContext *assets);
const char *assets_theme_name(ThemeId theme);
const ThemePalette *assets_palette(const AssetsContext *assets);

/**
 * Select the playable character drawn on the board (0 = default).
 */
void assets_set_character(AssetsContext *assets, int character_id);

/**
 * Crisp built-in 5x7 bitmap vector glyph text renderer (zero external fonts).
 */
void assets_draw_text(SDL_Renderer *r, const char *text, float x, float y, float scale, SDL_Color color);
void assets_draw_text_centered(SDL_Renderer *r, const char *text, SDL_FRect rect, float scale, SDL_Color color);
float assets_measure_text_width(const char *text, float scale);
float assets_text_height(float scale);

/**
 * Draw a framed UI panel or button with hover/active feedback.
 */
void assets_draw_panel(SDL_Renderer *r, SDL_FRect rect, SDL_Color bg, SDL_Color border);
bool assets_draw_button(SDL_Renderer *r, const AssetsContext *assets, SDL_FRect rect,
                        const char *label, float text_scale,
                        float mouse_x, float mouse_y, bool highlighted, bool disabled);
bool assets_point_in_rect(float px, float py, SDL_FRect rect);

#endif /* SOKOBAN_UI_ASSETS_H */
