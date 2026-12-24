/* SPDX-License-Identifier: GPL-2.0-or-later
 * Host test for MainActivity.installBundle's trial-open / close sequence.
 * Count output-stream ownership at the boundary to the device audio backend.
 */
#include "app.h"
#include "audio.h"
#include <jni.h>
#include <stdint.h>
#include <stdio.h>

JNIEXPORT void JNICALL Java_org_nonpareil_plus_MainActivity_audioOpen(JNIEnv *, jclass);
JNIEXPORT void JNICALL Java_org_nonpareil_plus_MainActivity_close(JNIEnv *, jclass, jlong);

static bool output_open;
bool np_audio_open(void) {
  return output_open = true;
}
void np_audio_close(void) {
  output_open = false;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: %s ACTIVE_KML TRIAL_KML\n", argv[0]);
    return 2;
  }
  np_app *active = np_open(argv[1]);
  if (!active) return 2;
  Java_org_nonpareil_plus_MainActivity_audioOpen(NULL, NULL);
  np_app *trial = np_open(argv[2]);
  if (!trial || !output_open) return 2;
  Java_org_nonpareil_plus_MainActivity_close(NULL, NULL, (jlong)(intptr_t)trial);
  bool retained = output_open;
  printf("after trial close: active model=%s, output stream %s\n",
         active->kml->model, retained ? "open" : "closed");
  Java_org_nonpareil_plus_MainActivity_close(NULL, NULL, (jlong)(intptr_t)active);
  return retained && !output_open ? 0 : 1;
}
