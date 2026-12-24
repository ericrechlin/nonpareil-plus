/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sound for the Qt front end on Linux: PulseAudio's simple API (works on PipeWire's pulse server too),
   driven by the same pump the Windows and Android front ends use: the GUI thread asks the core for
   samples (np_audio_render) whenever the server's buffer has room, so the core's audio state is only
   ever touched from one thread. Mono, 16 bit, 24 kHz, as the Windows output. */
#include "../audio.h"
#include "qt_bridge.h"
#include <pulse/simple.h>
#include <pulse/error.h>
#include <stddef.h>

enum { NPQ_AUDIO_RATE = 24000, NPQ_AUDIO_BLOCK = 512, NPQ_AUDIO_LATENCY_US = 70000 };
static pa_simple *stream;

bool np_audio_open(void) {
  if (stream) return true;
  static const pa_sample_spec spec = {PA_SAMPLE_S16LE, NPQ_AUDIO_RATE, 1};
  pa_buffer_attr attr = {(uint32_t)-1, (uint32_t)-1, (uint32_t)-1, (uint32_t)-1, (uint32_t)-1};
  attr.tlength = pa_usec_to_bytes(120000, &spec);
  attr.prebuf = 0;   /* start playing at once: the pump keeps only about 70 ms queued, less than the default prebuffer */
  int error = 0;
  stream = pa_simple_new(NULL, "Nonpareil+", PA_STREAM_PLAYBACK, NULL, "calculator", &spec, NULL, &attr, &error);
  if (!stream) return false;
  np_audio_mute(false);
  return true;
}

void np_audio_pump(void) {
  if (!stream) return;
  int error = 0;
  /* Write only while less than the target is queued, so a write never waits for the server. */
  for (int blocks = 0; blocks < 4; blocks++) {
    pa_usec_t queued = pa_simple_get_latency(stream, &error);
    if (queued == (pa_usec_t)-1 || queued >= NPQ_AUDIO_LATENCY_US) break;
    int16_t samples[NPQ_AUDIO_BLOCK];
    np_audio_render(samples, NPQ_AUDIO_BLOCK, NPQ_AUDIO_RATE);
    if (pa_simple_write(stream, samples, sizeof samples, &error) < 0) { np_audio_close(); return; }
  }
}

void np_audio_flush(void) {
  int error = 0;
  if (stream) pa_simple_flush(stream, &error);
}

void np_audio_close(void) {
  np_audio_silence();
  if (!stream) return;
  pa_simple_free(stream);
  stream = NULL;
}

bool npq_audio_start(void) { return np_audio_open(); }
void npq_audio_stop(void) { np_audio_close(); }
void npq_audio_pump(void) { np_audio_pump(); }
