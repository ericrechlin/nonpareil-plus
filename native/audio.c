/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "audio.h"
#include "sound.h"
#include <stdatomic.h>
#include <string.h>
/* One calculator owns the audio source. The audio callback never accesses sim.
 */
static _Atomic uint64_t command;
static atomic_bool muted, beep_disabled;
static unsigned generation;
enum { SQUARE, HP75_TONE, HP75_SIREN };
#define SOUND_ID_MASK 0x3fff
#define FREQUENCY_MASK 0x1fffff
#define HP75_AMPLITUDE 3276
sample_t squarewave_waveform_table[] = {32767, -32767};
uint32_t squarewave_waveform_table_length = 2;
static int publish_sound(uint64_t payload, unsigned shape) {
  unsigned id = (++generation) & SOUND_ID_MASK;
  if (!id)
    id = (++generation) & SOUND_ID_MASK;
  atomic_store(&command, payload | ((uint64_t)id << 48) |
                            ((uint64_t)shape << 62));
  return (int)id;
}
int synth_sound(float frequency, float amplitude, float duration,
                sample_t *wave, unsigned length) {
  if (!(frequency > 0 && frequency < 12000) ||
      !(amplitude >= 0 && amplitude <= 1) ||
      !(duration >= 0 && duration <= 40.95f) || length != 2 ||
      !wave)
    return -1;
  /* One atomic publication includes frequency (21 bits), amplitude (15),
     and duration in centiseconds (12, zero=infinite). */
  unsigned ticks = duration > 0 ? (unsigned)(duration * 100 + 0.5f) : 0;
  if (duration > 0 && !ticks) ticks = 1;
  return publish_sound((uint32_t)(frequency * 100) |
                         ((uint64_t)(unsigned)(amplitude * 32767) << 21) |
                         ((uint64_t)ticks << 36), SQUARE);
}
int np_audio_hp75_tone(float frequency, uint64_t ticks) {
  if (!(frequency > 0 && frequency < 12000))
    return -1;
  /* Longer than about 17 minutes: the ROM's stop write ends the voice. */
  if (ticks > NP_AUDIO_HP75_MAX_TICKS)
    ticks = 0;
  return publish_sound((uint32_t)(frequency * 100) | ((uint64_t)ticks << 21),
                       HP75_TONE);
}
int np_audio_hp75_siren(unsigned half_waves) {
  if (!half_waves || half_waves > 8 * 256)
    return -1;
  return publish_sound(half_waves, HP75_SIREN);
}
bool stop_sound(int id) {
  uint64_t current = atomic_load(&command);
  if (id <= 0 || ((current >> 48) & SOUND_ID_MASK) != (unsigned)id)
    return false;
  return atomic_compare_exchange_strong(&command, &current, 0);
}
void np_audio_mute(bool mute) { atomic_store(&muted, mute); }
bool np_audio_allow_beep(bool allow) {
  bool disable = !allow;
  return atomic_exchange(&beep_disabled, disable) != disable;
}
void np_audio_silence(void) { atomic_store(&command, 0); }
unsigned np_audio_events(void) { return generation; }

/* ALTROM1D polls ATTN between edges. Its byte countdown uses 12 CPU
   clocks per pass, plus 142 clocks of loop overhead and the longer FF80
   read (Service Manual 2-131). The low countdown byte makes eight sweeps
   of 256 half-waves each. */
static double siren_clocks(unsigned half_waves) {
  unsigned delay = (half_waves - 1) % 256 + 1;
  return 12 * delay + 142 + 1.0 / 6;
}
static void render_siren(int16_t *samples, size_t count, unsigned rate,
                         uint64_t value, bool start, bool silent) {
  static unsigned half_waves;
  static double clocks;
  if (start) {
    half_waves = value & 0xffff;
    clocks = siren_clocks(half_waves);
  }
  double step = NP_AUDIO_HP75_CLOCK_HZ / rate;
  size_t i = 0;
  for (; i < count && half_waves; i++) {
    samples[i] = silent ? 0 : (half_waves & 1) ? -HP75_AMPLITUDE : HP75_AMPLITUDE;
    clocks -= step;
    while (clocks <= 0 && --half_waves)
      clocks += siren_clocks(half_waves);
  }
  if (!half_waves) {
    memset(samples + i, 0, (count - i) * sizeof(*samples));
    atomic_compare_exchange_strong(&command, &value, 0);
  }
}

void np_audio_render(int16_t *samples, size_t count, unsigned rate) {
  /* These counters belong exclusively to the output callback. The producer
     only publishes complete commands, never mutating playback counters. */
  static double phase;
  static uint64_t previous, remaining;
  static unsigned previous_rate;
  uint64_t value = atomic_load(&command);
  if (!rate || !value) {
    memset(samples, 0, count * sizeof(*samples));
    if (!value) previous = 0;
    return;
  }
  bool start = value != previous;
  previous = value;
  unsigned shape = value >> 62;
  bool silent = atomic_load(&muted) || atomic_load(&beep_disabled);
  if (shape == HP75_SIREN) {
    render_siren(samples, count, rate, value, start, silent);
    return;
  }
  unsigned duration = shape == HP75_TONE ? (value >> 21) & NP_AUDIO_HP75_MAX_TICKS
                                        : (value >> 36) & 4095;
  unsigned ticks_per_second = shape == HP75_TONE ? 16384 : 100;
  if (start) {
    phase = 0;
    remaining = ((uint64_t)duration * rate + ticks_per_second / 2) /
                ticks_per_second;
  } else if (previous_rate && previous_rate != rate)
    remaining = (remaining * rate + previous_rate / 2) / previous_rate;
  previous_rate = rate;
  double step = (value & FREQUENCY_MASK) / (100.0 * rate);
  int amplitude = shape == HP75_TONE ? HP75_AMPLITUDE : (value >> 21) & 32767;
  for (size_t i = 0; i < count; i++) {
    if (duration && !remaining) {
      memset(samples+i,0,(count-i)*sizeof(*samples));
      atomic_compare_exchange_strong(&command, &value, 0);
      return;
    }
    samples[i] = silent ? 0 : phase < 0.5 ? amplitude : -amplitude;
    phase += step;
    while (phase >= 1) phase -= 1;
    if (duration) remaining--;
  }
  if (duration && !remaining)
    atomic_compare_exchange_strong(&command, &value, 0);
}
