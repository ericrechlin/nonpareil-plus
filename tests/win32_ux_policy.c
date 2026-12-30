/* SPDX-License-Identifier: GPL-2.0-or-later
 * Host checks of the Win32 UX policy (portable
 * headers only: no window, no clipboard, no registry).
 */
#include "app.h"
#include "win32_settings.h"
#include "win32_ux.h"
#include "aspect_sizing.h"
#include "debug.h"
#include "win32_calculators.h"
#include "win32_cli.h"
#include "back_diagram.h"
#include "back_label.h"
#include "about_text.h" /* 194: About names the release version */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

/* Settings labels are words, not INI key names such as
   "AutoSaveFiles": every word outside parentheses starts with a capital
   and no word has a capital after a lower-case letter. */
static void settings_labels(void) {
  unsigned seen = 0;
  for (unsigned i = 0; i < NP_WS_OPTION_COUNT; i++) {
    const char *label = np_ws_options[i].label;
    CHECK(label && *label);
    CHECK(!(seen & np_ws_options[i].bit));
    seen |= np_ws_options[i].bit;
    int depth = 0;
    for (const char *p = label; *p; p++) {
      if (*p == '(') depth++;
      if (*p == ')') depth--;
      bool word_start = p == label || p[-1] == ' ';
      /* Short connecting words may stay lower case ("Single Instance per Calculator"). */
      static const char *small[] = {"per ", "of ", "and ", "for ", "to ", "the ", "a ", "in "};
      bool small_word = false;
      for (unsigned k = 0; k < sizeof small / sizeof small[0]; k++)
        small_word |= p > label && !strncmp(p, small[k], strlen(small[k]));
      if (!depth && word_start && !small_word && isalpha((unsigned char)*p) && !isupper((unsigned char)*p)) {
        fprintf(stderr, "lower-case word in \"%s\"\n", label);
        CHECK(0);
      }
      if (p > label && islower((unsigned char)p[-1]) && isupper((unsigned char)*p)) {
        fprintf(stderr, "INI-style key name in \"%s\"\n", label);
        CHECK(0);
      }
    }
    CHECK(!depth);
  }
  bool autosave = false, exit_save = false;
  for (unsigned i = 0; i < NP_WS_OPTION_COUNT; i++) {
    autosave |= np_ws_options[i].bit == NP_WS_AUTOSAVE && !strncmp(np_ws_options[i].label, "Auto Save Files", 15);
    exit_save |= np_ws_options[i].bit == NP_WS_EXIT_SAVE && !strcmp(np_ws_options[i].label, "Auto Save On Exit");
  }
  CHECK(autosave && exit_save);
  printf("PASS %u settings labels are plain words (Auto Save Files, Auto Save On Exit)\n",
         (unsigned)NP_WS_OPTION_COUNT);
}

/* Shortcuts only in the right-hand column; Ctrl+C on Copy Display
   as Value, Ctrl+V on Paste as entry into X (the label was
   Paste Stack before; the accelerator is unchanged), every command
   present once. */
static void edit_menu(void) {
  unsigned seen = 0, shortcuts = 0;
  for (unsigned i = 0; i < NP_UX_EDIT_COUNT; i++) {
    const np_ux_menu_item *item = &np_ux_edit_menu[i];
    if (item->command == NP_UX_EDIT_SEPARATOR) {
      CHECK(!item->label && i > 0 && i + 1 < NP_UX_EDIT_COUNT &&
            np_ux_edit_menu[i - 1].command != NP_UX_EDIT_SEPARATOR);
      continue;
    }
    CHECK(item->label && !(seen & 1u << item->command));
    seen |= 1u << item->command;
    const char *tab = strchr(item->label, '\t');
    size_t body = tab ? (size_t)(tab - item->label) : strlen(item->label);
    for (size_t j = 0; j + 4 <= body; j++)
      CHECK(strncmp(item->label + j, "Ctrl", 4)); /* no shortcut inside the label */
    if (tab) {
      CHECK(tab[1] && !strchr(tab + 1, '\t'));
      shortcuts++;
    }
    if (item->command == NP_UX_EDIT_COPY_VALUE) CHECK(tab && !strcmp(tab + 1, "Ctrl+C"));
    if (item->command == NP_UX_EDIT_PASTE) CHECK(tab && !strcmp(tab + 1, "Ctrl+V"));
    /* No bare-Ctrl shortcut; text and image have chords. */
    if (item->command == NP_UX_EDIT_COPY_TEXT) CHECK(tab && !strcmp(tab + 1, "Ctrl+Shift+C"));
    if (item->command == NP_UX_EDIT_COPY_IMAGE) CHECK(tab && !strcmp(tab + 1, "Ctrl+Alt+C"));
    if (tab) CHECK(strcmp(tab + 1, "Ctrl alone") && strstr(tab + 1, "+"));
  }
  CHECK(seen == 0x7f && shortcuts == 4);
  /* Mnemonics are unique within the menu. */
  char letters[16] = "";
  for (unsigned i = 0; i < NP_UX_EDIT_COUNT; i++) {
    const char *amp = np_ux_edit_menu[i].label ? strchr(np_ux_edit_menu[i].label, '&') : NULL;
    if (!amp) continue;
    char c = (char)tolower((unsigned char)amp[1]);
    CHECK(!strchr(letters, c));
    letters[strlen(letters)] = c;
  }
  puts("PASS Edit menu shortcuts in the right-hand column; Ctrl+C = Value, "
       "Ctrl+Shift+C = Text, Ctrl+Alt+C = Image, no bare Ctrl");
}

/* 5: Variant lives in the View menu, after Back Faceplate —
   never in File — with the separators well formed (no leading, trailing or
   doubled one). */
static void view_menu(void) {
  bool variant = false, back = false, order = false, magnify = false,
       magnify_order = false, zoom = false;
  unsigned commands = 0;
  for (int i = 0; i < NP_UX_VIEW_ITEMS; i++) {
    const np_ux_menu_item *item = &np_ux_view_menu[i];
    if (item->command == NP_UX_VIEW_SEPARATOR) {
      CHECK(item->label == NULL);
      CHECK(i > 0 && i + 1 < NP_UX_VIEW_ITEMS);      /* not leading/trailing */
      CHECK(np_ux_view_menu[i - 1].command != NP_UX_VIEW_SEPARATOR);
      continue;
    }
    CHECK(item->label && *item->label);
    if (item->command == NP_UX_VIEW_BACK) back = true;
    if (item->command == NP_UX_VIEW_POPUP_VARIANT) {
      variant = true;
      order = back;                                   /* after Back Faceplate */
    }
    if (item->command == NP_UX_VIEW_MAGNIFY) {
      magnify = true;
      /* Beside the other appearance choices, after Keep
         Proportions and before the size entries */
      magnify_order = i > 0 &&
          np_ux_view_menu[i - 1].command == NP_UX_VIEW_PROPORTIONS;
    }
    /* Every size lives in View > Zoom, in a group of its own. */
    if (item->command == NP_UX_VIEW_POPUP_ZOOM)
      zoom = !zoom && !strcmp(item->label, "&Zoom") &&
          np_ux_view_menu[i - 1].command == NP_UX_VIEW_SEPARATOR &&
          np_ux_view_menu[i + 1].command == NP_UX_VIEW_SEPARATOR;
    if (item->command >= 0) commands |= 1u << item->command;
  }
  CHECK(np_ux_view_menu[0].command == NP_UX_VIEW_POPUP_SPEED);
  CHECK(variant && order && back);
  CHECK(magnify && magnify_order);
  CHECK(zoom);
  CHECK(commands == (1u << NP_UX_VIEW_COMMANDS) - 1); /* every command once */
  /* View > Zoom: Zoom In, Zoom Out, Default Zoom, a separator, then each
     size by its step (aspect_sizing.h): 0.5x ... the monitor's largest. */
  CHECK(NP_UX_ZOOM_MENU_ITEMS == 5 && NP_UX_ZOOM_COMMANDS == 3);
  CHECK(np_ux_zoom_menu[0].command == NP_UX_ZOOM_IN && !strncmp(np_ux_zoom_menu[0].label, "Zoom &In\t", 9));
  CHECK(np_ux_zoom_menu[1].command == NP_UX_ZOOM_OUT && !strncmp(np_ux_zoom_menu[1].label, "Zoom &Out\t", 10));
  CHECK(np_ux_zoom_menu[2].command == NP_UX_ZOOM_DEFAULT && !strncmp(np_ux_zoom_menu[2].label, "&Default Zoom\t", 14));
  CHECK(np_ux_zoom_menu[3].command == NP_UX_ZOOM_SEPARATOR && !np_ux_zoom_menu[3].label);
  CHECK(np_ux_zoom_menu[4].command == NP_UX_ZOOM_SIZES && !np_ux_zoom_menu[4].label);
  /* The sizes come from the monitor: 0.5x, 0.75x, 1x, then
     every 0.5x up to the largest that fits, at least to 3x. */
  double steps[NP_ZOOM_STEPS_MAX];
  static const double small[] = {0.5, 0.75, 1, 1.5, 2, 2.5, 3};
  CHECK(np_zoom_step_list(1.2, steps) == 7);
  for (int i = 0; i < 7; i++) CHECK(steps[i] == small[i]);
  CHECK(np_zoom_step_list(0, steps) == 7 && steps[6] == 3);
  CHECK(np_zoom_step_list(5.3, steps) == 11 && steps[10] == 5 && steps[9] == 4.5);
  CHECK(np_zoom_step_list(5.0, steps) == 11 && steps[10] == 5);
  CHECK(np_zoom_step_list(1000, steps) == NP_ZOOM_STEPS_MAX);
  puts("PASS Variant in the View menu after Back Faceplate; "
       "Magnify Display after Keep Proportions; View > Zoom holds "
       "Zoom In, Zoom Out, Default Zoom, then 0.5x up to the monitor's largest; separators well formed");
}

/* 5: the speed set and its storage text round-trip, and a
   missing, malformed or retired value falls back to the default 1x, so a
   model with no saved speed never inherits another model's choice. */
static void speed_policy(void) {
  CHECK(NP_UX_SPEED_COUNT == 7);
  CHECK(np_ux_speed_values[NP_UX_SPEED_DEFAULT] == 1.0);
  CHECK(!strcmp(np_ux_speed_labels[NP_UX_SPEED_DEFAULT], "1x (normal)"));
  for (int i = 0; i < NP_UX_SPEED_COUNT; i++) {
    CHECK(np_ux_speed_index(np_ux_speed_values[i]) == i);
    CHECK(np_ux_speed_parse(np_ux_speed_text(np_ux_speed_values[i])) == np_ux_speed_values[i]);
  }
  CHECK(np_ux_speed_values[NP_UX_SPEED_COUNT - 1] == 0.0);          /* Maximum */
  CHECK(!strcmp(np_ux_speed_text(0.0), "0"));
  /* Nothing else is remembered: 16x turbo is a held key, not a choice. */
  CHECK(np_ux_speed_index(16.0) == -1 && np_ux_speed_index(0.75) == -1);
  CHECK(np_ux_speed_parse("16") == 1.0);
  CHECK(np_ux_speed_parse("") == 1.0 && np_ux_speed_parse("fast") == 1.0);
  CHECK(np_ux_speed_parse(NULL) == 1.0 && np_ux_speed_parse("2junk") == 1.0);
  CHECK(np_ux_speed_text(16.0)[0] == '1');                          /* default's text */
  puts("PASS per-model speed set round-trips; unknown values fall back to 1x");
}

/* One frame for every Tools window, titles in the menu's words, and
   the Disassembly Listing has its full listing as soon as it opens. */
static void tool_windows(const char *root) {
  for (unsigned i = 0; i < NP_UX_TOOL_COUNT; i++) {
    const np_ux_tool *t = &np_ux_tools[i];
    CHECK(t->menu && *t->menu);
    unsigned long style = np_ux_tool_style(t->frame);
    CHECK(style & NP_UX_WS_CAPTION && style & NP_UX_WS_SYSMENU);
    CHECK(!(style & (NP_UX_WS_MINIMIZEBOX | NP_UX_WS_MAXIMIZEBOX)));
    CHECK(!!(style & NP_UX_WS_THICKFRAME) == (t->frame == NP_UX_TOOL_SIZABLE));
    if (!t->title) continue;
    char words[128]; size_t n = 0;
    for (const char *p = t->menu; *p && n < sizeof words - 1; p++) if (*p != '&') words[n++] = *p;
    words[n] = 0;
    if (n > 3 && !strcmp(words + n - 3, "...")) words[n - 3] = 0;
    if (strcmp(words, t->title)) { fprintf(stderr, "title \"%s\" vs menu \"%s\"\n", t->title, t->menu); CHECK(0); }
    for (unsigned j = 0; j < i; j++) CHECK(!np_ux_tools[j].title || strcmp(np_ux_tools[j].title, t->title));
  }
  CHECK(!strcmp(np_ux_tools[NP_UX_CARD_LIBRARY].title, "Card Library")); /* 125 */
  CHECK(np_ux_tool_ex_style() == NP_UX_WS_EX_TOOLWINDOW);
  const char *models[] = {"41cx", "15c", "35", "25"};
  for (unsigned m = 0; m < 4; m++) {
    char skin[4096];
    snprintf(skin, sizeof skin, "%s/%s/%s.kml", root, models[m], models[m]);
    if (access(skin, R_OK))
      snprintf(skin, sizeof skin, "%s/%s-adaptive/%s.kml", root, models[m], models[m]);
    np_app *a = np_open(skin); CHECK(a);
    sim_advance(a->sim, 100000); sim_stop(a->sim);
    static char text[32768]; np_debug_disassembly(a, text, sizeof text);
    unsigned lines = 0; bool pc = false;
    for (const char *p = text; (p = strstr(p, "\r\n")); p += 2) lines++;
    pc = strstr(text, "\r\n=>") != NULL;
    CHECK(!strncmp(text, "[Disassembly] ", 14) && pc && lines >= NP_DEBUG_DIS_LINES);
    np_close(a);
  }
  printf("PASS %u Tools windows share one frame (close button only) and use the menu's words; "
         "the disassembly is complete on open (41CX, 15C, 35, 25)\n", (unsigned)NP_UX_TOOL_COUNT);
}

/* Friendly names, the same on every platform: the KML title read
   by Win32 Known Calculators, and the "title" field of models.json that the
   web and Android frontends load. */
static void friendly_names(const char *root) {
  static const struct { const char *id, *title; } names[] = {
    {"01", "01 Calculator Watch"}};
  static np_known_calculators catalog;
  np_known_scan(root, &catalog);
  CHECK(catalog.count > 30 && !catalog.overflow);
  char path[4096]; snprintf(path, sizeof path, "%s/models.json", root);
  FILE *f = fopen(path, "rb"); CHECK(f);
  static char json[1 << 23]; size_t n = fread(json, 1, sizeof json - 1, f); fclose(f);
  CHECK(n > 0 && n < sizeof json - 1); json[n] = 0;
  for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
    bool found = false;
    for (unsigned j = 0; j < catalog.count; j++)
      /* The model's own folder (<root>/<id>/): its adaptive face, other skins
         and appearance variants (01-silver) are titled by their own
         KML. Folder names below root only: the checkout's path may contain
         "-adaptive". */
      if (!strcmp(catalog.item[j].id, names[i].id) && !strncmp(catalog.item[j].path + strlen(root) + 1, names[i].id, strlen(names[i].id))
          && catalog.item[j].path[strlen(root) + 1 + strlen(names[i].id)] == '/') {
        CHECK(!strcmp(catalog.item[j].title, names[i].title));
        found = true;
      }
    CHECK(found);
    char entry[256]; snprintf(entry, sizeof entry, "\"id\": \"%s\",", names[i].id);
    const char *at = strstr(json, entry); CHECK(at);
    const char *next = strstr(at + 1, "\"id\": \""); 
    char title[256]; snprintf(title, sizeof title, "\"title\": \"%s\"", names[i].title);
    const char *t = strstr(at, title); CHECK(t && (!next || t < next));
  }
  /* The 95C has only an adaptive face. */
  const np_known_calculator *hp95c = np_known_folder(&catalog, "95c-adaptive");
  CHECK(hp95c && !strcmp(hp95c->title, "95C Programmable Scientific Printing Calculator (reconstructed)"));
  /* Every model in the shared catalog carries a title. */
  unsigned ids = 0, titles = 0;
  for (const char *p = json; (p = strstr(p, "\n    {\n      \"id\": ")); p++) ids++;
  for (const char *p = json; (p = strstr(p, "\n      \"title\": ")); p++) titles++;
  CHECK(ids > 30 && titles == ids);
  printf("PASS 01 Calculator Watch in Known Calculators and models.json (%u titled models)\n", ids);
}

/* Calculator on the command line, and the instance policy. */
static np_cli parse(const char *line) {
  static char buffer[1024]; char *argv[64]; int argc = 0;
  snprintf(buffer, sizeof buffer, "nonpareil.exe %s", line);
  for (char *p = strtok(buffer, " "); p && argc < 64; p = strtok(NULL, " ")) argv[argc++] = p;
  np_cli c; np_cli_parse(argc, argv, &c); return c;
}
static void command_line(const char *root) {
  np_cli c;
  c = parse("15c"); CHECK(!c.error && c.kind == NP_CLI_BARE && !strcmp(c.value, "15c") && !c.console);
  c = parse("/model 41CX /console"); CHECK(!c.error && c.kind == NP_CLI_MODEL && !strcmp(c.value, "41cx") && c.console);
  c = parse("/model:41c"); CHECK(!c.error && c.kind == NP_CLI_MODEL && !strcmp(c.value, "41c"));
  c = parse("--model=16c"); CHECK(!c.error && c.kind == NP_CLI_MODEL && !strcmp(c.value, "16c"));
  c = parse("C:\\calc\\15c\\15c.kml"); CHECK(!c.error && c.kind == NP_CLI_KML);
  c = parse("session.LOD /console"); CHECK(!c.error && c.kind == NP_CLI_LOD && c.console);
  c = parse("/console"); CHECK(!c.error && c.kind == NP_CLI_NONE && c.console);
  /* Options and extensions in any case, as before 0.14: the Windows
     CLI harness starts with /CoNsOlE "session CV" (this helper splits on spaces, so one word). */
  c = parse("/CoNsOlE session"); CHECK(!c.error && c.kind == NP_CLI_BARE && !strcmp(c.value, "session") && c.console);
  c = parse("-Console"); CHECK(!c.error && c.console);
  c = parse("--CONSOLE"); CHECK(!c.error && c.console);
  c = parse("/MoDeL 15C"); CHECK(!c.error && c.kind == NP_CLI_MODEL && !strcmp(c.value, "15c"));
  c = parse("/Model:41Cx"); CHECK(!c.error && c.kind == NP_CLI_MODEL && !strcmp(c.value, "41cx"));
  c = parse("C:\\calc\\15c\\15c.KmL"); CHECK(!c.error && c.kind == NP_CLI_KML);
  c = parse("session.lOd"); CHECK(!c.error && c.kind == NP_CLI_LOD);
  c = parse("C:\\calc\\15c.NsT"); CHECK(!c.error && c.kind == NP_CLI_STATE && !strcmp(c.value, "C:\\calc\\15c.NsT"));
  c = parse("/consoles"); CHECK(c.error);
  c = parse("/cons"); CHECK(c.error);
  c = parse("/models 15c"); CHECK(c.error);
  c = parse("notes.kmlx"); CHECK(c.error);
  c = parse(""); CHECK(!c.error && c.kind == NP_CLI_NONE);
  c = parse("/model"); CHECK(c.error && c.message[0]);
  c = parse("/model ../15c"); CHECK(c.error);
  c = parse("15c 41cx"); CHECK(c.error);
  c = parse("/model 15c 41cx.kml"); CHECK(c.error);
  c = parse("/bogus"); CHECK(c.error);
  c = parse("15c /keys 2+3 /show"); CHECK(!c.error && c.headless && !c.console && c.kind == NP_CLI_BARE);
  c = parse("15c --keys 2 -show"); CHECK(!c.error && c.headless);
  c = parse("41cv /mod TIME.MOD /keys 2 /expect 2"); CHECK(!c.error && c.headless);
  c = parse("41cx /mod TIME.MOD /program app.raw"); CHECK(!c.error && !c.headless && c.kind == NP_CLI_BARE);
  c = parse("41cx /program app.raw"); CHECK(!c.error && !c.headless);
  c = parse("/console"); CHECK(!c.error && c.console && !c.headless);
  c = parse("/keys"); CHECK(c.error);
  c = parse("notes.txt"); CHECK(c.error);
  static np_known_calculators catalog; np_known_scan(root, &catalog);
  /* A model's default face is its adaptive face. A command-line model id
     opens that default; a folder name that is not a model id keeps that
     folder (np_known_folder, np_known_command_line). */
  const np_known_calculator *k = np_known_find(&catalog, "15c");
  CHECK(k && !strcmp(k->id, "15c") && strstr(k->path, "/15c-adaptive/15c.kml"));
  k = np_known_folder(&catalog, "15c");
  CHECK(k && !strcmp(k->id, "15c") && strstr(k->path, "/15c/15c.kml"));
  k = np_known_command_line(&catalog, "15c");
  CHECK(k && !strcmp(k->id, "15c") && strstr(k->path, "/15c-adaptive/15c.kml"));
  k = np_known_command_line(&catalog, "41cx");
  CHECK(k && !strcmp(k->id, "41cx") && strstr(k->path, "/41cx-adaptive/41cx.kml"));
  k = np_known_command_line(&catalog, "15c-adaptive");
  CHECK(k && !strcmp(k->id, "15c") && strstr(k->path, "/15c-adaptive/15c.kml"));
  k = np_known_command_line(&catalog, "hp15c");
  CHECK(k && !strcmp(k->id, "15c") && strstr(k->path, "/15c-adaptive/15c.kml"));
  k = np_known_find(&catalog, "15C-Adaptive"); CHECK(k && !strcmp(k->id, "15c") && strstr(k->path, "/15c-adaptive/15c.kml"));
  /* The 15C Max and 16C Extended are firmware of the 15C and 16C (Calculator >
     Firmware), no longer calculators of their own: no folder, no catalog entry. */
  CHECK(!np_known_folder(&catalog, "15c-192") && !np_known_find(&catalog, "15c-192"));
  CHECK(!np_known_folder(&catalog, "16c-extended") && !np_known_find(&catalog, "16c-extended"));
  /* Another skin of a model (<model>-<skin>/<model>.kml, the later HP-35):
     offered under its model, titled by its KML; orientation variants are not. */
  k = np_known_find(&catalog, "35-later");
  CHECK(k && !strcmp(k->id, "35") && !strcmp(k->title, "35 Scientific Calculator (later)") && strstr(k->path, "/35-later/35.kml"));
  CHECK(!np_known_find(&catalog, "21-landscape") && !np_known_find(&catalog, "15c-portrait"));
  CHECK(np_known_find(&catalog, "41cx") && !np_known_find(&catalog, "99z") && !np_known_find(&catalog, "15"));
  /* single, per calculator, another instance running, model known, model's window found */
  CHECK(np_instance_decide(false, false, true, true, true) == NP_INSTANCE_START);
  CHECK(np_instance_decide(true, false, true, true, false) == NP_INSTANCE_FORWARD);
  CHECK(np_instance_decide(true, false, false, true, false) == NP_INSTANCE_START);
  CHECK(np_instance_decide(true, true, true, true, true) == NP_INSTANCE_FORWARD);      /* Single Instance wins */
  CHECK(np_instance_decide(false, true, true, true, true) == NP_INSTANCE_ACTIVATE);
  CHECK(np_instance_decide(false, true, true, true, false) == NP_INSTANCE_START);    /* another model: new window */
  CHECK(np_instance_decide(false, true, true, false, false) == NP_INSTANCE_START);   /* no calculator named */
  bool option = false;
  for (unsigned i = 0; i < NP_WS_OPTION_COUNT; i++)
    option |= np_ws_options[i].bit == NP_WS_SINGLE_MODEL && strstr(np_ws_options[i].label, "Single Instance per Calculator");
  CHECK(option && (NP_WS_FLAGS & NP_WS_SINGLE_MODEL));
  np_window_settings ws = np_ws_defaults(); ws.flags |= NP_WS_SINGLE_MODEL; ws.checksum = np_ws_checksum(&ws);
  CHECK(np_ws_valid(&ws));
  puts("PASS /model and bare calculator names, catalog lookup, Single Instance per Calculator policy");
}

/* Every Known Calculators entry with a back shows a drawn label
   (back_diagram.h); since 0.16 none is a photograph, and the
   source provenance credits the drawings. */
/* Source and license notes belong in CREDITS and LICENSES, not in Help > About. */
static bool about_without_notes(const char *text) {
  return !strstr(text, "CIAAW") && !strstr(text, "Open Government Licence") && !strstr(text, "Wand constants") &&
         !strstr(text, "New code of Nonpareil+");
}

/* The same for the About texts that are written in a page or in Java: from START to END in FILE. */
static void about_in_source(const char *file, const char *start, const char *end) {
  char path[4096];
  snprintf(path, sizeof path, "%s/%s", NP_SOURCE_DIR, file);
  FILE *f = fopen(path, "rb"); CHECK(f);
  CHECK(!fseek(f, 0, SEEK_END));
  long size = ftell(f); CHECK(size > 0); rewind(f);
  char *text = malloc((size_t)size + 1); CHECK(text);
  CHECK(fread(text, 1, (size_t)size, f) == (size_t)size); fclose(f); text[size] = 0;
  char *from = strstr(text, start); CHECK(from);
  char *to = strstr(from, end); CHECK(to); *to = 0;
  CHECK(strstr(from, "Eric Rechlin") && about_without_notes(from));
  free(text);
}

static void back_faceplates(const char *root) {
  char path[4096], sources[16384] = "";
  snprintf(path, sizeof path, "%s/doc/native/back-labels-sources.txt", NP_SOURCE_DIR);
  FILE *f = fopen(path, "rb"); CHECK(f);
  size_t n = fread(sources, 1, sizeof sources - 1, f); fclose(f); sources[n] = 0;
  CHECK(strstr(sources, "Eric Rechlin") && strstr(sources, "12C Back.svg"));
  static np_known_calculators catalog; np_known_scan(root, &catalog);
  unsigned with = 0;
  for (unsigned i = 0; i < catalog.count; i++) {
    const char *id = catalog.item[i].id;
    CHECK(!np_back_photo(id));
    bool voyager = !strcmp(id, "10c") || !strcmp(id, "11c") || !strcmp(id, "12c") || !strncmp(id, "15c", 3) || !strncmp(id, "16c", 3);
    if (voyager) CHECK(np_back_diagram_available(id));
    with += np_back_diagram_available(id);
  }
  CHECK(with >= 7 && !np_back_photo(NULL));
  printf("PASS %u Known Calculators entries have a drawn back label (every Voyager as drawn art), no photos\n", with);
}

/* The Smooth scaling choices read as words. */
static void scaling_labels(void) {
  CHECK(!strcmp(np_ws_scaling_labels[NP_WS_LANCZOS], "Lanczos"));
  CHECK(!strcmp(np_ws_scaling_labels[NP_WS_HALFTONE], "Halftone"));
  CHECK(!strcmp(np_ws_scaling_labels[NP_WS_NEAREST], "Nearest neighbor"));
  CHECK(sizeof np_ws_scaling_labels / sizeof np_ws_scaling_labels[0] == NP_WS_NEAREST + 1);
  puts("PASS Smooth scaling = Lanczos, Halftone, Nearest neighbor");
}

/* 0.16: the pointer is a hand over every key and switch and the
   arrow elsewhere: stock and adaptive faces, stretched and letterboxed in a
   client area, and never over the back faceplate (np_cursor_hand). */
static void hand_cursor(const char *root) {
  const char *skins[][2] = {{"15c", "15c"}, {"15c-adaptive", "15c"}, {"41cx-adaptive", "41cx"}, {"35-adaptive", "35"}};
  const unsigned with_switch[] = {0, 0, 0, 1};      /* the HP-35's OFF/ON; the Voyagers' and the 41's ON is a key */
  for (unsigned s = 0; s < 4; s++) {
    char path[4096]; snprintf(path, sizeof path, "%s/%s/%s.kml", root, skins[s][0], skins[s][1]);
    np_app *a = np_open(path); CHECK(a && a->kml && a->width > 0 && a->height > 0);
    /* the face 1.7 x 1.3 its size, letterboxed at (40, 25) in the client */
    int left = 40, top = 25, right = left + a->width * 17 / 10, bottom = top + a->height * 13 / 10;
    #define CLIENT(v, lo, hi, n) ((lo) + (int)(((int64_t)(v) * ((hi) - (lo)) + (n) / 2) / (n)))
    unsigned keys = 0, switches = 0;
    for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {
      const kml_button_t *b = a->kml->button[i];
      if (!b || b->virtual) continue;
      int cx = CLIENT(b->offset.x + b->size.width / 2, left, right, a->width);
      int cy = CLIENT(b->offset.y + b->size.height / 2, top, bottom, a->height);
      CHECK(np_cursor_hand(a, cx, cy, left, top, right, bottom, false));
      CHECK(!np_cursor_hand(a, cx, cy, left, top, right, bottom, true));     /* the back faceplate */
      keys++;
    }
    for (unsigned i = 0; i < KML_MAX_SWITCH; i++) {
      const kml_switch_t *w = a->kml->kswitch[i];
      if (!w) continue;
      CHECK(np_cursor_hand(a, CLIENT(w->offset.x + w->size.width / 2, left, right, a->width),
                           CLIENT(w->offset.y + w->size.height / 2, top, bottom, a->height), left, top, right, bottom, false));
      switches++;
    }
    if (with_switch[s]) {
      kml_switch_t *power = a->kml->kswitch[0];
      int y = power->offset.y + power->size.height / 2;
      for (int p = 0; p < 2; p++) {
        int x = power->offset.x + (p ? power->size.width + 4 : -8);
        power->has_label[p] = true;
        power->label_offset[p] = (kml_offset_t){x, y - 4};
        power->label_size[p] = (kml_size_t){8, 8};
        CHECK(np_control_at(a, x + 4, y));
        CHECK(np_cursor_hand(a, CLIENT(x + 4, left, right, a->width),
                             CLIENT(y, top, bottom, a->height),
                             left, top, right, bottom, false) == (p == 1));
      }
    }
    CHECK(keys >= 30 && switches >= with_switch[s]);
    /* the arrow: the letterbox, and the display (no key there) */
    CHECK(!np_cursor_hand(a, left - 5, (top + bottom) / 2, left, top, right, bottom, false));
    CHECK(!np_cursor_hand(a, right + 3, top + 3, left, top, right, bottom, false));
    int dx = CLIENT(a->kml->display_offset.x + a->kml->display_size.width / 2, left, right, a->width);
    int dy = CLIENT(a->kml->display_offset.y + a->kml->display_size.height / 2, top, bottom, a->height);
    CHECK(!np_cursor_hand(a, dx, dy, left, top, right, bottom, false));
    #undef CLIENT
    np_close(a);
  }
  CHECK(!np_cursor_hand(NULL, 10, 10, 0, 0, 100, 100, false));
  puts("PASS: a hand over every key and switch (stock and adaptive, stretched and letterboxed), "
       "the arrow over guarded OFF labels, the letterbox, the display and the back faceplate");
}

/* 0.16, Windows' half of "Load skin...": a KML with no ROM beside
   it does not open by itself, but opens with the model's shipped ROM. */
static void rom_less_skin(const char *root) {
  static np_known_calculators catalog; np_known_scan(root, &catalog);
  char dir[] = "/tmp/np-romless-XXXXXX"; CHECK(mkdtemp(dir));
  char src[4096], dst[4096], rom[4096], cmd[9000];
  snprintf(src, sizeof src, "%s/15c", root);
  snprintf(cmd, sizeof cmd, "cd '%s' && for f in *; do case \"$f\" in *.ncd) ;; *) cp -r \"$f\" '%s/'; esac; done", src, dir);
  CHECK(system(cmd) == 0);
  snprintf(dst, sizeof dst, "%s/15c.kml", dir);
  CHECK(!np_open(dst));                                          /* no ROM beside it */
  CHECK(np_known_rom(&catalog, "15c", rom, sizeof rom) && strstr(rom, "15c.ncd") && !strcmp(rom + strlen(rom) - 4, ".ncd"));
  np_app *a = np_open_rom(dst, rom);
  CHECK(a && a->kml && !strcmp(a->kml->model, "15c") && !strcmp(a->ncd, rom));   /* the skin, the shipped ROM */
  np_close(a);
  CHECK(!np_known_rom(&catalog, "99z", rom, sizeof rom) && !np_known_rom(&catalog, "", rom, sizeof rom) && !np_known_rom(NULL, "15c", rom, sizeof rom));
  snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir); CHECK(system(cmd) == 0);
  puts("PASS: a skin without its ROM opens with the model's shipped ROM (np_known_rom + np_open_rom)");
}

int main(int argc, char **argv) {
  CHECK(argc == 2);
  settings_labels();
  scaling_labels();
  edit_menu();
  view_menu();
  speed_policy();
  tool_windows(argv[1]);
  friendly_names(argv[1]);
  back_faceplates(argv[1]);
  command_line(argv[1]);
  /* 194: Help > About says the version number, from the one VERSION
     file through the generated np_version.h (the same constant that builds
     the Windows VERSIONINFO, the web page's version.js and Android's
     versionName). */
  {
    CHECK(NP_VERSION_NAME[0] >= '0' && NP_VERSION_NAME[0] <= '9');
    char about[1024];
    np_about_text(about, sizeof about, "Native Win32 frontend; original Nonpareil KML\n");
    CHECK(strstr(about, NP_VERSION_NAME) == about + strlen("Nonpareil+ "));
    CHECK(strstr(about, "Eric Smith"));
    np_about_text(about, sizeof about, "");
    CHECK(strstr(about, NP_VERSION_NAME) == about + strlen("Nonpareil+ "));
    /* The Windows About text contains the release and credits. */
    char win[1024];
    CHECK(np_about_windows(win, sizeof win) < sizeof win);
    CHECK(about_without_notes(win) && about_without_notes(about));
    about_in_source("web/index.html", "<dialog id=\"about-dialog\"", "</dialog>");
    about_in_source("lite/page.html", "<dialog id=\"about\"", "</dialog>");
    about_in_source("android/app/src/main/java/org/nonpareil/plus/MainActivity.java", "void aboutDialog(){", ".show();");
    CHECK(strstr(win, NP_VERSION_NAME) == win + strlen("Nonpareil+ "));
    CHECK(strstr(win, "\n\nAn emulator for pre-Saturn HP calculators.  Microcode-level "
          "calculator simulator copyright 1995-2025 "
          "Eric Smith and contributors.  Native Win32 frontend and faceplate skins by "
          "Eric Rechlin, 2026.\n"));
    CHECK(strstr(win, "\n\nHP-75C emulation adapted from Emu75 by J-F Garnier, "
          "copyright 2010-2026 J-F Garnier.\n\n"));
    CHECK(strstr(win, "V41 by Warren Furlow, Christoph Gie\303\237elink and contributors."));
    CHECK(!strchr(win, '?'));
  }
  hand_cursor(argv[1]);
  rom_less_skin(argv[1]);
  puts("ALL WIN32 UX POLICY CHECKS PASS");
  return 0;
}
