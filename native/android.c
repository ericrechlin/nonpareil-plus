/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "user_registers.h"
#include "debug_view.h"
#include "firmware.h"
#include "program_listing.h"
#include "panamatik.h"
#include "hp41_ports.h"
#include "hp75_load_list.h"
#include "hp75_ports.h"
#include "hp75_screen_fonts.h"
#include "hp41_font.h"
#include "proc_capricorn.h"
#include "display_value.h"
#include "program_loader.h"
#include "program_editor.h"
#include "program_mnemonic_catalog.h"
#include "face.h"
#include "face_raster.h"
#include "overlay.h"
#include "paper_text.h"
#include "paper_render.h"
#include "atomic_file.h"
#include <errno.h>
#include <math.h>
#include "resample.h"
#include "card_library.h"
#include "program_library.h"
#include "pause_notice.h"
#include "hp41_ports.h"
#include "hp41_power.h"
#include "hp41_rom.h"
#include "hp41_module_browser.h"
#include "hp_docs.h"
#include "back_diagram.h"
#include <fcntl.h>
#include <unistd.h>
#include "arch.h"
#include "audio.h"
#include "debug.h"
#include "trace.h"
#include "breakpoint.h"
#include "hp41_program.h"
#include "hp41_card.h"
#include "module_info.h"
#include "memory_edit.h"
#include "dis_dialect.h"
#include "hpil_tcp.h"
#include "infrared_udp.h"
#include "state_io.h"
#include "skin_switch.h"
#include <android/bitmap.h>
#include <jni.h>
#include <string.h>
#include <stdlib.h>
static jstring latin1_string(JNIEnv *e,const char *text);
static jstring utf8_string(JNIEnv *e,const char *text);
#define JNI(name) Java_org_nonpareil_plus_MainActivity_##name
#include "android_registers.h"
#include "nut_ram.h"
#include "flag_info.h"
#include "android_card_band.h"
#include "win32_paste.h" /* Shared physical-key pacing used by Win32 paste. */

/* The activity runs clipboard input and frames on the same UI thread. */
static np_win_paste android_paste;
static np_app *android_paste_owner;
static void cancel_paste(np_app *app) {
  if (android_paste_owner == app) {
    np_wp_cancel(&android_paste, app, NULL);
    android_paste_owner = NULL;
  }
}
JNIEXPORT jstring JNICALL JNI(beginPaste)(JNIEnv *e, jclass c, jlong h, jbyteArray bytes, jlong now) {
  np_app *app = (np_app *)(intptr_t)h;
  if (!app || !sim_running(app->sim))
    return utf8_string(e, "Resume the calculator before pasting.");
  if (android_paste_owner)
    return utf8_string(e, "A paste is already in progress.");
  if (app->slide.sw >= 0)
    return utf8_string(e, "Finish the switch gesture before pasting.");
  jsize length = bytes ? (*e)->GetArrayLength(e, bytes) : 0;
  if (length <= 0 || length > NP_PASTE_MAX_TEXT)
    return utf8_string(e, "Paste requires 1 to 4096 bytes of clipboard text.");
  char text[NP_PASTE_MAX_TEXT + 1], error[256];
  (*e)->GetByteArrayRegion(e, bytes, 0, length, (jbyte *)text);
  if ((*e)->ExceptionCheck(e)) return NULL;
  if (memchr(text, 0, (size_t)length))
    return utf8_string(e, "Clipboard text contains a null character.");
  text[length] = 0;
  if (!np_wp_begin(&android_paste, app, text, 1, now, error, sizeof error))
    return utf8_string(e, error);
  android_paste_owner = app;
  return NULL;
}
/* null while replaying, empty string on completion, reason on cancellation. */
JNIEXPORT jstring JNICALL JNI(pasteFrame)(JNIEnv *e, jclass c, jlong h, jlong now) {
  np_app *app = (np_app *)(intptr_t)h;
  if (android_paste_owner != app) return utf8_string(e, "");
  int status = np_wp_tick(&android_paste, app, 1, now);
  if (status == NP_WP_ACTIVE) return NULL;
  android_paste_owner = NULL;
  return utf8_string(e, status == NP_WP_CANCELLED ? android_paste.reason : "");
}
JNIEXPORT void JNICALL JNI(cancelPaste)(JNIEnv *e, jclass c, jlong h) {
  cancel_paste((np_app *)(intptr_t)h);
}

JNIEXPORT jlong JNICALL JNI(open)(JNIEnv *e, jclass c, jstring path) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  if (!p) return 0;
  np_app *a = np_open(p);
  if (a) a->touch_key_gutters = true;
  (*e)->ReleaseStringUTFChars(e, path, p);
  return (jlong)(intptr_t)a;
}
/* The view sets every face's size before drawing it, so faces open as a
 * thumbnail and are painted once, at the view's size (np_set_open_preview). */
JNIEXPORT void JNICALL JNI(setOpenPreview)(JNIEnv *e, jclass c, jboolean on) {
  np_set_open_preview(on);
}
/* The faceplate of the model's standard face at its design ratio, the longer side `side`
 * pixels, without display contents: the shortcut icon when the window shows the other
 * orientation, painted without laying the live face out twice more. ARGB, then
 * the width and the height in the last two entries; NULL when there is no face. */
JNIEXPORT jintArray JNICALL JNI(faceIcon)(JNIEnv *e, jclass c, jlong h, jint side) {
  np_app *a = (np_app *)(intptr_t)h;
  const np_face *f = a ? a->face_standard : NULL;
  if (!f || side < NP_FACE_MIN_SIZE)
    return NULL;
  int dw = np_face_design_width(f), dh = np_face_design_height(f);
  double k = (double)side / (dw > dh ? dw : dh);
  int w = (int)lround(dw * k), hh = (int)lround(dh * k);
  if (w < NP_FACE_MIN_SIZE) w = NP_FACE_MIN_SIZE;
  if (hh < NP_FACE_MIN_SIZE) hh = NP_FACE_MIN_SIZE;
  np_face_layout L;
  if (!np_face_resolve(f, w, hh, &L))
    return NULL;
  uint32_t *px = malloc((size_t)w * hh * 4);
  jintArray out = NULL;
  if (px && np_face_paint(f, &L, px)) {
    for (size_t i = 0; i < (size_t)w * hh; i++)
      px[i] |= 0xff000000u;
    out = (*e)->NewIntArray(e, (jsize)((size_t)w * hh + 2));
    if (out) {
      (*e)->SetIntArrayRegion(e, out, 0, w * hh, (const jint *)px);
      jint size[2] = {w, hh};
      (*e)->SetIntArrayRegion(e, out, w * hh, 2, size);
    }
  }
  free(px);
  np_face_layout_free(&L);
  return out;
}
/* A skin-only bundle has no NCD beside its KML; rom is the app's own. */
JNIEXPORT jlong JNICALL JNI(openRom)(JNIEnv *e, jclass c, jstring path, jstring rom) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  if (!p) return 0;
  const char *r = rom ? (*e)->GetStringUTFChars(e, rom, NULL) : NULL;
  np_app *a = np_open_rom(p, r);
  if (a) a->touch_key_gutters = true;
  if (r) (*e)->ReleaseStringUTFChars(e, rom, r);
  (*e)->ReleaseStringUTFChars(e, path, p);
  return (jlong)(intptr_t)a;
}
JNIEXPORT jstring JNICALL JNI(openError)(JNIEnv *e,jclass c) {
  return (*e)->NewStringUTF(e,np_open_error());
}
JNIEXPORT void JNICALL JNI(audioOpen)(JNIEnv *e,jclass c) { np_audio_silence(); np_audio_open(); }
JNIEXPORT void JNICALL JNI(close)(JNIEnv *e, jclass c, jlong h) {
  cancel_paste((np_app *)(intptr_t)h);
  np_ar_close((np_app *)(intptr_t)h);
  np_close((np_app *)(intptr_t)h);
  if (!np_apps_open()) {
    np_audio_silence();
    np_audio_close();
  }
}
JNIEXPORT jint JNICALL JNI(width)(JNIEnv *e, jclass c, jlong h) {
  return ((np_app *)(intptr_t)h)->width;
}
JNIEXPORT jint JNICALL JNI(height)(JNIEnv *e, jclass c, jlong h) {
  return ((np_app *)(intptr_t)h)->height;
}
/* Advances the simulation; called from the activity's frame callback so the
 * calculator keeps running while another page covers the calculator view. */
JNIEXPORT void JNICALL JNI(tick)(JNIEnv *e, jclass c, jlong h,
                                 jdouble seconds) {
  np_app *a = (np_app *)(intptr_t)h;
  np_tick(a, seconds);
  np_audio_pump();
}

/* A face whose printhead moves prints its own paper (paint_moving_paper
 * in native/paper_render.c), in the ink and the HP printer font paperStyle chose, as
 * Win32's animated_paper_font does. render() lends its JNIEnv to the font for the
 * length of np_render, on the thread that draws the face. */
static JNIEnv *render_env;
static jclass render_class;
static bool android_paper_font(const np_app *a, unsigned first, int lines, int samples,
                               uint32_t *pixels) {
  JNIEnv *e = render_env;
  if (!e || !a->paper || lines <= 0 || samples <= 0)
    return false;
  static jmethodID band;
  if (!band)
    band = (*e)->GetStaticMethodID(e, render_class, "paperFontBand", "(JIII)[B");
  if (!band) {
    (*e)->ExceptionClear(e);
    return false;
  }
  int width = NP_PAPER_WIDTH * samples, slot = NP_PAPER_SLOT_ROWS * samples;
  jbyteArray cover = (*e)->CallStaticObjectMethod(e, render_class, band, (jlong)(intptr_t)a,
                                                  (jint)first, (jint)lines, (jint)samples);
  if ((*e)->ExceptionCheck(e)) {
    (*e)->ExceptionClear(e);
    return false;
  }
  if (!cover)
    return false;
  jbyte *font = (*e)->GetArrayLength(e, cover) == width * slot * lines
                  ? (*e)->GetByteArrayElements(e, cover, NULL) : NULL;
  if (!font) {
    (*e)->DeleteLocalRef(e, cover);
    return false;
  }
  /* The ROM dots show where the font draws nothing, as on the rest of Android's
     paper (PaperCells.withoutFontCells): a line that is not text, a blank-glyph cell. */
  np_paper_font_compose(a, first, lines, samples, (const uint8_t *)font, pixels);
  (*e)->ReleaseByteArrayElements(e, cover, font, JNI_ABORT);
  (*e)->DeleteLocalRef(e, cover);
  return true;
}
JNIEXPORT void JNICALL JNI(paperStyle)(JNIEnv *e, jclass c, jlong h, jboolean blue,
                                       jboolean font) {
  np_app *a = (np_app *)(intptr_t)h;
  if (!a)
    return;
  if (a->paper_blue != (bool)blue || (a->paper_font_raster != NULL) != (bool)font) {
    a->paper_blue = blue;
    a->paper_font_raster = font ? android_paper_font : NULL;
    a->paper_dirty = true;
  }
}

/* Copies the current calculator frame into the bitmap when it changed. */
JNIEXPORT jboolean JNICALL JNI(needsDraw)(JNIEnv *e, jclass c, jlong h) {
  return np_needs_draw((np_app *)(intptr_t)h);
}

JNIEXPORT void JNICALL JNI(render)(JNIEnv *e, jclass c, jlong h,
                                   jobject bitmap) {
  np_app *a = (np_app *)(intptr_t)h;
  render_env = e;
  render_class = c;
  bool changed = np_render(a);
  render_env = NULL;
  if (!changed)
    return;
  AndroidBitmapInfo info;
  void *data;
  if (AndroidBitmap_getInfo(e, bitmap, &info) !=
          ANDROID_BITMAP_RESULT_SUCCESS ||
      info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
      info.width != a->width || info.height != a->height)
    return;
  if (AndroidBitmap_lockPixels(e, bitmap, &data) !=
      ANDROID_BITMAP_RESULT_SUCCESS)
    return;
  for (int y = 0; y < a->height; y++) {
    unsigned char *p = (unsigned char *)data + y * info.stride;
    for (int x = 0; x < a->width; x++) {
      uint32_t v = a->pixels[y * a->width + x];
      /* Canvas expects premultiplied RGBA in an ARGB_8888 bitmap. */
      unsigned alpha = v >> 24;
      p[x * 4] = (((v >> 16) & 255) * alpha + 127) / 255;
      p[x * 4 + 1] = (((v >> 8) & 255) * alpha + 127) / 255;
      p[x * 4 + 2] = ((v & 255) * alpha + 127) / 255;
      p[x * 4 + 3] = alpha;
    }
  }
  AndroidBitmap_unlockPixels(e, bitmap);
}
/* Adaptive faces (doc/native/adaptive-skins-poc.md): the view renders them at
 * its own pixel size instead of scaling the bitmap. */
JNIEXPORT jboolean JNICALL JNI(adaptive)(JNIEnv *e, jclass c, jlong h) {
  return np_is_adaptive((np_app *)(intptr_t)h);
}
JNIEXPORT jboolean JNICALL JNI(setRenderSize)(JNIEnv *e, jclass c, jlong h,
                                              jint width, jint height) {
  return np_set_render_size((np_app *)(intptr_t)h, width, height);
}
/* np_render_size_kept (0, 1, or 2 while painted ahead). */
JNIEXPORT jint JNICALL JNI(renderSizeKept)(JNIEnv *e, jclass c, jlong h,
                                           jint width, jint height) {
  return np_render_size_kept((np_app *)(intptr_t)h, width, height);
}
/* np_paint_ahead, the other orientation's faceplate in the background. */
JNIEXPORT jboolean JNICALL JNI(paintAhead)(JNIEnv *e, jclass c, jlong h,
                                           jint width, jint height) {
  return np_paint_ahead((np_app *)(intptr_t)h, width, height);
}
/* np_paint_soon, a zoom step's faceplate off the UI thread at its priority. */
JNIEXPORT jboolean JNICALL JNI(paintSoon)(JNIEnv *e, jclass c, jlong h, jint width, jint height) {
  return np_paint_soon((np_app *)(intptr_t)h, width, height);
}
/* np_face_rect as {x, y, w, h, 'L' | 'P'}, or null
 * (a bitmap skin, or a refused size): what the view needs to stretch the
 * raster it already holds while the splitter is dragged. */
JNIEXPORT jintArray JNICALL JNI(faceRect)(JNIEnv *e, jclass c, jlong h,
                                          jint width, jint height) {
  int rect[5];
  if (!np_face_rect((np_app *)(intptr_t)h, width, height, rect))
    return NULL;
  jintArray result = (*e)->NewIntArray(e, 5);
  if (result)
    (*e)->SetIntArrayRegion(e, result, 0, 5, (const jint *)rect);
  return result;
}
/* 0.16: lock 0 (the view's shape chooses), 'L' or 'P'; the
 * locked face is shown at its design size (the next draw re-lays it out). */
JNIEXPORT void JNICALL JNI(setOrientationLock)(JNIEnv *e, jclass c, jlong h, jint lock) {
  (void)e; (void)c;
  np_set_orientation_lock((np_app *)(intptr_t)h, (char)lock);
  np_show_locked_face((np_app *)(intptr_t)h);
}
JNIEXPORT jint JNICALL JNI(orientationLock)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c; return np_orientation_lock((np_app *)(intptr_t)h);
}
JNIEXPORT jboolean JNICALL JNI(magnifyDisplay)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  return np_magnify((np_app *)(intptr_t)h);
}
JNIEXPORT void JNICALL JNI(setMagnifyDisplay)(JNIEnv *e, jclass c, jlong h, jboolean on) {
  (void)e; (void)c;
  np_set_magnify((np_app *)(intptr_t)h, on);
}
/* Each orientation's Magnify Display choice ('L' or 'P'), and the
 * orientation shown. */
JNIEXPORT void JNICALL JNI(setMagnifyOrientation)(JNIEnv *e, jclass c, jlong h, jchar orientation, jboolean on) {
  (void)e; (void)c;
  np_set_magnify_orientation((np_app *)(intptr_t)h, (char)orientation, on);
}
/* View > Preferences > Compact mode (np_set_compact). */
JNIEXPORT jboolean JNICALL JNI(hasCompact)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  return np_has_compact((np_app *)(intptr_t)h);
}
JNIEXPORT jboolean JNICALL JNI(compact)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  return np_compact((np_app *)(intptr_t)h);
}
JNIEXPORT void JNICALL JNI(setCompact)(JNIEnv *e, jclass c, jlong h, jboolean on) {
  (void)e; (void)c;
  np_set_compact((np_app *)(intptr_t)h, on);
}
/* Help > HP documentation (np_docs_text, hp_docs.h). */
JNIEXPORT jstring JNICALL JNI(docs)(JNIEnv *e, jclass c, jlong h) {
  (void)c;
  static char text[NP_DOCS_TEXT_MAX];
  np_docs_text((np_app *)(intptr_t)h, text, sizeof text);
  return (*e)->NewStringUTF(e, text);
}
/* Help > Show keyboard mappings (np_set_keymap_labels). */
JNIEXPORT jboolean JNICALL JNI(hasKeymapLabels)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  return np_has_keymap_labels((np_app *)(intptr_t)h);
}
JNIEXPORT jboolean JNICALL JNI(keymapLabels)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  return np_keymap_labels((np_app *)(intptr_t)h);
}
JNIEXPORT void JNICALL JNI(setKeymapLabels)(JNIEnv *e, jclass c, jlong h, jboolean on) {
  (void)e; (void)c;
  np_set_keymap_labels((np_app *)(intptr_t)h, on);
}
JNIEXPORT jchar JNICALL JNI(shownOrientation)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  return (jchar)np_shown_orientation((np_app *)(intptr_t)h);
}
JNIEXPORT jint JNICALL JNI(visibleFaceOrientation)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  np_app *a = (np_app *)(intptr_t)h;
  if (!a || !a->face) return 0;
  return np_face_design_width(a->face) >= np_face_design_height(a->face) ? 'L' : 'P';
}
/* View > Overlay (native/overlay.h), for the HP-41 and the Voyagers.
 * The names are the library's catalog; a choice returns null, or the reason it could not be shown. */
JNIEXPORT jboolean JNICALL JNI(overlayAvailable)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c; np_app *a = (np_app *)(intptr_t)h; return a && np_is_adaptive(a) && np_overlay_available(a);
}
/* The overlays are files, assets/overlays copied to the app's files; the
   activity opens the index before a calculator opens. Null when it is read, else why not. */
JNIEXPORT jstring JNICALL JNI(overlayLibraryOpen)(JNIEnv *e, jclass c, jstring index) {
  (void)c; char error[512] = "";
  const char *path = index ? (*e)->GetStringUTFChars(e, index, NULL) : NULL;
  bool ok = path && np_overlay_library_open(path, error, sizeof error);
  if (path) (*e)->ReleaseStringUTFChars(e, index, path);
  return ok ? NULL : (*e)->NewStringUTF(e, *error ? error : "The overlay index cannot be read.");
}
JNIEXPORT jint JNICALL JNI(overlayCount)(JNIEnv *e, jclass c) { (void)e; (void)c; return (jint)np_overlay_count(); }
JNIEXPORT jstring JNICALL JNI(overlayName)(JNIEnv *e, jclass c, jint i) {
  (void)c; const np_overlay_entry *o = i >= 0 ? np_overlay_entry_at((size_t)i) : NULL;
  return (*e)->NewStringUTF(e, o ? o->name : "");
}
JNIEXPORT jstring JNICALL JNI(overlayGroup)(JNIEnv *e, jclass c, jint i) {   /* "" at the top level */
  (void)c; const np_overlay_entry *o = i >= 0 ? np_overlay_entry_at((size_t)i) : NULL;
  return (*e)->NewStringUTF(e, o && o->group ? o->group : "");
}
JNIEXPORT jint JNICALL JNI(overlayGroupCount)(JNIEnv *e, jclass c) { (void)e; (void)c; return (jint)np_overlay_group_count(); }
/* The open calculator's overlays only (its keyboard's family, its model). */
JNIEXPORT jboolean JNICALL JNI(overlayFits)(JNIEnv *e, jclass c, jlong h, jint i) {
  (void)e; (void)c; return i >= 0 && np_overlay_entry_fits((np_app *)(intptr_t)h, (size_t)i);
}
JNIEXPORT jboolean JNICALL JNI(overlayGroupFits)(JNIEnv *e, jclass c, jlong h, jint g) {
  (void)e; (void)c; return g >= 0 && np_overlay_group_fits((np_app *)(intptr_t)h, (size_t)g);
}
JNIEXPORT jboolean JNICALL JNI(overlayMenuGrouped)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  return np_overlay_menu_grouped((np_app *)(intptr_t)h);
}
JNIEXPORT jstring JNICALL JNI(overlayGroupName)(JNIEnv *e, jclass c, jint g) {
  (void)c; return (*e)->NewStringUTF(e, g >= 0 ? np_overlay_group_name((size_t)g) : "");
}
/* The overlays made for the HP-41 modules plugged in: library indexes (View > Overlay lists them at its top level). */
JNIEXPORT jintArray JNICALL JNI(overlayModuleEntries)(JNIEnv *e, jclass c, jlong h) {
  (void)c; int items[16];
  size_t n = h ? np_overlay_module_entries((np_app *)(intptr_t)h, items, 16) : 0;
  jintArray out = (*e)->NewIntArray(e, (jsize)n);
  if (out && n) (*e)->SetIntArrayRegion(e, out, 0, (jsize)n, (const jint *)items);
  return out;
}
JNIEXPORT jint JNICALL JNI(overlayChoice)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c; return np_overlay_choice((np_app *)(intptr_t)h);
}
JNIEXPORT jstring JNICALL JNI(overlayChoose)(JNIEnv *e, jclass c, jlong h, jint index) {
  (void)c; char error[512];
  if (np_overlay_choose((np_app *)(intptr_t)h, index, error, sizeof error)) return NULL;
  return (*e)->NewStringUTF(e, *error ? error : "This overlay cannot be shown.");
}
JNIEXPORT jstring JNICALL JNI(overlayChooseText)(JNIEnv *e, jclass c, jlong h, jbyteArray bytes) {
  (void)c; char error[512];
  jsize n = (*e)->GetArrayLength(e, bytes);
  jbyte *text = (*e)->GetByteArrayElements(e, bytes, NULL);
  if (!text) return (*e)->NewStringUTF(e, "Out of memory.");
  bool ok = np_overlay_choose_text((np_app *)(intptr_t)h, (const char *)text, (size_t)n, error, sizeof error);
  (*e)->ReleaseByteArrayElements(e, bytes, text, JNI_ABORT);
  return ok ? NULL : (*e)->NewStringUTF(e, *error ? error : "This overlay cannot be shown.");
}
JNIEXPORT jint JNICALL JNI(standardOrientation)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c; return np_standard_orientation((np_app *)(intptr_t)h);
}
JNIEXPORT jboolean JNICALL JNI(twoOrientations)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c; return np_has_two_orientations((np_app *)(intptr_t)h);
}
/* The design size of the face a view of width x height
 * shows (the locked face when an orientation lock is set), so the view can
 * keep the face's default proportions instead of stretching to the screen
 * (Win32's Keep Proportions constrains the window; Android fits the face).
 * The face is picked for the view's whole area, as without
 * Keep Proportions, so rotating the phone switches portrait and landscape;
 * picked for the render size (the last face's own proportions) it never did. */
JNIEXPORT jintArray JNICALL JNI(designSize)(JNIEnv *e, jclass c, jlong h, jint width, jint height) {
  np_app *a = (np_app *)(intptr_t)h;
  if (!a || !a->face)
    return NULL;
  if (width <= 0 || height <= 0)
    width = a->width, height = a->height;
  const np_face *pick = np_face_pick(a->face, a->face_alt, width, height);
  if (a->orientation_lock && np_has_two_orientations(a))
    pick = np_face_design_width(a->face) >= np_face_design_height(a->face) ==
               (a->orientation_lock == 'L')
               ? a->face
               : a->face_alt;
  jint v[2] = {np_face_design_width(pick), np_face_design_height(pick)};
  jintArray result = (*e)->NewIntArray(e, 2);
  if (result)
    (*e)->SetIntArrayRegion(e, result, 0, 2, v);
  return result;
}
JNIEXPORT void JNICALL JNI(pointer)(JNIEnv *e, jclass c, jlong h, jint x,
                                    jint y, jboolean down) {
  np_pointer((np_app *)(intptr_t)h, x, y, down);
}
/* True when a press at skin pixel (x,y) would act on a key or switch:
   such touches press at once and never start a page swipe. */
JNIEXPORT jboolean JNICALL JNI(controlAt)(JNIEnv *e, jclass c, jlong h, jint x,
                                       jint y) {
  return np_control_at((np_app *)(intptr_t)h, x, y);
}
/* Paused notice (pause_notice.h): the shared key probes,
   wording and display time. */
JNIEXPORT jboolean JNICALL JNI(pointOnKey)(JNIEnv *e, jclass c, jlong h, jint x,
                                        jint y) {
  return np_point_on_key((np_app *)(intptr_t)h, x, y);
}
JNIEXPORT jboolean JNICALL JNI(hostKeyMapped)(JNIEnv *e, jclass c, jlong h,
                                           jint key) {
  return np_host_key_mapped((np_app *)(intptr_t)h, key);
}
JNIEXPORT jstring JNICALL JNI(pauseNoticeText)(JNIEnv *e, jclass c) {
  return (*e)->NewStringUTF(e, NP_PAUSE_NOTICE_TEXT);
}
JNIEXPORT jint JNICALL JNI(pauseNoticeMs)(JNIEnv *e, jclass c) {
  return (jint)NP_PAUSE_NOTICE_MS;
}
JNIEXPORT jboolean JNICALL JNI(rollover)(JNIEnv *e, jclass c, jlong h) {
  return np_has_rollover((np_app *)(intptr_t)h);
}
JNIEXPORT void JNICALL JNI(pointerId)(JNIEnv *e, jclass c, jlong h, jint id,
                                     jint x, jint y, jboolean down) {
  if (down) cancel_paste((np_app *)(intptr_t)h);
  np_pointer_id((np_app *)(intptr_t)h,id,x,y,down);
}
/* OFF/ON switches move only by a slide; the view sends
   the moves of a touch that went down on one. */
JNIEXPORT jboolean JNICALL JNI(powerSwitchAt)(JNIEnv *e, jclass c, jlong h, jint x, jint y) {
  return np_power_switch_at((np_app *)(intptr_t)h, x, y) >= 0;
}
JNIEXPORT void JNICALL JNI(pointerMove)(JNIEnv *e, jclass c, jlong h, jint id, jint x, jint y) {
  np_pointer_move((np_app *)(intptr_t)h, (unsigned)id, x, y);
}
JNIEXPORT jboolean JNICALL JNI(pointerHold)(JNIEnv *e, jclass c, jlong h, jint id) {
  return np_pointer_hold((np_app *)(intptr_t)h, (unsigned)id);
}
static jobjectArray strings(JNIEnv *e, const char **values, int n);
/* Program listings (native/program_loader.h): hook for the
   Android owner. Returns the result message; status via programStatus. */
static np_program android_listing;
static np_prog_report android_program_result;
static char *listing_utf8(JNIEnv *env, jstring input, char *error, size_t size) {
  jsize length = (*env)->GetStringLength(env, input);
  if (length > 262144) {
    snprintf(error, size, "Program listing exceeds 256 KiB.");
    return NULL;
  }
  unsigned char *bytes = malloc((size_t)length * 2 + 2);
  const jchar *chars = bytes ? (*env)->GetStringChars(env, input, NULL) : NULL;
  if (!chars) {
    free(bytes);
    snprintf(error, size, "Out of memory reading the listing.");
    return NULL;
  }
  bytes[0] = 0xff;
  bytes[1] = 0xfe;
  for (jsize i = 0; i < length; i++) {
    bytes[2 + 2 * i] = (unsigned char)chars[i];
    bytes[3 + 2 * i] = (unsigned char)(chars[i] >> 8);
  }
  (*env)->ReleaseStringChars(env, input, chars);
  char *text = np_listing_decode(bytes, (size_t)length * 2 + 2, error, size);
  free(bytes);
  return text;
}

JNIEXPORT jstring JNICALL JNI(programLoad)(JNIEnv *e, jclass c, jlong h,
                                         jstring text, jboolean clear) {
  char error[256] = "";
  char *utf = listing_utf8(e, text, error, sizeof error);
  memset(&android_program_result, 0, sizeof android_program_result);
  np_app *target = (np_app *)(intptr_t)h;
  if (!utf || !np_program_read_listing(utf, np_firmware_listing_model(target), false,
                                       &android_listing, error, sizeof error)) {
    android_program_result.status = NP_PROG_BAD_CODE;
    snprintf(android_program_result.message, sizeof android_program_result.message, "%s",
             error);
  } else {
    np_prog_options options = {.clear = clear != 0, .recover = true};
    np_program_load(target, &android_listing, &options, &android_program_result);
  }
  free(utf);
  return utf8_string(e, android_program_result.message);
}
JNIEXPORT jint JNICALL JNI(programStatus)(JNIEnv *e, jclass c) {
  return android_program_result.status;
}
/* Program Library (native/program_library.h): hooks for the Android
   owner. The packaged library is assets/programs/library.xml (with the
   listings beside it); open it from a filesystem copy. programLibraryJson
   gives the books and listings calculator h is offered, each with what it
   lacks if it is too large (JSON in program_library.h), or every listing
   keys entry index in, after CLEAR PRGM when clear, and returns the message
   (status via programStatus). The core can translate verified model pairs. */
JNIEXPORT jlong JNICALL JNI(programLibraryOpen)(JNIEnv *e, jclass c, jstring path) {
  const char *utf = (*e)->GetStringUTFChars(e, path, NULL);
  np_program_library *library = utf ? np_program_library_open(utf) : NULL;
  if (utf) (*e)->ReleaseStringUTFChars(e, path, utf);
  return (jlong)(intptr_t)library;
}
JNIEXPORT void JNICALL JNI(programLibraryClose)(JNIEnv *e, jclass c, jlong library) {
  np_program_library_close((np_program_library *)(intptr_t)library);
}
JNIEXPORT jstring JNICALL JNI(programLibraryJson)(JNIEnv *e, jclass c, jlong h, jlong library, jboolean every) {
  np_app *a = (np_app *)(intptr_t)h;
  char *json = np_program_library_json((np_program_library *)(intptr_t)library, a, every != 0);
  jstring out = (*e)->NewStringUTF(e, json ? json : "{\"model\":\"\",\"books\":[]}");
  free(json);
  return out;
}
JNIEXPORT jstring JNICALL JNI(programLibraryLoad)(JNIEnv *e, jclass c, jlong h, jlong library,
                                                 jint index, jboolean clear) {
  np_program_library *lib = (np_program_library *)(intptr_t)library;
  np_app *a = (np_app *)(intptr_t)h;
  if (index < 0 || !a || !a->kml) {
    memset(&android_program_result, 0, sizeof android_program_result);
    android_program_result.status = NP_PROG_MODEL_MISMATCH;
    snprintf(android_program_result.message, sizeof android_program_result.message,
             "No calculator is loaded for this listing.");
  } else {
    np_program_library_load(a, lib, (size_t)index, clear != 0, &android_program_result);
  }
  return (*e)->NewStringUTF(e, android_program_result.message);
}
/* The global labels of an HP-41 entry that are already in program memory, as "A", "B"; "" when none. */
JNIEXPORT jstring JNICALL JNI(programLibraryDuplicates)(JNIEnv *e, jclass c, jlong h, jlong library, jint index) {
  char names[128] = "";
  np_app *a = (np_app *)(intptr_t)h;
  if (index >= 0 && a && a->kml)
    np_program_library_duplicates(a, (np_program_library *)(intptr_t)library, (size_t)index, names, sizeof names);
  return (*e)->NewStringUTF(e, names);
}
/* Loads an HP-41 entry, taking the program that carries its global label out first when REPLACE. */
JNIEXPORT jstring JNICALL JNI(programLibraryLoadDup)(JNIEnv *e, jclass c, jlong h, jlong library,
                                                    jint index, jboolean replace) {
  np_app *a = (np_app *)(intptr_t)h;
  if (index < 0 || !a || !a->kml) {
    memset(&android_program_result, 0, sizeof android_program_result);
    android_program_result.status = NP_PROG_MODEL_MISMATCH;
    snprintf(android_program_result.message, sizeof android_program_result.message,
             "No calculator is loaded for this listing.");
  } else {
    np_program_library_load_dup(a, (np_program_library *)(intptr_t)library, (size_t)index, false,
                                replace ? NP_DUP_REPLACE : NP_DUP_KEEP_BOTH, &android_program_result);
  }
  return (*e)->NewStringUTF(e, android_program_result.message);
}
JNIEXPORT jstring JNICALL JNI(programLibraryPreview)(JNIEnv *e, jclass c, jlong h, jlong library,
                                                    jint index) {
  char preview[1500];
  bool ok = np_program_library_hp41_preview((np_app *)(intptr_t)h,
      (np_program_library *)(intptr_t)library, (size_t)index, preview + 1, sizeof preview - 1);
  preview[0] = ok ? '1' : '0';
  return (*e)->NewStringUTF(e, preview);
}
/* Program Memory (native/program_memory.h): the step
   viewer/editor, as the Win32 Tools window and the web Programs tab.
   progmemRead returns the bridge rows ("NN\tcodes\tmnemonic[\tu]"); its
   status and message come back through progmemStatus/progmemMessage.
   progmemMnemonic names one step's codes; progmemMnemonicChoices supplies
   the ROM-verified picker rows; progmemShift renumbers absolute
   branch targets after an edit ("ok", rows) or ("error", message);
   progmemApply parses the rows, snapshots the state to path, keys the
   program in through the calculator's keyboard and restores the snapshot
   when the readback verification fails. */
static np_progmem_report android_progmem_result;
JNIEXPORT jboolean JNICALL JNI(progmemSupported)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  return (np_capabilities(a) & NP_CAP_PROGRAM_MEMORY) != 0;
}
JNIEXPORT jboolean JNICALL JNI(progmemReadOnly)(JNIEnv *e, jclass c, jlong h) {
  return np_progmem_catalog_for((np_app *)(intptr_t)h) != NP_PROGMEM_NO_CATALOG;
}
JNIEXPORT jobjectArray JNICALL JNI(progmemCatalog)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  size_t count = np_progmem_catalog(a, NULL, 0);
  jclass cls = (*e)->FindClass(e, "java/lang/String");
  if (!cls) return NULL;
  jobjectArray result = (*e)->NewObjectArray(e, (jsize)count, cls, NULL);
  if (!result || !count) return result;

  np_program_info *programs = malloc(count * sizeof *programs);
  if (!programs) return NULL;
  np_progmem_catalog(a, programs, count);
  for (size_t i = 0; i < count; i++) {
    char label[96];
    if (programs[i].bytes)
      snprintf(label, sizeof label, "%s (%zu bytes)", programs[i].name, programs[i].bytes);
    else
      snprintf(label, sizeof label, "%s", programs[i].name);
    jstring value = utf8_string(e, label);
    if (!value) { result = NULL; break; }
    (*e)->SetObjectArrayElement(e, result, (jsize)i, value);
    (*e)->DeleteLocalRef(e, value);
  }
  free(programs);
  return result;
}
JNIEXPORT jstring JNICALL JNI(progmemView)(JNIEnv *e, jclass c, jlong h, jint index) {
  if (index < 0) return NULL;
  char *text = np_progmem_view((np_app *)(intptr_t)h, (size_t)index);
  jstring result = text ? latin1_string(e, text) : NULL;
  free(text);
  return result;
}
JNIEXPORT jstring JNICALL JNI(progmemHp55ShiftLabel)(JNIEnv *e, jclass c,
                                                    jstring codes, jstring previous) {
  if (!codes || !previous) return NULL;
  const char *code = (*e)->GetStringUTFChars(e, codes, NULL);
  if (!code) return NULL;
  const char *shift = (*e)->GetStringUTFChars(e, previous, NULL);
  char label[72];
  bool formatted = shift && np_progmem_hp55_shift_label(code, shift, label, sizeof label);
  if (shift) (*e)->ReleaseStringUTFChars(e, previous, shift);
  (*e)->ReleaseStringUTFChars(e, codes, code);
  return formatted ? utf8_string(e, label) : NULL;
}
JNIEXPORT jobjectArray JNICALL JNI(progmemMnemonicChoices)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  const char *model = np_active_model(a);
  size_t count = np_progmem_mnemonic_catalog_count(model);
  if (!count) return NULL;
  jclass cls = (*e)->FindClass(e, "java/lang/String");
  if (!cls) return NULL;
  jobjectArray choices = (*e)->NewObjectArray(e, (jsize)count, cls, NULL);
  if (!choices) return NULL;
  for (size_t i = 0; i < count; i++) {
    np_progmem_step step;
    if (!np_progmem_mnemonic_catalog_step(model, i, &step)) return NULL;
    char row[128];
    size_t used = (size_t)snprintf(row, sizeof row, "%zu\t", i + 1);
    for (int k = 0; k < step.count; k++)
      used += (size_t)snprintf(row + used, sizeof row - used, "%s%s",
                               k ? " " : "", step.code[k]);
    snprintf(row + used, sizeof row - used, "\t%s%s", step.mnemonic, step.user ? "\tu" : "");
    jstring value = utf8_string(e, row);
    if (!value) return NULL;
    (*e)->SetObjectArrayElement(e, choices, (jsize)i, value);
    (*e)->DeleteLocalRef(e, value);
    if ((*e)->ExceptionCheck(e)) return NULL;
  }
  return choices;
}
JNIEXPORT jstring JNICALL JNI(progmemCaps)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  static char text[256];
  text[0] = 0;
  np_progmem_caps caps;
  if (a && a->kml && np_progmem_caps_for(np_active_model(a), &caps) && caps.supported)
    snprintf(text, sizeof text, "%d\t%s\t%s", caps.max_steps, caps.branches,
             caps.note);
  return (*e)->NewStringUTF(e, text);
}
static void progmem_editor_rows(np_progmem_program *program, char *rows, size_t size) {
  if (np_progmem_mnemonic_catalog_count(program->model))
    for (int i = 0; i < program->count; i++) {
      np_progmem_step *step = &program->step[i];
      char label[sizeof step->mnemonic];
      if (np_progmem_mnemonic_label(program->model, step, label, sizeof label))
        snprintf(step->mnemonic, sizeof step->mnemonic, "%s", label);
    }
  np_progmem_rows(program, rows, size);
}
JNIEXPORT jstring JNICALL JNI(progmemRead)(JNIEnv *e, jclass c, jlong h) {
  static np_progmem_program program;
  static char rows[NP_PROG_MAX_STEPS * 96];
  memset(&android_progmem_result, 0, sizeof android_progmem_result);
  int n = np_progmem_read((np_app *)(intptr_t)h, &program,
                          &android_progmem_result);
  rows[0] = 0;
  if (n >= 0) progmem_editor_rows(&program, rows, sizeof rows);
  return utf8_string(e, rows);
}
JNIEXPORT jint JNICALL JNI(progmemStatus)(JNIEnv *e, jclass c) {
  return android_progmem_result.status;
}
JNIEXPORT jstring JNICALL JNI(progmemMessage)(JNIEnv *e, jclass c) {
  return (*e)->NewStringUTF(e, android_progmem_result.message);
}
JNIEXPORT jstring JNICALL JNI(progmemMnemonic)(JNIEnv *e, jclass c, jlong h,
                                               jstring codes) {
  np_app *a = (np_app *)(intptr_t)h;
  const char *utf = (*e)->GetStringUTFChars(e, codes, NULL);
  const char *tokens[NP_PROG_MAX_CODES];
  char buf[64];
  char mnemonic[72] = "";
  int count = 0;
  if (utf && a && a->kml) {
    snprintf(buf, sizeof buf, "%s", utf);
    for (char *t = strtok(buf, " ,"); t && count < NP_PROG_MAX_CODES;
         t = strtok(NULL, " ,"))
      tokens[count++] = t;
    np_progmem_mnemonic(np_active_model(a), tokens, count, mnemonic, sizeof mnemonic);
  }
  if (utf) (*e)->ReleaseStringUTFChars(e, codes, utf);
  return (*e)->NewStringUTF(e, mnemonic);
}
JNIEXPORT jobjectArray JNICALL JNI(progmemShift)(JNIEnv *e, jclass c, jlong h,
                                                 jstring text, jint at, jint delta) {
  static np_progmem_program program;
  static char rows[NP_PROG_MAX_STEPS * 96];
  const char *utf = (*e)->GetStringUTFChars(e, text, NULL);
  char error[256] = "";
  np_app *a = (np_app *)(intptr_t)h;
  bool ok = utf && a && a->kml &&
            np_progmem_parse_rows(np_active_model(a), utf, &program, error, sizeof error) &&
            np_progmem_shift_branches(np_active_model(a), program.step, program.count,
                                      at, delta, error, sizeof error);
  if (utf) (*e)->ReleaseStringUTFChars(e, text, utf);
  if (ok) {
    progmem_editor_rows(&program, rows, sizeof rows);
    const char *fields[2] = {"ok", rows};
    return strings(e, fields, 2);
  }
  const char *fields[2] = {"error", error[0] ? error : "cannot edit these steps"};
  return strings(e, fields, 2);
}
JNIEXPORT jstring JNICALL JNI(progmemApply)(JNIEnv *e, jclass c, jlong h,
                                            jstring text, jstring path) {
  static np_progmem_program program;
  const char *utf = (*e)->GetStringUTFChars(e, text, NULL);
  const char *state = (*e)->GetStringUTFChars(e, path, NULL);
  char error[256];
  memset(&android_progmem_result, 0, sizeof android_progmem_result);
  android_progmem_result.status = NP_PROG_UNSUPPORTED;
  snprintf(android_progmem_result.message, sizeof android_progmem_result.message,
           "No calculator is loaded.");
  if (utf && state &&
      np_progmem_parse_rows("", utf, &program, error, sizeof error))
    np_progmem_apply((np_app *)(intptr_t)h, &program, state, &android_progmem_result);
  else if (utf && state) {
    android_progmem_result.status = NP_PROG_BAD_CODE;
    snprintf(android_progmem_result.message, sizeof android_progmem_result.message,
             "%s", error);
  }
  if (utf) (*e)->ReleaseStringUTFChars(e, text, utf);
  if (state) (*e)->ReleaseStringUTFChars(e, path, state);
  return (*e)->NewStringUTF(e, android_progmem_result.message);
}

/* The calculator's program display, read back step by step ("nn  codes"
   lines), for the result of the last programLoad. */
JNIEXPORT jstring JNICALL JNI(programReadback)(JNIEnv *e, jclass c) {
  return (*e)->NewStringUTF(e, android_program_result.readback);
}
JNIEXPORT void JNICALL JNI(debugHideProgram)(JNIEnv *e,jclass c,jlong h) {
  np_app *a=(np_app *)(intptr_t)h;
  sim_debug_record *r=a ? sim_record_current(a->sim) : NULL;
  if (r) r->program_view=false;
}
JNIEXPORT jint JNICALL JNI(debugStopEvent)(JNIEnv *e,jclass c,jlong h) {
  return np_debug_stop_event((np_app *)(intptr_t)h);
}
JNIEXPORT jboolean JNICALL JNI(debugWriteRam)(JNIEnv *e,jclass c,jlong h,jint address,jstring value) {
  const char *v=(*e)->GetStringUTFChars(e,value,NULL);
  if (!v) return false;
  bool ok=np_debug_write_ram((np_app *)(intptr_t)h,address,v);
  (*e)->ReleaseStringUTFChars(e,value,v);
  return ok;
}
/* the HP-75's write watches: arm one from text, or "clear"; says what */
JNIEXPORT jstring JNICALL JNI(debugWatch)(JNIEnv *e,jclass c,jlong h,jstring value) {
  const char *v=(*e)->GetStringUTFChars(e,value,NULL);
  if (!v || !h) { if (v) (*e)->ReleaseStringUTFChars(e,value,v); return NULL; }
  char msg[320];
  np_debug_watch_command((np_app *)(intptr_t)h,v,msg,sizeof msg);
  (*e)->ReleaseStringUTFChars(e,value,v);
  return utf8_string(e,msg);
}
/* the Inspect dialog's address: hex, or on the HP-75 a name; -1 if neither */
JNIEXPORT jint JNICALL JNI(debugResolve)(JNIEnv *e,jclass c,jlong h,jstring value) {
  const char *v=(*e)->GetStringUTFChars(e,value,NULL);
  if (!v) return -1;
  unsigned address;
  bool ok=h && np_debug_resolve((np_app *)(intptr_t)h,v,&address);
  (*e)->ReleaseStringUTFChars(e,value,v);
  return ok ? (jint)address : -1;
}
JNIEXPORT jboolean JNICALL JNI(debugProgramSupported)(JNIEnv *e,jclass c,jlong h) {
  np_app *a=(np_app *)(intptr_t)h;
  return a && sim_debug_user_step_limit(a->sim);
}
JNIEXPORT jstring JNICALL JNI(debugViewText)(JNIEnv *e,jclass c,jlong h,jboolean program,jint report,jint scope,jint selected,jboolean hasRows) {
  char *text=np_debug_report_text((np_app *)(intptr_t)h,program,report,scope,selected,hasRows);
  jstring result=text ? utf8_string(e,text) : NULL;
  free(text);
  return result;
}
JNIEXPORT jboolean JNICALL JNI(debugAction)(JNIEnv *e,jclass c,jlong h,jboolean program,jint action,jint scope,jint address) {
  return np_debug_action((np_app *)(intptr_t)h,program,action,scope,address);
}
JNIEXPORT void JNICALL JNI(releaseInput)(JNIEnv *e, jclass c, jlong h) {
  np_release((np_app *)(intptr_t)h);
}
JNIEXPORT void JNICALL JNI(inputTime)(JNIEnv *e, jclass c, jlong h, jlong ms) {
  np_input_time((np_app *)(intptr_t)h, (double)ms / 1000);
}
JNIEXPORT jint JNICALL JNI(hp75KeyRoom)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  hp75_t *m = a && np_is_hp75(a) ? capricorn_machine(a->sim) : NULL;
  return m ? (m->keyq_head + HP75_KEYQ - 1 - m->keyq_tail) % HP75_KEYQ : 0;
}
JNIEXPORT void JNICALL JNI(keyIdentity)(JNIEnv *e, jclass c, jlong h, jint source,
                                      jint key, jboolean down) {
  if (down) cancel_paste((np_app *)(intptr_t)h);
  np_app *a=(np_app *)(intptr_t)h;
  if(down || np_has_rollover(a)) np_key_identity(a,source,key,down);
  else np_release(a);
}
JNIEXPORT void JNICALL JNI(key)(JNIEnv *e, jclass c, jlong h, jint key,
                                jboolean down) {
  if (down) cancel_paste((np_app *)(intptr_t)h);
  if (down)
    np_key((np_app *)(intptr_t)h, key, true);
  else if(np_has_rollover((np_app *)(intptr_t)h))
    np_key((np_app *)(intptr_t)h,key,false);
  else
    np_release((np_app *)(intptr_t)h);
}
JNIEXPORT void JNICALL JNI(pause)(JNIEnv *e, jclass c, jlong h,
                                  jboolean paused) {
  cancel_paste((np_app *)(intptr_t)h);
  np_app *a = (np_app *)(intptr_t)h;
  np_release(a);
  np_audio_mute(paused);
  if (paused)
    np_audio_close();
  else
    np_audio_open();
  if (paused)
    sim_stop(a->sim);
  else if (!sim_running(a->sim))
    sim_debug_resume(a->sim);
}
JNIEXPORT void JNICALL JNI(reset)(JNIEnv *e, jclass c, jlong h) {
  cancel_paste((np_app *)(intptr_t)h);
  np_app *a = (np_app *)(intptr_t)h;
  np_release(a);
  sim_reset(a->sim);
  np_ar_invalidate(a);
}
JNIEXPORT jboolean JNICALL JNI(factoryReset)(JNIEnv *e, jclass c, jlong h, jstring path) {
  cancel_paste((np_app *)(intptr_t)h);
  np_app *a = (np_app *)(intptr_t)h;
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  bool ok = p && np_factory_reset(a, p);
  if (p) (*e)->ReleaseStringUTFChars(e, path, p);
  if (ok) np_ar_invalidate(a);
  return ok;
}
JNIEXPORT jboolean JNICALL JNI(state)(JNIEnv *e, jclass c, jlong h,
                                      jstring path, jboolean save) {
  cancel_paste((np_app *)(intptr_t)h);
  np_app *a = (np_app *)(intptr_t)h;
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  np_release(a);
  bool ok = true;
  if (save)
    ok=np_state_save(a,p);
  else {
    ok = np_state_restore(a, p);
    if(ok)np_ar_invalidate(a);
  }
  (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}
JNIEXPORT jboolean JNICALL JNI(card)(JNIEnv *e, jclass c, jlong h, jstring path,
                                     jint action) {
  np_app *a = (np_app *)(intptr_t)h;
  const char *p = path ? (*e)->GetStringUTFChars(e, path, NULL) : NULL;
  bool ok = action == 4 ? np_card_record(a) : action == 3 ? np_card_remove(a) : action == 2 ? np_card_save(a, p)
                        : np_card_insert(a, p, action == 1, false);
  if (p)
    (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}
JNIEXPORT jintArray JNICALL JNI(paper)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  /* Nothing printed is an empty array; a printed tape is the roll:
     its blank lead line, then each line's slot of two feed rows
     above its ink, as the face's paper and the exports show it. A 0 handle (startup not
     finished) has printed nothing, as paperRect() and paperDots() already treat it. */
  int count = a && a->paper_lines ? np_paper_tape_rows(a->paper_lines) * NP_PAPER_WIDTH : 0;
  jintArray result = (*e)->NewIntArray(e, count);
  if (!result || !count)
    return result;
  jint *data = (*e)->GetIntArrayElements(e, result, NULL);
  if (!data)
    return result;
  for (int i = 0; i < NP_PAPER_LEAD_ROWS * NP_PAPER_WIDTH; i++)
    data[i] = 0xffffffff;
  for (unsigned l = 0; l < a->paper_lines; l++)
    for (int y = 0; y < NP_PAPER_SLOT_ROWS; y++)
      for (int x = 0; x < NP_PAPER_WIDTH; x++)
        data[(np_paper_line_row(l) + y) * NP_PAPER_WIDTH + x] =
            np_paper_slot_ink(a->paper[l * NP_PAPER_WIDTH + x], y)
                ? 0xff000000
                : 0xffffffff;
  (*e)->ReleaseIntArrayElements(e, result, data, 0);
  return result;
}
JNIEXPORT jboolean JNICALL JNI(scalePaper)(JNIEnv *e, jclass c, jintArray dots,
                                          jint first, jobject bitmap) {
  AndroidBitmapInfo info;
  if (AndroidBitmap_getInfo(e, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
      info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.stride != info.width * 4)
    return false;
  int rows = (*e)->GetArrayLength(e, dots) / NP_PAPER_WIDTH;
  jint *source = (*e)->GetIntArrayElements(e, dots, NULL);
  if (!source) return false;
  void *pixels;
  bool ok = false;
  if (AndroidBitmap_lockPixels(e, bitmap, &pixels) == ANDROID_BITMAP_RESULT_SUCCESS) {
    ok = np_resample_paper((const uint32_t *)source, NP_PAPER_WIDTH, rows,
                           pixels, info.width, first, info.height);
    AndroidBitmap_unlockPixels(e, bitmap);
  }
  (*e)->ReleaseIntArrayElements(e, dots, source, JNI_ABORT);
  return ok;
}
/* The skin's paper rectangle plus the visible dot-row count
   ({x, y, width, height, rows}, or null without paper or when a moving printhead
   draws the face's own paper; printedPaperAt() finds printed paper on any face) and the unscaled
   visible dot image (NP_PAPER_WIDTH x rows, ARGB), so the view can draw the
   paper at screen resolution with filtering. "rows" is the visible
   part of the growing paper (the bottom rows of the tape, drawn bottom
   anchored), not the whole rectangle. np_paper_render and the face bitmap
   are unchanged. */
JNIEXPORT jboolean JNICALL JNI(printedPaperAt)(JNIEnv *e, jclass c, jlong h, jint x, jint y) {
  return np_printed_paper_at((np_app *)(intptr_t)h, x, y);
}
JNIEXPORT jintArray JNICALL JNI(paperRect)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  if (!a || !a->kml || !a->kml->has_paper || a->printer.back) return NULL;
  jint v[5] = {a->kml->paper_offset.x, a->kml->paper_offset.y, a->kml->paper_size.width,
               a->kml->paper_size.height, np_paper_visible_dot_rows(a)};
  jintArray result = (*e)->NewIntArray(e, 5);
  if (result) (*e)->SetIntArrayRegion(e, result, 0, 5, v);
  return result;
}
JNIEXPORT jint JNICALL JNI(paperRevision)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  return a ? (jint)a->paper_revision : 0;
}
JNIEXPORT jintArray JNICALL JNI(paperDots)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  int rows = a ? np_paper_visible_dot_rows(a) : 0;
  if (rows <= 0) return NULL;
  jintArray result = (*e)->NewIntArray(e, rows * NP_PAPER_WIDTH);
  if (!result) return NULL;
  jint *data = (*e)->GetIntArrayElements(e, result, NULL);
  if (!data) return result;
  bool ok = np_paper_visible_dots(a, (uint32_t *)data, rows);
  (*e)->ReleaseIntArrayElements(e, result, data, 0);
  return ok ? result : NULL;
}
JNIEXPORT void JNICALL JNI(clearPaper)(JNIEnv *e, jclass c, jlong h) {
  np_paper_clear((np_app *)(intptr_t)h);
}
/* Android keeps the printer's roll independently of the calculator state, one file per
 * model (np_paper_file, which the other hosts share). */
JNIEXPORT jboolean JNICALL JNI(paperFile)(JNIEnv *e, jclass c, jlong h,
                                         jstring path, jboolean save) {
  np_app *a = (np_app *)(intptr_t)h;
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  if (!p) return false;
  bool ok = np_paper_file(a, p, save);
  (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}
/* Printer paper as plain text (Copy as Text, Save as Text...; np_paper_text,
 * doc/native/printer-text.md), LF line ends; null without paper or a printer to read. */
JNIEXPORT jstring JNICALL JNI(paperPlainText)(JNIEnv *e, jclass c, jlong h) {
  (void)c;
  char *text = np_paper_text((np_app *)(intptr_t)h, "\n", NULL);
  if (!text) return NULL;
  jstring result = utf8_string(e, text);
  free(text);
  return result;
}
/* The tape decoded to text for the HP printer font, as
 * Win32's "HP printer font (smooth)" paper style draws it (paper_text.h):
 * {kind, lines, then per retained line the cell count, or -1 when the line
 * is not text at all, followed by column, font code point and ROM dot count
 * triples}. Null unless the HP printer font setting is for this model's
 * printer (np_paper_font_applies): a built-in printer, or the HP-41's thermal 82143A, where the activity draws
 * the font only from the HP-41's own stored choice. The
 * dot counts let the frontend density-match the font to the dots without
 * the tape itself. */
JNIEXPORT jintArray JNICALL JNI(paperText)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  if (!np_paper_font_applies(a))
    return NULL;
  np_paper_text_kind kind = np_paper_text_kind_of(a);
  unsigned lines = a->paper_lines > NP_PAPER_LINES ? NP_PAPER_LINES : a->paper_lines;
  int *flat = malloc(sizeof(jint) * (2 + (size_t)lines * (1 + NP_PAPER_TEXT_CELLS * 3)));
  if (!flat)
    return NULL;
  flat[0] = (int)kind;
  flat[1] = (int)lines;
  int n = 2;
  for (unsigned line = 0; line < lines; line++) {
    np_paper_cell cells[NP_PAPER_TEXT_CELLS];
    int count = np_paper_line_cells(a, line, cells, NP_PAPER_TEXT_CELLS);
    if (count < 0) {
      flat[n++] = -1;
      continue;
    }
    flat[n++] = count;
    const uint8_t *tape = a->paper + (size_t)line * NP_PAPER_WIDTH;
    for (int i = 0; i < count; i++) {
      int dots = 0;
      for (int x = 0; x < 5; x++)
        for (int y = 0; y < 8; y++)
          dots += (tape[cells[i].column + x] >> y) & 1;
      flat[n++] = cells[i].column;
      flat[n++] = (int)cells[i].glyph;
      flat[n++] = dots;
    }
  }
  jintArray result = (*e)->NewIntArray(e, n);
  if (result)
    (*e)->SetIntArrayRegion(e, result, 0, n, flat);
  free(flat);
  return result;
}

JNIEXPORT jboolean JNICALL JNI(module)(JNIEnv *e, jclass c, jlong h,
                                       jstring path) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  bool ok = np_module_load((np_app *)(intptr_t)h, p);
  if(ok)np_ar_invalidate((np_app *)(intptr_t)h);
  (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}

JNIEXPORT jstring JNICALL JNI(moduleLoadChecked)(JNIEnv *e, jclass c, jlong h, jstring path) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  if (!p) return NULL;
  np_app *a = (np_app *)(intptr_t)h;
  char why[200];
  bool ok = np_module_load_checked(a, p, why, sizeof why);
  (*e)->ReleaseStringUTFChars(e, path, p);
  if (!ok)
    return (*e)->NewStringUTF(e, *why ? why : "Cannot load module. Use MOD1 or MOD2 with an HP-41 and a free port.");
  np_ar_invalidate(a);
  return NULL;
}

JNIEXPORT jstring JNICALL JNI(userRegisters)(JNIEnv *e, jclass c, jlong h) {
  char *report = np_register_fields((np_app *)(intptr_t)h);
  jstring result = (*e)->NewStringUTF(e,report ? report : "");
  free(report);
  return result;
}
JNIEXPORT jstring JNICALL JNI(registerSet)(JNIEnv *e, jclass c, jlong h, jchar kind,
                                           jstring label, jstring text) {
  const char *l = (*e)->GetStringUTFChars(e, label, NULL);
  const char *t = (*e)->GetStringUTFChars(e, text, NULL);
  char message[256] = "";
  if (l && t && !np_register_set((np_app *)(intptr_t)h, (char)kind, l, t, message, sizeof message) &&
      !message[0])
    snprintf(message, sizeof message, "This value can't be changed.");
  if (l) (*e)->ReleaseStringUTFChars(e, label, l);
  if (t) (*e)->ReleaseStringUTFChars(e, text, t);
  return (*e)->NewStringUTF(e, message);
}
/* Each flag's tooltip and Yes/No questions (np_flag_table). */
JNIEXPORT jstring JNICALL JNI(flagTable)(JNIEnv *e, jclass c, jlong h) {
  char *table = np_flag_table((np_app *)(intptr_t)h);
  jstring result = (*e)->NewStringUTF(e, table ? table : "");
  free(table);
  return result;
}
/* The Nut RAM Editor page (NutRamEditor.java). */
JNIEXPORT jstring JNICALL JNI(nutRamText)(JNIEnv *e, jclass c, jlong h) {
  char *text = np_nut_ram_text((np_app *)(intptr_t)h);
  jstring result = (*e)->NewStringUTF(e, text ? text : "");
  free(text);
  return result;
}
JNIEXPORT jstring JNICALL JNI(nutRamSet)(JNIEnv *e, jclass c, jlong h, jint address, jstring text) {
  const char *t = (*e)->GetStringUTFChars(e, text, NULL);
  char message[256] = "";
  if (t && !np_nut_ram_set((np_app *)(intptr_t)h, (unsigned)address, t, message, sizeof message) &&
      !message[0])
    snprintf(message, sizeof message, "This register can't be changed.");
  if (t) (*e)->ReleaseStringUTFChars(e, text, t);
  return (*e)->NewStringUTF(e, message);
}
/* A row of module RAM. */
JNIEXPORT jstring JNICALL JNI(nutRamSetWords)(JNIEnv *e, jclass c, jlong h, jint block, jint address,
                                              jstring text) {
  const char *t = (*e)->GetStringUTFChars(e, text, NULL);
  char message[256] = "";
  if (t && !np_nut_ram_set_words((np_app *)(intptr_t)h, block, (unsigned)address, t, message, sizeof message) &&
      !message[0])
    snprintf(message, sizeof message, "This row can't be changed.");
  if (t) (*e)->ReleaseStringUTFChars(e, text, t);
  return (*e)->NewStringUTF(e, message);
}
JNIEXPORT jstring JNICALL JNI(registerWritable)(JNIEnv *e, jclass c, jlong h) {
  char *mask = np_register_writable((np_app *)(intptr_t)h);
  jstring result = (*e)->NewStringUTF(e, mask ? mask : "");
  free(mask);
  return result;
}
JNIEXPORT jstring JNICALL JNI(registerClipboard)(JNIEnv *e, jclass c, jlong h) {
  char *text = np_register_clipboard((np_app *)(intptr_t)h);
  jstring result = (*e)->NewStringUTF(e, text ? text : "");
  free(text);
  return result;
}
JNIEXPORT jstring JNICALL JNI(inspect)(JNIEnv *e, jclass c, jlong h,
                                       jboolean memory) {
  char *text = malloc(65536);
  if (!text)
    return (*e)->NewStringUTF(e, "Out of memory");
  if (memory)
    np_memory_debug((np_app *)(intptr_t)h, text, 65536);
  else
    np_debug((np_app *)(intptr_t)h, text, 65536);
  jstring result = (*e)->NewStringUTF(e, text);
  free(text);
  return result;
}

JNIEXPORT jboolean JNICALL JNI(program)(JNIEnv *e, jclass c, jlong h,
                                        jstring path, jboolean save) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  np_app *a = (np_app *)(intptr_t)h;
  bool ok = save ? np_hp41_export_raw(a, p) : np_hp41_import_raw(a, p);
  (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}

JNIEXPORT jboolean JNICALL JNI(dump)(JNIEnv *e, jclass c, jlong h, jstring path,
                                     jboolean save) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  np_app *a = (np_app *)(intptr_t)h;
  bool ok = save ? np_hp41_export_dump(a, p) : np_hp41_import_dump(a, p);
  if(ok&&!save)np_ar_invalidate(a);
  (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}

JNIEXPORT jboolean JNICALL JNI(hpilConnect)(JNIEnv *e, jclass c, jlong h,
                                            jstring peer, jint outgoing,
                                            jint incoming) {
  np_app *a = (np_app *)(intptr_t)h;
  if (!a->hpil_chip)
    return false;
  const char *p = (*e)->GetStringUTFChars(e, peer, NULL);
  np_hpil_tcp_close(a->hpil_link);
  a->hpil_link = np_hpil_tcp_open(a->sim, a->hpil_chip, p, outgoing, incoming);
  (*e)->ReleaseStringUTFChars(e, peer, p);
  return a->hpil_link != NULL;
}
JNIEXPORT void JNICALL JNI(hpilDisconnect)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  np_hpil_tcp_close(a->hpil_link);
  a->hpil_link = NULL;
}
JNIEXPORT jstring JNICALL JNI(hpilStatus)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  char text[240];
  snprintf(text, sizeof text, "Incoming port %u. %s",
           np_hpil_tcp_port(a->hpil_link), np_hpil_tcp_status(a->hpil_link));
  return (*e)->NewStringUTF(e, text);
}

JNIEXPORT jobjectArray JNICALL JNI(moduleNames)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  jclass string = (*e)->FindClass(e, "java/lang/String");
  jobjectArray result = (*e)->NewObjectArray(e, 4, string, NULL);
  np_port_module ports[4];
  np_ports_current(a, ports);
  for (int port = 1; port <= 4; port++) {
    char label[96] = "empty";
    if (ports[port - 1].present) np_port_module_label(&ports[port - 1], label, sizeof label);
    char text[160];
    snprintf(text, sizeof text, "Port %d: %s", port, label);
    jstring value = latin1_string(e, text);
    (*e)->SetObjectArrayElement(e, result, port - 1, value);
    (*e)->DeleteLocalRef(e, value);
  }
  return result;
}
/* Up/Down (port swap), V41 File/New and the LOD rejection reason. */
JNIEXPORT jboolean JNICALL JNI(moduleMove)(JNIEnv *e, jclass c, jlong h, jint port, jint delta) {
  bool ok=np_module_move((np_app *)(intptr_t)h, port, delta);
  if(ok)np_ar_invalidate((np_app *)(intptr_t)h);
  return ok;
}
JNIEXPORT jboolean JNICALL JNI(hp41New)(JNIEnv *e, jclass c, jlong h, jboolean remove) {
  bool ok=np_hp41_new((np_app *)(intptr_t)h, remove);
  if(ok)np_ar_invalidate((np_app *)(intptr_t)h);
  return ok;
}
JNIEXPORT jstring JNICALL JNI(lodError)(JNIEnv *e, jclass c) {
  return latin1_string(e, np_hp41_lod_error());
}
JNIEXPORT jboolean JNICALL JNI(moduleRemove)(JNIEnv *e, jclass c, jlong h,
                                             jint port) {
  bool ok=np_module_remove((np_app *)(intptr_t)h, port);
  if(ok)np_ar_invalidate((np_app *)(intptr_t)h);
  return ok;
}

JNIEXPORT jobjectArray JNICALL JNI(programNames)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  size_t count = np_hp41_programs(a, NULL, 0);
  np_program_info *items = calloc(count, sizeof *items);
  if (count && !items)
    return NULL;
  if (count)
    np_hp41_programs(a, items, count);
  jclass string = (*e)->FindClass(e, "java/lang/String");
  jobjectArray result = (*e)->NewObjectArray(e, (jsize)count, string, NULL);
  for (size_t i = 0; i < count; i++) {
    char text[120];
    snprintf(text, sizeof text, "%s - %u bytes", items[i].name,
             (unsigned)items[i].bytes);
    jstring value = (*e)->NewStringUTF(e, text);
    (*e)->SetObjectArrayElement(e, result, (jsize)i, value);
    (*e)->DeleteLocalRef(e, value);
  }
  free(items);
  return result;
}
JNIEXPORT jboolean JNICALL JNI(exportProgram)(JNIEnv *e, jclass c, jlong h,
                                              jstring path, jint index) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  bool ok = np_hp41_export_program((np_app *)(intptr_t)h, p, (size_t)index);
  (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}

JNIEXPORT jboolean JNICALL JNI(infraredConnect)(JNIEnv *e, jclass c, jlong h,
                                                jstring peer, jint port) {
  np_app *a = (np_app *)(intptr_t)h;
  if (!a->infrared_chip)
    return false;
  const char *p = (*e)->GetStringUTFChars(e, peer, NULL);
  np_infrared_udp_close(a->infrared_link);
  a->infrared_link = np_infrared_udp_open(a->infrared_chip, p, port);
  (*e)->ReleaseStringUTFChars(e, peer, p);
  return a->infrared_link != NULL;
}
JNIEXPORT void JNICALL JNI(infraredDisconnect)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  np_infrared_udp_close(a->infrared_link);
  a->infrared_link = NULL;
}
JNIEXPORT jstring JNICALL JNI(infraredStatus)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  return (*e)->NewStringUTF(e, np_infrared_udp_status(a->infrared_link));
}

JNIEXPORT jboolean JNICALL JNI(thermalConnect)(JNIEnv *e,jclass c,jlong h,jstring peer,jint port) {
 np_app *a=(np_app *)(intptr_t)h;if(!a->printer_chip||!peer)return false;
 const char *p=(*e)->GetStringUTFChars(e,peer,NULL);if(!p)return false;
 np_infrared_udp_close(a->thermal_link);
 a->thermal_link=np_thermal_udp_open(a->printer_chip,p,(unsigned)port);
 (*e)->ReleaseStringUTFChars(e,peer,p);return a->thermal_link!=NULL;
}
JNIEXPORT void JNICALL JNI(thermalDisconnect)(JNIEnv *e,jclass c,jlong h) {
 np_app *a=(np_app *)(intptr_t)h;np_infrared_udp_close(a->thermal_link);a->thermal_link=NULL;
}
JNIEXPORT jstring JNICALL JNI(thermalStatus)(JNIEnv *e,jclass c,jlong h) {
 np_app *a=(np_app *)(intptr_t)h;return (*e)->NewStringUTF(e,np_infrared_udp_status(a->thermal_link));
}

JNIEXPORT jboolean JNICALL JNI(lod)(JNIEnv *e, jclass c, jlong h,
                                    jstring path, jboolean save) {
  np_app *a = (np_app *)(intptr_t)h;
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  bool ok = save ? np_hp41_export_lod(a, p) : np_hp41_import_lod(a, p);
  if(ok&&!save)np_ar_invalidate(a);
  (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}
/* Skin-coordinate display rectangle for display-local swipe gestures. */
JNIEXPORT jintArray JNICALL JNI(displayRect)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  jintArray result = (*e)->NewIntArray(e, 4);
  if (!result)
    return result;
  jint rect[4] = {a->kml->display_offset.x, a->kml->display_offset.y,
                  a->kml->display_size.width, a->kml->display_size.height};
  (*e)->SetIntArrayRegion(e, result, 0, 4, rect);
  return result;
}

JNIEXPORT jstring JNICALL JNI(disassembly)(JNIEnv *e, jclass c, jlong h) {
  char *text = malloc(65536);
  if (!text)
    return (*e)->NewStringUTF(e, "Out of memory");
  np_debug_disassembly((np_app *)(intptr_t)h, text, 65536);
  jstring result = (*e)->NewStringUTF(e, text);
  free(text);
  return result;
}

JNIEXPORT void JNICALL JNI(stepInstruction)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  np_release(a);
  sim_single_inst(a->sim);
}

/* Decoded display text, the same bytes Win32 "Copy Display Text" copies.
   Returned as bytes so Java decodes UTF-8 without JNI modified-UTF-8 rules. */
JNIEXPORT jbyteArray JNICALL JNI(displayText)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  const char *text = a ? np_display_text(a) : NULL;
  if (!text) text = "";
  jsize n = (jsize)strlen(text);
  jbyteArray out = (*e)->NewByteArray(e, n);
  if (out && n) (*e)->SetByteArrayRegion(e, out, 0, n, (const jbyte *)text);
  return out;
}

/* True when an HP-41 Time module/CX timer chip is installed; Android only
   forwards background/closed-app time to calculators that have one. */
JNIEXPORT jboolean JNICALL JNI(timeModule)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  return a && a->sim && sim_find_chip(a->sim, "Phineas clock", 0) != NULL;
}

/* The calculator back in front (np_clocks_activated): its clock
   from the computer when that is on; true when it set one. */
JNIEXPORT jboolean JNICALL JNI(clocksActivated)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  return np_clocks_activated((np_app *)(intptr_t)h);
}

JNIEXPORT jstring JNICALL JNI(stateFirmware)(JNIEnv *e, jclass c, jstring path) {
  (void)c;
  char name[256];
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  bool ok = p && np_firmware_named_by_state(p, name, sizeof name);
  if (p) (*e)->ReleaseStringUTFChars(e, path, p);
  return ok ? utf8_string(e, name) : NULL;   /* any text can stand in the file */
}

/* Saves with a key down, which stays down (np_state_save_held). */
JNIEXPORT jboolean JNICALL JNI(stateHeld)(JNIEnv *e, jclass c, jlong h, jstring path) {
  (void)c;
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  bool ok = p && np_state_save_held((np_app *)(intptr_t)h, p);
  if (p) (*e)->ReleaseStringUTFChars(e, path, p);
  return ok;
}

JNIEXPORT jboolean JNICALL JNI(inputsIdle)(JNIEnv *e, jclass c, jlong h) {
  (void)e; (void)c;
  /* np_release, which a save calls, also lets go of the paper button and ends a switch's slide. */
  const np_app *a = (const np_app *)(intptr_t)h;
  return np_inputs_idle(a) && !np_paper_button_held(a) && a->slide.sw < 0;
}
JNIEXPORT jboolean JNICALL JNI(used)(JNIEnv *e, jclass c, jlong h) {
  return np_used((np_app *)(intptr_t)h);
}
JNIEXPORT jboolean JNICALL JNI(changed)(JNIEnv *e, jclass c, jlong h) {
  return np_changed((np_app *)(intptr_t)h);
}
JNIEXPORT void JNICALL JNI(setSaved)(JNIEnv *e, jclass c, jlong h) {
  np_set_saved((np_app *)(intptr_t)h);
}
JNIEXPORT jboolean JNICALL JNI(running)(JNIEnv *e, jclass c, jlong h) {
  return sim_running(((np_app *)(intptr_t)h)->sim);
}


JNIEXPORT jboolean JNICALL JNI(breakpoint)(JNIEnv *e, jclass c, jlong h,
                                           jint address, jboolean set) {
  np_app *a = (np_app *)(intptr_t)h;
  if (address < 0 ||
      (unsigned)address >= (unsigned)sim_get_max_rom_addr(a->sim))
    return false;
  if (set)
    sim_set_breakpoint(a->sim, (addr_t)address);
  else
    sim_clear_breakpoint(a->sim, (addr_t)address);
  return true;
}

JNIEXPORT jobjectArray JNICALL JNI(dialectNames)(JNIEnv *e, jclass c,
                                                 jlong h) {
  (void)h;
  int count = np_dialect_count();
  jclass string = (*e)->FindClass(e, "java/lang/String");
  jobjectArray result =
      (*e)->NewObjectArray(e, (jsize)count, string, NULL);
  for (int d = 0; d < count; d++) {
    jstring value = (*e)->NewStringUTF(e, np_dialect_description((np_dialect_t)d));
    (*e)->SetObjectArrayElement(e, result, (jsize)d, value);
    (*e)->DeleteLocalRef(e, value);
  }
  return result;
}

JNIEXPORT jbooleanArray JNICALL JNI(dialectSupported)(JNIEnv *e, jclass c,
                                                      jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(a->sim));
  int count = np_dialect_count();
  jbooleanArray result = (*e)->NewBooleanArray(e, (jsize)count);
  if (!result)
    return result;
  jboolean flags[8];
  for (int d = 0; d < count && d < 8; d++)
    flags[d] = np_dialect_supported(arch, (np_dialect_t)d);
  (*e)->SetBooleanArrayRegion(e, result, 0, count < 8 ? count : 8, flags);
  return result;
}

JNIEXPORT void JNICALL JNI(setDialect)(JNIEnv *e, jclass c, jlong h,
                                       jint dialect) {
  (void)h;
  if (dialect >= 0 && dialect < (int)NP_DIALECT_MAX)
    np_dialect_set((np_dialect_t)dialect);
}

JNIEXPORT jint JNICALL JNI(stepInstructions)(JNIEnv *e,jclass c,jlong h,jint count) {
  return count>0 ? (jint)np_debug_steps((np_app *)(intptr_t)h,(unsigned)count) : 0;
}
JNIEXPORT jboolean JNICALL JNI(traceFiltered)(JNIEnv *e,jclass c,jlong h,jstring path,jboolean append,jint flags,jint bank,jint first,jint last) {
  const char *p=(*e)->GetStringUTFChars(e,path,NULL);
  if (!p) return false;
  bool ok=np_trace_start_filtered((np_app *)(intptr_t)h,p,append,flags,64u*1024u*1024u,bank,first,last);
  (*e)->ReleaseStringUTFChars(e,path,p);
  return ok;
}
JNIEXPORT jboolean JNICALL JNI(traceStart)(JNIEnv *e,jclass c,jlong h,jstring path,jboolean append,jint flags) {
  const char *p=(*e)->GetStringUTFChars(e,path,NULL);if(!p)return false;
  bool ok=np_trace_start((np_app *)(intptr_t)h,p,append,(unsigned)flags,64u*1024u*1024u);
  (*e)->ReleaseStringUTFChars(e,path,p);return ok;
}
JNIEXPORT jstring JNICALL JNI(traceStop)(JNIEnv *e,jclass c,jlong h) {
  np_app *a=(np_app *)(intptr_t)h;np_trace_stop(a);
  return (*e)->NewStringUTF(e,np_trace_status(a));
}
JNIEXPORT jboolean JNICALL JNI(breakpointText)(JNIEnv *e,jclass c,jlong h,jstring text) {
 const char *p=(*e)->GetStringUTFChars(e,text,NULL);if(!p)return false;
 bool ok=np_breakpoint_set((np_app *)(intptr_t)h,p);(*e)->ReleaseStringUTFChars(e,text,p);return ok;
}
JNIEXPORT jobjectArray JNICALL JNI(breakpointList)(JNIEnv *e,jclass c,jlong h) {
 np_app *a=(np_app *)(intptr_t)h;int n=sim_breakpoint_count(a->sim);
 jclass string=(*e)->FindClass(e,"java/lang/String");
 jobjectArray result=(*e)->NewObjectArray(e,n,string,NULL);if(!result)return NULL;
 for(int i=0;i<n;i++) {
  char text[160],line[180];bool enabled;np_breakpoint_format(a,i,text,sizeof text);
  sim_breakpoint_get(a->sim,i,NULL,NULL,&enabled);snprintf(line,sizeof line,"[%c] %s",enabled?'x':' ',text);
  jstring entry=(*e)->NewStringUTF(e,line);(*e)->SetObjectArrayElement(e,result,i,entry);(*e)->DeleteLocalRef(e,entry);
 }
 return result;
}
JNIEXPORT void JNICALL JNI(breakpointAction)(JNIEnv *e,jclass c,jlong h,jint index,jboolean remove) {
 np_app *a=(np_app *)(intptr_t)h;addr_t address;int bank;bool enabled;
 if(sim_breakpoint_get(a->sim,index,&address,&bank,&enabled)) {
  if(remove)sim_clear_breakpoint_bank(a->sim,address,bank);
  else sim_breakpoint_set_enabled(a->sim,index,!enabled);
 }
}
JNIEXPORT jboolean JNICALL JNI(breakpointsEnabled)(JNIEnv *e,jclass c,jlong h,jint change) {
 np_app *a=(np_app *)(intptr_t)h;if(change>=0)sim_breakpoints_enable(a->sim,change!=0);
 return sim_breakpoints_enabled(a->sim);
}
JNIEXPORT jstring JNICALL JNI(programImport)(JNIEnv *e,jclass c,jlong h,jstring path) {
 np_app *a=(np_app *)(intptr_t)h;const char *p=(*e)->GetStringUTFChars(e,path,NULL);if(!p)return NULL;
 char message[256];np_hp41_import_raw_file_report(a,p,message,sizeof message);
 (*e)->ReleaseStringUTFChars(e,path,p);return (*e)->NewStringUTF(e,message);
}

/* Firmware choice (native/firmware.h; the Q2). */
JNIEXPORT jint JNICALL JNI(firmwareCount)(JNIEnv *e,jclass c,jlong h) {
 return h ? (jint)np_firmware_count((np_app *)(intptr_t)h) : 0;
}
JNIEXPORT jstring JNICALL JNI(firmwareName)(JNIEnv *e,jclass c,jlong h,jint i) {
 const char *s = h ? np_firmware_name((np_app *)(intptr_t)h, i) : NULL;
 return (*e)->NewStringUTF(e, s ? s : "");
}
JNIEXPORT jstring JNICALL JNI(firmwareLabel)(JNIEnv *e,jclass c,jlong h,jint i) {
 const char *s = h ? np_firmware_label((np_app *)(intptr_t)h, i) : NULL;
 return (*e)->NewStringUTF(e, s ? s : "");
}
JNIEXPORT jstring JNICALL JNI(firmwareCurrent)(JNIEnv *e,jclass c,jlong h) {
 const char *s = h ? np_firmware_current((np_app *)(intptr_t)h) : NULL;
 return (*e)->NewStringUTF(e, s ? s : "");
}
JNIEXPORT jboolean JNICALL JNI(beepSupported)(JNIEnv *e,jclass c,jlong h) {
  return np_beep_supported((np_app *)(intptr_t)h);
}
JNIEXPORT void JNICALL JNI(allowBeep)(JNIEnv *e,jclass c,jboolean allow) {
  if (np_audio_allow_beep(allow) && !allow)
    np_audio_flush();
}
/* Panamatik: a board runs this calculator; keep every board awake; the
   battery's voltage and temperature for the boards to measure (NaN: the defaults). */
JNIEXPORT jstring JNICALL JNI(activeModel)(JNIEnv *e, jclass c, jlong h) {
  return utf8_string(e, np_active_model((np_app *)(intptr_t)h));
}

JNIEXPORT jboolean JNICALL JNI(lpPresent)(JNIEnv *e,jclass c,jlong h) {
 (void)e; (void)c;
 np_app *a = (np_app *)(intptr_t)h;
 return a && np_lp_present(a->sim);
}
/* One setting for the HP-41 and the HP-75: change 1 on, 0 off, -1 ask. Returns bit 0 for the
   HP-41's clock from the device and bit 1 for the HP-75's. */
JNIEXPORT jint JNICALL JNI(hostClocks)(JNIEnv *e,jclass c,jint change) {
 (void)e; (void)c;
 if (change >= 0) { np_hp41_set_host_clock(change != 0); np_hp75_set_host_clock(change != 0); }
 return (np_hp41_host_clock() ? 1 : 0) | (np_hp75_host_clock() ? 2 : 0);
}
JNIEXPORT void JNICALL JNI(lpKeepAwake)(JNIEnv *e,jclass c,jboolean on) {
 (void)e; (void)c;
 np_lp_set_keep_awake(on != 0);
}
/* The Large Screen's font for every HP-75 (np_hp75_set_screen_font): change
   >= 0 sets it, h if not 0 is redrawn; returns it. The app remembers it by name. */
JNIEXPORT jint JNICALL JNI(hp75ScreenFont)(JNIEnv *e,jclass c,jlong h,jint change) {
 (void)e; (void)c;
 if(change>=0)np_hp75_set_screen_font((np_app *)(intptr_t)h,change);
 return np_hp75_screen_font();
}
JNIEXPORT jobjectArray JNICALL JNI(hp75ScreenFontNames)(JNIEnv *e,jclass c) {
 (void)c;
 jclass string=(*e)->FindClass(e,"java/lang/String");
 jobjectArray names=(*e)->NewObjectArray(e,NP_HP75_FONT_COUNT,string,NULL);
 for(int i=0;names&&i<NP_HP75_FONT_COUNT;i++){
  jstring name=(*e)->NewStringUTF(e,np_hp75_screen_font_name(i));
  (*e)->SetObjectArrayElement(e,names,i,name);
  (*e)->DeleteLocalRef(e,name);
 }
 return names;
}
/* The HP-41's display font (np_hp41_set_font), as the HP-75's above. */
JNIEXPORT jint JNICALL JNI(hp41Font)(JNIEnv *e,jclass c,jlong h,jint change) {
 (void)e; (void)c;
 if(change>=0)np_hp41_set_font((np_app *)(intptr_t)h,change);
 return np_hp41_font();
}
JNIEXPORT jobjectArray JNICALL JNI(hp41FontNames)(JNIEnv *e,jclass c) {
 (void)c;
 int count=0;
 while(np_hp41_font_name(count))count++;
 jclass string=(*e)->FindClass(e,"java/lang/String");
 jobjectArray names=(*e)->NewObjectArray(e,count,string,NULL);
 for(int i=0;names&&i<count;i++){
  jstring name=(*e)->NewStringUTF(e,np_hp41_font_name(i));
  (*e)->SetObjectArrayElement(e,names,i,name);
  (*e)->DeleteLocalRef(e,name);
 }
 return names;
}
JNIEXPORT void JNICALL JNI(lpGuise)(JNIEnv *e,jclass c,jboolean on) {
 (void)e; (void)c;
 np_set_lp_guise(on != 0);
}
JNIEXPORT jboolean JNICALL JNI(lpGuiseUpdate)(JNIEnv *e,jclass c,jlong h) {
 (void)e; (void)c;
 np_app *a = (np_app *)(intptr_t)h;
 return a && np_lp_guise_update(a);
}
JNIEXPORT void JNICALL JNI(lpHostSensors)(JNIEnv *e,jclass c,jdouble volts,jdouble celsius) {
 (void)e; (void)c;
 np_lp_set_host_sensors(volts, celsius);
}

/* Cold start on the named firmware; false leaves the calculator unchanged. */
JNIEXPORT jboolean JNICALL JNI(firmwareSelect)(JNIEnv *e,jclass c,jlong h,jstring name) {
  cancel_paste((np_app *)(intptr_t)h);
 const char *n = (*e)->GetStringUTFChars(e, name, NULL);
 jboolean ok = h && n && np_firmware_select((np_app *)(intptr_t)h, n);
 if (n) (*e)->ReleaseStringUTFChars(e, name, n);
 return ok;
}

JNIEXPORT jint JNICALL JNI(capabilities)(JNIEnv *e,jclass c,jlong h) {
 return (jint)np_capabilities((np_app *)(intptr_t)h);
}

JNIEXPORT jboolean JNICALL JNI(setSpeed)(JNIEnv *e,jclass c,jlong h,jdouble ratio) {
 return np_set_speed((np_app *)(intptr_t)h,ratio);
}

JNIEXPORT jint JNICALL JNI(hpilAutoIdy)(JNIEnv *e,jclass c,jlong h,jint change) {
 np_app *a=(np_app *)(intptr_t)h;if(!a->hpil_chip)return -1;
 if(change>=0)np_hpil_auto_idy(a->hpil_chip,change!=0);
 return np_hpil_auto_idy_enabled(a->hpil_chip);
}

/* Module Info reports are UTF-8 (V41 R9N); decode to UTF-16 explicitly
   (NewStringUTF expects modified UTF-8). Invalid sequences become U+FFFD. */
static jstring utf8_string(JNIEnv *e, const char *text) {
 size_t length=strlen(text);
 jchar *wide=malloc((length?length:1)*sizeof *wide);
 if(!wide)return (*e)->NewStringUTF(e,"Out of memory.");
 size_t n=0;const unsigned char *p=(const unsigned char *)text;
 while(*p){
  unsigned c=*p,need=c<0x80?0:(c&0xe0)==0xc0?1:(c&0xf0)==0xe0?2:3;
  unsigned cp=need==0?c:need==1?(c&0x1f):need==2?(c&0x0f):(c&0x07);
  bool ok=c<0x80||(c>=0xc2&&c<=0xf4);p++;
  for(unsigned k=0;k<need;k++){if((*p&0xc0)!=0x80){ok=false;break;}cp=(cp<<6)|(*p++&0x3f);}
  if(!ok||cp>0x10ffff){wide[n++]=0xfffd;continue;}
  if(cp>=0x10000){cp-=0x10000;wide[n++]=(jchar)(0xd800|(cp>>10));wide[n++]=(jchar)(0xdc00|(cp&0x3ff));}
  else wide[n++]=(jchar)cp;
 }
 jstring result=(*e)->NewString(e,wide,(jsize)n);free(wide);return result;
}

/* MOD titles and calculator characters are byte strings, not modified UTF-8. */
static jstring latin1_string(JNIEnv *e, const char *text) {
 size_t length=strlen(text);
 if(!length)return (*e)->NewStringUTF(e, "");
 jchar *wide=malloc(length*sizeof *wide);
 if(!wide)return (*e)->NewStringUTF(e,"Out of memory.");
 for(size_t i=0;i<length;i++)wide[i]=(unsigned char)text[i];
 jstring result=(*e)->NewString(e,wide,(jsize)length);free(wide);return result;
}

JNIEXPORT jstring JNICALL JNI(moduleInfo)(JNIEnv *e,jclass c,jlong h,jboolean full) {
 np_app *a=(np_app *)(intptr_t)h;
 size_t size=full?np_module_report(a,NULL,0):np_module_pages(a,NULL,0);
 if(size>4u*1024u*1024u)return (*e)->NewStringUTF(e,"Module report is too large.");
 char *text=malloc(size+1);if(!text)return (*e)->NewStringUTF(e,"Out of memory.");
 if(full)np_module_report(a,text,size+1);else np_module_pages(a,text,size+1);
 jstring result=utf8_string(e,text);free(text);return result;
}

JNIEXPORT jstring JNICALL JNI(memoryAction)(JNIEnv *e,jclass c,jlong h,jint action,jint address,jlong value,jstring text) {
 np_app *a=(np_app *)(intptr_t)h;
 if(action==8||action==9){
  size_t need=np_mem_blocks(a,action==9,NULL,0);
  if(need>4u*1024u*1024u)return (*e)->NewStringUTF(e,"Memory report is too large.");
  char *buffer=malloc(need+1);if(!buffer)return (*e)->NewStringUTF(e,"Out of memory.");
  np_mem_blocks(a,action==9,buffer,need+1);jstring result=latin1_string(e,buffer);free(buffer);return result;
 }
 char report[65536]={0};np_mem_status status=NP_MEM_BAD_VALUE;
 if(action==0){status=np_mem_report(a,report,sizeof report);if(status!=NP_MEM_OK&&status!=NP_MEM_NO_ROOM)snprintf(report,sizeof report,"%s",np_mem_status_text(status));}
 else if(action==1){uint64_t number=0;status=np_mem_read_register(a,(unsigned)address,&number);if(status==NP_MEM_OK)snprintf(report,sizeof report,"%014llX",(unsigned long long)number);else snprintf(report,sizeof report,"%s",np_mem_status_text(status));}
 else if(action==7){char alpha[NP_MEM_ALPHA_CAPACITY+1];status=np_mem_alpha_read(a,alpha);snprintf(report,sizeof report,"%s",status==NP_MEM_OK?alpha:np_mem_status_text(status));}
 else{
  np_release(a);sim_stop(a->sim);
  if(action==2&&value>=0)status=np_mem_write_register(a,(unsigned)address,(uint64_t)value);
  else if(action==3||action==4)status=np_mem_flag_write(a,(unsigned)address,action==3);
  else if(action==5&&text){const char *p=(*e)->GetStringUTFChars(e,text,NULL);if(p){bool ascii=true;for(const unsigned char *v=(const unsigned char *)p;*v;v++)if(*v>127)ascii=false;if(ascii)status=np_mem_alpha_write(a,p);(*e)->ReleaseStringUTFChars(e,text,p);}}
  else if(action==6)status=np_mem_xm_repair_checksum(a,(unsigned)address);
  snprintf(report,sizeof report,"%s",np_mem_status_text(status));
 }
 return latin1_string(e,report);
}

/* The HP-75C's Large Screen: np_hp75_screen_sizes from 1 (0 the face's grid,
   np_hp75_screen_choice); the key hints 0 or 1; -1 query, and -1 back
   without one. */
JNIEXPORT jint JNICALL JNI(hp75ScreenGrid)(JNIEnv *e,jclass c,jlong h,jint change) {
 np_app *a=(np_app *)(intptr_t)h;
 if(!a||!np_hp75_large_screen(a))return -1;
 if(change==0)np_hp75_set_screen_size(a,0,0);
 else if(change>0&&(unsigned)change<=np_hp75_screen_size_count)
  np_hp75_set_screen_size(a,np_hp75_screen_sizes[change-1].cols,np_hp75_screen_sizes[change-1].rows);
 return np_hp75_screen_choice(a);
}
/* The HP-75C's HP-IL devices (doc/native/hp75.md) for the HP-75 open now (h,
   when it is one) and every one opened after: devices (NP_HP75_*), read_only
   (bit 0 HDRIVE1, bit 1 HDRIVE2) and the files ("" or null for none). */
static void jni_path(JNIEnv *e,jstring s,char *out,size_t size) {
 out[0]=0;
 if(!s)return;
 const char *c=(*e)->GetStringUTFChars(e,s,NULL);
 if(c){snprintf(out,size,"%s",c);(*e)->ReleaseStringUTFChars(e,s,c);}
}
JNIEXPORT void JNICALL JNI(hp75HpilSet)(JNIEnv *e,jclass c,jlong handle,jint devices,jint read_only,
                                        jstring disc1,jstring disc2,jstring dos_in,jstring dos_out) {
 np_app *a=(np_app *)(intptr_t)handle;
 np_hp75_hpil h={.devices=(unsigned)devices,.read_only={(read_only&1)!=0,(read_only&2)!=0}};
 jni_path(e,disc1,h.disc[0],sizeof h.disc[0]);
 jni_path(e,disc2,h.disc[1],sizeof h.disc[1]);
 jni_path(e,dos_in,h.dos_in,sizeof h.dos_in);
 jni_path(e,dos_out,h.dos_out,sizeof h.dos_out);
 np_hp75_hpil_defaults(&h);
 if(a&&np_is_hp75(a))np_hp75_set_hpil(a,&h);
}
/* the media a new image can have, the default first marked "*" */
JNIEXPORT jobjectArray JNICALL JNI(hp75Media)(JNIEnv *e,jclass c) {
 jobjectArray out=(*e)->NewObjectArray(e,(jsize)np_hp75_medium_count,(*e)->FindClass(e,"java/lang/String"),NULL);
 if(!out)return NULL;
 for(unsigned i=0;i<np_hp75_medium_count;i++){
  char line[96];snprintf(line,sizeof line,"%s%s",i==NP_HP75_MEDIUM_DEFAULT?"*":"",np_hp75_media[i].name);
  jstring s=(*e)->NewStringUTF(e,line);(*e)->SetObjectArrayElement(e,out,(jsize)i,s);(*e)->DeleteLocalRef(e,s);
 }
 return out;
}
/* a new, empty LIF volume in path: "" or why not */
JNIEXPORT jstring JNICALL JNI(hp75NewImage)(JNIEnv *e,jclass c,jstring path,jint medium) {
 char p[1024],error[300]="";
 jni_path(e,path,p,sizeof p);
 if(!np_hp75_new_image(p,(unsigned)medium,error,sizeof error)&&!error[0])snprintf(error,sizeof error,"The image could not be made.");
 return (*e)->NewStringUTF(e,error);
}
/* what path holds ("3 files, 16 MB", "blank medium"), or "!" and why it cannot go into a drive */
JNIEXPORT jstring JNICALL JNI(hp75CheckImage)(JNIEnv *e,jclass c,jstring path) {
 char p[1024],line[300],about[320];
 jni_path(e,path,p,sizeof p);
 bool ok=np_hp75_check_image(p,line,sizeof line);
 snprintf(about,sizeof about,"%s%s",ok?"":"!",line);
 return (*e)->NewStringUTF(e,about);
}
JNIEXPORT jboolean JNICALL JNI(hp75DoslinkError)(JNIEnv *e,jclass c,jlong handle) {
 return np_hp75_doslink_error((np_app *)(intptr_t)handle);
}
JNIEXPORT void JNICALL JNI(hp75DoslinkClear)(JNIEnv *e,jclass c,jlong handle) {
 np_app *a=(np_app *)(intptr_t)handle;
 if(a)np_hp75_doslink_clear(a);
}
JNIEXPORT jint JNICALL JNI(hp75KeyHints)(JNIEnv *e,jclass c,jlong h,jint change) {
 np_app *a=(np_app *)(intptr_t)h;
 if(!a||!np_hp75_large_screen(a))return -1;
 if(change>=0)np_hp75_set_key_hints(a,change!=0);
 return np_hp75_key_hints(a)?1:0;
}

/* Load Program. Web and Android use the checklist in
   hp75_load_list.h. A '1' in chosen selects the corresponding file. */
static np_hp75_load_set android_load;
JNIEXPORT jstring JNICALL JNI(hp75LoadRead)(JNIEnv *e,jclass c,jlong h,jstring path) {
 np_app *a=(np_app *)(intptr_t)h;
 char p[1024],error[401]="!";
 np_hp75_load_free(&android_load);
 jni_path(e,path,p,sizeof p);
 if(!a||!np_is_hp75(a))return (*e)->NewStringUTF(e,"!Load Program is for the HP-75.");
 if(!np_hp75_load_read_file(p,&android_load,error+1,sizeof error-1))
  return (*e)->NewStringUTF(e,error);
 size_t size=np_hp75_load_list_size(&android_load);
 char *out=malloc(size);
 jstring result=(*e)->NewStringUTF(e,np_hp75_load_list(a,&android_load,out,size));
 free(out);
 return result;
}
JNIEXPORT jstring JNICALL JNI(hp75Load)(JNIEnv *e,jclass c,jlong h,jstring chosen) {
 np_app *a=(np_app *)(intptr_t)h;
 char message[1024];
 const char *pick=chosen?(*e)->GetStringUTFChars(e,chosen,NULL):NULL;
 bool *want=calloc(android_load.count?android_load.count:1,sizeof *want);
 size_t count=0;
 for(size_t i=0;want&&pick&&i<android_load.count&&pick[i];i++)
  count+=want[i]=pick[i]=='1'&&android_load.files[i].loadable;
 if(pick)(*e)->ReleaseStringUTFChars(e,chosen,pick);
 int loaded=-1;
 if(!want)snprintf(message+1,sizeof message-1,"Out of memory.");
 else if(!a||!np_is_hp75(a))snprintf(message+1,sizeof message-1,"Load Program is for the HP-75.");
 else if(!count)snprintf(message+1,sizeof message-1,"No file was chosen.");
 else loaded=np_hp75_load(a,&android_load,want,message+1,sizeof message-1);
 free(want);
 message[0]=loaded>0&&(size_t)loaded==count?' ':'!';
 return (*e)->NewStringUTF(e,message[0]==' '?message+1:message);
}

/* The HP-75C's modules (hp75_ports.h): the bundled ROMs present, as
   "file<TAB>name"; a port's module file ("" empty; null when not an
   HP-75); the memory module; the Expansion Pod (its KB, 0 none, -2 its ROM
   missing). A change returns "" or why it was refused. */
JNIEXPORT jobjectArray JNICALL JNI(hp75Modules)(JNIEnv *e,jclass c,jlong h) {
 np_app *a=(np_app *)(intptr_t)h;
 unsigned n=0;
 for(unsigned i=0;np_is_hp75(a)&&i<np_hp75_module_count;i++)if(np_hp75_module_available(a,i))n++;
 jobjectArray out=(*e)->NewObjectArray(e,(jsize)n,(*e)->FindClass(e,"java/lang/String"),NULL);
 if(!out)return NULL;
 for(unsigned i=0,k=0;np_is_hp75(a)&&i<np_hp75_module_count;i++)
  if(np_hp75_module_available(a,i)){
   char line[200];snprintf(line,sizeof line,"%s\t%s",np_hp75_modules[i].file,np_hp75_modules[i].name);
   jstring s=(*e)->NewStringUTF(e,line);(*e)->SetObjectArrayElement(e,out,(jsize)k++,s);(*e)->DeleteLocalRef(e,s);
  }
 return out;
}
JNIEXPORT jstring JNICALL JNI(hp75Port)(JNIEnv *e,jclass c,jlong h,jint port) {
 np_app *a=(np_app *)(intptr_t)h;
 if(!np_is_hp75(a)||port<1||port>NP_HP75_PORTS)return NULL;
 return latin1_string(e,capricorn_port(a->sim,port));
}
JNIEXPORT jstring JNICALL JNI(hp75PortSet)(JNIEnv *e,jclass c,jlong h,jint port,jstring file) {
 np_app *a=(np_app *)(intptr_t)h;
 char why[400]="";
 const char *f=file?(*e)->GetStringUTFChars(e,file,NULL):NULL;
 np_hp75_port_change(a,port,f&&*f?f:NULL,why,sizeof why);
 if(f)(*e)->ReleaseStringUTFChars(e,file,f);
 return latin1_string(e,why);
}
JNIEXPORT jint JNICALL JNI(hp75Ram)(JNIEnv *e,jclass c,jlong h) {
 np_app *a=(np_app *)(intptr_t)h;
 return np_is_hp75(a)?(np_hp75_ram_module(a)?1:0):-1;
}
JNIEXPORT jstring JNICALL JNI(hp75RamSet)(JNIEnv *e,jclass c,jlong h,jboolean in) {
 char why[400]="";
 np_hp75_ram_change((np_app *)(intptr_t)h,in!=0,why,sizeof why);
 return latin1_string(e,why);
}
JNIEXPORT jint JNICALL JNI(hp75Pod)(JNIEnv *e,jclass c,jlong h) {
 np_app *a=(np_app *)(intptr_t)h;
 if(!np_is_hp75(a))return -1;
 int kb=np_hp75_pod(a);
 return kb||np_hp75_pod_available(a)?kb:-2;
}
JNIEXPORT jstring JNICALL JNI(hp75PodSet)(JNIEnv *e,jclass c,jlong h,jint kb) {
 char why[400]="";
 np_hp75_pod_change((np_app *)(intptr_t)h,kb,why,sizeof why);
 return latin1_string(e,why);
}

JNIEXPORT jint JNICALL JNI(printerMode)(JNIEnv *e,jclass c,jlong h,jint change) {
 return np_printer_mode((np_app *)(intptr_t)h,change);
}

JNIEXPORT jstring JNICALL JNI(changeSkin)(JNIEnv *e,jclass c,jlong h,jstring path) {
  cancel_paste((np_app *)(intptr_t)h);
  if (!path) return (*e)->NewStringUTF(e,"Select a calculator skin.");
  const char *p=(*e)->GetStringUTFChars(e,path,NULL);
  if (!p) return NULL; /* pending Java allocation exception */
  char error[512];
  bool ok=np_select_skin((np_app *)(intptr_t)h,p,error,sizeof error);
  (*e)->ReleaseStringUTFChars(e,path,p);
  return ok ? NULL : latin1_string(e,error);
}

/* Import policy shared with the Windows frontend: parse the KML without a
 * simulator or pixel decode. Model and diagnostic strings are returned to
 * Java through StringBuilder buffers on success/failure respectively. */
JNIEXPORT jint JNICALL JNI(skinTraits)(JNIEnv *e, jclass c, jstring path) {
  if (!path) return 0;
  const char *p = (*e)->GetStringUTFChars(e,path,NULL);
  if (!p) return 0;
  np_skin_info info;
  char error[256];
  bool ok = np_skin_preflight(p,&info,error,sizeof error);
  (*e)->ReleaseStringUTFChars(e,path,p);
  return ok ? info.orientation | (info.adaptive?4:0) | (info.follows_rotation?8:0) : 0;
}

JNIEXPORT jboolean JNICALL JNI(skinPreflight)(JNIEnv *e, jclass c,
                                              jstring path, jobject model,
                                              jobject error) {
  if (!path) return JNI_FALSE;
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  if (!p) return JNI_FALSE;
  np_skin_info info;
  char diagnostic[256] = {0};
  bool ok = np_skin_preflight(p, &info, diagnostic, sizeof diagnostic);
  (*e)->ReleaseStringUTFChars(e, path, p);
  jobject target = ok ? model : error;
  if (!target) return ok;
  jclass builder = (*e)->FindClass(e, "java/lang/StringBuilder");
  if (!builder) return JNI_FALSE;
  jmethodID append = (*e)->GetMethodID(e, builder, "append",
                                       "(Ljava/lang/String;)Ljava/lang/StringBuilder;");
  if (!append) { (*e)->DeleteLocalRef(e,builder); return JNI_FALSE; }
  jstring value = ok ? latin1_string(e,info.model) : (*e)->NewStringUTF(e,diagnostic);
  if (value) {
    jobject result = (*e)->CallObjectMethod(e,target,append,value);
    if (result) (*e)->DeleteLocalRef(e,result);
    (*e)->DeleteLocalRef(e,value);
  }
  (*e)->DeleteLocalRef(e,builder);
  return !(*e)->ExceptionCheck(e) && value && ok;
}

/* Catalog strings cross JNI as standard UTF-8, not modified UTF-8. */
JNIEXPORT jlong JNICALL JNI(libraryOpen)(JNIEnv *e,jclass c,jstring path) {
 const char *p=(*e)->GetStringUTFChars(e,path,NULL); if(!p)return 0;
 np_card_library *l=np_card_library_open(p); (*e)->ReleaseStringUTFChars(e,path,p);
 return (jlong)(intptr_t)l;
}
JNIEXPORT void JNICALL JNI(libraryClose)(JNIEnv *e,jclass c,jlong h) {np_card_library_close((void*)(intptr_t)h);}
JNIEXPORT jobjectArray JNICALL JNI(libraryEntries)(JNIEnv *e,jclass c,jlong h) {
 np_card_library *l=(void*)(intptr_t)h; size_t n=np_card_count(l);
 jclass bytes=(*e)->FindClass(e,"[B");
 if(!bytes||(*e)->ExceptionCheck(e))return NULL;
 jobjectArray out=(*e)->NewObjectArray(e,n*10,bytes,NULL);
 (*e)->DeleteLocalRef(e,bytes);
 if(!out||(*e)->ExceptionCheck(e))return NULL;
 for(size_t i=0;i<n;i++){
  const np_card_entry *v=np_card_entry_at(l,i);
  const char *fields[10]={v->pac,v->card,v->title,v->kind==NP_CARD_HP65_PROG?"65":"67/97",v->provenance,
   v->key_labels[0],v->key_labels[1],v->key_labels[2],v->key_labels[3],v->key_labels[4]};
  for(int k=0;k<10;k++) {size_t len=strlen(fields[k]);jbyteArray b=(*e)->NewByteArray(e,len);
   if(!b||(*e)->ExceptionCheck(e))return NULL;
   (*e)->SetByteArrayRegion(e,b,0,len,(const jbyte*)fields[k]);
   if((*e)->ExceptionCheck(e)){(*e)->DeleteLocalRef(e,b);return NULL;}
   (*e)->SetObjectArrayElement(e,out,i*10+k,b);(*e)->DeleteLocalRef(e,b);
   if((*e)->ExceptionCheck(e))return NULL;}
 }return out;
}
/* The name to show for each entry, in libraryEntries order
   (np_card_display_name: "BD1-04A", "BD1-04A-2"; the card id when unnamed). */
JNIEXPORT jobjectArray JNICALL JNI(libraryNames)(JNIEnv *e,jclass c,jlong h) {
 np_card_library *l=(void*)(intptr_t)h; size_t n=np_card_count(l);
 jclass string=(*e)->FindClass(e,"java/lang/String");
 if(!string||(*e)->ExceptionCheck(e))return NULL;
 jobjectArray out=(*e)->NewObjectArray(e,(jsize)n,string,NULL);
 (*e)->DeleteLocalRef(e,string);
 if(!out||(*e)->ExceptionCheck(e))return NULL;
 for(size_t i=0;i<n;i++){
  jstring s=(*e)->NewStringUTF(e,np_card_display_name(np_card_entry_at(l,i)));
  if(!s||(*e)->ExceptionCheck(e))return NULL;
  (*e)->SetObjectArrayElement(e,out,(jsize)i,s);(*e)->DeleteLocalRef(e,s);
  if((*e)->ExceptionCheck(e))return NULL;
 }
 return out;
}
JNIEXPORT jstring JNICALL JNI(libraryPacLabel)(JNIEnv *e,jclass c,jlong h,jint index,jstring model) {
 const np_card_entry *entry=np_card_entry_at((void*)(intptr_t)h,(size_t)index);
 if(!entry)return NULL;
 const char *current=model?(*e)->GetStringUTFChars(e,model,NULL):NULL;
 if(model&&!current)return NULL;
 char label[NP_CARD_PAC_LABEL_SIZE];
 bool visible=np_card_pac_label(entry,current,label,sizeof label);
 if(current)(*e)->ReleaseStringUTFChars(e,model,current);
 return visible?utf8_string(e,label):NULL;
}
static char android_card_message[256];
JNIEXPORT jstring JNICALL JNI(hp41DataTrack)(JNIEnv *e,jclass c,jlong app,jstring path,jboolean write) {
 char result[257];
 const char *file=(*e)->GetStringUTFChars(e,path,NULL);
 if(!file)return NULL;
 result[0]=np_hp41_data_track((np_app *)(intptr_t)app,file,write,result+1,sizeof result-1)?'1':'0';
 (*e)->ReleaseStringUTFChars(e,path,file);
 return (*e)->NewStringUTF(e,result);
}
JNIEXPORT jstring JNICALL JNI(libraryMessage)(JNIEnv *e,jclass c) {
 return (*e)->NewStringUTF(e,android_card_message);
}
JNIEXPORT jlong JNICALL JNI(libraryHp41Environment)(JNIEnv *e,jclass c,jlong app) {
 return (jlong)np_card_hp41_environment((void*)(intptr_t)app);
}
JNIEXPORT jstring JNICALL JNI(libraryHp41Reader)(JNIEnv *e,jclass c,jlong app) {
 return (*e)->NewStringUTF(e,np_card_hp41_reader_path((void*)(intptr_t)app));
}
JNIEXPORT jstring JNICALL JNI(libraryTranslation)(JNIEnv *e,jclass c,jlong app,jlong lib,jint index,jboolean bundled) {
 char result[512],ticket[NP_CARD_TRANSLATION_TICKET],detail[384];
 bool ready=np_card_translation_offer((void*)(intptr_t)app,(void*)(intptr_t)lib,(size_t)index,
                                      bundled,ticket,detail,sizeof detail);
 snprintf(result,sizeof result,"%s\n%s",ready?ticket:"",detail);
 return (*e)->NewStringUTF(e,result);
}
JNIEXPORT jboolean JNICALL JNI(libraryTranslate)(JNIEnv *e,jclass c,jlong app,jlong lib,jint index,jboolean bundled,jstring ticket) {
 if(!ticket)return false;
 const char *confirmation=(*e)->GetStringUTFChars(e,ticket,NULL);
 if(!confirmation)return false;
 bool ok=np_card_translation_load((void*)(intptr_t)app,(void*)(intptr_t)lib,(size_t)index,
                                   bundled,confirmation,android_card_message,sizeof android_card_message);
 (*e)->ReleaseStringUTFChars(e,ticket,confirmation);
 return ok;
}
JNIEXPORT jboolean JNICALL JNI(libraryIsProgram)(JNIEnv *e,jclass c,jlong lib,jint index) {
 return np_card_hp41_is_program((void*)(intptr_t)lib,index);
}
JNIEXPORT jlong JNICALL JNI(libraryStartHp41)(JNIEnv *e,jclass c,jlong app,jlong lib,jint index) {
 char path[4200];
 if(!np_card_data_path((void*)(intptr_t)lib,index,path,sizeof path))return 0;
 return (jlong)(intptr_t)np_card_hp41_job_create((void*)(intptr_t)app,path);
}
JNIEXPORT jstring JNICALL JNI(libraryFinishHp41)(JNIEnv *e,jclass c,jlong handle) {
 np_card_hp41_job *job=(void*)(intptr_t)handle;
 jstring result=(*e)->NewStringUTF(e,np_card_hp41_job_run(job));
 np_card_hp41_job_free(job);
 return result;
}
JNIEXPORT jstring JNICALL JNI(libraryHp41Offer)(JNIEnv *e,jclass c,jlong app,jlong lib,
                                                jint index,jboolean bundled,jstring proof) {
 const char *input=proof?(*e)->GetStringUTFChars(e,proof,NULL):NULL;
 char result[512],ticket[NP_CARD_TRANSLATION_TICKET],detail[384];
 np_card_hp41_status status=np_card_hp41_preview((void*)(intptr_t)app,(void*)(intptr_t)lib,index,bundled,
                                                input,ticket,detail,sizeof detail);
 if(input)(*e)->ReleaseStringUTFChars(e,proof,input);
 snprintf(result,sizeof result,"%c%s\n%s",status,ticket,detail);
 return (*e)->NewStringUTF(e,result);
}
JNIEXPORT jboolean JNICALL JNI(libraryHp41Load)(JNIEnv *e,jclass c,jlong app,jlong lib,jint index,
                                                 jboolean bundled,jstring proof,jstring ticket) {
 const char *input=proof?(*e)->GetStringUTFChars(e,proof,NULL):NULL;
 const char *confirmation=ticket?(*e)->GetStringUTFChars(e,ticket,NULL):NULL;
 bool ok=np_card_hp41_load((void*)(intptr_t)app,(void*)(intptr_t)lib,index,bundled,input,confirmation,
                          android_card_message,sizeof android_card_message);
 if(input)(*e)->ReleaseStringUTFChars(e,proof,input);
 if(confirmation)(*e)->ReleaseStringUTFChars(e,ticket,confirmation);
 return ok;
}
JNIEXPORT jboolean JNICALL JNI(libraryLoad)(JNIEnv *e,jclass c,jlong app,jlong lib,jint index) {
 np_app *a=(void*)(intptr_t)app;if(!a)return false;
 np_release(a);bool was_running=sim_running(a->sim);
 if(!was_running)sim_start(a->sim);
 bool ok=np_card_load_report(a,(void*)(intptr_t)lib,index,android_card_message,sizeof android_card_message);
 if(!was_running)sim_stop(a->sim);
 return ok;
}
JNIEXPORT jboolean JNICALL JNI(libraryShow)(JNIEnv *e,jclass c,jlong app,jlong lib,jint index) {
 np_app *a=(void*)(intptr_t)app;
 return a && np_card_show(a,(void*)(intptr_t)lib,(size_t)index,android_card_message,sizeof android_card_message);
}
JNIEXPORT jboolean JNICALL JNI(libraryLabels)(JNIEnv *e,jclass c,jlong lib,jint index,jobjectArray labels) {
 if((*e)->GetArrayLength(e,labels)!=5)return false;
 char storage[5][40];const char *values[5];
 for(int i=0;i<5;i++){
  jbyteArray b=(*e)->GetObjectArrayElement(e,labels,i);if(!b)return false;
  int n=(*e)->GetArrayLength(e,b);if(n>=40){(*e)->DeleteLocalRef(e,b);return false;}
  (*e)->GetByteArrayRegion(e,b,0,n,(jbyte*)storage[i]);(*e)->DeleteLocalRef(e,b);
  if(memchr(storage[i],0,n))return false;storage[i][n]=0;values[i]=storage[i];
 }return np_card_library_set_labels((void*)(intptr_t)lib,index,values);
}
JNIEXPORT jboolean JNICALL JNI(libraryWrite)(JNIEnv *e,jclass c,jlong lib,jstring path) {
 const char *p=(*e)->GetStringUTFChars(e,path,NULL);if(!p)return false;
 int fd=open(p,O_WRONLY|O_CREAT|O_EXCL,0600);
 bool ok=false;
 if(fd>=0){FILE *f=fdopen(fd,"w");if(f){ok=np_card_library_write((void*)(intptr_t)lib,f);if(fclose(f))ok=false;}else close(fd);
 if(!ok)unlink(p);}
 (*e)->ReleaseStringUTFChars(e,path,p);return ok;
}

JNIEXPORT jboolean JNICALL JNI(libraryCapture)(JNIEnv *e,jclass c,jlong app,jstring manifest,jstring dataPath,jstring temporary,jbyteArray title,jboolean hp65) {
 const char *m=(*e)->GetStringUTFChars(e,manifest,NULL);
 const char *d=(*e)->GetStringUTFChars(e,dataPath,NULL);
 const char *t=(*e)->GetStringUTFChars(e,temporary,NULL);
 bool ok=false,created=false,tempCreated=false;np_card_library *l=NULL;
 if(!m||!d||!t)goto done;
 l=access(m,F_OK)==0?np_card_library_open(m):np_card_library_create(m,"user-created","User-created cards");
 if(!l)goto done;
 np_card_entry entry={0};entry.kind=hp65?NP_CARD_HP65_PROG:NP_CARD_HP67_XML;
 strcpy(entry.pac,"user-created");strcpy(entry.provenance,"Captured calculator card snapshot; original authorship not asserted");
 const char *name=strrchr(d,'/');name=name?name+1:d;
 if(strlen(name)>=sizeof(entry.file))goto done;strcpy(entry.file,name);
 /* A unique filename is also a stable, short user card identifier. */
 if(strlen(name)>=sizeof(entry.card))goto done;strcpy(entry.card,name);
 int n=(*e)->GetArrayLength(e,title);if(n<=0||n>=sizeof(entry.title))goto done;
 (*e)->GetByteArrayRegion(e,title,0,n,(jbyte*)entry.title);
 if(memchr(entry.title,0,n)||!np_card_library_add(l,&entry))goto done;
 int fd=open(d,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)goto done;close(fd);created=true;
 if(!np_card_save((void*)(intptr_t)app,d))goto done;
 fd=open(t,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)goto done;tempCreated=true;
 FILE *f=fdopen(fd,"w");if(!f){close(fd);goto done;}
 ok=np_card_library_write(l,f);if(fclose(f))ok=false;
 if(ok)ok=rename(t,m)==0;
 done:
 if(!ok&&created)unlink(d);if(tempCreated)unlink(t);
 np_card_library_close(l);
 if(m)(*e)->ReleaseStringUTFChars(e,manifest,m);
 if(d)(*e)->ReleaseStringUTFChars(e,dataPath,d);
 if(t)(*e)->ReleaseStringUTFChars(e,temporary,t);
 return ok;
}

/* HP-41 Modules view (13 on Android; shared rules in
   hp41_ports.c). Strings are UTF-8 from MOD headers. */
static jobjectArray strings(JNIEnv *e, const char **values, int n) {
  jclass cls = (*e)->FindClass(e, "java/lang/String");
  if (!cls) return NULL;
  jobjectArray out = (*e)->NewObjectArray(e, n, cls, NULL);
  for (int i = 0; out && i < n; i++) {
    jstring s = (*e)->NewStringUTF(e, values[i]);
    if (!s) return NULL;
    (*e)->SetObjectArrayElement(e, out, i, s);
    (*e)->DeleteLocalRef(e, s);
  }
  return out;
}
/* Ports 1..4: present ("1"/"0"), part number, label ("Empty" when empty). */
JNIEXPORT jobjectArray JNICALL JNI(modulePorts)(JNIEnv *e, jclass c, jlong h) {
  np_port_module ports[4];
  if (!np_ports_current((np_app *)(intptr_t)h, ports)) return NULL;
  char labels[4][96]; const char *v[12];
  for (int i = 0; i < 4; i++) {
    if (ports[i].present) np_port_module_label(&ports[i], labels[i], sizeof labels[i]);
    else snprintf(labels[i], sizeof labels[i], "Empty");
    v[3 * i] = ports[i].present ? "1" : "0"; v[3 * i + 1] = ports[i].part; v[3 * i + 2] = labels[i];
  }
  return strings(e, v, 12);
}
/* What port's drop-down offers (np_module_menu), as
   label/path pairs: HP's bundled modules (in dir) that port accepts now, the
   one already in the port left out, as on Win32; the third-party module in
   the port (its own file when it is not a bundled one); the recent
   third-party modules (recents, one file a line) that port accepts. */
JNIEXPORT jobjectArray JNICALL JNI(moduleChoices)(JNIEnv *e, jclass c, jlong h, jint port, jstring dir, jstring recents) {
  np_app *a = (np_app *)(intptr_t)h;
  np_port_module ports[4];
  if (port < 1 || port > 4 || !np_ports_current(a, ports)) return NULL;
  const char *d = (*e)->GetStringUTFChars(e, dir, NULL);
  if (!d) return NULL;
  const char *r = recents ? (*e)->GetStringUTFChars(e, recents, NULL) : NULL;
  np_hp41_model model = a && a->kml ? np_hp41_model_of(a->kml->model) : NP_HP41_UNKNOWN;
  static char labels[128][96], paths[128][4096];
  const char *v[256]; int n = 0;
  int menu[128];
  size_t count = np_module_menu(&ports[port - 1], r, menu, 128);
  for (size_t k = 0; k < count && n < 128; k++) {
    if (menu[k] == NP_MODULE_MENU_IN_PORT) {
      plugin_module_t *in = plugin_module_get_by_port(a->sim, port);
      const char *from = in ? plugin_module_get_path(in) : NULL;
      if (!from) continue;
      np_port_module_label(&ports[port - 1], labels[n], sizeof labels[n]);
      snprintf(paths[n], sizeof paths[n], "%s", from);
      v[2 * n] = labels[n]; v[2 * n + 1] = paths[n]; n++;
      continue;
    }
    int i = menu[k];
    np_port_module candidate;
    snprintf(paths[n], sizeof paths[n], "%s/%s", d, np_standard_modules[i].file);
    if (!np_port_module_read(paths[n], &candidate)) continue;
    bool here = ports[port - 1].present && np_same_module(&ports[port - 1], &candidate);
    if (here && np_module_infos[i].hp) continue;
    if (!here && !np_port_accepts(model, ports, port, &candidate, NULL, 0) &&
        !np_ports_peripheral_conflict(ports, &candidate, port, NULL, 0)) continue;
    np_port_module_label(&candidate, labels[n], sizeof labels[n]);
    v[2 * n] = labels[n]; v[2 * n + 1] = paths[n]; n++;
  }
  if (r) (*e)->ReleaseStringUTFChars(e, recents, r);
  (*e)->ReleaseStringUTFChars(e, dir, d);
  return strings(e, v, 2 * n);
}
/* The recents list with file made the most recent (np_module_recents_add). */
JNIEXPORT jstring JNICALL JNI(moduleRecentsAdd)(JNIEnv *e, jclass c, jstring list, jstring file) {
  const char *l = list ? (*e)->GetStringUTFChars(e, list, NULL) : NULL;
  const char *f = file ? (*e)->GetStringUTFChars(e, file, NULL) : NULL;
  char out[1024];
  np_module_recents_add(l, f, out, sizeof out);
  if (l) (*e)->ReleaseStringUTFChars(e, list, l);
  if (f) (*e)->ReleaseStringUTFChars(e, file, f);
  return (*e)->NewStringUTF(e, out);
}
/* The HP-41 Modules Browser's rows, nine strings each, in np_module_infos
   order (the bundled modules, then those not available yet): file, "1" for
   HP's or "0", name, author, date, description (shortened for the list),
   manual, manual URL, "1" when available (bundled) or "0". */
JNIEXPORT jobjectArray JNICALL JNI(moduleCatalog)(JNIEnv *e, jclass c) {
  jclass cls = (*e)->FindClass(e, "java/lang/String");
  if (!cls) return NULL;
  jobjectArray out = (*e)->NewObjectArray(e, (jsize)(9 * np_module_info_count), cls, NULL);
  for (unsigned i = 0; out && i < np_module_info_count; i++) {
    const np_module_info *m = &np_module_infos[i];
    char brief[512];
    np_module_description_short(m->description, 70, brief, sizeof brief);
    const char *v[9] = {m->file, m->hp ? "1" : "0", m->name, m->author, m->date, brief, m->manual, m->manual_url,
                        m->available ? "1" : "0"};
    for (int k = 0; k < 9; k++) {
      jstring s = utf8_string(e, v[k]);
      if (!s) return NULL;
      (*e)->SetObjectArrayElement(e, out, (jsize)(9 * i + k), s);
      (*e)->DeleteLocalRef(e, s);
    }
  }
  return out;
}
/* Whether row i shows under filter (0 all, 1 HP, 2 third party) and search. */
JNIEXPORT jboolean JNICALL JNI(moduleBrowserShows)(JNIEnv *e, jclass c, jint i, jint filter, jstring search) {
  const char *s = search ? (*e)->GetStringUTFChars(e, search, NULL) : NULL;
  np_module_filter f = filter == 1 ? NP_MODULE_FILTER_HP : filter == 2 ? NP_MODULE_FILTER_THIRD_PARTY : NP_MODULE_FILTER_ALL;
  bool shows = i >= 0 && np_module_browser_shows((unsigned)i, f, s);
  if (s) (*e)->ReleaseStringUTFChars(e, search, s);
  return shows;
}
/* Everything known about row i, for the details. */
JNIEXPORT jstring JNICALL JNI(moduleDetails)(JNIEnv *e, jclass c, jint i) {
  if (i < 0 || (unsigned)i >= np_module_info_count) return (*e)->NewStringUTF(e, "");
  size_t n = np_module_details((unsigned)i, NULL, 0);
  char *text = malloc(n + 1);
  if (!text) return (*e)->NewStringUTF(e, "Out of memory.");
  np_module_details((unsigned)i, text, n + 1);
  jstring result = utf8_string(e, text);
  free(text);
  return result;
}
/* Label of a MOD file, or NULL when it is not an HP-41 module. */
JNIEXPORT jstring JNICALL JNI(moduleLabel)(JNIEnv *e, jclass c, jstring path) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  if (!p) return NULL;
  np_port_module m; char label[96]; bool ok = np_port_module_read(p, &m);
  (*e)->ReleaseStringUTFChars(e, path, p);
  if (!ok) return NULL;
  np_port_module_label(&m, label, sizeof label);
  return (*e)->NewStringUTF(e, label);
}
/* NULL on success, else the refusal worded for the user. */
JNIEXPORT jstring JNICALL JNI(moduleInstall)(JNIEnv *e, jclass c, jlong h, jstring path, jint port) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  if (!p) return NULL;
  char why[200] = "";
  bool ok = np_module_install((np_app *)(intptr_t)h, p, port, why, sizeof why);
  (*e)->ReleaseStringUTFChars(e, path, p);
  return ok ? NULL : (*e)->NewStringUTF(e, why[0] ? why : "The module could not be loaded. Nothing changed.");
}
/* "From file..." with a .ROM image. The image copied to path (the
   user's file name: name) is converted into dir (native/hp41_rom.h) with
   hint (0 infer, 1 separate pages, 2 banks): {"1", MOD path}; {"2", question,
   separate-pages answer, banks answer} when the layout is ambiguous; or
   {"0", why}, nothing written. */
JNIEXPORT jobjectArray JNICALL JNI(romConvert)(JNIEnv *e, jclass c, jstring path, jstring name, jstring dir, jint hint) {
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  const char *n = name ? (*e)->GetStringUTFChars(e, name, NULL) : NULL;
  const char *d = (*e)->GetStringUTFChars(e, dir, NULL);
  char out[4096] = "", why[600] = "";
  np_rom_plan plan;
  int r = p && d ? np_hp41_rom_convert_file(p, n, d, hint == 1 ? NP_ROM_HINT_PAGES : hint == 2 ? NP_ROM_HINT_BANKS
                                            : NP_ROM_HINT_AUTO, out, sizeof out, &plan, why, sizeof why)
                 : NP_ROM_FAILED;
  if (p) (*e)->ReleaseStringUTFChars(e, path, p);
  if (n) (*e)->ReleaseStringUTFChars(e, name, n);
  if (d) (*e)->ReleaseStringUTFChars(e, dir, d);
  if (r == NP_ROM_CONVERTED) { const char *v[2] = {"1", out}; return strings(e, v, 2); }
  if (r == NP_ROM_ASK) { const char *v[4] = {"2", plan.question, plan.pages_answer, plan.banks_answer}; return strings(e, v, 4); }
  const char *v[2] = {"0", why[0] ? why : "The ROM image could not be converted. Nothing changed."};
  return strings(e, v, 2);
}
JNIEXPORT jstring JNICALL JNI(moduleMoveTo)(JNIEnv *e, jclass c, jlong h, jint from, jint to) {
  char why[200] = "";
  bool ok = np_module_move_to((np_app *)(intptr_t)h, from, to, why, sizeof why);
  return ok ? NULL : (*e)->NewStringUTF(e, why[0] ? why : "The module could not be moved. Nothing changed.");
}
/* 0.16 (doc/native/hp41-module-memory.md): module changes keep Continuous
   Memory. What a change loses, for the confirmation: {"1", text} or
   {"0", refusal}. op: 0 install (path into port), 1 remove port, 2 move
   port to to. */
JNIEXPORT jobjectArray JNICALL JNI(moduleChangePreview)(JNIEnv *e, jclass c, jlong h, jint op,
                                                     jint port, jint to, jstring path) {
  const char *p = path ? (*e)->GetStringUTFChars(e, path, NULL) : NULL;
  if (path && !p) return NULL;
  char text[700] = "";
  np_module_op kind = op == 0 ? NP_MODULE_INSTALL : op == 1 ? NP_MODULE_REMOVE : NP_MODULE_MOVE;
  bool ok = np_module_change_preview((np_app *)(intptr_t)h, kind, port, to, p, text, sizeof text);
  if (p) (*e)->ReleaseStringUTFChars(e, path, p);
  const char *v[2] = {ok ? "1" : "0", text};
  return strings(e, v, 2);
}
/* Remove after the port rules (82106A highest port first): NULL on success,
   else the refusal. */
JNIEXPORT jstring JNICALL JNI(moduleRemoveChecked)(JNIEnv *e, jclass c, jlong h, jint port) {
  char why[600] = "";
  bool ok = np_module_remove_checked((np_app *)(intptr_t)h, port, why, sizeof why);
  return ok ? NULL : (*e)->NewStringUTF(e, why[0] ? why : "The module could not be removed. Nothing changed.");
}
/* The compatibility notice after a restore or V41 import ("" when none). */
JNIEXPORT jstring JNICALL JNI(stateNotice)(JNIEnv *e, jclass c) {
  const char *text = np_state_notice();
  return (*e)->NewStringUTF(e, text ? text : "");
}
/* 82104A Read Card for a program card dump (.raw), worded as on Win32:
   {"ok"|"foreign"|"error", message}. */
JNIEXPORT jobjectArray JNICALL JNI(cardRead41)(JNIEnv *e, jclass c, jlong h, jstring path) {
  np_app *a = (np_app *)(intptr_t)h;
  const char *p = (*e)->GetStringUTFChars(e, path, NULL);
  if (!p) return NULL;
  const char *status = "error"; char message[200];
  if (!(np_capabilities(a) & NP_CAP_HP41))   /* No 82104A needed */
    snprintf(message, sizeof message, "Program cards are for the HP-41.");
  else {
    np_raw_info info; np_hp41_raw_probe(a, p, &info);
    if (info.kind == NP_RAW_INVALID) snprintf(message, sizeof message, "This file holds no HP-41 program. Only program cards can be read.");
    else if (info.missing_registers > 0) snprintf(message, sizeof message, "Not enough program memory: %d more register(s) needed.", info.missing_registers);
    else if (!np_hp41_import_raw(a, p)) snprintf(message, sizeof message, "The program could not be added to memory.");
    else if (info.kind == NP_RAW_FOREIGN) { status = "foreign"; snprintf(message, sizeof message, "Read a program written by another calculator or tool; its jump offsets were normalized."); }
    else { status = "ok"; snprintf(message, sizeof message, "Program card read into program memory."); }
  }
  (*e)->ReleaseStringUTFChars(e, path, p);
  const char *v[2] = {status, message};
  return strings(e, v, 2);
}

/* Back labels, from the core as on Win32 and the web: the
   drawn labels (back_diagram.c) as {width, height, ARGB pixels...}. Every
   back is drawn since 0.16; Android no longer reads photos. */
/* The label id of the calculator as shown (np_back_diagram_id), or "". */
JNIEXPORT jstring JNICALL JNI(backLabel)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  const char *id = a && a->kml ? np_back_diagram_id(a->kml->model, a->kml->title) : NULL;
  return (*e)->NewStringUTF(e, id ? id : "");
}
JNIEXPORT jboolean JNICALL JNI(backDiagramAvailable)(JNIEnv *e, jclass c, jstring model) {
  const char *m = (*e)->GetStringUTFChars(e, model, NULL);
  if (!m) return false;
  bool ok = np_back_diagram_available(m);
  (*e)->ReleaseStringUTFChars(e, model, m);
  return ok;
}
JNIEXPORT jintArray JNICALL JNI(backDiagram)(JNIEnv *e, jclass c, jstring model) {
  const char *m = (*e)->GetStringUTFChars(e, model, NULL);
  if (!m) return NULL;
  int w = 0, h = 0;
  uint32_t *pixels = np_back_diagram_render(m, &w, &h);
  (*e)->ReleaseStringUTFChars(e, model, m);
  if (!pixels) return NULL;
  jintArray out = (*e)->NewIntArray(e, 2 + w * h);
  if (out) {
    jint size[2] = {w, h};
    (*e)->SetIntArrayRegion(e, out, 0, 2, size);
    (*e)->SetIntArrayRegion(e, out, 2, w * h, (const jint *)pixels);
  }
  free(pixels);
  return out;
}
/* The label id to show for the given shape: a Voyager's
   regions-stacked portrait label when portrait, else the model itself. */
JNIEXPORT jstring JNICALL JNI(backOrient)(JNIEnv *e, jclass c, jstring model, jboolean portrait) {
  const char *m = (*e)->GetStringUTFChars(e, model, NULL);
  if (!m) return NULL;
  const char *id = np_back_diagram_orient(m, portrait);
  jstring out = (*e)->NewStringUTF(e, id);
  (*e)->ReleaseStringUTFChars(e, model, m);
  return out;
}

/* 0.16: the back is vector, painted at the size it is shown.
   backDesignSize: {width, height} of the label at scale 1 (its proportions),
   or NULL. backView: the width x height window at (x, y) of the label painted
   at scale times its design size (np_back_diagram_render_view), as ARGB
   pixels, or NULL; the back page paints the whole label to fit, and the
   visible part again at the zoom when a pinch or pan settles. */
JNIEXPORT jintArray JNICALL JNI(backDesignSize)(JNIEnv *e, jclass c, jstring model) {
  const char *m = (*e)->GetStringUTFChars(e, model, NULL);
  if (!m) return NULL;
  int w = 0, h = 0;
  bool ok = np_back_diagram_size(m, &w, &h);
  (*e)->ReleaseStringUTFChars(e, model, m);
  if (!ok) return NULL;
  jintArray out = (*e)->NewIntArray(e, 2);
  if (out) {
    jint size[2] = {w, h};
    (*e)->SetIntArrayRegion(e, out, 0, 2, size);
  }
  return out;
}
JNIEXPORT jintArray JNICALL JNI(backView)(JNIEnv *e, jclass c, jstring model, jdouble scale, jint x,
                                          jint y, jint width, jint height) {
  const char *m = (*e)->GetStringUTFChars(e, model, NULL);
  if (!m) return NULL;
  uint32_t *pixels = np_back_diagram_render_view(m, scale, x, y, width, height);
  (*e)->ReleaseStringUTFChars(e, model, m);
  if (!pixels) return NULL;
  jintArray out = (*e)->NewIntArray(e, width * height);
  if (out) (*e)->SetIntArrayRegion(e, out, 0, width * height, (const jint *)pixels);
  free(pixels);
  return out;
}

/* On Android: Ctrl+C copies the display as a value, as on
   Win32 (np_display_value). UTF-8 bytes, or NULL when the display holds no
   value (the caller then copies the display text). */
JNIEXPORT jbyteArray JNICALL JNI(displayValue)(JNIEnv *e, jclass c, jlong h) {
  np_app *a = (np_app *)(intptr_t)h;
  char value[NP_VALUE_CAPACITY];
  np_value_kind kind = a ? np_display_value(a, value, sizeof value) : NP_VALUE_ERROR;
  if (kind != NP_VALUE_NUMBER && kind != NP_VALUE_TEXT) return NULL;
  jsize n = (jsize)strlen(value);
  jbyteArray out = (*e)->NewByteArray(e, n);
  if (out && n) (*e)->SetByteArrayRegion(e, out, 0, n, (const jbyte *)value);
  return out;
}

JNIEXPORT jstring JNICALL JNI(progmemExportText)(JNIEnv *e, jclass c, jlong h, jint index,
                                                 jstring rows) {
  np_app *a = (np_app *)(intptr_t)h;
  if (!a || !a->kml || !rows)
    return NULL;
  static np_progmem_program draft;
  const char *s = (*e)->GetStringUTFChars(e, rows, NULL);
  if (!s)
    return NULL;
  char error[128];
  bool ok = np_progmem_parse_rows(np_active_model(a), s, &draft, error, sizeof error);
  (*e)->ReleaseStringUTFChars(e, rows, s);
  char *listing = ok ? np_progmem_export_text(a, index, &draft) : NULL;
  jstring value = listing ? utf8_string(e, listing) : NULL;
  free(listing);
  return value;
}

JNIEXPORT jstring JNICALL JNI(progmemImportText)(JNIEnv *e, jclass c, jlong h, jint index,
                                                 jstring input) {
  np_app *a = (np_app *)(intptr_t)h;
  static np_progmem_program draft;
  static char rows[NP_PROG_MAX_STEPS * 160];
  const char *s = input ? (*e)->GetStringUTFChars(e, input, NULL) : NULL;
  bool catalog = np_progmem_catalog_for(a) != NP_PROGMEM_NO_CATALOG;
  char error[256] = "Cannot import listing.";
  bool ok = a && a->kml && s &&
            (catalog ? np_progmem_import_catalog(a, index, s, error, sizeof error)
                     : np_progmem_import_listing(np_active_model(a), s, &draft, error, sizeof error));
  if (s)
    (*e)->ReleaseStringUTFChars(e, input, s);
  android_progmem_result.status = ok ? NP_PROG_OK : NP_PROG_BAD_CODE;
  if (!ok)
    return utf8_string(e, error);
  rows[0] = 0;
  if (!catalog)
    np_progmem_rows(&draft, rows, sizeof rows);
  return utf8_string(e, rows);
}

JNIEXPORT jlong JNICALL JNI(newProgramEditor)(JNIEnv *e, jclass c) {
  return (jlong)(intptr_t)calloc(1, sizeof(np_program_editor));
}
JNIEXPORT void JNICALL JNI(closeProgramEditor)(JNIEnv *e, jclass c, jlong handle) {
  np_program_editor *editor = (np_program_editor *)(intptr_t)handle;
  if (editor) {
    np_editor_close(editor);
    free(editor);
  }
}
JNIEXPORT jstring JNICALL JNI(programEditor)(JNIEnv *e, jclass c, jlong handle, jlong h,
                                             jstring command, jint at, jstring input) {
  np_program_editor *editor = (np_program_editor *)(intptr_t)handle;
  if (!editor || !command || !input)
    return NULL;
  const char *cmd = (*e)->GetStringUTFChars(e, command, NULL);
  if (!cmd)
    return NULL;
  char *value = listing_utf8(e, input, editor->message, sizeof editor->message);
  char *result = value ? np_editor_command(editor, (np_app *)(intptr_t)h, cmd, at, value) : NULL;
  if (!value && (!strcmp(cmd, "apply") || !strcmp(cmd, "convert-text")))
    np_editor_mark_error(editor);
  if (!strcmp(cmd, "apply"))
    android_progmem_result.status = result ? NP_PROG_OK : NP_PROG_BAD_CODE;
  free(value);
  (*e)->ReleaseStringUTFChars(e, command, cmd);
  jstring text = result ? utf8_string(e, result) : NULL;
  free(result);
  return text;
}
