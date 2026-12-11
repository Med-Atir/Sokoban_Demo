#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "core/game.h"
#include "storage/storage.h"
#include "ui/assets.h"
#include "ui/ui_audio.h"
#include "ui/ui_board.h"
#include "ui/ui_menus.h"

#ifdef _WIN32
#include <direct.h>
#define SOKOBAN_CHDIR(path) _chdir(path)
#else
#include <unistd.h>
#define SOKOBAN_CHDIR(path) chdir(path)
#endif

#define WINDOW_INIT_W 1120
#define WINDOW_INIT_H 760
#define WINDOW_MIN_W  780
#define WINDOW_MIN_H  560

static bool has_levels_dir(const char *root) {
    char path[1024];
    snprintf(path, sizeof(path), "%sassets/levels", root);
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

/* The game uses paths relative to the project folder (assets/, data/).
   If it was started from elsewhere (e.g. double-clicking build/Sokoban.exe
   on Windows), move to the first folder at or above the executable that
   contains assets/levels. */
static void enter_project_root(void) {
    if (has_levels_dir("")) {
        return; /* already in the right place */
    }
    const char *base = SDL_GetBasePath(); /* ends with a path separator */
    if (!base) {
        return;
    }
    char dir[1024];
    snprintf(dir, sizeof(dir), "%s", base);
    for (int up = 0; up < 4; up++) {
        if (has_levels_dir(dir)) {
            if (SOKOBAN_CHDIR(dir) != 0) {
                fprintf(stderr, "Warning: could not enter %s\n", dir);
            }
            return;
        }
        /* strip the last folder: "a/b/c/" -> "a/b/" */
        size_t len = strlen(dir);
        if (len < 2) {
            break;
        }
        dir[len - 1] = '\0';
        char *slash = strrchr(dir, '/');
        char *bslash = strrchr(dir, '\\');
        char *cut = (bslash && (!slash || bslash > slash)) ? bslash : slash;
        if (!cut) {
            break;
        }
        cut[1] = '\0';
    }
    fprintf(stderr, "Warning: assets/levels not found; run the game from the project folder.\n");
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    enter_project_root();

    if (!storage_init_db("data/sokoban.db")) {
        fprintf(stderr, "Failed to initialize SQLite database at data/sokoban.db\n");
        return 1;
    }

    if (!SDL_SetAppMetadata("Sokoban", "1.0.0", "com.sokoban.c17")) {
        fprintf(stderr, "SDL_SetAppMetadata warning: %s\n", SDL_GetError());
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init(VIDEO) failed: %s\n", SDL_GetError());
        storage_close_db();
        return 1;
    }

    bool audio_subsystem_ok = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (!audio_subsystem_ok) {
        fprintf(stderr, "Warning: SDL audio unavailable (%s); continuing muted.\n", SDL_GetError());
    }

    SDL_Window *window = SDL_CreateWindow(
        "Sokoban — C17 / SDL3 / SQLite3",
        WINDOW_INIT_W,
        WINDOW_INIT_H,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        storage_close_db();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, WINDOW_MIN_W, WINDOW_MIN_H);

    SDL_Renderer *renderer = SDL_CreateRenderer(window, NULL);
    if (!renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        storage_close_db();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);

    AssetsContext assets;
    if (!assets_init(&assets, renderer)) {
        fprintf(stderr, "assets_init failed\n");
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        storage_close_db();
        return 1;
    }

    AudioContext audio;
    if (audio_subsystem_ok) {
        ui_audio_init(&audio);
    } else {
        SDL_zero(audio);
        audio.muted = true;
    }

    GameState gs;
    game_init(&gs);

    BoardViewState bv;
    ui_board_init(&bv);

    MenuContext mc;
    ui_menus_init(&mc);

    /* Enable text input immediately for the login screen */
    SDL_StartTextInput(window);

    bool running = true;
    Uint64 last_sec_tick = SDL_GetTicks();

    while (running) {
        int win_w_i = WINDOW_INIT_W;
        int win_h_i = WINDOW_INIT_H;
        SDL_GetWindowSize(window, &win_w_i, &win_h_i);
        float win_w = (float)win_w_i;
        float win_h = (float)win_h_i;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
                break;
            }
            bool want_quit = false;
            ui_menus_handle_event(&mc, &assets, &gs, &bv, &audio, window, &ev,
                                  win_w, win_h, &want_quit);
            if (want_quit) {
                running = false;
                break;
            }
        }

        Uint64 now = SDL_GetTicks();
        if (now - last_sec_tick >= 1000ULL) {
            last_sec_tick += 1000ULL;
            if (now - last_sec_tick >= 5000ULL) {
                last_sec_tick = now;
            }
            game_tick_second(&gs);
        }

        ui_menus_update(&mc, &gs, &bv, &audio);

        int px_w = win_w_i;
        int px_h = win_h_i;
        SDL_GetCurrentRenderOutputSize(renderer, &px_w, &px_h);
        if (win_w_i > 0 && win_h_i > 0) {
            SDL_SetRenderScale(renderer, (float)px_w / win_w, (float)px_h / win_h);
        }

        float mx = 0.0f;
        float my = 0.0f;
        SDL_GetMouseState(&mx, &my);

        const ThemePalette *pal = assets_palette(&assets);
        SDL_SetRenderDrawColor(renderer, pal->bg_window.r, pal->bg_window.g, pal->bg_window.b, 255);
        SDL_RenderClear(renderer);

        ui_menus_render(renderer, &assets, &mc, &gs, &bv, &audio, win_w, win_h, mx, my);

        SDL_RenderPresent(renderer);
        SDL_Delay(8);
    }

    SDL_StopTextInput(window);
    ui_menus_free(&mc);
    game_cleanup(&gs);
    ui_audio_free(&audio);
    assets_free(&assets);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    storage_close_db();
    return 0;
}
