/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Sound for the Qt front end on macOS: Audio Queue playback, driven by the same pump the Windows,
   Linux and Android front ends use: the GUI thread asks the core for samples (np_audio_render)
   whenever a buffer has finished, so the core's audio state is only ever touched from one thread.
   Mono, 16 bit, 24 kHz, as the Windows output. */
#include "../audio.h"
#include "qt_bridge.h"
#include <AudioToolbox/AudioToolbox.h>
#include <stdatomic.h>
#include <string.h>

enum { NPQ_AUDIO_RATE = 24000, NPQ_AUDIO_BLOCK = 512, NPQ_AUDIO_BUFFERS = 3 };
static AudioQueueRef queue;
static AudioQueueBufferRef buffers[NPQ_AUDIO_BUFFERS];
static atomic_int busy[NPQ_AUDIO_BUFFERS];

static void bufferDone(void *user, AudioQueueRef q, AudioQueueBufferRef buf) {
  (void)user;
  (void)q;
  int index = (int)(intptr_t)buf->mUserData;
  if (index >= 0 && index < NPQ_AUDIO_BUFFERS) atomic_store(&busy[index], 0);
}

bool np_audio_open(void) {
  if (queue) return true;
  AudioStreamBasicDescription format;
  memset(&format, 0, sizeof format);
  format.mSampleRate = NPQ_AUDIO_RATE;
  format.mFormatID = kAudioFormatLinearPCM;
  format.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
  format.mBytesPerPacket = 2;
  format.mFramesPerPacket = 1;
  format.mBytesPerFrame = 2;
  format.mChannelsPerFrame = 1;
  format.mBitsPerChannel = 16;
  if (AudioQueueNewOutput(&format, bufferDone, NULL, NULL, NULL, 0, &queue) != noErr) {
    queue = NULL;
    return false;
  }
  for (int i = 0; i < NPQ_AUDIO_BUFFERS; i++) {
    if (AudioQueueAllocateBuffer(queue, NPQ_AUDIO_BLOCK * sizeof(int16_t), &buffers[i]) != noErr) {
      np_audio_close();
      return false;
    }
    buffers[i]->mUserData = (void *)(intptr_t)i;
    atomic_store(&busy[i], 0);
  }
  if (AudioQueueStart(queue, NULL) != noErr) {
    np_audio_close();
    return false;
  }
  np_audio_mute(false);
  return true;
}

void np_audio_pump(void) {
  if (!queue) return;
  for (int i = 0; i < NPQ_AUDIO_BUFFERS; i++) {
    if (atomic_load(&busy[i])) continue;
    int16_t samples[NPQ_AUDIO_BLOCK];
    np_audio_render(samples, NPQ_AUDIO_BLOCK, NPQ_AUDIO_RATE);
    memcpy(buffers[i]->mAudioData, samples, sizeof samples);
    buffers[i]->mAudioDataByteSize = sizeof samples;
    atomic_store(&busy[i], 1);
    if (AudioQueueEnqueueBuffer(queue, buffers[i], 0, NULL) != noErr) {
      atomic_store(&busy[i], 0);
      np_audio_close();
      return;
    }
  }
}

void np_audio_flush(void) {
  if (queue) AudioQueueReset(queue);
}

void np_audio_close(void) {
  np_audio_silence();
  if (!queue) return;
  AudioQueueStop(queue, true);
  AudioQueueDispose(queue, true);
  queue = NULL;
  for (int i = 0; i < NPQ_AUDIO_BUFFERS; i++) {
    buffers[i] = NULL;
    atomic_store(&busy[i], 0);
  }
}

bool npq_audio_start(void) { return np_audio_open(); }
void npq_audio_stop(void) { np_audio_close(); }
void npq_audio_pump(void) { np_audio_pump(); }
