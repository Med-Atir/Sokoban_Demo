#include "ui/ui_audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define AUDIO_SAMPLE_RATE 44100
#define PI_F 3.14159265358979323846f

static void alloc_synth_tone(SfxBuffer *buf, float duration_sec,
                             float freq_start, float freq_end,
                             float amp, bool square_mix, bool noise_mix) {
    int samples = (int)(duration_sec * (float)AUDIO_SAMPLE_RATE);
    if (samples <= 0) {
        return;
    }
    Sint16 *pcm = (Sint16 *)malloc((size_t)samples * sizeof(Sint16));
    if (!pcm) {
        return;
    }

    float phase = 0.0f;
    unsigned int rng = 0x12345678U;
    for (int i = 0; i < samples; i++) {
        float t = (float)i / (float)samples;
        float env = (t < 0.05f) ? (t / 0.05f) : (1.0f - (t - 0.05f) / 0.95f);
        env = env * env;

        float freq = freq_start + (freq_end - freq_start) * t;
        phase += 2.0f * PI_F * freq / (float)AUDIO_SAMPLE_RATE;
        float s = sinf(phase);
        if (square_mix) {
            float sq = (s >= 0.0f) ? 1.0f : -1.0f;
            s = 0.65f * s + 0.35f * sq;
        }
        if (noise_mix) {
            rng = rng * 1664525U + 1013904223U;
            float n = ((float)(rng >> 16) / 32768.0f) - 1.0f;
            s = 0.6f * s + 0.4f * n;
        }

        float v = s * env * amp * 32767.0f;
        if (v > 32767.0f) v = 32767.0f;
        if (v < -32767.0f) v = -32767.0f;
        pcm[i] = (Sint16)v;
    }

    buf->data = (Uint8 *)pcm;
    buf->len = samples * (int)sizeof(Sint16);
}

static void alloc_synth_arpeggio(SfxBuffer *buf, const float *freqs, int num_notes,
                                 float note_dur, float amp) {
    int per_note = (int)(note_dur * (float)AUDIO_SAMPLE_RATE);
    int total = per_note * num_notes;
    if (total <= 0) {
        return;
    }
    Sint16 *pcm = (Sint16 *)calloc((size_t)total, sizeof(Sint16));
    if (!pcm) {
        return;
    }

    for (int n = 0; n < num_notes; n++) {
        float phase = 0.0f;
        float f = freqs[n];
        int start = n * per_note;
        int len = (n == num_notes - 1) ? per_note : (int)((float)per_note * 1.25f);
        for (int i = 0; i < len && (start + i) < total; i++) {
            float t = (float)i / (float)len;
            float env = (t < 0.06f) ? (t / 0.06f) : (1.0f - (t - 0.06f) / 0.94f);
            phase += 2.0f * PI_F * f / (float)AUDIO_SAMPLE_RATE;
            float s = 0.75f * sinf(phase) + 0.25f * sinf(phase * 2.0f);
            float add = s * env * amp * 32767.0f;
            float cur = (float)pcm[start + i] + add;
            if (cur > 32767.0f) cur = 32767.0f;
            if (cur < -32767.0f) cur = -32767.0f;
            pcm[start + i] = (Sint16)cur;
        }
    }

    buf->data = (Uint8 *)pcm;
    buf->len = total * (int)sizeof(Sint16);
}

bool ui_audio_init(AudioContext *audio) {
    if (!audio) {
        return false;
    }
    memset(audio, 0, sizeof(AudioContext));

    audio->spec.format = SDL_AUDIO_S16;
    audio->spec.channels = 1;
    audio->spec.freq = AUDIO_SAMPLE_RATE;

    /* Synthesize buffers regardless of device availability */
    alloc_synth_tone(&audio->buffers[SFX_STEP],     0.045f, 220.0f, 130.0f, 0.20f, false, false);
    alloc_synth_tone(&audio->buffers[SFX_PUSH],     0.095f, 150.0f,  85.0f, 0.30f, false, true);
    {
        static const float chime[2] = {523.25f, 783.99f};
        alloc_synth_arpeggio(&audio->buffers[SFX_TARGET], chime, 2, 0.095f, 0.32f);
    }
    alloc_synth_tone(&audio->buffers[SFX_UNDO],     0.110f, 440.0f, 240.0f, 0.24f, false, false);
    {
        static const float reset_notes[2] = {392.00f, 293.66f};
        alloc_synth_arpeggio(&audio->buffers[SFX_RESET], reset_notes, 2, 0.085f, 0.26f);
    }
    alloc_synth_tone(&audio->buffers[SFX_DEADLOCK], 0.240f, 145.0f, 105.0f, 0.32f, true, false);
    {
        static const float fanfare[4] = {523.25f, 659.25f, 783.99f, 1046.50f};
        alloc_synth_arpeggio(&audio->buffers[SFX_VICTORY], fanfare, 4, 0.130f, 0.36f);
    }
    alloc_synth_tone(&audio->buffers[SFX_CLICK],    0.030f, 680.0f, 520.0f, 0.18f, false, false);

    audio->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                              &audio->spec, NULL, NULL);
    if (!audio->stream) {
        audio->initialized = false;
        return false;
    }

    SDL_ResumeAudioStreamDevice(audio->stream);
    audio->initialized = true;
    audio->muted = false;
    return true;
}

void ui_audio_free(AudioContext *audio) {
    if (!audio) {
        return;
    }
    if (audio->stream) {
        SDL_DestroyAudioStream(audio->stream);
        audio->stream = NULL;
    }
    for (int i = 0; i < SFX_COUNT; i++) {
        free(audio->buffers[i].data);
        audio->buffers[i].data = NULL;
        audio->buffers[i].len = 0;
    }
    audio->initialized = false;
}

void ui_audio_play(AudioContext *audio, SfxId sfx) {
    if (!audio || !audio->initialized || audio->muted || !audio->stream) {
        return;
    }
    if (sfx < 0 || sfx >= SFX_COUNT) {
        return;
    }
    const SfxBuffer *buf = &audio->buffers[sfx];
    if (buf->data && buf->len > 0) {
        SDL_ClearAudioStream(audio->stream);
        SDL_PutAudioStreamData(audio->stream, buf->data, buf->len);
    }
}

void ui_audio_toggle_mute(AudioContext *audio) {
    if (!audio) {
        return;
    }
    audio->muted = !audio->muted;
    if (audio->muted && audio->stream) {
        SDL_ClearAudioStream(audio->stream);
    }
}

bool ui_audio_is_muted(const AudioContext *audio) {
    return audio ? audio->muted : true;
}
