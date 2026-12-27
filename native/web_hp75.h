/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HP-75 screen, HP-IL devices, Load Program and plug-in modules.
   Included by web.c for the page's app and scratch_text buffer. */
#include "hp75_ports.h"
#include "hp75_screen_fonts.h"
#include "hp75_load_list.h"
#include "proc_capricorn.h"
#include "sha-256.h"

/* A closing page cannot wait for a Web Crypto promise. */
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_digest(const uint8_t *data, size_t size) {
  static char hex[65];
  uint8_t digest[32];
  calc_sha_256(digest, data, size);
  for (unsigned i = 0; i < sizeof digest; i++)
    snprintf(hex + 2 * i, 3, "%02x", digest[i]);
  return hex;
}

/* The HP-75C's Large Screen: its grids (np_hp75_screen_sizes from 1; 0 the
   face's, np_hp75_screen_choice) and the key hints. -1 when the face has none. */
EMSCRIPTEN_KEEPALIVE
int npw_hp75_screen_grid(int change) {
  if (!app || !np_hp75_large_screen(app)) return -1;
  if (change == 0) np_hp75_set_screen_size(app, 0, 0);
  else if (change > 0 && (unsigned)change <= np_hp75_screen_size_count)
    np_hp75_set_screen_size(app, np_hp75_screen_sizes[change - 1].cols,
                            np_hp75_screen_sizes[change - 1].rows);
  return np_hp75_screen_choice(app);
}
/* The HP-75C's HP-IL devices (doc/native/hp75.md) for the HP-75 open now
   and every one opened after: devices (NP_HP75_*), read_only (bit 0
   HDRIVE1, bit 1 HDRIVE2) and the files in the page's file system ("" for
   none). The page keeps the drives' images in IndexedDB. */
EMSCRIPTEN_KEEPALIVE
void npw_hp75_hpil_set(int devices, int read_only, const char *disc1, const char *disc2,
                       const char *dos_in, const char *dos_out) {
  np_hp75_hpil h = {.devices = (unsigned)devices,
                    .read_only = {(read_only & 1) != 0, (read_only & 2) != 0}};
  snprintf(h.disc[0], sizeof h.disc[0], "%s", disc1 ? disc1 : "");
  snprintf(h.disc[1], sizeof h.disc[1], "%s", disc2 ? disc2 : "");
  snprintf(h.dos_in, sizeof h.dos_in, "%s", dos_in ? dos_in : "");
  snprintf(h.dos_out, sizeof h.dos_out, "%s", dos_out ? dos_out : "");
  np_hp75_hpil_defaults(&h);
  if (app && np_is_hp75(app))
    np_hp75_set_hpil(app, &h);
}
/* the media a new image can have: one "name" a line, the default first marked "*" */
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_media(void) {
  static char out[512];
  size_t n = 0;
  out[0] = 0;
  for (unsigned i = 0; i < np_hp75_medium_count && n < sizeof out; i++)
    n += (size_t)snprintf(out + n, sizeof out - n, "%s%s\n", i == NP_HP75_MEDIUM_DEFAULT ? "*" : "",
                          np_hp75_media[i].name);
  return out;
}
/* a new, empty LIF volume in path: "" or why not */
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_new_image(const char *path, int medium) {
  static char error[300];
  return np_hp75_new_image(path, (unsigned)medium, error, sizeof error) ? "" : error;
}
EMSCRIPTEN_KEEPALIVE
double npw_hp75_disc_stamp(int drive) { return (double)np_hp75_disc_stamp(app, drive); }
/* what path holds ("3 files, 16 MB", "blank medium"), or "!" and why it
   cannot go into a drive */
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_check_image(const char *path) {
  static char about[320];
  char line[300];
  bool ok = np_hp75_check_image(path, line, sizeof line);
  snprintf(about, sizeof about, "%s%s", ok ? "" : "!", line);
  return about;
}
/* Load Program. Web and Android use the checklist in
   hp75_load_list.h. A '1' in chosen selects the corresponding file. */
static np_hp75_load_set web_load;
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_load_read(const char *path) {
  static char error[401] = "!";
  np_hp75_load_free(&web_load);
  if (!app || !np_is_hp75(app)) return "!Load Program is for the HP-75.";
  if (!np_hp75_load_read_file(path, &web_load, error + 1, sizeof error - 1))
    return error;
  size_t size = np_hp75_load_list_size(&web_load);
  return np_hp75_load_list(app, &web_load, scratch_text(size), size);
}
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_load(const char *chosen) {
  static char message[1024];
  bool *pick = calloc(web_load.count ? web_load.count : 1, sizeof *pick);
  if (!pick) return "!Out of memory.";
  size_t want = 0;
  for (size_t i = 0; i < web_load.count && chosen && chosen[i]; i++)
    want += pick[i] = chosen[i] == '1' && web_load.files[i].loadable;
  int loaded = want ? np_hp75_load(app, &web_load, pick, message + 1, sizeof message - 1) : -1;
  free(pick);
  if (!want) snprintf(message + 1, sizeof message - 1, "No file was chosen.");
  message[0] = loaded > 0 && (size_t)loaded == want ? ' ' : '!';
  return message[0] == ' ' ? message + 1 : message;
}
EMSCRIPTEN_KEEPALIVE
int npw_hp75_doslink_error(void) { return np_hp75_doslink_error(app); }
/* DOSLINK's Clear pointer (ILPer's "C") */
EMSCRIPTEN_KEEPALIVE
void npw_hp75_doslink_clear(void) {
  if (app) np_hp75_doslink_clear(app);
}

/* The HP-75's clock from the computer at a cold start (np_hp75_set_host_clock),
   for every HP-75: change 0 or 1 sets it; returns it. */
EMSCRIPTEN_KEEPALIVE
int npw_hp75_host_clock(int change) {
  if (change >= 0) np_hp75_set_host_clock(change != 0);
  return np_hp75_host_clock() ? 1 : 0;
}
/* The Large Screen's font for every HP-75 (np_hp75_set_screen_font): change
   >= 0 sets it; returns it. The page remembers it by name. */
EMSCRIPTEN_KEEPALIVE
int npw_hp75_screen_font(int change) {
  if (change >= 0) np_hp75_set_screen_font(app, change);
  return np_hp75_screen_font();
}
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_screen_font_name(int font) {
  const char *name = np_hp75_screen_font_name(font);
  return name ? name : "";
}
EMSCRIPTEN_KEEPALIVE
int npw_hp75_key_hints(int change) {
  if (!app || !np_hp75_large_screen(app)) return -1;
  if (change >= 0) np_hp75_set_key_hints(app, change != 0);
  return np_hp75_key_hints(app) ? 1 : 0;
}

/* The HP-75C's modules (hp75_ports.h): the bundled ROMs this page has, as
   "file<TAB>name" lines; a port's module; the memory module; the Expansion
   Pod. A change returns "" or why it was refused. -1 when not an HP-75. */
static char hp75_modules_text[512];
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_module_list(void) {
  hp75_modules_text[0] = 0;
  if (!np_is_hp75(app)) return hp75_modules_text;
  for (unsigned i = 0; i < np_hp75_module_count; i++)
    if (np_hp75_module_available(app, i)) {
      size_t n = strlen(hp75_modules_text);
      snprintf(hp75_modules_text + n, sizeof hp75_modules_text - n, "%s\t%s\n",
               np_hp75_modules[i].file, np_hp75_modules[i].name);
    }
  return hp75_modules_text;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_port(int port) {
  hp75_modules_text[0] = 0;
  if (np_is_hp75(app) && port >= 1 && port <= NP_HP75_PORTS)
    snprintf(hp75_modules_text, sizeof hp75_modules_text, "%s", capricorn_port(app->sim, port));
  return hp75_modules_text;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_port_set(int port, const char *file) {
  hp75_modules_text[0] = 0;
  np_hp75_port_change(app, port, file && *file ? file : NULL, hp75_modules_text, sizeof hp75_modules_text);
  return hp75_modules_text;
}
EMSCRIPTEN_KEEPALIVE
int npw_hp75_ram(void) { return np_is_hp75(app) ? np_hp75_ram_module(app) : -1; }
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_ram_set(int in) {
  hp75_modules_text[0] = 0;
  np_hp75_ram_change(app, in != 0, hp75_modules_text, sizeof hp75_modules_text);
  return hp75_modules_text;
}
/* the Pod's memory in KB (0: none); -1 when not an HP-75, -2 when its ROM
   is not on this page */
EMSCRIPTEN_KEEPALIVE
int npw_hp75_pod(void) {
  if (!np_is_hp75(app)) return -1;
  int kb = np_hp75_pod(app);
  return kb || np_hp75_pod_available(app) ? kb : -2;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_hp75_pod_set(int kb) {
  hp75_modules_text[0] = 0;
  np_hp75_pod_change(app, kb, hp75_modules_text, sizeof hp75_modules_text);
  return hp75_modules_text;
}
