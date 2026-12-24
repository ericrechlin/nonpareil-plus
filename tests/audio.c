/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "audio.h"
#include "sound.h"
#include <math.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "audio line %d: %s\n", __LINE__, #x);                    \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static void physical(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 5000);
}
int main(int argc, char **argv) {
  int16_t pcm[24000];
  np_audio_mute(false);
  int id = synth_sound(1000, 0.1, 0, squarewave_waveform_table, 2);
  CHECK(id >= 0);
  np_audio_render(pcm, 24000, 24000);
  unsigned changes = 0;
  for (unsigned i = 0; i < 24000; i++) {
    CHECK(pcm[i] == 3276 || pcm[i] == -3276);
    if (i && pcm[i] != pcm[i - 1])
      changes++;
  }
  CHECK(changes >= 1999 && changes <= 2001);
  np_audio_mute(true);
  np_audio_render(pcm, 24000, 24000);
  for (unsigned i = 0; i < 24000; i++)
    CHECK(!pcm[i]);
  np_audio_mute(false);
  np_audio_allow_beep(false);
  unsigned muted_events = np_audio_events();
  int muted_tone = synth_sound(800, 0.4, 0.01, squarewave_waveform_table, 2);
  CHECK(muted_tone >= 0 && np_audio_events() == muted_events + 1);
  np_audio_mute(false); /* Resuming the emulator does not override Allow Beep. */
  np_audio_render(pcm, 24000, 24000);
  for (unsigned i = 0; i < 24000; i++)
    CHECK(!pcm[i]);
  np_audio_allow_beep(true);
  np_audio_render(pcm, 24000, 24000);
  for (unsigned i = 0; i < 24000; i++)
    CHECK(!pcm[i]); /* The finite tone already expired. */
  int next = synth_sound(2000, 0.1, 0, squarewave_waveform_table, 2);
  CHECK(next != id);
  CHECK(!stop_sound(id));
  CHECK(stop_sound(next));
  np_audio_render(pcm, 24000, 24000);
  for (unsigned i = 0; i < 24000; i++)
    CHECK(!pcm[i]);
  CHECK(synth_sound(NAN,0.1,0,squarewave_waveform_table,2)<0);
  CHECK(synth_sound(INFINITY,0.1,0,squarewave_waveform_table,2)<0);
  CHECK(synth_sound(1000,NAN,0,squarewave_waveform_table,2)<0);
  CHECK(synth_sound(1000,0.1,NAN,squarewave_waveform_table,2)<0);
  CHECK(synth_sound(1000,0.1,INFINITY,squarewave_waveform_table,2)<0);
  CHECK(synth_sound(1000,0.1,-1,squarewave_waveform_table,2)<0);
  CHECK(synth_sound(1000,0.1,41,squarewave_waveform_table,2)<0);
  /* HP-01 original Owner's Guide specifies 2.5 seconds. Finite commands
     must reach PCM, then expire without a running simulator timer. */
  CHECK(synth_sound(4000,0.4,2.5,squarewave_waveform_table,2)>=0);
  for(int block=0;block<2;block++) {
    np_audio_render(pcm,24000,24000);
    for(unsigned i=0;i<24000;i++)CHECK(pcm[i]!=0);
  }
  np_audio_render(pcm,24000,24000);
  for(unsigned i=0;i<24000;i++)CHECK(i<12000 ? pcm[i]!=0 : pcm[i]==0);
  np_audio_render(pcm,24000,24000);
  for(unsigned i=0;i<24000;i++)CHECK(pcm[i]==0);
  CHECK(synth_sound(1000,0.4,0.01,squarewave_waveform_table,2)>=0);
  np_audio_mute(true);np_audio_render(pcm,24000,24000);np_audio_mute(false);
  np_audio_render(pcm,24000,24000);
  for(unsigned i=0;i<24000;i++)CHECK(pcm[i]==0);
  int finite=synth_sound(1000,0.4,2.5,squarewave_waveform_table,2);
  CHECK(finite>=0);np_audio_render(pcm,100,24000);np_audio_silence();
  np_audio_render(pcm,24000,24000);
  for(unsigned i=0;i<24000;i++)CHECK(pcm[i]==0);
  CHECK(!stop_sound(finite));
  int infinite=synth_sound(1000,0.4,0,squarewave_waveform_table,2);
  for(int block=0;block<4;block++)np_audio_render(pcm,24000,24000);
  for(unsigned i=0;i<24000;i++)CHECK(pcm[i]!=0);
  CHECK(stop_sound(infinite));
  if (argc == 2) {
    np_app *a = np_open(argv[1]);
    CHECK(a && np_beep_supported(a));
    sim_advance(a->sim, 100000);
    np_key(a, 8, true);
    np_key(a, 8, false);
    sim_advance(a->sim, 10000);
    unsigned before = np_audio_events();
    np_audio_allow_beep(false);
    physical(a, 32);
    physical(a, 4);
    for (char *p = "beep"; *p; p++) {
      np_key(a, *p, true);
      sim_advance(a->sim, 1000);
      np_key(a, *p, false);
      sim_advance(a->sim, 5000);
    }
    physical(a, 4);
    sim_advance(a->sim, 100000);
    CHECK(np_audio_events() > before);
    np_audio_render(pcm, 24000, 24000);
    for (unsigned i = 0; i < 24000; i++) CHECK(!pcm[i]);
    np_audio_allow_beep(true);
    np_close(a);
  }
  return 0;
}
