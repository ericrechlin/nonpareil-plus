/* SPDX-License-Identifier: GPL-2.0-or-later
 * Win32 command line and instance policy, portable so
 * host tests run the exact rules the frontend uses.
 *
 *   nonpareil.exe [calculator | state.nst | skin.kml | configuration.lod] [/console]
 *   nonpareil.exe /model <calculator> [/console]
 *
 * <calculator> is a startup identifier: the folder name under calculators/
 * (15c, 41cx, 35-v1, 15c-adaptive, ...), case-insensitive. An extensionless
 * name is a calculator id; a V41 configuration is named with its .lod
 * extension. Arguments arrive already converted to the Windows code page.
 */
#ifndef NP_WIN32_CLI_H
#define NP_WIN32_CLI_H
#include "headless.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

typedef enum { NP_CLI_NONE, NP_CLI_KML, NP_CLI_LOD, NP_CLI_STATE, NP_CLI_MODEL, NP_CLI_BARE } np_cli_kind;
typedef struct {
  np_cli_kind kind;  /* NP_CLI_BARE: extensionless name, resolved by the caller */
  bool console, debug_pacs, headless, error;
  const char *mods[16], *programs[16];  /* borrowed from argv */
  int nmods, nprograms;
  char value[4096];
  char message[160];
} np_cli;

static inline bool np_cli_model_id(const char *id) {
  size_t n = strlen(id);
  if (!n || n >= 64) return false;
  for (size_t i = 0; i < n; i++)
    if (!(isalnum((unsigned char)id[i]) || id[i] == '_' || id[i] == '-')) return false;
  return true;
}
/* ASCII case-insensitive comparison of the first n characters (n < 0: whole
   strings). Options and extensions are case-insensitive, as the Win32
   parser before 0.14 was (_wcsicmp for /console, _stricmp for .kml
   and .lod): /CoNsOlE, /Model and x.Lod all count. */
static inline bool np_cli_ieq(const char *a, const char *b, int n) {
  for (int i = 0; n < 0 || i < n; i++, a++, b++) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    if (!*a) return true;
  }
  return true;
}
static inline bool np_cli_fail(np_cli *c, const char *why) {
  c->error = true;
  snprintf(c->message, sizeof c->message, "%s", why);
  return false;
}
static inline bool np_cli_set(np_cli *c, np_cli_kind kind, const char *value) {
  if (c->kind != NP_CLI_NONE) return np_cli_fail(c, "Supply one calculator or document only.");
  if (!*value || strlen(value) >= sizeof c->value) return np_cli_fail(c, "The calculator or document name is empty or too long.");
  c->kind = kind;
  snprintf(c->value, sizeof c->value, "%s", value);
  if (kind == NP_CLI_MODEL) {
    if (!np_cli_model_id(value)) return np_cli_fail(c, "A calculator name uses letters, digits, '-' and '_' only.");
    for (char *p = c->value; *p; p++) *p = (char)tolower((unsigned char)*p);
  }
  return true;
}
/* argv[0] is the program. Returns false (c->error, c->message) on bad input. */
static inline bool np_cli_parse(int argc, char **argv, np_cli *c) {
  memset(c, 0, sizeof *c);
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
    if (!a) return np_cli_fail(c, "Unreadable argument.");
    if (a[0] == '/' || a[0] == '-') {
      const char *name = a + (a[0] == '-' && a[1] == '-' ? 2 : 1);
      if (np_cli_ieq(name, "console", -1)) { c->console = true; continue; }
      if (np_cli_ieq(name, "debug-pacs", -1)) { c->debug_pacs = true; continue; }
      {
        size_t hn = strcspn(name, ":=");
        const char *hname = name;
        bool valued = (hn == 3 && (np_cli_ieq(hname, "mod", 3))) ||
                      (hn == 7 && np_cli_ieq(hname, "program", 7)) ||
                      (hn == 6 && np_cli_ieq(hname, "switch", 6)) ||
                      (hn == 4 && np_cli_ieq(hname, "keys", 4)) ||
                      (hn == 6 && np_cli_ieq(hname, "expect", 6)) ||
                      (hn == 7 && np_cli_ieq(hname, "timeout", 7)) ||
                      (hn == 10 && np_cli_ieq(hname, "faceplates", 10));
        bool flag = valued || (hn == 4 && np_cli_ieq(hname, "show", 4));
        bool headless = (hn == 6 && np_cli_ieq(hname, "switch", 6)) ||
                        (hn == 4 && np_cli_ieq(hname, "keys", 4)) ||
                        (hn == 6 && np_cli_ieq(hname, "expect", 6)) ||
                        (hn == 7 && np_cli_ieq(hname, "timeout", 7)) ||
                        (hn == 4 && np_cli_ieq(hname, "show", 4));
        if (flag) {
          if (headless) c->headless = true;
          if (valued) {
            const char *value = np_option_value(argc, argv, &i);
            if (!value) return np_cli_fail(c, "A command-line option needs a value.");
            if (hn == 3 && np_cli_ieq(name, "mod", 3)) {
              if (c->nmods == 16) return np_cli_fail(c, "Too many --mod arguments.");
              c->mods[c->nmods++] = value;
            } else if (hn == 7 && np_cli_ieq(name, "program", 7)) {
              if (c->nprograms == 16) return np_cli_fail(c, "Too many --program arguments.");
              c->programs[c->nprograms++] = value;
            }
          }
          continue;
        }
      }
      size_t n = strcspn(name, ":=");
      if (n == 5 && np_cli_ieq(name, "model", 5)) {
        const char *value = np_option_value(argc, argv, &i);
        if (!value) return np_cli_fail(c, "/model needs a calculator name, e.g. /model 15c.");
        if (!np_cli_set(c, NP_CLI_MODEL, value)) return false;
        continue;
      }
      return np_cli_fail(c, "Unknown option. Use /model <calculator>, /console, /mod, /program, or a headless flag such as /keys.");
    }
    const char *base = a;
    for (const char *p = a; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
    const char *dot = strrchr(base, '.');
    np_cli_kind kind = !dot ? NP_CLI_BARE
                     : np_cli_ieq(dot, ".kml", -1) ? NP_CLI_KML
                     : np_cli_ieq(dot, ".lod", -1) ? NP_CLI_LOD
                     : np_cli_ieq(dot, ".nst", -1) ? NP_CLI_STATE
                     : NP_CLI_NONE;
    if (kind == NP_CLI_NONE) return np_cli_fail(c, "Open a calculator name, a .nst state, a .kml skin or a V41 .lod configuration.");
    if (!np_cli_set(c, kind, a)) return false;
  }
  return true;
}

/* Settings > General instance policy (win32_settings.h bits passed in):
   Single Instance sends every launch to the one running window; Single
   Instance per Calculator activates a running window that already shows the
   requested calculator, and otherwise starts a new one. Single Instance wins
   when both are set. */
typedef enum { NP_INSTANCE_START, NP_INSTANCE_FORWARD, NP_INSTANCE_ACTIVATE } np_instance_action;
static inline np_instance_action np_instance_decide(bool single, bool per_calculator, bool other_running,
                                                    bool has_model, bool model_running) {
  if (single && other_running) return NP_INSTANCE_FORWARD;
  if (!single && per_calculator && has_model && model_running) return NP_INSTANCE_ACTIVATE;
  return NP_INSTANCE_START;
}
#endif
