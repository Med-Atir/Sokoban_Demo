#include "ui/assets.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Compact 5x7 bitmap font covering ASCII 32..126 (5 bits per row, MSB = leftmost pixel) */
static const Uint8 FONT_5X7[95][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 32 ' ' */
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* 33 '!' */
    {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00}, /* 34 '"' */
    {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00}, /* 35 '#' */
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, /* 36 '$' */
    {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, /* 37 '%' */
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, /* 38 '&' */
    {0x04,0x04,0x08,0x00,0x00,0x00,0x00}, /* 39 ''' */
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* 40 '(' */
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* 41 ')' */
    {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, /* 42 '*' */
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* 43 '+' */
    {0x00,0x00,0x00,0x00,0x04,0x04,0x08}, /* 44 ',' */
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, /* 45 '-' */
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, /* 46 '.' */
    {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, /* 47 '/' */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* 48 '0' */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* 49 '1' */
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /* 50 '2' */
    {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}, /* 51 '3' */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* 52 '4' */
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* 53 '5' */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* 54 '6' */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* 55 '7' */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* 56 '8' */
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* 57 '9' */
    {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}, /* 58 ':' */
    {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, /* 59 ';' */
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, /* 60 '<' */
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, /* 61 '=' */
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, /* 62 '>' */
    {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, /* 63 '?' */
    {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E}, /* 64 '@' */
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 65 'A' */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* 66 'B' */
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* 67 'C' */
    {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}, /* 68 'D' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* 69 'E' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* 70 'F' */
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* 71 'G' */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 72 'H' */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 73 'I' */
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, /* 74 'J' */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* 75 'K' */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* 76 'L' */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* 77 'M' */
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, /* 78 'N' */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 79 'O' */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* 80 'P' */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* 81 'Q' */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* 82 'R' */
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /* 83 'S' */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* 84 'T' */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 85 'U' */
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /* 86 'V' */
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /* 87 'W' */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* 88 'X' */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, /* 89 'Y' */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* 90 'Z' */
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, /* 91 '[' */
    {0x10,0x10,0x08,0x04,0x02,0x01,0x01}, /* 92 '\' */
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, /* 93 ']' */
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, /* 94 '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}, /* 95 '_' */
    {0x08,0x04,0x02,0x00,0x00,0x00,0x00}, /* 96 '`' */
    {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}, /* 97 'a' */
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E}, /* 98 'b' */
    {0x00,0x00,0x0E,0x11,0x10,0x11,0x0E}, /* 99 'c' */
    {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F}, /* 100 'd' */
    {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}, /* 101 'e' */
    {0x06,0x08,0x1C,0x08,0x08,0x08,0x08}, /* 102 'f' */
    {0x00,0x00,0x0F,0x11,0x0F,0x01,0x0E}, /* 103 'g' */
    {0x10,0x10,0x1E,0x11,0x11,0x11,0x11}, /* 104 'h' */
    {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}, /* 105 'i' */
    {0x02,0x00,0x06,0x02,0x02,0x12,0x0C}, /* 106 'j' */
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, /* 107 'k' */
    {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 108 'l' */
    {0x00,0x00,0x1A,0x15,0x15,0x15,0x11}, /* 109 'm' */
    {0x00,0x00,0x1E,0x11,0x11,0x11,0x11}, /* 110 'n' */
    {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}, /* 111 'o' */
    {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10}, /* 112 'p' */
    {0x00,0x00,0x0F,0x11,0x0F,0x01,0x01}, /* 113 'q' */
    {0x00,0x00,0x16,0x19,0x10,0x10,0x10}, /* 114 'r' */
    {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E}, /* 115 's' */
    {0x08,0x08,0x1C,0x08,0x08,0x09,0x06}, /* 116 't' */
    {0x00,0x00,0x11,0x11,0x11,0x11,0x0F}, /* 117 'u' */
    {0x00,0x00,0x11,0x11,0x11,0x0A,0x04}, /* 118 'v' */
    {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}, /* 119 'w' */
    {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}, /* 120 'x' */
    {0x00,0x00,0x11,0x11,0x0F,0x01,0x0E}, /* 121 'y' */
    {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}, /* 122 'z' */
    {0x02,0x04,0x04,0x08,0x04,0x04,0x02}, /* 123 '{' */
    {0x04,0x04,0x04,0x04,0x04,0x04,0x04}, /* 124 '|' */
    {0x08,0x04,0x04,0x02,0x04,0x04,0x08}, /* 125 '}' */
    {0x00,0x00,0x08,0x15,0x02,0x00,0x00}  /* 126 '~' */
};

static ThemePalette get_theme_palette(ThemeId id) {
    switch (id) {
    case THEME_NEON_CYBER:
        return (ThemePalette){
            .bg_window            = {12, 14, 26, 255},
            .bg_board             = {16, 19, 36, 255},
            .floor_even           = {22, 26, 48, 255},
            .floor_odd            = {19, 23, 42, 255},
            .wall_base            = {44, 50, 92, 255},
            .wall_highlight       = {96, 112, 245, 255},
            .wall_shadow          = {22, 25, 52, 255},
            .target_ring          = {255, 59, 154, 255},
            .target_glow          = {130, 32, 92, 160},
            .box_fill             = {0, 185, 235, 255},
            .box_border           = {125, 240, 255, 255},
            .box_on_target_fill   = {42, 235, 110, 255},
            .box_on_target_border = {190, 255, 210, 255},
            .player_body          = {250, 200, 45, 255},
            .player_visor         = {255, 255, 255, 255},
            .hud_bg               = {18, 21, 38, 255},
            .panel_bg             = {24, 28, 52, 245},
            .panel_border         = {78, 92, 185, 255},
            .button_bg            = {34, 40, 74, 255},
            .button_hover         = {52, 62, 114, 255},
            .button_active        = {0, 175, 225, 255},
            .accent               = {0, 212, 255, 255},
            .text_primary         = {238, 242, 255, 255},
            .text_muted           = {145, 158, 205, 255},
            .danger               = {255, 76, 106, 255},
            .success              = {56, 238, 130, 255},
            .warning              = {255, 198, 70, 255}
        };

    case THEME_WARM_TIMBER:
        return (ThemePalette){
            .bg_window            = {34, 26, 21, 255},
            .bg_board             = {48, 37, 29, 255},
            .floor_even           = {76, 60, 46, 255},
            .floor_odd            = {69, 54, 41, 255},
            .wall_base            = {128, 92, 68, 255},
            .wall_highlight       = {166, 126, 95, 255},
            .wall_shadow          = {80, 54, 38, 255},
            .target_ring          = {244, 162, 97, 255},
            .target_glow          = {165, 95, 45, 160},
            .box_fill             = {212, 155, 84, 255},
            .box_border           = {138, 86, 36, 255},
            .box_on_target_fill   = {82, 183, 136, 255},
            .box_on_target_border = {45, 116, 82, 255},
            .player_body          = {231, 111, 81, 255},
            .player_visor         = {255, 243, 224, 255},
            .hud_bg               = {42, 32, 26, 255},
            .panel_bg             = {54, 42, 34, 245},
            .panel_border         = {156, 114, 82, 255},
            .button_bg            = {74, 57, 45, 255},
            .button_hover         = {98, 76, 60, 255},
            .button_active        = {212, 155, 84, 255},
            .accent               = {244, 162, 97, 255},
            .text_primary         = {250, 242, 232, 255},
            .text_muted           = {195, 174, 154, 255},
            .danger               = {230, 82, 72, 255},
            .success              = {96, 200, 146, 255},
            .warning              = {245, 188, 72, 255}
        };

    case THEME_CLASSIC_WAREHOUSE:
    default:
        return (ThemePalette){
            .bg_window            = {24, 31, 42, 255},
            .bg_board             = {32, 41, 55, 255},
            .floor_even           = {52, 62, 78, 255},
            .floor_odd            = {46, 56, 71, 255},
            .wall_base            = {102, 115, 136, 255},
            .wall_highlight       = {142, 156, 178, 255},
            .wall_shadow          = {60, 69, 86, 255},
            .target_ring          = {245, 176, 65, 255},
            .target_glow          = {160, 108, 30, 160},
            .box_fill             = {202, 130, 58, 255},
            .box_border           = {124, 72, 24, 255},
            .box_on_target_fill   = {46, 204, 113, 255},
            .box_on_target_border = {26, 128, 68, 255},
            .player_body          = {52, 152, 219, 255},
            .player_visor         = {236, 248, 255, 255},
            .hud_bg               = {29, 37, 50, 255},
            .panel_bg             = {36, 46, 62, 245},
            .panel_border         = {84, 104, 134, 255},
            .button_bg            = {50, 64, 86, 255},
            .button_hover         = {68, 86, 116, 255},
            .button_active        = {52, 152, 219, 255},
            .accent               = {72, 178, 245, 255},
            .text_primary         = {240, 245, 252, 255},
            .text_muted           = {156, 172, 196, 255},
            .danger               = {235, 87, 87, 255},
            .success              = {46, 204, 113, 255},
            .warning              = {245, 176, 65, 255}
        };
    }
}

static void set_color(SDL_Renderer *r, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
}

static SDL_Texture *create_tile_texture(SDL_Renderer *r, int size) {
    SDL_Texture *tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888,
                                         SDL_TEXTUREACCESS_TARGET, size, size);
    if (tex) {
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    }
    return tex;
}

static void destroy_textures(AssetsContext *assets) {
    if (assets->tex_wall) SDL_DestroyTexture(assets->tex_wall);
    if (assets->tex_floor_a) SDL_DestroyTexture(assets->tex_floor_a);
    if (assets->tex_floor_b) SDL_DestroyTexture(assets->tex_floor_b);
    if (assets->tex_target) SDL_DestroyTexture(assets->tex_target);
    if (assets->tex_box) SDL_DestroyTexture(assets->tex_box);
    if (assets->tex_box_on_target) SDL_DestroyTexture(assets->tex_box_on_target);
    assets->tex_wall = NULL;
    assets->tex_floor_a = NULL;
    assets->tex_floor_b = NULL;
    assets->tex_target = NULL;
    assets->tex_box = NULL;
    assets->tex_box_on_target = NULL;
}

static void build_floor_texture(SDL_Renderer *r, SDL_Texture *tex, SDL_Color base, SDL_Color border) {
    SDL_SetRenderTarget(r, tex);
    set_color(r, base);
    SDL_RenderClear(r);

    SDL_FRect rim = {0.0f, 0.0f, 128.0f, 128.0f};
    set_color(r, border);
    SDL_RenderRect(r, &rim);
    SDL_SetRenderTarget(r, NULL);
}

static void build_wall_texture(SDL_Renderer *r, SDL_Texture *tex, const ThemePalette *p) {
    SDL_SetRenderTarget(r, tex);
    set_color(r, p->wall_base);
    SDL_RenderClear(r);

    /* Top & left bevel highlight */
    set_color(r, p->wall_highlight);
    SDL_FRect top_hi = {0, 0, 128, 10};
    SDL_FRect left_hi = {0, 0, 10, 128};
    SDL_RenderFillRect(r, &top_hi);
    SDL_RenderFillRect(r, &left_hi);

    /* Bottom & right bevel shadow */
    set_color(r, p->wall_shadow);
    SDL_FRect bot_sh = {0, 116, 128, 12};
    SDL_FRect right_sh = {116, 0, 12, 128};
    SDL_RenderFillRect(r, &bot_sh);
    SDL_RenderFillRect(r, &right_sh);

    /* Staggered mortar lines */
    SDL_FRect h1 = {10, 42, 106, 4};
    SDL_FRect h2 = {10, 84, 106, 4};
    SDL_FRect v1 = {62, 10, 4, 32};
    SDL_FRect v2 = {32, 46, 4, 38};
    SDL_FRect v3 = {92, 46, 4, 38};
    SDL_FRect v4 = {62, 88, 4, 28};
    SDL_RenderFillRect(r, &h1);
    SDL_RenderFillRect(r, &h2);
    SDL_RenderFillRect(r, &v1);
    SDL_RenderFillRect(r, &v2);
    SDL_RenderFillRect(r, &v3);
    SDL_RenderFillRect(r, &v4);

    SDL_SetRenderTarget(r, NULL);
}

static void build_target_texture(SDL_Renderer *r, SDL_Texture *tex, const ThemePalette *p) {
    SDL_SetRenderTarget(r, tex);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderClear(r);

    /* Soft glow pad */
    set_color(r, p->target_glow);
    SDL_FRect pad = {28, 28, 72, 72};
    SDL_RenderFillRect(r, &pad);

    /* Outer concentric ring */
    set_color(r, p->target_ring);
    for (int i = 0; i < 7; i++) {
        SDL_FRect ring = {(float)(24 + i), (float)(24 + i), (float)(80 - 2 * i), (float)(80 - 2 * i)};
        SDL_RenderRect(r, &ring);
    }

    /* Center beacon dot */
    SDL_FRect dot = {52, 52, 24, 24};
    SDL_RenderFillRect(r, &dot);

    SDL_SetRenderTarget(r, NULL);
}

static void build_crate_texture(SDL_Renderer *r, SDL_Texture *tex,
                                SDL_Color fill, SDL_Color border, bool energized) {
    SDL_SetRenderTarget(r, tex);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderClear(r);

    /* Drop shadow */
    SDL_SetRenderDrawColor(r, 0, 0, 0, 85);
    SDL_FRect shadow = {14, 18, 104, 102};
    SDL_RenderFillRect(r, &shadow);

    /* Crate body */
    set_color(r, border);
    SDL_FRect outer = {10, 10, 108, 108};
    SDL_RenderFillRect(r, &outer);

    set_color(r, fill);
    SDL_FRect inner = {18, 18, 92, 92};
    SDL_RenderFillRect(r, &inner);

    /* Recessed panel */
    SDL_Color recess = {
        (Uint8)(fill.r * 3 / 4),
        (Uint8)(fill.g * 3 / 4),
        (Uint8)(fill.b * 3 / 4),
        255
    };
    set_color(r, recess);
    SDL_FRect mid = {28, 28, 72, 72};
    SDL_RenderFillRect(r, &mid);

    /* Cross-brace beams */
    set_color(r, border);
    for (int t = -4; t <= 4; t++) {
        SDL_RenderLine(r, 28.0f + (float)t, 28.0f, 100.0f + (float)t, 100.0f);
        SDL_RenderLine(r, 100.0f + (float)t, 28.0f, 28.0f + (float)t, 100.0f);
    }

    /* Inner top highlight */
    SDL_SetRenderDrawColor(r, 255, 255, 255, energized ? 110 : 65);
    SDL_FRect hi = {18, 18, 92, 7};
    SDL_RenderFillRect(r, &hi);

    /* Energized center badge when crate is on target */
    if (energized) {
        SDL_SetRenderDrawColor(r, 255, 255, 255, 230);
        SDL_FRect badge = {48, 48, 32, 32};
        SDL_RenderFillRect(r, &badge);
        set_color(r, border);
        SDL_FRect core = {56, 56, 16, 16};
        SDL_RenderFillRect(r, &core);
    }

    SDL_SetRenderTarget(r, NULL);
}

static void rebuild_theme_textures(AssetsContext *assets) {
    if (!assets || !assets->renderer) {
        return;
    }
    destroy_textures(assets);

    const int S = 128;
    assets->tex_wall = create_tile_texture(assets->renderer, S);
    assets->tex_floor_a = create_tile_texture(assets->renderer, S);
    assets->tex_floor_b = create_tile_texture(assets->renderer, S);
    assets->tex_target = create_tile_texture(assets->renderer, S);
    assets->tex_box = create_tile_texture(assets->renderer, S);
    assets->tex_box_on_target = create_tile_texture(assets->renderer, S);

    const ThemePalette *p = &assets->palette;
    SDL_Color floor_line = p->bg_board;

    if (assets->tex_floor_a) build_floor_texture(assets->renderer, assets->tex_floor_a, p->floor_even, floor_line);
    if (assets->tex_floor_b) build_floor_texture(assets->renderer, assets->tex_floor_b, p->floor_odd, floor_line);
    if (assets->tex_wall) build_wall_texture(assets->renderer, assets->tex_wall, p);
    if (assets->tex_target) build_target_texture(assets->renderer, assets->tex_target, p);
    if (assets->tex_box) build_crate_texture(assets->renderer, assets->tex_box, p->box_fill, p->box_border, false);
    if (assets->tex_box_on_target) build_crate_texture(assets->renderer, assets->tex_box_on_target, p->box_on_target_fill, p->box_on_target_border, true);
}

bool assets_init(AssetsContext *assets, SDL_Renderer *renderer) {
    if (!assets || !renderer) {
        return false;
    }
    memset(assets, 0, sizeof(AssetsContext));
    assets->renderer = renderer;
    assets_set_theme(assets, THEME_CLASSIC_WAREHOUSE);
    return true;
}

void assets_free(AssetsContext *assets) {
    if (!assets) {
        return;
    }
    destroy_textures(assets);
    assets->renderer = NULL;
}

void assets_set_theme(AssetsContext *assets, ThemeId theme) {
    if (!assets) {
        return;
    }
    if (theme < 0 || theme >= THEME_COUNT) {
        theme = THEME_CLASSIC_WAREHOUSE;
    }
    assets->active_theme = theme;
    assets->palette = get_theme_palette(theme);
    rebuild_theme_textures(assets);
}

void assets_next_theme(AssetsContext *assets) {
    if (!assets) {
        return;
    }
    ThemeId next = (ThemeId)((assets->active_theme + 1) % THEME_COUNT);
    assets_set_theme(assets, next);
}

void assets_set_character(AssetsContext *assets, int character_id) {
    if (assets) {
        assets->character_id = character_id;
    }
}

ThemeId assets_get_theme(const AssetsContext *assets) {
    return assets ? assets->active_theme : THEME_CLASSIC_WAREHOUSE;
}

const char *assets_theme_name(ThemeId theme) {
    switch (theme) {
    case THEME_CLASSIC_WAREHOUSE: return "Classic Warehouse";
    case THEME_NEON_CYBER:        return "Neon Cyber";
    case THEME_WARM_TIMBER:       return "Warm Timber";
    default:                      return "Classic Warehouse";
    }
}

const ThemePalette *assets_palette(const AssetsContext *assets) {
    return assets ? &assets->palette : NULL;
}

float assets_measure_text_width(const char *text, float scale) {
    if (!text || text[0] == '\0') {
        return 0.0f;
    }
    size_t len = strlen(text);
    return ((float)len * 6.0f - 1.0f) * scale;
}

float assets_text_height(float scale) {
    return 7.0f * scale;
}

void assets_draw_text(SDL_Renderer *r, const char *text, float x, float y, float scale, SDL_Color color) {
    if (!r || !text || text[0] == '\0' || scale <= 0.0f) {
        return;
    }

    SDL_FRect rects[512];
    int n = 0;
    SDL_SetRenderDrawColor(r, color.r, color.g, color.b, color.a);

    float cursor_x = x;
    for (size_t i = 0; text[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)text[i];
        if (ch < 32 || ch > 126) {
            ch = '?';
        }
        const Uint8 *glyph = FONT_5X7[ch - 32];
        for (int row = 0; row < 7; row++) {
            Uint8 bits = glyph[row];
            for (int col = 0; col < 5; col++) {
                if (bits & (1u << (4 - col))) {
                    rects[n++] = (SDL_FRect){
                        cursor_x + (float)col * scale,
                        y + (float)row * scale,
                        scale,
                        scale
                    };
                    if (n == 512) {
                        SDL_RenderFillRects(r, rects, n);
                        n = 0;
                    }
                }
            }
        }
        cursor_x += 6.0f * scale;
    }

    if (n > 0) {
        SDL_RenderFillRects(r, rects, n);
    }
}

void assets_draw_text_centered(SDL_Renderer *r, const char *text, SDL_FRect rect, float scale, SDL_Color color) {
    if (!text) {
        return;
    }
    float tw = assets_measure_text_width(text, scale);
    float th = assets_text_height(scale);
    float x = rect.x + (rect.w - tw) * 0.5f;
    float y = rect.y + (rect.h - th) * 0.5f;
    assets_draw_text(r, text, x, y, scale, color);
}

void assets_draw_panel(SDL_Renderer *r, SDL_FRect rect, SDL_Color bg, SDL_Color border) {
    if (!r) {
        return;
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    set_color(r, bg);
    SDL_RenderFillRect(r, &rect);
    set_color(r, border);
    SDL_RenderRect(r, &rect);
    SDL_FRect inner = {rect.x + 1.0f, rect.y + 1.0f, rect.w - 2.0f, rect.h - 2.0f};
    if (inner.w > 2.0f && inner.h > 2.0f) {
        SDL_RenderRect(r, &inner);
    }
}

bool assets_point_in_rect(float px, float py, SDL_FRect rect) {
    return px >= rect.x && px <= (rect.x + rect.w) &&
           py >= rect.y && py <= (rect.y + rect.h);
}

bool assets_draw_button(SDL_Renderer *r, const AssetsContext *assets, SDL_FRect rect,
                        const char *label, float text_scale,
                        float mouse_x, float mouse_y, bool highlighted, bool disabled) {
    const ThemePalette *p = assets_palette(assets);
    bool hovered = !disabled && assets_point_in_rect(mouse_x, mouse_y, rect);

    SDL_Color bg = p->button_bg;
    SDL_Color border = p->panel_border;
    SDL_Color fg = p->text_primary;

    if (disabled) {
        bg = p->hud_bg;
        fg = p->text_muted;
    } else if (highlighted) {
        bg = hovered ? p->accent : p->button_active;
        border = p->text_primary;
    } else if (hovered) {
        bg = p->button_hover;
        border = p->accent;
    }

    assets_draw_panel(r, rect, bg, border);
    assets_draw_text_centered(r, label, rect, text_scale, fg);
    return hovered;
}
