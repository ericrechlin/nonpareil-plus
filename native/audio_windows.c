/* SPDX-License-Identifier: GPL-2.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "audio.h"
static HWAVEOUT output;
static WAVEHDR headers[3];
static int16_t buffers[3][512];
bool np_audio_open(void) {
  if (output)
    return true;
  WAVEFORMATEX format = {WAVE_FORMAT_PCM, 1, 24000, 48000, 2, 16, 0};
  if (waveOutOpen(&output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) !=
      MMSYSERR_NOERROR) {
    output = NULL;
    return false;
  }
  for (unsigned i = 0; i < 3; i++) {
    headers[i] = (WAVEHDR){0};
    headers[i].lpData = (LPSTR)buffers[i];
    headers[i].dwBufferLength = sizeof buffers[i];
    if (waveOutPrepareHeader(output, &headers[i], sizeof headers[i]) !=
        MMSYSERR_NOERROR) {
      np_audio_close();
      return false;
    }
  }
  np_audio_mute(false);
  return true;
}
void np_audio_pump(void) {
  if (!output)
    return;
  for (unsigned i = 0; i < 3; i++)
    if (!(headers[i].dwFlags & WHDR_INQUEUE)) {
      np_audio_render(buffers[i], 512, 24000);
      waveOutWrite(output, &headers[i], sizeof headers[i]);
    }
}
void np_audio_flush(void) {
  if (output)
    waveOutReset(output);
}
void np_audio_close(void) {
  np_audio_silence();
  if (!output)
    return;
  waveOutReset(output);
  for (unsigned i = 0; i < 3; i++)
    if (headers[i].dwFlags & WHDR_PREPARED)
      waveOutUnprepareHeader(output, &headers[i], sizeof headers[i]);
  waveOutClose(output);
  output = NULL;
}
