#include "ui/characters.h"

#include <math.h>

#define PI_F 3.14159265f

/* ---- Small shape helpers (triangle fans through SDL_RenderGeometry) ---- */

static SDL_FColor fcol(SDL_Color c) {
    return (SDL_FColor){c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
}

static void fill_ellipse_arc(SDL_Renderer *r, float cx, float cy, float rx, float ry,
                             float a0, float a1, SDL_Color c) {
    enum { SEG = 28 };
    SDL_Vertex v[SEG + 2];
    SDL_FColor fc = fcol(c);
    v[0] = (SDL_Vertex){{cx, cy}, fc, {0, 0}};
    for (int i = 0; i <= SEG; i++) {
        float a = a0 + (a1 - a0) * (float)i / (float)SEG;
        v[i + 1] = (SDL_Vertex){{cx + cosf(a) * rx, cy + sinf(a) * ry}, fc, {0, 0}};
    }
    int idx[SEG * 3];
    for (int i = 0; i < SEG; i++) {
        idx[i * 3 + 0] = 0;
        idx[i * 3 + 1] = i + 1;
        idx[i * 3 + 2] = i + 2;
    }
    SDL_RenderGeometry(r, NULL, v, SEG + 2, idx, SEG * 3);
}

static void fill_ellipse(SDL_Renderer *r, float cx, float cy, float rx, float ry, SDL_Color c) {
    fill_ellipse_arc(r, cx, cy, rx, ry, 0.0f, 2.0f * PI_F, c);
}

static void fill_circle(SDL_Renderer *r, float cx, float cy, float rad, SDL_Color c) {
    fill_ellipse(r, cx, cy, rad, rad, c);
}

static void fill_tri(SDL_Renderer *r, float x1, float y1, float x2, float y2,
                     float x3, float y3, SDL_Color c) {
    SDL_FColor fc = fcol(c);
    SDL_Vertex v[3] = {
        {{x1, y1}, fc, {0, 0}},
        {{x2, y2}, fc, {0, 0}},
        {{x3, y3}, fc, {0, 0}}
    };
    SDL_RenderGeometry(r, NULL, v, 3, NULL, 0);
}

static void thick_line(SDL_Renderer *r, float x1, float y1, float x2, float y2,
                       float w, SDL_Color c) {
    float dx = x2 - x1, dy = y2 - y1;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) {
        return;
    }
    float nx = -dy / len * w * 0.5f, ny = dx / len * w * 0.5f;
    fill_tri(r, x1 + nx, y1 + ny, x2 + nx, y2 + ny, x2 - nx, y2 - ny, c);
    fill_tri(r, x1 + nx, y1 + ny, x2 - nx, y2 - ny, x1 - nx, y1 - ny, c);
}

/* Unit vector for a facing direction (DIR_NONE faces down). */
static void face_vec(Directions dir, float *fx, float *fy) {
    int dr = 0, dc = 0;
    dir_delta(dir == DIR_NONE ? DIR_DOWN : dir, &dr, &dc);
    *fx = (float)dc;
    *fy = (float)dr;
}

/* Two cartoon eyes looking toward the facing direction. */
static void draw_eyes(SDL_Renderer *r, float cx, float cy, float spread, float rad,
                      Directions dir, SDL_Color white, SDL_Color pupil) {
    float fx, fy;
    face_vec(dir, &fx, &fy);
    /* When facing sideways the eyes bunch toward that side */
    float ex = cx + fx * rad * 0.9f;
    float ey = cy + fy * rad * 0.6f;
    float half = (fx != 0.0f) ? spread * 0.7f : spread;
    for (int k = -1; k <= 1; k += 2) {
        float x = ex + (float)k * half;
        fill_circle(r, x, ey, rad, white);
        fill_circle(r, x + fx * rad * 0.40f, ey + fy * rad * 0.40f, rad * 0.50f, pupil);
        fill_circle(r, x + fx * rad * 0.40f - rad * 0.18f,
                    ey + fy * rad * 0.40f - rad * 0.20f, rad * 0.16f,
                    (SDL_Color){255, 255, 255, 230});
    }
}

static void drop_shadow(SDL_Renderer *r, float cx, float cy, float rx, float ry) {
    fill_ellipse(r, cx, cy, rx, ry, (SDL_Color){0, 0, 0, 80});
}

static const SDL_Color WHITE = {250, 250, 250, 255};
static const SDL_Color INK = {22, 24, 32, 255};

/* ---- Characters ---- */

/* Default: the original warehouse robot (colours follow the theme). */
static void draw_robo(SDL_Renderer *r, const ThemePalette *p,
                      float cx, float cy, float s, Directions dir, float t) {
    (void)t;
    float x = cx - s * 0.5f, y = cy - s * 0.5f;
    SDL_SetRenderDrawColor(r, 0, 0, 0, 95);
    SDL_FRect shadow = {x + s * 0.16f, y + s * 0.22f, s * 0.72f, s * 0.68f};
    SDL_RenderFillRect(r, &shadow);

    SDL_SetRenderDrawColor(r, 18, 22, 30, 255);
    SDL_FRect rim = {x + s * 0.13f, y + s * 0.13f, s * 0.74f, s * 0.74f};
    SDL_RenderFillRect(r, &rim);

    SDL_SetRenderDrawColor(r, p->player_body.r, p->player_body.g, p->player_body.b, 255);
    SDL_FRect body = {x + s * 0.18f, y + s * 0.18f, s * 0.64f, s * 0.64f};
    SDL_RenderFillRect(r, &body);

    SDL_SetRenderDrawColor(r, 255, 255, 255, 70);
    SDL_FRect cap = {body.x + s * 0.06f, body.y + s * 0.04f, body.w - s * 0.12f, s * 0.12f};
    SDL_RenderFillRect(r, &cap);

    SDL_FRect visor, eye1, eye2;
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

/* Puff: a round, spiky pufferfish. */
static void draw_puff(SDL_Renderer *r, const ThemePalette *p,
                      float cx, float cy, float s, Directions dir, float t) {
    (void)p;
    float fx, fy;
    face_vec(dir, &fx, &fy);
    float rad = s * 0.27f + sinf(t * 3.0f) * s * 0.008f; /* slow "breathing" */
    SDL_Color body = {255, 176, 46, 255};
    SDL_Color spike = {196, 110, 20, 255};
    SDL_Color belly = {255, 232, 170, 255};

    drop_shadow(r, cx, cy + s * 0.30f, s * 0.26f, s * 0.07f);

    /* tail fin, opposite to facing */
    float tx = cx - fx * rad * 1.05f, ty = cy - fy * rad * 1.05f;
    float px = -fy, py = fx; /* perpendicular */
    if (fx == 0.0f && fy == 0.0f) { px = 1.0f; py = 0.0f; }
    fill_tri(r, tx, ty, tx - fx * s * 0.16f + px * s * 0.12f, ty - fy * s * 0.16f + py * s * 0.12f,
             tx - fx * s * 0.16f - px * s * 0.12f, ty - fy * s * 0.16f - py * s * 0.12f, spike);

    /* spikes */
    for (int i = 0; i < 12; i++) {
        float a = (float)i * 2.0f * PI_F / 12.0f + 0.13f;
        float a1 = a - 0.16f, a2 = a + 0.16f;
        fill_tri(r, cx + cosf(a1) * rad * 0.92f, cy + sinf(a1) * rad * 0.92f,
                 cx + cosf(a) * rad * 1.30f, cy + sinf(a) * rad * 1.30f,
                 cx + cosf(a2) * rad * 0.92f, cy + sinf(a2) * rad * 0.92f, spike);
    }
    fill_circle(r, cx, cy, rad, body);
    fill_ellipse(r, cx, cy + rad * 0.35f, rad * 0.70f, rad * 0.50f, belly);
    /* spots */
    fill_circle(r, cx - rad * 0.50f, cy - rad * 0.45f, rad * 0.10f, spike);
    fill_circle(r, cx + rad * 0.55f, cy - rad * 0.30f, rad * 0.08f, spike);
    fill_circle(r, cx + rad * 0.10f, cy - rad * 0.70f, rad * 0.07f, spike);

    draw_eyes(r, cx, cy - rad * 0.15f, rad * 0.38f, rad * 0.24f, dir, WHITE, INK);
    /* little round "o" mouth */
    if (dir != DIR_UP) {
        float mx = cx + fx * rad * 0.55f, my = cy + rad * 0.30f + fy * rad * 0.25f;
        fill_circle(r, mx, my, rad * 0.11f, (SDL_Color){150, 50, 40, 255});
    }
}

/* Inky: a purple octopus with swaying tentacles. */
static void draw_inky(SDL_Renderer *r, const ThemePalette *p,
                      float cx, float cy, float s, Directions dir, float t) {
    (void)p;
    SDL_Color body = {150, 92, 214, 255};
    SDL_Color dark = {110, 62, 170, 255};
    SDL_Color spot = {196, 150, 245, 255};
    float hy = cy - s * 0.07f;

    drop_shadow(r, cx, cy + s * 0.32f, s * 0.28f, s * 0.07f);

    /* 5 tentacles made of shrinking beads */
    for (int k = 0; k < 5; k++) {
        float base_x = cx + ((float)k - 2.0f) * s * 0.10f;
        float base_y = hy + s * 0.14f;
        for (int j = 0; j < 6; j++) {
            float f = (float)j / 5.0f;
            float sway = sinf(t * 4.0f + (float)k * 1.3f + f * 2.5f) * s * 0.035f * f;
            float spread = ((float)k - 2.0f) * s * 0.035f * f;
            fill_circle(r, base_x + sway + spread, base_y + f * s * 0.24f,
                        s * (0.055f - 0.030f * f), (j % 2) ? dark : body);
        }
    }
    /* head */
    fill_ellipse(r, cx, hy, s * 0.25f, s * 0.23f, body);
    fill_ellipse(r, cx, hy - s * 0.08f, s * 0.17f, s * 0.10f, (SDL_Color){176, 120, 234, 255});
    fill_circle(r, cx - s * 0.14f, hy - s * 0.10f, s * 0.030f, spot);
    fill_circle(r, cx + s * 0.12f, hy - s * 0.15f, s * 0.025f, spot);
    fill_circle(r, cx + s * 0.17f, hy - s * 0.02f, s * 0.020f, spot);

    draw_eyes(r, cx, hy + s * 0.03f, s * 0.085f, s * 0.062f, dir, WHITE, INK);
    if (dir != DIR_UP) {
        thick_line(r, cx - s * 0.04f, hy + s * 0.13f, cx + s * 0.04f, hy + s * 0.13f,
                   s * 0.02f, (SDL_Color){70, 30, 110, 255});
    }
}

/* Shelly: a teal hermit crab living in a big spiral shell. */
static void draw_shelly(SDL_Renderer *r, const ThemePalette *p,
                        float cx, float cy, float s, Directions dir, float t) {
    (void)p;
    float fx, fy;
    face_vec(dir, &fx, &fy);
    SDL_Color shell_a = {242, 214, 176, 255};
    SDL_Color shell_b = {214, 160, 120, 255};
    SDL_Color crab = {48, 176, 176, 255};
    SDL_Color crab_d = {28, 124, 130, 255};

    drop_shadow(r, cx, cy + s * 0.31f, s * 0.28f, s * 0.07f);

    /* shell sits behind the crab (opposite to facing) */
    float sx = cx - fx * s * 0.10f, sy = cy - fy * s * 0.10f - s * 0.04f;
    if (dir == DIR_DOWN || dir == DIR_NONE) {
        sy = cy - s * 0.10f;
    }
    float sr = s * 0.24f;
    fill_circle(r, sx, sy, sr, shell_b);
    fill_circle(r, sx + sr * 0.10f, sy - sr * 0.05f, sr * 0.80f, shell_a);
    fill_circle(r, sx + sr * 0.18f, sy - sr * 0.10f, sr * 0.56f, shell_b);
    fill_circle(r, sx + sr * 0.24f, sy - sr * 0.14f, sr * 0.34f, shell_a);
    fill_circle(r, sx + sr * 0.28f, sy - sr * 0.17f, sr * 0.14f, shell_b);
    fill_tri(r, sx + sr * 0.6f, sy - sr * 0.8f, sx + sr * 1.05f, sy - sr * 1.15f,
             sx + sr * 0.9f, sy - sr * 0.55f, shell_b);

    /* crab body peeking out toward the facing side */
    float bx = cx + fx * s * 0.16f, by = cy + fy * s * 0.14f + s * 0.08f;
    fill_ellipse(r, bx, by, s * 0.17f, s * 0.11f, crab);
    /* legs */
    for (int k = -1; k <= 1; k += 2) {
        thick_line(r, bx + (float)k * s * 0.12f, by + s * 0.04f,
                   bx + (float)k * s * 0.22f, by + s * 0.14f, s * 0.03f, crab_d);
    }
    /* claws that open and close */
    float pinch = 0.25f + 0.15f * sinf(t * 5.0f);
    for (int k = -1; k <= 1; k += 2) {
        float clx = bx + (float)k * s * 0.17f + fx * s * 0.06f;
        float cly = by - s * 0.03f + fy * s * 0.06f;
        fill_circle(r, clx, cly, s * 0.065f, crab);
        float ang = (k < 0) ? PI_F * 1.25f : PI_F * 1.75f;
        fill_tri(r, clx, cly,
                 clx + cosf(ang - pinch) * s * 0.08f, cly + sinf(ang - pinch) * s * 0.08f,
                 clx + cosf(ang + pinch) * s * 0.08f, cly + sinf(ang + pinch) * s * 0.08f,
                 crab_d);
    }
    /* eye stalks */
    for (int k = -1; k <= 1; k += 2) {
        float ex = bx + (float)k * s * 0.05f + fx * s * 0.03f;
        float ey = by - s * 0.15f;
        thick_line(r, bx + (float)k * s * 0.04f, by - s * 0.05f, ex, ey, s * 0.025f, crab_d);
        fill_circle(r, ex, ey, s * 0.042f, WHITE);
        fill_circle(r, ex + fx * s * 0.015f, ey + fy * s * 0.015f, s * 0.022f, INK);
    }
}

/* Turbo: a green sea turtle seen from above; turns to face the move. */
static void draw_turbo(SDL_Renderer *r, const ThemePalette *p,
                       float cx, float cy, float s, Directions dir, float t) {
    (void)p;
    float fx, fy;
    face_vec(dir, &fx, &fy);
    float px = -fy, py = fx;
    SDL_Color skin = {126, 200, 110, 255};
    SDL_Color shell = {46, 128, 74, 255};
    SDL_Color plate = {84, 164, 96, 255};

    drop_shadow(r, cx, cy + s * 0.30f, s * 0.28f, s * 0.07f);

    /* flippers paddle back and forth */
    float paddle = sinf(t * 6.0f) * s * 0.03f;
    for (int a = -1; a <= 1; a += 2) {
        for (int b = -1; b <= 1; b += 2) {
            float ox = fx * (float)a * s * 0.15f + px * (float)b * s * 0.20f;
            float oy = fy * (float)a * s * 0.15f + py * (float)b * s * 0.20f;
            fill_circle(r, cx + ox + fx * paddle * (float)b, cy + oy + fy * paddle * (float)b,
                        s * (a > 0 ? 0.085f : 0.065f), skin);
        }
    }
    /* head */
    float hx = cx + fx * s * 0.27f, hy = cy + fy * s * 0.27f;
    fill_circle(r, hx, hy, s * 0.10f, skin);
    for (int k = -1; k <= 1; k += 2) {
        float ex = hx + px * (float)k * s * 0.045f + fx * s * 0.03f;
        float ey = hy + py * (float)k * s * 0.045f + fy * s * 0.03f;
        fill_circle(r, ex, ey, s * 0.026f, INK);
    }
    /* shell with plates */
    fill_ellipse(r, cx, cy, s * 0.24f, s * 0.24f, shell);
    fill_circle(r, cx, cy, s * 0.085f, plate);
    for (int i = 0; i < 6; i++) {
        float a = (float)i * PI_F / 3.0f + PI_F / 6.0f;
        fill_circle(r, cx + cosf(a) * s * 0.15f, cy + sinf(a) * s * 0.15f, s * 0.055f, plate);
    }
    fill_ellipse(r, cx - s * 0.06f, cy - s * 0.09f, s * 0.07f, s * 0.03f, (SDL_Color){255, 255, 255, 50});
}

/* Jelly: a glowing pink jellyfish. */
static void draw_jelly(SDL_Renderer *r, const ThemePalette *p,
                       float cx, float cy, float s, Directions dir, float t) {
    (void)p;
    float bob = sinf(t * 2.5f) * s * 0.03f;
    float by = cy - s * 0.04f + bob;
    SDL_Color glow = {255, 130, 200, 60};
    SDL_Color bell = {255, 140, 196, 225};
    SDL_Color bell_l = {255, 196, 228, 230};
    SDL_Color tent = {236, 110, 170, 200};

    drop_shadow(r, cx, cy + s * 0.33f, s * 0.20f, s * 0.05f);
    fill_circle(r, cx, by, s * 0.34f, glow);

    /* wavy tentacles */
    for (int k = 0; k < 4; k++) {
        float base_x = cx + ((float)k - 1.5f) * s * 0.10f;
        for (int j = 0; j < 7; j++) {
            float f = (float)j / 6.0f;
            float wave = sinf(t * 5.0f + (float)k + f * 5.0f) * s * 0.035f;
            fill_circle(r, base_x + wave, by + s * 0.06f + f * s * 0.28f, s * 0.022f, tent);
        }
    }
    /* bell (upper half ellipse) + frilly rim */
    fill_ellipse_arc(r, cx, by + s * 0.06f, s * 0.26f, s * 0.28f, PI_F, 2.0f * PI_F, bell);
    for (int i = 0; i < 6; i++) {
        float fx = cx - s * 0.22f + (float)i * s * 0.088f;
        fill_circle(r, fx, by + s * 0.07f, s * 0.045f, bell);
    }
    fill_ellipse(r, cx - s * 0.08f, by - s * 0.12f, s * 0.07f, s * 0.04f, bell_l);

    draw_eyes(r, cx, by - s * 0.04f, s * 0.08f, s * 0.050f, dir, WHITE, INK);
    if (dir != DIR_UP) {
        fill_ellipse_arc(r, cx, by + s * 0.02f, s * 0.04f, s * 0.03f, 0.0f, PI_F,
                         (SDL_Color){150, 40, 100, 255});
    }
}

/* =====================================================================
 *  CHARACTER REGISTRY
 *
 *  To add a character, edit only this file:
 *    1. Write a draw function above with this signature:
 *         static void draw_xxx(SDL_Renderer *r, const ThemePalette *p,
 *                              float cx, float cy, float s,
 *                              Directions dir, float t);
 *       (cx, cy) is the tile centre, s the tile size, dir the facing
 *       direction, t the time in seconds for idle animation.
 *    2. Add one line to CHARACTERS[] below.
 *  The selection screen, the board and the saved profile choice pick it up
 *  automatically. Keep existing entries in place: profiles store the index,
 *  so append new characters at the end. Entry 0 is the default.
 * ===================================================================== */

typedef void (*CharacterDrawFn)(SDL_Renderer *r, const ThemePalette *p,
                                float cx, float cy, float s, Directions dir, float t);

typedef struct {
    const char *name;
    const char *tagline;
    CharacterDrawFn draw;
} CharacterDef;

static const CharacterDef CHARACTERS[] = {
    {"Robo",   "Warehouse robot (default)", draw_robo},
    {"Puff",   "Spiky pufferfish",          draw_puff},
    {"Inky",   "Eight arms, five shown",    draw_inky},
    {"Shelly", "Hermit crab, big shell",    draw_shelly},
    {"Turbo",  "Slow and steady turtle",    draw_turbo},
    {"Jelly",  "Glowing jellyfish",         draw_jelly},
};

#define CHARACTER_TOTAL ((int)(sizeof(CHARACTERS) / sizeof(CHARACTERS[0])))

/* ---- Public API ---- */

int characters_count(void) {
    return CHARACTER_TOTAL;
}

int characters_sanitize(int id) {
    return (id >= 0 && id < CHARACTER_TOTAL) ? id : CHARACTER_DEFAULT;
}

const char *characters_name(int id) {
    return CHARACTERS[characters_sanitize(id)].name;
}

const char *characters_tagline(int id) {
    return CHARACTERS[characters_sanitize(id)].tagline;
}

void characters_draw(SDL_Renderer *r, int id, const ThemePalette *p,
                     float x, float y, float size, Directions dir, float time_s) {
    if (!r || !p) {
        return;
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    CHARACTERS[characters_sanitize(id)].draw(r, p, x + size * 0.5f, y + size * 0.5f,
                                             size, dir, time_s);
}
