/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The lifecycle tests exercise state IO on a host without bitmap or audio devices. */
#include "audio.h"
#include <android/bitmap.h>

bool np_audio_open(void) { return true; }
void np_audio_close(void) {}
void np_audio_pump(void) {}
void np_audio_flush(void) {}

int AndroidBitmap_getInfo(JNIEnv *env, jobject bitmap, AndroidBitmapInfo *info) {
    return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
}
int AndroidBitmap_lockPixels(JNIEnv *env, jobject bitmap, void **addr) {
    return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
}
int AndroidBitmap_unlockPixels(JNIEnv *env, jobject bitmap) {
    return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
}
