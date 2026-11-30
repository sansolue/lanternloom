#include "audio.h"
#include "pack.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

#define MAX_SOUNDS 64

static const char *EXTS[] = { ".ogg", ".mp3", ".wav", ".qoa", NULL };

static struct {
    bool ready;
    float musicVol, sfxVol;

    Music music;              /* current track */
    unsigned char *musicData; /* its file, kept in memory while it streams (works with game.pak) */
    bool hasMusic;
    char musicName[MAX_IDENT];
    float fade;               /* 0..1 multiplier on the current track */
    float fadeSpeed;          /* per second; < 0 fading out, > 0 fading in */

    char nextName[MAX_IDENT]; /* queued after the fade-out ("" = silence) */
    bool switching;
    float nextFade;

    struct { char name[MAX_IDENT]; Sound sound; bool ok; } sounds[MAX_SOUNDS];
    int soundCount;
} A = { .musicVol = 0.8f, .sfxVol = 0.8f };

bool audio_find_file(const char *sub, const char *name, char *out, int size)
{
    for (int i = 0; EXTS[i]; i++) {
        project_path(out, size, "audio/%s/%s%s", sub, name, EXTS[i]);
        if (asset_exists(out)) return true;
    }
    return false;
}

void audio_init(void)
{
    InitAudioDevice();
    A.ready = IsAudioDeviceReady();
    if (!A.ready) TraceLog(LOG_WARNING, "AUDIO: no audio device; running silent");
}

static void unload_music(void)
{
    if (A.hasMusic) {
        StopMusicStream(A.music);
        UnloadMusicStream(A.music);
    }
    if (A.musicData) UnloadFileData(A.musicData);
    A.musicData = NULL;
    A.hasMusic = false;
    A.musicName[0] = '\0';
}

void audio_shutdown(void)
{
    if (!A.ready) return;
    unload_music();
    for (int i = 0; i < A.soundCount; i++) if (A.sounds[i].ok) UnloadSound(A.sounds[i].sound);
    A.soundCount = 0;
    CloseAudioDevice();
    A.ready = false;
}

static void start_track(const char *name, float fadeSeconds)
{
    unload_music();
    if (!name || !name[0]) return;
    char path[512];
    if (!audio_find_file("music", name, path, sizeof path)) {
        TraceLog(LOG_WARNING, "AUDIO: no music file for '%s' in audio/music/", name);
        return;
    }
    int size = 0;
    A.musicData = LoadFileData(path, &size);
    if (A.musicData) A.music = LoadMusicStreamFromMemory(GetFileExtension(path), A.musicData, size);
    if (!A.musicData || !IsMusicValid(A.music)) {
        if (A.musicData) UnloadFileData(A.musicData);
        A.musicData = NULL;
        TraceLog(LOG_WARNING, "AUDIO: couldn't load %s", path);
        return;
    }
    A.music.looping = true;
    A.hasMusic = true;
    str_copy(A.musicName, name, sizeof A.musicName);
    A.fade = fadeSeconds > 0 ? 0 : 1;
    A.fadeSpeed = fadeSeconds > 0 ? 1.0f / fadeSeconds : 0;
    SetMusicVolume(A.music, A.musicVol * A.fade);
    PlayMusicStream(A.music);
}

void audio_play_music(const char *name, float fadeSeconds)
{
    if (!A.ready) return;
    if (!name) name = "";
    /* already playing (or already on its way): keep going, no restart */
    if (A.switching ? !strcmp(A.nextName, name) : (!strcmp(A.musicName, name) && (A.hasMusic || !name[0]))) return;
    if (A.hasMusic && fadeSeconds > 0) {
        /* fade the old track out first, then start the new one */
        str_copy(A.nextName, name, sizeof A.nextName);
        A.switching = true;
        A.nextFade = fadeSeconds;
        A.fadeSpeed = -1.0f / fadeSeconds;
    } else {
        A.switching = false;
        start_track(name, fadeSeconds);
    }
}

void audio_stop_music(float fadeSeconds) { audio_play_music("", fadeSeconds); }

const char *audio_current_music(void) { return A.switching ? A.nextName : A.musicName; }

void audio_update(float dt)
{
    if (!A.ready) return;
    if (A.hasMusic) {
        if (A.fadeSpeed != 0) {
            A.fade += A.fadeSpeed * dt;
            if (A.fade >= 1) { A.fade = 1; A.fadeSpeed = 0; }
            if (A.fade <= 0) {
                A.fade = 0;
                A.fadeSpeed = 0;
                if (A.switching) {
                    A.switching = false;
                    start_track(A.nextName, A.nextFade);
                }
            }
        }
        if (A.hasMusic) {
            SetMusicVolume(A.music, A.musicVol * A.fade);
            UpdateMusicStream(A.music);
        }
    } else if (A.switching) {
        A.switching = false;
        start_track(A.nextName, A.nextFade);
    }
}

void audio_play_sound(const char *name)
{
    if (!A.ready || !name || !name[0]) return;
    int idx = -1;
    for (int i = 0; i < A.soundCount; i++) if (!strcmp(A.sounds[i].name, name)) idx = i;
    if (idx < 0) {
        if (A.soundCount >= MAX_SOUNDS) return;
        idx = A.soundCount++;
        str_copy(A.sounds[idx].name, name, sizeof A.sounds[idx].name);
        char path[512];
        A.sounds[idx].ok = false;
        if (audio_find_file("sfx", name, path, sizeof path)) {
            A.sounds[idx].sound = LoadSound(path);
            A.sounds[idx].ok = IsSoundValid(A.sounds[idx].sound);
        }
        if (!A.sounds[idx].ok) TraceLog(LOG_WARNING, "AUDIO: no sound '%s' in audio/sfx/", name); /* warns once */
    }
    if (!A.sounds[idx].ok) return;
    SetSoundVolume(A.sounds[idx].sound, A.sfxVol);
    PlaySound(A.sounds[idx].sound);
}

void audio_set_volumes(float music, float sfx)
{
    A.musicVol = music < 0 ? 0 : music > 1 ? 1 : music;
    A.sfxVol = sfx < 0 ? 0 : sfx > 1 ? 1 : sfx;
    if (A.ready && A.hasMusic) SetMusicVolume(A.music, A.musicVol * A.fade);
}

float audio_music_volume(void) { return A.musicVol; }
float audio_sfx_volume(void) { return A.sfxVol; }
