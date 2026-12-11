#ifndef SOKOBAN_UI_AUDIO_H
#define SOKOBAN_UI_AUDIO_H

#include <stdbool.h>
#include <SDL3/SDL.h>

typedef enum {
    SFX_STEP = 0,
    SFX_PUSH,
    SFX_TARGET,
    SFX_UNDO,
    SFX_RESET,
    SFX_DEADLOCK,
    SFX_VICTORY,
    SFX_CLICK,
    SFX_COUNT
} SfxId;

typedef struct {
    Uint8 *data;
    int len;
} SfxBuffer;

typedef struct {
    SDL_AudioStream *stream;
    SDL_AudioSpec spec;
    SfxBuffer buffers[SFX_COUNT];
    bool initialized;
    bool muted;
} AudioContext;

/**
 * Initialize SDL3 audio output stream and synthesize procedural PCM buffers.
 * Gracefully degrades to silent mode if no audio device is present.
 */
bool ui_audio_init(AudioContext *audio);

/**
 * Free synthesized buffers and destroy the SDL3 audio stream.
 */
void ui_audio_free(AudioContext *audio);

/**
 * Play a synthesized sound effect unless muted.
 */
void ui_audio_play(AudioContext *audio, SfxId sfx);

/**
 * Toggle mute state or query current mute state.
 */
void ui_audio_toggle_mute(AudioContext *audio);
bool ui_audio_is_muted(const AudioContext *audio);

#endif /* SOKOBAN_UI_AUDIO_H */
