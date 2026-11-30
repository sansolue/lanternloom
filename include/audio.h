#ifndef AUDIO_H
#define AUDIO_H

#include "engine.h"

/* Music lives in <project>/audio/music/, sound effects in <project>/audio/sfx/.
 * Names are file names without the extension; .ogg, .mp3, .wav and .qoa are tried in turn.
 * Every call is a safe no-op if the audio device isn't available. */

void audio_init(void);
void audio_shutdown(void);
void audio_update(float dt);                       /* call once per frame: streams + fades */

/* Crossfades to a looping track; does nothing if it's already playing. NULL/"" stops. */
void audio_play_music(const char *name, float fadeSeconds);
void audio_stop_music(float fadeSeconds);
const char *audio_current_music(void);             /* "" when silent */
void audio_play_sound(const char *name);

void audio_set_volumes(float music, float sfx);    /* 0..1 */
float audio_music_volume(void);
float audio_sfx_volume(void);

/* Finds audio/<sub>/<name>.<ext>; returns false if no supported file exists. */
bool audio_find_file(const char *sub, const char *name, char *out, int size);

#endif
