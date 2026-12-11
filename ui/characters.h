#ifndef SOKOBAN_UI_CHARACTERS_H
#define SOKOBAN_UI_CHARACTERS_H

#include <SDL3/SDL.h>
#include "core/grid.h"
#include "ui/assets.h"

/* Playable characters, all drawn procedurally (no image files).
   A character is identified by its index in the registry inside
   ui/characters.c, which is the only file to edit to add one.
   Index 0 is the default for every new profile. */

#define CHARACTER_DEFAULT 0

/* Number of registered characters. */
int characters_count(void);

/* Clamp any stored index to a valid one (falls back to the default). */
int characters_sanitize(int id);

const char *characters_name(int id);
const char *characters_tagline(int id);

/**
 * Draw character `id` inside the square (x, y, size), facing `dir`.
 * `time_s` drives small idle animations (bobbing, tentacle sway).
 */
void characters_draw(SDL_Renderer *r, int id, const ThemePalette *p,
                     float x, float y, float size, Directions dir, float time_s);

#endif /* SOKOBAN_UI_CHARACTERS_H */
