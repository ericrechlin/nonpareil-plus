/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "audio.h"
#include <aaudio/AAudio.h>
static AAudioStream *output;
static aaudio_data_callback_result_t samples(AAudioStream *stream, void *user,
                                             void *data, int32_t count) {
  np_audio_render(data, (size_t)count,
                  (unsigned)AAudioStream_getSampleRate(stream));
  return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
bool np_audio_open(void) {
  if (output)
    return true;
  AAudioStreamBuilder *builder = NULL;
  if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK)
    return false;
  AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
  AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
  AAudioStreamBuilder_setChannelCount(builder, 1);
  AAudioStreamBuilder_setSampleRate(builder, 24000);
  AAudioStreamBuilder_setDataCallback(builder, samples, NULL);
  aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &output);
  AAudioStreamBuilder_delete(builder);
  if (result != AAUDIO_OK) {
    output = NULL;
    return false;
  }
  if (AAudioStream_requestStart(output) != AAUDIO_OK) {
    AAudioStream_close(output);
    output = NULL;
    return false;
  }
  np_audio_mute(false);
  return true;
}
void np_audio_close(void) {
  if (output) {
    AAudioStream_requestStop(output);
    AAudioStream_close(output);
    output = NULL;
  }
}
void np_audio_flush(void) {
  if (output) {
    np_audio_close();
    np_audio_open();
  }
}
void np_audio_pump(void) {
  if(output && AAudioStream_getState(output)==AAUDIO_STREAM_STATE_DISCONNECTED) {
    np_audio_close();np_audio_open();
  }
}
