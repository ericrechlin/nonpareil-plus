/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_AUDIO_H
#define NP_AUDIO_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
void np_audio_render(int16_t *samples, size_t count, unsigned rate);
void np_audio_mute(bool mute);
/* Apply the speaker preference without changing the simulator or tone commands. */
bool np_audio_allow_beep(bool allow);
void np_audio_flush(void);
void np_audio_silence(void);
unsigned np_audio_events(void);
/* HP-75 speaker commands. A tone uses 1/16384 second ticks, with zero
   meaning it runs until the ROM turns it off. The siren starts at the
   indicated half-wave countdown. */
#define NP_AUDIO_HP75_MAX_TICKS 0xffffffu
#define NP_AUDIO_HP75_CLOCK_HZ (32768.0 * 112 / 6)
int np_audio_hp75_tone(float frequency, uint64_t ticks);
int np_audio_hp75_siren(unsigned half_waves);
bool np_audio_open(void);
void np_audio_close(void);
void np_audio_pump(void);
#endif
