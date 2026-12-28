/* SPDX-License-Identifier: GPL-2.0-or-later */ /* HP-41 keyboard overlays (native/overlay.h, doc/native/overlay-format.md).
 *
 *   np-overlay-test parse            the format's accepted and refused texts
 *   np-overlay-test scale FACE       checks that overlay dimensions convert while key anchors stay fixed
 *   np-overlay-test builtins FACE... every built-in parses, its legends are in each face's fonts, it applies
 *                                    to the resolved layout at two sizes (legends replaced, keys untouched)
 *   np-overlay-test app KML ADVANTAGE SERVICE  through the app: each overlay changes only the faceplate, never a key's
 *                                    pixels, Default restores the plain face exactly, a new size keeps the overlay
 *   np-overlay-test board KML XQ2.MOD    the Laitram XQ2's pad, a board, pressed through the app with its module */
#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "app.h"
#include "face.h"
#include "face_raster.h"
#include "overlay.h"
#include "hp41_ports.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static bool parses(const char *text, char *error) {
  np_overlay *o = np_overlay_parse(text, strlen(text), error, 256);
  np_overlay_free(o);
  return o != NULL;
}

static int parse_tests(void) {
  char e[256];
  const char *ok = "overlay 1\nname \"T\"\nfamily 41\ncolor gold #ffcc66\nplate #101418 edge gold\n"
                   "text 11 0.5 -0.25 7 gold center bold \"A\"\nrect 12 0 -0.3 1 0.1 radius 1 fill #ffffff\n"
                   "line 13 0 -0.2 14 1 -0.2 0.5 gold\npath gold M 15 0 -0.3 L 15 1 -0.3 L 15 1 -0.1 Z\n"
                   "# a comment\n\n";
  CHECK(parses(ok, e), "a valid overlay: %s", e);
  const char *old = "overlay 1\nname \"Untitled Overlay\"\nmodel 41\nlayer plate\n"
                    "text 31 1.25714285714 0.903225806452 7 #427B9A center \"H\"\n";
  np_overlay *legacy = np_overlay_parse(old, strlen(old), e, sizeof e);
  CHECK(legacy && !strcmp(np_overlay_file_family(legacy), "41"), "Face Editor 1.0 overlay: %s", e);
  np_overlay_free(legacy);
  CHECK(!parses("overlay 1\nname \"T\"\nmodel 42\n", e) && strstr(e, "expected model 41"),
        "unknown overlay model needs an explanation: %s", e);
  CHECK(parses("\xEF\xBB\xBF" "overlay 1\nname \"B\"\nfamily 41\n", e), "a byte order mark is skipped: %s", e);
  CHECK(parses("overlay 1\nname \"V\"\nfamily voyager\nrelabel 17\nlayer keys\n"
               "text 17 0.5 0.3 9 #e0e040 center \"C\"\nlayer plate\ntext 11 0.5 -0.2 7 #e0e040 center \"X\"\n", e),
        "a Voyager overlay with a relabelled key: %s", e);
  CHECK(parses("overlay 1\nname \"K\"\nfamily voyager\nkeep legends\nunlabel 11\n"
               "text 11 0.5 legend 10 #c8d255 center \"Lat.Lon\"\n", e), "a text where the face's legend stood: %s", e);
  CHECK(parses("overlay 1\nname \"F\"\nfamily voyager\nkeep legends\nrelabel 18 front\n"
               "text 18 0.5 front 9.5 #7cb8f4 center \"+TAX\"\nunlabel wordmark\n"
               "text wordmark 0 0.5 7.5 #ffbd4f left bold \"HP15c FINANCE\"\n", e),
        "a key front's legend and the wordmark replaced: %s", e);
  CHECK(parses("overlay 1\nname \"F\"\nfamily voyager\nkeep legends\nrelabel 29 front\n"
               "text 29 0.5 front-0.55 7.8 #7cb8f4 center \"TAS from\"\ntext 29 0.5 front+0.55 7.8 #7cb8f4 center \"IAS&OAT\"\n", e),
        "a front of two lines: %s", e);
  CHECK(parses("overlay 1\nname \"R\"\nfamily 41\ncolor ring #fbc976 face frame\nring 8.23 ring bold \"MATH PAC\"\n", e) &&
        parses("overlay 1\nname \"R\"\nfamily voyager\nkeep legends\nring wordmark \"HP 15C FINANCE PAC\"\n", e),
        "a colour the face gives, and a name in the ring: %s", e);
  struct { const char *text, *why; } bad[] = {
    {"overlay 1\nname \"T\"\nfamily 41\ncolor g #ffffff face\n", "a face colour without its name"},
    {"overlay 1\nname \"T\"\nfamily 41\ncolor g #ffffff hue gold\n", "a colour's second value not face"},
    {"overlay 1\nname \"T\"\nfamily 41\nring 8 #ffffff \"A\"\nring 8 #ffffff \"B\"\n", "two ring names"},
    {"overlay 1\nname \"T\"\nfamily 41\nring wordmark 8 \"A\"\n", "a size for the wordmark's lettering"},
    {"overlay 1\nname \"T\"\nfamily 41\nring 8 #ffffff wide \"A\"\n", "a ring name's unknown weight"},
    {"overlay 1\nname \"T\"\nfamily 41\nring 8 #ffffff \"A\"\nboard 100 100\nbutton 11 board 0 0 10 10\n",
     "a ring name on a board"},
    {"name \"T\"\n", "no header"},
    {"overlay 2\nname \"T\"\n", "version 2"},
    {"overlay 1\n", "no name"},
    {"overlay 1\nname \"T\"\n", "no family"},
    {"overlay 1\nname \"T\"\nfamily 12\n", "an unknown family"},
    {"overlay 1\nname \"T\"\nmodel voyager\n", "model cannot name another family"},
    {"overlay 1\nname \"T\"\nmodel \"41\"\n", "quoted model number"},
    {"overlay 1\nname \"T\"\nmodel 41 extra\n", "extra model argument"},
    {"overlay 1\nname \"T\"\nmodel 41\nfamily 41\n", "model and family together"},
    {"overlay 1\nname \"T\"\nfamily 41\nfamily voyager\n", "two families"},
    {"overlay 1\nname \"T\"\nfamily 41\nlayer top\n", "an unknown layer"},
    {"overlay 1\nname \"T\"\nfamily 41\nrelabel 0\n", "relabel key 0"},
    {"overlay 1\nname \"T\"\nfamily voyager\ntext 18 0.5 front 9 #ffffff center \"A\"\n", "a front text without relabel KEY front"},
    {"overlay 1\nname \"T\"\nfamily voyager\nrelabel 18 back\n", "relabel a key's back"},
    {"overlay 1\nname \"T\"\nfamily voyager\nrelabel 18 front\ntext 18 0.5 front-3 9 #ffffff center \"A\"\n",
     "a front line more than 2 ems off"},
    {"overlay 1\nname \"T\"\nfamily voyager\nrelabel 18 front\ntext 18 0.5 front0.5 9 #ffffff center \"A\"\n",
     "a front offset without its sign"},
    {"overlay 1\nname \"T\"\nfamily voyager\nkeep legends\ntext wordmark 0 0.5 7 #ffffff left \"A\"\n",
     "a name at the wordmark that keeps it"},
    {"overlay 1\nname \"T\"\nfamily voyager\nrect wordmark 0 0 1 1 fill #ffffff\n", "a rect at the wordmark"},
    {"overlay 1\nname \"T\"\nfamily 41\nrelabel 11.5\n", "relabel a fractional key"},
    {"overlay 1\nname \"T\"\ntext 11 0 0 7 nosuch center \"A\"\n", "an unknown colour"},
    {"overlay 1\nname \"T\"\ntext 11 0 0 7 #fff center \"A\"\n", "a short colour"},
    {"overlay 1\nname \"T\"\ntext 11 0 0 7 #ffffff middle \"A\"\n", "an unknown alignment"},
    {"overlay 1\nname \"T\"\ntext 11 0 0 7 #ffffff center \"\"\n", "empty text"},
    {"overlay 1\nname \"T\"\ntext 11 0 0 7 #ffffff center xscale 0.1 \"A\"\n", "an xscale under 0.25"},
    {"overlay 1\nname \"T\"\ntext 11 0 0 7 #ffffff center xscale \"A\"\n", "an xscale with no factor"},
    {"overlay 1\nname \"T\"\ntext 11 0 0 7 #ffffff center xscale 0.8 bold \"A\"\n", "an xscale before the weight"},
    {"overlay 1\nname \"T\"\ntext 11 0 0 7 #ffffff center bold wide \"A\"\n", "a word after the weight"},
    {"overlay 1\nname \"T\"\nfamily 41\nkeep plate\n", "keep anything but legends"},
    {"overlay 1\nname \"T\"\nfamily 41\nunlabel 1.5\n", "unlabel a fractional key"},
    {"overlay 1\nname \"T\"\ntext 11 0 above 7 #ffffff center \"A\"\n", "a DY of neither a number nor legend"},
    {"overlay 1\nname \"T\"\ntext 0 0 0 7 #ffffff center \"A\"\n", "key 0"},
    {"overlay 1\nname \"T\"\ntext 11.5 0 0 7 #ffffff center \"A\"\n", "a fractional key"},
    {"overlay 1\nname \"T\"\ntext 11 1e9 0 7 #ffffff center \"A\"\n", "an offset out of range"},
    {"overlay 1\nname \"T\"\nrect 11 0 0 1 1\n", "a rect with no fill or stroke"},
    {"overlay 1\nname \"T\"\nline 11 0 0 12 0 0 0 #ffffff\n", "a zero-width line"},
    {"overlay 1\nname \"T\"\npath #ffffff L 11 0 0\n", "a path not starting with M"},
    {"overlay 1\nname \"T\"\npath #ffffff M 11 0\n", "a path point with two numbers"},
    {"overlay 1\nname \"T\"\npath+ M 11 0 0\n", "path+ with nothing to continue"},
    {"overlay 1\nname \"T\"\nfrobnicate\n", "an unknown statement"},
    {"overlay 1\nname \"T\n", "an unterminated string"},
    /* A board (a keyboard of the overlay's own, the Laitram XQ2) */
    {"overlay 1\nname \"T\"\nfamily 41\nbutton 11 board 0 0 10 10\n", "a button without a board"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nboard 100 100\nbutton 11 board 0 0 10 10\n", "two boards"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 0 100\nbutton 11 board 0 0 10 10\n", "a board of no width"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 95 0 10 10\n", "a button off the board"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board -1 0 10 10\n", "a button left of the board"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 0 0 0 10\n", "a button of no width"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 0 0 50 50\nbutton 12 board 40 40 20 20\n",
     "overlapping buttons"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 0 0 10 10\nbutton 11 board 20 0 10 10\n",
     "two buttons for one key"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 16 board 0 0 10 10\n", "a key the 41 has not (16)"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 45 board 0 0 10 10\n", "a key the 41 has not (45)"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 85 board 0 0 10 10\n", "a key the 41 has not (85)"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 1 board 0 0 10 10\n", "the top row, outside the ring"},
    {"overlay 1\nname \"T\"\nfamily voyager\nboard 100 100\nbutton 46 board 0 0 10 10\n", "the Voyager's 46 (ENTER is 36)"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11.5 board 0 0 10 10\n", "a fractional key"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 12 0 0 1 1\n", "a button at a key, not on the board"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 0 0 10 10 key \"7\"\n"
     "button 12 board 20 0 10 10 key \"7\"\n", "one host key for two buttons"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 0 0 10 10 key \"77\"\n", "a host key of two characters"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 0 0 10 10 key 7\n", "an unquoted host key"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 0 0 10 10 wobble 2\n", "an unknown button option"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\n", "a board without buttons"},
    {"overlay 1\nname \"T\"\nfamily 41\nkeep legends\nboard 100 100\nbutton 11 board 0 0 10 10\n", "a board keeping the legends"},
    {"overlay 1\nname \"T\"\nfamily 41\nrelabel 12\nboard 100 100\nbutton 11 board 0 0 10 10\n", "a board relabelling a key"},
    {"overlay 1\nname \"T\"\nfamily 41\nboard 100 100\nbutton 11 board 0 0 10 10\nlayer keys\n", "a keys layer on a board"},
    {"overlay 1\nname \"T\"\nfamily 41\nlayer keys\ntext 11 0 0 7 #ffffff center \"A\"\nlayer plate\nboard 100 100\n"
     "button 11 board 0 0 10 10\n", "a board with a keys layer before it"},
    {"overlay 1\nname \"T\"\nfamily 41\ntext board 1 1 7 #ffffff center \"A\"\n", "a board point without a board"},
    {"overlay 1\nname \"T\"\nfamily 41\npath #ffffff M 11 0 0 L board 1 1 L 12 0 0 Z\n", "a board point in a path, no board"},
  };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    CHECK(!parses(bad[i].text, e), "refused: %s", bad[i].why);
    CHECK(*e, "a message for: %s", bad[i].why);
  }
  CHECK(!np_overlay_parse(NULL, 0, e, sizeof e), "NULL text");
  const char *board = "overlay 1\nname \"Pad\"\nfamily 41\nboard 100 150\nrect board 0 0 100 150 fill #ffffff\n"
                      "button 11 board 0 0 40 30 radius 3 key \"7\"\ntext board 20 15 10 #000000 center \"7\"\n"
                      "button 84 board 50 0 40 30\nlayer plate\ntext board 50 100 8 #000000 left \"NOTE\"\n"
                      "button 12 board 0 30 40 30\n";   /* touching buttons do not overlap */
  np_overlay *o = np_overlay_parse(board, strlen(board), e, sizeof e);
  CHECK(o && np_overlay_has_board(o), "a board with buttons: %s", e);
  CHECK(np_overlay_host_key(o, '7') == 11 && !np_overlay_host_key(o, '8'), "a button's host key");
  np_overlay_free(o);
  CHECK(!np_overlay_has_board(NULL) && !np_overlay_host_key(NULL, '7'), "no overlay, no board");
  CHECK(parses("overlay 1\nname \"V\"\nfamily voyager\nboard 100 100\nbutton 41 board 0 0 10 10\n"
               "button 10 board 20 0 10 10\nbutton 36 board 40 0 10 10\n", e), "a Voyager board, ON included: %s", e);
  return failures;
}

/* The layout's item drawing this text, or NULL. */
static const np_face_draw *text_item(const np_face_layout *L, const char *text) {
  for (size_t i = 0; i < L->draw_count; i++)
    if (L->draw[i].kind == NP_FACE_TEXT && L->draw[i].text && !strcmp(L->draw[i].text, text))
      return &L->draw[i];
  return NULL;
}

static bool draws_text(const np_face_layout *L, const char *text) {
  return text_item(L, text) != NULL;
}

/* "relabel KEY" replaces a key's top only where the face tags it: key 11's top is
 * untagged and keeps its printing, and the overlay's fallback names it
 * above the key instead; key 12's is tagged key-legend and takes the overlay's new top, with no
 * fallback. The face is written beside the scale fixture, for its font. */
static void relabel_tests(const char *fixture) {
  char path[1024], error[256];
  const char *slash = strrchr(fixture, '/');
  snprintf(path, sizeof path, "%.*soverlay-relabel.face", slash ? (int)(slash - fixture + 1) : 0, fixture);
  FILE *f = fopen(path, "w");
  CHECK(f, "write %s", path);
  if (!f)
    return;
  fputs("face 1\nsize 400 600\noverlay-scale 2.25\nfont regular \"NonpareilHeros-41c.ttf\"\n"
        "display 10 10 100 40 #dddddd #111111\ndigits 1 20 15 15 25\n"
        "tag panel\nrect 0 0 400 600 fill #222222\ntag none\n"
        "key 11 100 120 80 60\ntext 140 150 20 #ffffff center \"OLD1\"\n"
        "key 12 220 120 80 60\ntag key-legend\ntext 260 150 20 #ffffff center \"OLD2\"\ntag none\n", f);
  fclose(f);
  const char *source = "overlay 1\nname \"Relabel\"\nfamily 41\nrelabel 11\nrelabel 12\nlayer keys\n"
                       "text 11 0.5 0.5 9 #ffffff center \"NEW1\"\ntext 12 0.5 0.5 9 #ffffff center \"NEW2\"\n"
                       "layer fallback\ntext 11 0.5 -0.25 9 #ffffff center \"FALL1\"\n"
                       "text 12 0.5 -0.25 9 #ffffff center \"FALL2\"\n"
                       "layer replaced\ntext 11 0.5 -0.2 9 #ffffff center \"REPL1\"\n"
                       "text 12 0.5 -0.2 9 #ffffff center \"REPL2\"\n";
  np_face *face = np_face_load(path, error, sizeof error);
  CHECK(face, "load the relabel face: %s", error);
  np_overlay *overlay = np_overlay_parse(source, strlen(source), error, sizeof error);
  CHECK(overlay, "parse the relabel overlay: %s", error);
  np_face_layout l;
  if (face && overlay && np_face_resolve(face, 400, 600, &l)) {
    CHECK(np_overlay_apply(overlay, face, &l), "apply the relabel overlay");
    CHECK(draws_text(&l, "OLD1") && !draws_text(&l, "NEW1"),
          "an untagged key top keeps its printing, and the overlay's top is not drawn on it");
    CHECK(!draws_text(&l, "OLD2") && draws_text(&l, "NEW2"), "a tagged key top is replaced by the overlay's");
    const np_face_draw *fall = text_item(&l, "FALL1"), *old = text_item(&l, "OLD1");
    CHECK(fall, "an untagged key's new name is drawn as its fallback, on the plate");
    if (fall && old) {
      double half = 0.729 / 2 * fall->size, old_top = old->y - 0.729 / 2 * old->size;
      CHECK(fall->y + half <= 120 && fall->y + half <= old_top,
            "the fallback stands above the key, clear of its printed top (%g, key at 120)", fall->y + half);
    }
    CHECK(!draws_text(&l, "FALL2"), "a tagged key draws no fallback");
    CHECK(!draws_text(&l, "REPL1"), "an untagged key draws nothing of the replaced layer");
    CHECK(draws_text(&l, "REPL2"), "a tagged key draws its replaced layer, on the plate");
    np_face_layout_free(&l);
  }
  np_overlay_free(overlay);
  np_face_free(face);
  remove(path);
}

/* A face whose keyboard font lacks a glyph an overlay uses (a faceplate pac's subset, made before the glyph was
   added; here the HP-65's, which has no keycap glyphs): the legend is drawn in the app's own HP-41 keyboard font
   instead of the overlay being refused. A character neither font has is still refused, as is a Voyager overlay. */
static void fallback_tests(const char *fixture) {
  char path[1024], error[256];
  const char *slash = strrchr(fixture, '/');
  snprintf(path, sizeof path, "%.*soverlay-fallback.face", slash ? (int)(slash - fixture + 1) : 0, fixture);
  FILE *f = fopen(path, "w");
  CHECK(f, "write %s", path);
  if (!f)
    return;
  fputs("face 1\nsize 400 600\noverlay-scale 2.25\nfont regular \"NonpareilHeros-Medium-65.ttf\"\n"
        "display 10 10 100 40 #dddddd #111111\ndigits 1 20 15 15 25\n"
        "tag panel\nrect 0 0 400 600 fill #222222\ntag none\nkey 11 100 120 80 60\n", f);
  fclose(f);
  const char *source = "overlay 1\nname \"Fallback\"\nfamily 41\n"
    "text 11 0.5 -0.25 8 #ffffff center \"SIN\"\n"
    "text 11 0.5 1.4 8 #ffffff center bold \"A\xEE\x84\xA8\"\n";        /* U+E128, not in the HP-65's font */
  np_face *face = np_face_load(path, error, sizeof error);
  CHECK(face, "load %s: %s", path, error);
  np_overlay *o = np_overlay_parse(source, strlen(source), error, sizeof error);
  CHECK(o, "parse the fallback overlay: %s", error);
  if (face && o) {
    CHECK(np_overlay_fonts_cover(o, face, error, sizeof error), "a glyph the face's font lacks is not refused: %s", error);
    np_face_layout l;
    if (np_face_resolve(face, 400, 600, &l)) {
      CHECK(np_overlay_apply(o, face, &l), "the overlay applies");
      const np_face_draw *own = NULL, *app = NULL;
      for (size_t i = 0; i < l.draw_count; i++)
        if (l.draw[i].kind == NP_FACE_TEXT && !strcmp(l.draw[i].text, "SIN"))
          own = &l.draw[i];
        else if (l.draw[i].kind == NP_FACE_TEXT && !strcmp(l.draw[i].text, "A\xEE\x84\xA8"))
          app = &l.draw[i];
      CHECK(own && !own->font, "a legend the face's font has stays in it");
      CHECK(app && app->font, "a legend it lacks a glyph of is in the app's own keyboard font");
      CHECK(np_face_layout_glyphs_valid(face, &l, error, sizeof error), "every legend has its glyphs: %s", error);
      if (app) {                                      /* the glyph is drawn: wider ink than its letter alone */
        np_face_draw letter = *app;
        letter.text = "A";
        const np_face_draw *items[2] = {app, &letter};
        double b[8];
        CHECK(np_face_text_inks(face, items, 2, b) && b[2] - b[0] > (b[6] - b[4]) * 1.5,
              "the glyph has ink (%.1f px, the letter %.1f)", b[2] - b[0], b[6] - b[4]);
      }
      np_face_layout_free(&l);
    }
  }
  np_overlay_free(o);
  const char *neither = "overlay 1\nname \"N\"\nfamily 41\ntext 11 0.5 -0.3 8 #ffffff center \"\xE2\x84\xB5\"\n";
  const char *voyager = "overlay 1\nname \"V\"\nfamily voyager\ntext 11 0.5 -0.3 8 #ffffff center \"A\xEE\x84\xA8\"\n";
  for (int k = 0; k < 2 && face; k++) {
    o = np_overlay_parse(k ? voyager : neither, strlen(k ? voyager : neither), error, sizeof error);
    CHECK(o && !np_overlay_fonts_cover(o, face, error, sizeof error) && strstr(error, "lacks"),
          k ? "a Voyager overlay has no HP-41 font to fall back on" : "a character neither font has is refused");
    np_overlay_free(o);
  }
  np_face_free(face);
}

static void scale_tests(const char *path) {
  const char *source = "overlay 1\nname \"Scale\"\nfamily 41\n"
    "text 11 0.5 -0.25 8 #ffffff center \"A\"\n"
    "rect 11 0 -0.5 1 0.25 radius 2 fill #ffffff stroke #ffffff 4\n"
    "line 11 0 -0.75 11 1 -0.75 4 #ffffff\n"
    "text 11 0.5 -0.25 8 #ffffff center bold xscale 0.8 \"A\"\n";
  char error[256];
  np_face *face = np_face_load(path, error, sizeof error);
  CHECK(face, "load scale fixture: %s", error);
  np_overlay *overlay = np_overlay_parse(source, strlen(source), error, sizeof error);
  CHECK(overlay, "parse scale test overlay: %s", error);
  if (face && overlay) {
    np_face_layout l;
    bool resolved = np_face_resolve(face, 200, 300, &l);
    CHECK(resolved, "resolve scale fixture at half size");
    if (resolved) {
      bool applied = np_overlay_apply(overlay, face, &l);
      CHECK(applied && l.draw_count == 5, "all overlay elements are placed");
      if (applied && l.draw_count == 5) {
        const np_face_draw *narrow = &l.draw[4];
        CHECK(fabs(narrow->size - 9 * 0.8) < 1e-9 && fabs(narrow->yscale - 1 / 0.8) < 1e-9 && !l.draw[1].yscale &&
              narrow->bold == NP_FACE_BOLD,
              "xscale 0.8: the text as high, four fifths as wide (%g, yscale %g)", narrow->size, narrow->yscale);
        const np_face_draw *text = &l.draw[1], *rect = &l.draw[2], *line = &l.draw[3];
        CHECK(text->size == 9, "text em scales by 2.25 times the canvas scale");
        CHECK(rect->radius == 2.25 && rect->width == 4.5 && line->width == 4.5,
              "radius and stroke widths use the same scale as text");
        CHECK(text->x == 70 && text->y == 52.5 && rect->x == 50 && rect->y == 45 &&
              rect->w == 40 && rect->h == 7.5 && line->y == 37.5,
              "positions and dimensions tied to a key use the actual key box");
      }
      np_face_layout_free(&l);
    }
  }
  np_overlay_free(overlay);
  np_face_free(face);
  relabel_tests(path);
  fallback_tests(path);
}

static size_t count_tag(const np_face_layout *L, int tag) {
  size_t n = 0;
  for (size_t i = 0; i < L->draw_count; i++) n += L->draw[i].tag == tag;
  return n;
}

/* The retainer above the keyboard of a portrait face (the landscape faces have none): the recess shows where the
 * tab stood when it is down, and the tab's dark edge lies over the panel's top edge. */
static void latch_pixels(const uint32_t *pixels, int width, int height, bool down) {
  if (width > height)
    return;
  const double sx = width / 780.0, sy = height / 1430.0;
  const uint32_t recess = pixels[(int)(281 * sy) * width + (int)(390 * sx)];
  const uint32_t edge = pixels[(int)(354.5 * sy) * width + (int)(390 * sx)];
  CHECK((recess == 0xff2c2a2e) == down, "the retainer's recess is %08x", recess);
  CHECK(((edge >> 8 & 255) < 0x2a) == down, "the retainer's tab edge is %08x", edge);
}

static void latch_layout(const np_face *face, const np_overlay *overlay) {
  int width = 2 * np_face_design_width(face), height = 2 * np_face_design_height(face);
  np_face_layout layout;
  CHECK(np_face_resolve(face, width, height, &layout), "resolve retainer test face");
  if (!layout.draw)
    return;
  uint32_t *pixels = malloc((size_t)width * height * sizeof *pixels);
  if (pixels) {
    CHECK(np_face_paint(face, &layout, pixels), "paint plain face");
    latch_pixels(pixels, width, height, false);
    CHECK(np_overlay_apply(overlay, face, &layout) && np_face_paint(face, &layout, pixels), "paint overlay");
    latch_pixels(pixels, width, height, true);
  } else {
    CHECK(false, "allocate retainer test face");
  }
  free(pixels);
  np_face_layout_free(&layout);
}

/* The overlay library: the shipped index and the text of every file it lists. */
typedef struct { const char *id, *group, *name, *models; char *text; } ov_file;
static ov_file *ov_files;
static size_t ov_file_count;
static char *read_text(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *t = n >= 0 ? malloc((size_t)n + 1) : NULL;
  if (t && fread(t, 1, (size_t)n, f) != (size_t)n) { free(t); t = NULL; }
  if (t) t[n] = 0;
  fclose(f);
  return t;
}
/* The library's overlays of one family ("41", "voyager"), in menu order. */
static void load_library(const char *family) {
  char error[512];
  CHECK(np_overlay_library_open(NP_OVERLAY_INDEX, error, sizeof error), "open %s: %s", NP_OVERLAY_INDEX, error);
  ov_files = calloc(np_overlay_count() + 1, sizeof *ov_files);
  ov_file_count = 0;
  for (size_t i = 0; ov_files && i < np_overlay_count(); i++) {
    const np_overlay_entry *e = np_overlay_entry_at(i);
    if (strcmp(e->family, family))
      continue;
    ov_file *f = &ov_files[ov_file_count++];
    *f = (ov_file){e->id, e->group, e->name, e->models, read_text(e->path)};
    CHECK(f->text != NULL, "read %s", e->path);
    if (!f->text) f->text = "";
  }
}

static void write_text(const char *path, const char *text) {
  FILE *f = fopen(path, "wb");
  CHECK(f != NULL, "write %s", path);
  if (f) { fputs(text, f); fclose(f); }
}

/* An index a user edits: an added overlay shows up under its file's name, in its group, and is
 * read when chosen; mistakes in the index are refused with a reason. DIR is an empty scratch folder. */
static int library_tests(const char *dir, const char *kml) {
  char index[1024], path[1024], error[512];
  snprintf(index, sizeof index, "%s/overlays.xml", dir);
  snprintf(path, sizeof path, "%s/mine.nov", dir);
  write_text(path, "overlay 1\nname \"My Test Overlay\"\nfamily 41\nplate #102030 edge #f0c060\n"
                   "text 11 0.5 -0.25 7 #f0c060 center bold \"MINE\"\n");
  snprintf(path, sizeof path, "%s/broken.nov", dir);
  write_text(path, "overlay 1\nname \"Broken\"\nfamily 41\nwobble 3\n");
  snprintf(path, sizeof path, "%s/voyager.nov", dir);
  write_text(path, "overlay 1\nname \"For a Voyager\"\nfamily voyager\ntext 11 0.5 -0.3 7 #f0c060 center \"V\"\n");
  write_text(index, "<?xml version=\"1.0\"?>\n<overlays version=\"2\">\n  <family name=\"41\">\n"
                    "  <overlay file=\"mine.nov\"/>\n  <!-- a comment -->\n"
                    "  <group name=\"Mine\"><overlay file=\"broken.nov\"/><overlay file=\"gone.nov\"/></group>\n"
                    "  </family>\n  <family name=\"voyager\">\n"
                    "  <group name=\"Theirs\"><overlay file=\"voyager.nov\" models=\"15c 15c-192\"/></group>\n"
                    "  </family>\n</overlays>\n");
  CHECK(np_overlay_library_open(index, error, sizeof error), "a user's index opens: %s", error);
  CHECK(np_overlay_count() == 4 && np_overlay_group_count() == 2 && !strcmp(np_overlay_group_name(0), "Mine"),
        "four entries and the groups");
  const np_overlay_entry *e = np_overlay_entry_at(0);
  CHECK(e && !strcmp(e->name, "My Test Overlay") && !strcmp(e->id, "mine") && !e->group && !strcmp(e->family, "41") &&
        !e->models, "the menu name is the file's");
  e = np_overlay_entry_at(2);
  CHECK(e && !strcmp(e->name, "gone.nov") && !strcmp(e->group, "Mine"), "a missing file is listed by its file name");
  e = np_overlay_entry_at(3);
  CHECK(e && !strcmp(e->family, "voyager") && e->models && !strcmp(e->models, "15c 15c-192"), "a family's models");
  np_app *a = np_open(kml);
  CHECK(a != NULL, "open %s", kml);
  if (a) {
    CHECK(np_set_render_size(a, 780, 1430), "size");
    CHECK(!strcmp(np_overlay_family(a), "41"), "an HP-41's family");
    CHECK(np_overlay_entry_fits(a, 0) && np_overlay_entry_fits(a, 2) && !np_overlay_entry_fits(a, 3),
          "an HP-41 lists its family's overlays only");
    CHECK(np_overlay_group_fits(a, 0) && !np_overlay_group_fits(a, 1), "and its family's submenus only");
    CHECK(!np_overlay_choose(a, 3, error, sizeof error), "another family's entry is refused");
    CHECK(np_overlay_choose(a, 0, error, sizeof error) && np_overlay_choice(a) == 0, "the added overlay shows: %s", error);
    CHECK(!strcmp(np_overlay_state_id(a), "mine"), "a state keeps its ID");
    CHECK(!np_overlay_choose(a, 1, error, sizeof error) && strstr(error, "broken.nov") && strstr(error, "line 4"),
          "a broken file is refused with its name and line: %s", error);
    CHECK(!np_overlay_choose(a, 2, error, sizeof error) && strstr(error, "gone.nov"), "a missing file is refused: %s", error);
    CHECK(np_overlay_choice(a) == 0, "a refused choice keeps the overlay shown");
    np_close(a);
  }
#define F41(x) "<overlays version=\"2\"><family name=\"41\">" x "</family></overlays>"
  static const char *const bad[] = {
    "<overlays version=\"1\"/>", "<overlay file=\"mine.nov\"/>", F41("<overlay file=\"../x.nov\"/>"),
    F41("<overlay file=\"/etc/x.nov\"/>"), F41("<overlay file=\"x.txt\"/>"),
    F41("<overlay file=\"mine.nov\"/><overlay file=\"mine.nov\"/>"),
    F41("<overlay file=\"mine.nov\" name=\"x\"/>"), F41("<item/>"),
    F41("<group><overlay file=\"mine.nov\"/></group>"), "not xml",
    "<overlays version=\"2\"><overlay file=\"mine.nov\"/></overlays>",
    "<overlays version=\"2\"><family name=\"12c\"><overlay file=\"mine.nov\"/></family></overlays>",
    "<overlays version=\"2\"><family><overlay file=\"mine.nov\"/></family></overlays>",
  };
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
    write_text(index, bad[i]);
    CHECK(!np_overlay_library_open(index, error, sizeof error) && strstr(error, "overlays.xml") && np_overlay_count() == 0,
          "refused: %s (%s)", bad[i], error);
  }
  snprintf(path, sizeof path, "%s/none.xml", dir);
  CHECK(!np_overlay_library_open(path, error, sizeof error) && strstr(error, "cannot be read"), "a missing index: %s", error);
  return failures;
}

/* The buttons of a board overlay's text: their keys, in file order. */
static int board_buttons(const char *text, int *code, int most) {
  int n = 0;
  for (const char *line = text; line && *line && n < most; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL)
    if (!strncmp(line, "button ", 7))
      code[n++] = atoi(line + 7);
  return n;
}

/* The x extent of the panel's outline (its path items) at height y, as overlay.c's ring_span. */
static bool panel_span(const np_face_layout *L, double y, double *left, double *right) {
  bool found = false;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->tag != NP_FACE_TAG_PANEL || d->kind != NP_FACE_PATH)
      continue;
    for (int k = 0; k < d->path_count; k++) {
      int j = (k + 1) % d->path_count;
      double ay = d->py + d->path[k].y * d->psy, by = d->py + d->path[j].y * d->psy;
      if ((ay <= y) == (by <= y))
        continue;
      double ax = d->px + d->path[k].x * d->psx, bx = d->px + d->path[j].x * d->psx;
      double x = ax + (y - ay) / (by - ay) * (bx - ax);
      *left = found ? fmin(*left, x) : x;
      *right = found ? fmax(*right, x) : x;
      found = true;
    }
  }
  return found;
}

/* A board fills the inside of the ring (the whole area inside the gold ring): its buttons
   lie inside the ring as its outline runs, and together they span 90% of the panel at least (their
   board's own margins are the rest): across and down on a portrait face, down on a landscape one,
   which is far wider than the pad. The XQ2 spans 91% both ways; at its own proportions, 89% down. */
static void board_fills(const ov_file *b, const char *face, const np_face_layout *L) {
  double panel[4] = {1e9, 1e9, -1e9, -1e9}, art[4] = {1e9, 1e9, -1e9, -1e9};
  bool outline = false;                   /* the panel is a path: its sides are checked as they run */
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->tag != NP_FACE_TAG_PANEL)
      continue;
    if (d->kind == NP_FACE_PATH) {
      outline = true;
      for (int k = 0; k < d->path_count; k++) {
        double x = d->px + d->path[k].x * d->psx, y = d->py + d->path[k].y * d->psy;
        panel[0] = fmin(panel[0], x); panel[1] = fmin(panel[1], y); panel[2] = fmax(panel[2], x); panel[3] = fmax(panel[3], y);
      }
    } else {
      panel[0] = fmin(panel[0], fmin(d->x, d->x + d->w)); panel[1] = fmin(panel[1], fmin(d->y, d->y + d->h));
      panel[2] = fmax(panel[2], fmax(d->x, d->x + d->w)); panel[3] = fmax(panel[3], fmax(d->y, d->y + d->h));
    }
  }
  CHECK(panel[2] > panel[0], "%s on %s: the face has a panel inside its ring", b->id, face);
  if (panel[2] <= panel[0])
    return;
  for (int k = 0; k < L->key_count; k++) {
    const np_face_box *c = &L->key[k];
    if (!L->key_overlay[k] || c->w <= 0)
      continue;
    art[0] = fmin(art[0], c->x); art[1] = fmin(art[1], c->y);
    art[2] = fmax(art[2], c->x + c->w); art[3] = fmax(art[3], c->y + c->h);
    CHECK(c->x >= panel[0] - 1 && c->y >= panel[1] - 1 && c->x + c->w <= panel[2] + 1 && c->y + c->h <= panel[3] + 1,
          "%s on %s: key %d's button lies inside the panel", b->id, face, L->key_code[k]);
    for (int r = 0; outline && r <= 8; r++) {
      double y = c->y + c->h * r / 8.0, left, right;
      CHECK(panel_span(L, y, &left, &right) && c->x >= left - 1 && c->x + c->w <= right + 1,
            "%s on %s: key %d's button lies inside the ring", b->id, face, L->key_code[k]);
    }
  }
  double across = (art[2] - art[0]) / (panel[2] - panel[0]), down = (art[3] - art[1]) / (panel[3] - panel[1]);
  bool portrait = !strstr(face, "landscape");
  CHECK(portrait ? across >= 0.9 && down >= 0.9 : down >= 0.9,
        "%s on %s: the buttons fill the ring (%.0f%% across, %.0f%% down)", b->id, face, 100 * across, 100 * down);
}

/* Whether an applied overlay's item is one the face draws without it. */
static bool of_face(const np_face_layout *plain, const np_face_draw *d) {
  for (size_t i = 0; i < plain->draw_count; i++) {
    const np_face_draw *p = &plain->draw[i];
    if (p->kind == d->kind && p->when_key == d->when_key && p->key == d->key && p->key_state == d->key_state &&
        p->path_count == d->path_count && p->text == d->text && p->x == d->x && p->y == d->y && p->w == d->w && p->h == d->h &&
        p->px == d->px && p->py == d->py)
      return true;
  }
  return false;
}

/* A board applied to a layout whose keys stood at before: each button's key has the button's box,
   inside the keyboard ring (the frame and panel items' box) and drawn with the overlay's own press
   look; every other key of the 41's keyboard inside the ring has no box (it does not answer); the
   top row (ON, USER, PRGM, ALPHA: outside the ring, or inside it on a landscape face) keeps its. */
static void board_keys(const ov_file *b, const char *face, const np_face_layout *L, const np_face_box *before,
                       const np_face_layout *plain) {
  int code[NP_FACE_MAX_KEYS], n = board_buttons(b->text, code, NP_FACE_MAX_KEYS);
  double ring[4] = {1e9, 1e9, -1e9, -1e9};
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->tag != NP_FACE_TAG_FRAME && d->tag != NP_FACE_TAG_PANEL)
      continue;
    double b[4] = {d->x, d->y, d->x + d->w, d->y + d->h};
    if (d->kind == NP_FACE_PATH)
      for (int k = 0; k < d->path_count; k++) {
        double x = d->px + d->path[k].x * d->psx, y = d->py + d->path[k].y * d->psy;
        if (!k) b[0] = b[2] = x, b[1] = b[3] = y;
        b[0] = fmin(b[0], x); b[1] = fmin(b[1], y); b[2] = fmax(b[2], x); b[3] = fmax(b[3], y);
      }
    else if (d->kind == NP_FACE_LINE) {
      double half = d->width / 2;
      b[0] = fmin(d->x, d->x + d->w) - half; b[2] = fmax(d->x, d->x + d->w) + half;
      b[1] = fmin(d->y, d->y + d->h) - half; b[3] = fmax(d->y, d->y + d->h) + half;
    }
    ring[0] = fmin(ring[0], b[0]); ring[1] = fmin(ring[1], b[1]); ring[2] = fmax(ring[2], b[2]); ring[3] = fmax(ring[3], b[3]);
  }
  CHECK(ring[2] > ring[0], "%s on %s: a ring", b->id, face);
  int found = 0;
  for (int k = 0; k < L->key_count; k++) {
    const np_face_box *box = &L->key[k];
    bool button = false;
    for (int i = 0; i < n; i++) button |= code[i] == L->key_code[k];
    found += button;
    double cx = before[k].x + before[k].w / 2.0, cy = before[k].y + before[k].h / 2.0;
    bool inside = cx >= ring[0] && cx <= ring[2] && cy >= ring[1] && cy <= ring[3];
    if (button)
      CHECK(box->w > 0 && box->h > 0 && L->key_overlay[k] && box->x >= ring[0] - 1 && box->y >= ring[1] - 1 &&
            box->x + box->w <= ring[2] + 1 && box->y + box->h <= ring[3] + 1,
            "%s on %s: key %d is its button, inside the ring", b->id, face, L->key_code[k]);
    else if (inside && L->key_code[k] >= 11)        /* the 41's keyboard; ON, USER, PRGM, ALPHA are not */
      CHECK(!box->w && !box->h && !L->key_overlay[k], "%s on %s: key %d is hidden", b->id, face, L->key_code[k]);
    else
      CHECK(!memcmp(box, &before[k], sizeof *box), "%s on %s: key %d, not the keyboard's, stays", b->id, face,
            L->key_code[k]);
  }
  CHECK(found == n, "%s on %s: every button's key (%d of %d)", b->id, face, found, n);
  board_fills(b, face, L);
  /* A button's art at rest lies inside the box its pressed look is drawn in (its key's cover): what
     reached outside would stay behind, unmoved, while the button is held. */
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (!d->when_key || d->key_state || d->kind == NP_FACE_TEXT || of_face(plain, d))   /* the face's own keys lie under the board */
      continue;
    int k = 0;
    while (k < L->key_count && L->key_code[k] != d->key)
      k++;
    if (k == L->key_count)
      continue;
    double x0 = d->x, y0 = d->y, x1 = d->x + d->w, y1 = d->y + d->h;
    if (d->kind == NP_FACE_PATH)
      for (int v = 0; v < d->path_count; v++) {
        double x = d->px + d->path[v].x * d->psx, y = d->py + d->path[v].y * d->psy;
        if (!v) x0 = x1 = x, y0 = y1 = y;
        x0 = fmin(x0, x); y0 = fmin(y0, y); x1 = fmax(x1, x); y1 = fmax(y1, y);
      }
    else if (d->kind == NP_FACE_LINE) {
      x0 = fmin(d->x, d->x + d->w) - d->width / 2; x1 = fmax(d->x, d->x + d->w) + d->width / 2;
      y0 = fmin(d->y, d->y + d->h) - d->width / 2; y1 = fmax(d->y, d->y + d->h) + d->width / 2;
    }
    const np_face_box *c = &L->key_cover[k];
    CHECK(x0 >= c->x - 0.5 && y0 >= c->y - 0.5 && x1 <= c->x + c->w + 0.5 && y1 <= c->y + c->h + 0.5,
          "%s on %s: the art of key %d's button (item %zu, %.1f %.1f to %.1f %.1f) lies inside its box %d %d %d %d",
          b->id, face, d->key, i, x0, y0, x1, y1, c->x, c->y, c->w, c->h);
  }
}

static int builtin_tests(int nfaces, char **faces) {
  CHECK(ov_file_count >= 3, "at least Alpha, Alarm Catalog and Stopwatch");
  CHECK(!strcmp(ov_files[0].name, "Alpha") && !strcmp(ov_files[1].name, "Alarm Catalog") &&
        !strcmp(ov_files[2].name, "Stopwatch"), "Alpha, Alarm Catalog, Stopwatch come first");
  CHECK(np_overlay_group_count() == 3 && !strcmp(np_overlay_group_name(0), "Application Pacs") &&
        !strcmp(np_overlay_group_name(1), "Other HP Modules") && !strcmp(np_overlay_group_name(2), "3rd Party"),
        "the three groups, named as the overlay images' folders");
  for (size_t i = 0; i < ov_file_count; i++) {
    const ov_file *b = &ov_files[i];
    for (size_t j = 0; j < i; j++)
      CHECK(strcmp(b->id, ov_files[j].id), "duplicate id %s", b->id);
    if (b->group) {
      bool known = false;
      for (size_t g = 0; g < np_overlay_group_count(); g++) known |= !strcmp(b->group, np_overlay_group_name(g));
      CHECK(known, "%s: group %s is one of the three", b->id, b->group);
    }
    char error[256];
    np_overlay *o = np_overlay_parse(b->text, strlen(b->text), error, sizeof error);
    CHECK(o != NULL, "%s: %s", b->id, error);
    if (!o) continue;
    CHECK(!strcmp(np_overlay_name(o), b->name), "%s: the menu name is the file's", b->id);
    for (int f = 0; f < nfaces; f++) {
      np_face *face = np_face_load(faces[f], error, sizeof error);
      CHECK(face != NULL, "%s: %s", faces[f], error);
      if (!face) continue;
      CHECK(np_overlay_fonts_cover(o, face, error, sizeof error), "%s on %s: %s", b->id, faces[f], error);
      if (i == 0) latch_layout(face, o);
      for (int pass = 0; pass < 2; pass++) {
        int w = pass ? 500 : np_face_design_width(face), h = pass ? 900 : np_face_design_height(face);
        np_face_layout L;
        if (!np_face_resolve(face, w, h, &L)) { CHECK(0, "resolve %s", faces[f]); continue; }
        size_t legends = count_tag(&L, NP_FACE_TAG_LEGEND);
        CHECK(legends > 0 || strstr(faces[f], "blanknut"), "%s has tagged legends", faces[f]);
        np_face_box keys[NP_FACE_MAX_KEYS];
        memcpy(keys, L.key, sizeof keys);
        uint32_t frame = 0;           /* the ring's colour: the face's "frame", else its ring's own */
        if (!np_face_colour(face, "frame", &frame))
          for (size_t i2 = 0; i2 < L.draw_count && !frame; i2++)
            if (L.draw[i2].tag == NP_FACE_TAG_FRAME)
              frame = L.draw[i2].fill ? L.draw[i2].fill : L.draw[i2].stroke;
        CHECK(frame, "%s has a ring", faces[f]);
        np_face_layout plain;         /* the face without the overlay */
        if (!np_face_resolve(face, w, h, &plain)) { CHECK(0, "resolve %s", faces[f]); np_face_layout_free(&L); continue; }
        CHECK(np_overlay_apply(o, face, &L), "%s on %s applies", b->id, faces[f]);
        CHECK(count_tag(&L, NP_FACE_TAG_LEGEND) == 0, "the face's legends are gone");
        if (np_overlay_has_board(o))
          board_keys(b, faces[f], &L, keys, &plain);
        size_t own = 0;
        for (size_t i2 = 0; i2 < L.draw_count; i2++)
          own += !of_face(&plain, &L.draw[i2]);
        np_face_layout_free(&plain);
        CHECK(own > 0, "%s on %s: the overlay is drawn in the face's legends' place", b->id, faces[f]);
        /* The face's own ring, and the card's name in its bottom line, in its colour, under the keys */
        const char *ring = strstr(b->text, "\nring ");
        char ring_name[80] = "";
        if (ring)
          sscanf(strchr(ring, '"'), "\"%79[^\"]", ring_name);
        size_t named = 0;
        int lowest = 0;
        for (int k = 0; k < L.key_count; k++)
          lowest = L.key[k].y + L.key[k].h > lowest ? L.key[k].y + L.key[k].h : lowest;
        for (size_t i2 = 0; i2 < L.draw_count; i2++) {
          const np_face_draw *d = &L.draw[i2];
          if (d->tag == NP_FACE_TAG_FRAME && d->fill && !np_overlay_has_board(o))
            CHECK(d->fill == frame, "%s on %s: the ring keeps the face's colour", b->id, faces[f]);
          if (ring && d->kind == NP_FACE_TEXT && d->tag == NP_FACE_TAG_NONE && !strcmp(d->text, ring_name)) {
            named++;
            CHECK(d->fill == frame && d->y > lowest, "%s on %s: its name is in the ring's colour, below the keys",
                  b->id, faces[f]);
          }
        }
        CHECK(named == (ring ? 1 : 0), "%s on %s: its name in the ring", b->id, faces[f]);
        for (size_t i2 = 0; i2 < L.draw_count; i2++) {   /* every overlay item lies inside the face */
          const np_face_draw *d = &L.draw[i2];
          if (d->kind == NP_FACE_TEXT && d->tag == NP_FACE_TAG_NONE)
            CHECK(d->x > -w && d->x < 2 * w && d->y > -h && d->y < 2 * h, "%s: legend out of the face", b->id);
        }
        np_face_layout_free(&L);
      }
      np_face_free(face);
    }
    np_overlay_free(o);
  }
  return failures;
}

static uint32_t *copy_pixels(const np_app *a) {
  size_t n = (size_t)a->width * a->height;
  uint32_t *p = malloc(n * 4);
  memcpy(p, a->base, n * 4);
  return p;
}

static bool copy_module(const char *source, const char *target) {
  FILE *in = fopen(source, "rb");
  if (!in) return false;
  FILE *out = fopen(target, "wb");
  bool ok = out != NULL;
  char buffer[4096];
  size_t n;
  while (ok && (n = fread(buffer, 1, sizeof buffer, in)))
    ok = fwrite(buffer, 1, n, out) == n;
  ok = ok && !ferror(in);
  if (out && fclose(out)) ok = false;
  fclose(in);
  return ok;
}

static int app_tests(const char *kml, const char *advantage, const char *service) {
  np_app *a = np_open(kml);
  CHECK(a != NULL, "open %s", kml);
  if (!a) return failures;
  CHECK(np_overlay_available(a), "an HP-41 offers overlays");
  CHECK(np_overlay_choice(a) == -1, "the plain faceplate to begin with");
  char error[256];
  CHECK(np_set_render_size(a, 780, 1430), "size");
  size_t n = (size_t)a->width * a->height;
  uint32_t *plain = copy_pixels(a);
  latch_pixels(a->base, a->width, a->height, false);
  const char *state = "overlay-app-41cx.nps";
  for (size_t i = 0; i < ov_file_count; i++) {
    CHECK(np_overlay_choose(a, (int)i, error, sizeof error), "%s: %s", ov_files[i].id, error);
    CHECK(np_overlay_choice(a) == (int)i, "%s is the one shown", ov_files[i].id);
    if (!np_overlay_has_board(np_overlay_shown(a)))      /* a board lies over the retainer too */
      latch_pixels(a->base, a->width, a->height, true);
    size_t changed = 0;
    for (size_t p = 0; p < n; p++) changed += a->base[p] != plain[p];
    /* most keep the face's own plate: their printing alone changes it */
    CHECK(changed > n / 100, "%s changes the faceplate (%zu of %zu pixels)", ov_files[i].id, changed, n);
    /* The keys are not relabelled: the middle of every key's top is as it was. A board covers them:
       a key it does not press has no box, the others are its buttons. */
    bool board = np_overlay_has_board(np_overlay_shown(a));
    int code[NP_FACE_MAX_KEYS], buttons = board ? board_buttons(ov_files[i].text, code, NP_FACE_MAX_KEYS) : 0;
    for (int b = 0; b < KML_MAX_BUTTON; b++) {
      const kml_button_t *k = a->kml->button[b];
      if (!k || k->user_keycode < 11) continue;
      if (board) {
        bool button = false;
        for (int j = 0; j < buttons; j++) button |= code[j] == k->user_keycode;
        CHECK(button == (k->size.width > 0 && k->size.height > 0), "%s: key %d %s", ov_files[i].id, k->user_keycode,
              button ? "is a button" : "is hidden");
        continue;
      }
      char relabel[32];
      snprintf(relabel, sizeof relabel, "\nrelabel %d\n", k->user_keycode);
      if (strstr(ov_files[i].text, relabel)) continue;   /* its own legend goes */
      int x = k->offset.x + k->size.width / 2, y = k->offset.y + k->size.height / 3;
      CHECK(a->base[(size_t)y * a->width + x] == plain[(size_t)y * a->width + x], "%s: key %d is untouched",
            ov_files[i].id, k->user_keycode);
    }
  }
  CHECK(np_set_render_size(a, 400, 760) && np_overlay_choice(a) == (int)ov_file_count - 1, "a new size keeps the overlay");
  CHECK(np_set_render_size(a, 1289, 797), "resize to landscape");
  latch_pixels(a->base, a->width, a->height, true);
  CHECK(np_overlay_choose(a, -1, error, sizeof error), "clear overlay in landscape");
  latch_pixels(a->base, a->width, a->height, false);
  CHECK(np_set_render_size(a, 780, 1430), "size back");
  CHECK(np_overlay_choose(a, -1, error, sizeof error) && np_overlay_choice(a) == -1, "Default");
  CHECK(!memcmp(a->base, plain, n * 4), "Default restores the plain faceplate exactly");
  const char *mine = "overlay 1\nname \"Mine\"\nfamily 41\nplate #202020\ntext 11 0.5 -0.3 8 #ffffff center \"HELLO\"\n";
  const char *voyager = "overlay 1\nname \"V\"\nfamily voyager\ntext 11 0.5 -0.3 8 #ffffff center \"V\"\n";
  CHECK(!np_overlay_choose_text(a, voyager, strlen(voyager), error, sizeof error) && strstr(error, "Voyager"),
        "a Voyager overlay is refused on an HP-41: %s", error);
  CHECK(np_overlay_choice(a) == -1, "and the plain faceplate stays");
  CHECK(np_overlay_choose_text(a, mine, strlen(mine), error, sizeof error) && np_overlay_choice(a) == -2, "a browsed overlay: %s", error);
  latch_pixels(a->base, a->width, a->height, true);
  CHECK(np_state_save(a, state), "save a browsed overlay");
  CHECK(np_overlay_choose(a, -1, error, sizeof error), "clear the browsed overlay");
  latch_pixels(a->base, a->width, a->height, false);
  CHECK(np_state_restore(a, state) && np_overlay_choice(a) == -2, "restore a browsed overlay");
  CHECK(np_render(a), "restoring the overlay invalidates the rendered frame");
  latch_pixels(a->pixels, a->width, a->height, true);
  const char *lacking = "overlay 1\nname \"X\"\nfamily 41\ntext 11 0.5 -0.3 8 #ffffff center \"\xE2\x84\xB5\"\n";   /* U+2135, not in the font */
  CHECK(!np_overlay_choose_text(a, lacking, strlen(lacking), error, sizeof error) && *error, "a legend the font lacks is refused");
  CHECK(np_overlay_choice(a) == -2, "a refused overlay leaves the one shown");
  /* A filled path draws (its points name their own keys, the element has no anchor). */
  const char *shape = "overlay 1\nname \"S\"\nfamily 41\ncolor r #ff0000\npath r M 11 0 -1 L 15 1 -1 L 15 1 3 L 11 0 3 Z\n";
  CHECK(np_overlay_choose_text(a, shape, strlen(shape), error, sizeof error), "a path overlay: %s", error);
  size_t red = 0;
  for (size_t p = 0; p < n; p++) red += a->base[p] == 0xffff0000u;
  CHECK(red > n / 100, "the path is drawn (%zu red pixels)", red);
  CHECK(np_overlay_choose(a, 0, error, sizeof error) && np_state_save(a, state), "save a built-in overlay");
  CHECK(np_overlay_choose(a, -1, error, sizeof error), "clear built-in overlay");
  CHECK(np_state_restore(a, state) && np_overlay_choice(a) == 0, "restore the built-in overlay by ID");
  latch_pixels(a->base, a->width, a->height, true);

  CHECK(np_overlay_choose(a, -1, error, sizeof error) && np_state_save(a, state), "save the plain face");
  CHECK(np_module_install(a, advantage, 1, error, sizeof error), "install Advantage Pac: %s", error);
  CHECK(np_overlay_shown(a) && !strcmp(np_overlay_name(np_overlay_shown(a)), "Advantage Pac - TVM"),
        "the module's TVM overlay is shown");
  /* View > Overlay lists the plugged-in modules' overlays at its top level (the module catalog's) */
  int listed[16];
  size_t modules = np_overlay_module_entries(a, listed, 16);
  CHECK(modules == 1 && !strcmp(np_overlay_entry_at((size_t)listed[0])->id, "41/application-pacs/advantage-tvm"),
        "the Advantage Pac's overlay is listed for the module plugged in (%zu)", modules);
  latch_pixels(a->base, a->width, a->height, true);
  CHECK(np_state_restore(a, state) && !np_overlay_shown(a), "restore the plain face");
  CHECK(np_overlay_module_entries(a, listed, 16) == 0, "no module, no module overlays listed");
  latch_pixels(a->base, a->width, a->height, false);

  CHECK(np_module_install(a, service, 1, error, sizeof error), "install HP Service Module: %s", error);
  modules = np_overlay_module_entries(a, listed, 16);
  CHECK(modules == 1 && !strcmp(np_overlay_entry_at((size_t)listed[0])->id,
                               "41/other-hp-modules/diagnostic-module"),
        "the HP Service Module suggests the Diagnostic overlay (%zu)", modules);
  CHECK(np_state_restore(a, state) && np_overlay_module_entries(a, listed, 16) == 0,
        "restoring the plain face clears the Diagnostic suggestion");

  const char *module = "overlay-app-41cx.mod", *sidecar = "overlay-app-41cx.nov";
  CHECK(copy_module(advantage, module), "copy a module for the sidecar test");
  FILE *file = fopen(sidecar, "wb");
  CHECK(file, "open module sidecar");
  if (file) {
    CHECK(fputs(mine, file) >= 0, "write module sidecar");
    CHECK(!fclose(file), "close module sidecar");
  }
  CHECK(np_module_install(a, module, 1, error, sizeof error), "install a module with a sidecar: %s", error);
  CHECK(np_overlay_shown(a) && !strcmp(np_overlay_name(np_overlay_shown(a)), "Mine"), "the sidecar takes precedence");
  CHECK(np_overlay_module_entries(a, listed, 16) == 1, "a module file of another name is known by its header");
  latch_pixels(a->base, a->width, a->height, true);
  CHECK(np_state_save(a, state), "save the module overlay");
  CHECK(np_module_remove(a, 1) && !np_overlay_shown(a), "remove the module and its overlay");
  latch_pixels(a->base, a->width, a->height, false);
  CHECK(np_state_restore(a, state) && np_overlay_shown(a) &&
        !strcmp(np_overlay_name(np_overlay_shown(a)), "Mine"), "restore the module and its sidecar");
  latch_pixels(a->base, a->width, a->height, true);
  CHECK(np_module_remove(a, 1) && !np_overlay_shown(a), "remove the restored module and its overlay");
  latch_pixels(a->base, a->width, a->height, false);
  remove(state);
  remove(sidecar);
  remove(module);
  free(plain);
  np_close(a);
  return failures;
}

/* ---- The Laitram XQ2, a board over the whole keyboard ------------------------
 *
 *   np-overlay-test board KML XQ2.MOD
 *
 * With the XQ2 module plugged in and its overlay shown, a click on each of the pad's sixteen
 * buttons goes through the app's pointer path (np_pointer_id) and presses the 41 key the
 * button's bump presses, which the module reads as the pad's key: the digits type themselves and
 * the operators work on the stack (the module's own behaviour, as its overlay documents it). A
 * click where a hidden key stands, between the buttons, does nothing; a host key presses its
 * button; a held button shows its press look inside its box only, and its release restores the
 * plate exactly. */
static np_app *board_app;
static void board_tick(double s) {
  while (s > 0) {
    double f = s > 0.001 ? 0.001 : s;
    np_tick(board_app, f);
    s -= f;
  }
}

static const kml_button_t *board_key(np_app *a, int code) {
  for (int b = 0; b < KML_MAX_BUTTON; b++)
    if (a->kml->button[b] && a->kml->button[b]->user_keycode == code)
      return a->kml->button[b];
  return NULL;
}

/* A click in the middle of the button that presses key code; the display after it. */
static const char *board_click(np_app *a, int code) {
  const kml_button_t *k = board_key(a, code);
  CHECK(k && k->size.width > 0, "key %d has a button", code);
  if (!k)
    return "";
  int x = k->offset.x + k->size.width / 2, y = k->offset.y + k->size.height / 2;
  np_pointer_id(a, 0, x, y, true);
  board_tick(0.1);
  np_pointer_id(a, 0, x, y, false);
  board_tick(0.6);
  return np_display_text(a);
}

static void board_expect(np_app *a, int code, const char *shown, const char *what) {
  const char *got = board_click(a, code);
  CHECK(strstr(got, shown) != NULL, "%s: the display shows \"%s\", not \"%s\"", what, got, shown);
}

static int board_tests(const char *kml, const char *module) {
  np_app *a = board_app = np_open(kml);
  CHECK(a != NULL, "open %s", kml);
  if (!a) return failures;
  char error[256];
  CHECK(np_set_speed(a, 1) && np_set_render_size(a, 780, 1430), "speed and size");
  CHECK(np_module_install(a, module, 1, error, sizeof error), "install the XQ2: %s", error);
  board_tick(1);
  int index = -1;
  for (size_t i = 0; i < np_overlay_count(); i++)
    if (!strcmp(np_overlay_entry_at(i)->id, "41/3rd-party/laitram-xq2"))
      index = (int)i;
  CHECK(index >= 0, "the library has the Laitram XQ2");
  CHECK(np_overlay_choose(a, index, error, sizeof error) && np_overlay_has_board(np_overlay_shown(a)), "show it: %s", error);
  /* The pad as printed, by row, and the HP-41 key under each button (page 3 of the overlay's PDF). */
  static const struct { const char *pad; int code; } pad[16] = {
    {"-", 11}, {"7", 12}, {"8", 14}, {"9", 15}, {"+", 31}, {"4", 32}, {"5", 34}, {"6", 35},
    {"x", 51}, {"1", 52}, {"2", 53}, {"3", 54}, {"/", 71}, {"SHIFT", 72}, {"0", 73}, {"XQ", 84}};
  int buttons = 0;
  for (int b = 0; b < KML_MAX_BUTTON; b++) {
    const kml_button_t *k = a->kml->button[b];
    if (k && k->user_keycode >= 11 && k->size.width > 0) buttons++;
  }
  CHECK(buttons == 16, "sixteen buttons answer (%d)", buttons);
  for (int i = 0; i < 16; i++) {
    const kml_button_t *k = board_key(a, pad[i].code);
    CHECK(k && k->size.width > 0, "pad %s presses key %d", pad[i].pad, pad[i].code);
    for (int j = 0; k && j < i; j++) {         /* the 4 x 4 pad: rows top down, columns left to right */
      const kml_button_t *u = board_key(a, pad[j].code);
      if (u && j / 4 == i / 4 && j % 4 == i % 4 - 1)   /* XQ, on its own, stands lower than the row */
        CHECK(u->offset.x + u->size.width <= k->offset.x && (i == 15 || abs(u->offset.y - k->offset.y) <= 1),
              "pad %s right of pad %s", pad[i].pad, pad[j].pad);
      if (u && j % 4 == i % 4 && j / 4 == i / 4 - 1 && i != 15)
        CHECK(u->offset.y + u->size.height < k->offset.y, "pad %s under pad %s", pad[i].pad, pad[j].pad);
    }
  }
  /* The digits type themselves; the operators work the stack ("5 +" adds 5 to it). */
  static const struct { const char *pad; int code; const char *shown; } run[] = {
    {"1", 52, "1_"}, {"+", 31, "1.0000"}, {"2", 53, "2_"}, {"+", 31, "3.0000"}, {"3", 54, "3_"}, {"+", 31, "6.0000"},
    {"4", 32, "4_"}, {"+", 31, "10.0000"}, {"5", 34, "5_"}, {"+", 31, "15.0000"}, {"6", 35, "6_"}, {"+", 31, "21.0000"},
    {"7", 12, "7_"}, {"+", 31, "28.0000"}, {"8", 14, "8_"}, {"+", 31, "36.0000"}, {"9", 15, "9_"}, {"+", 31, "45.0000"},
    {"5", 34, "5_"}, {"-", 11, "40.0000"}, {"2", 53, "2_"}, {"x", 51, "80.0000"}, {"4", 32, "4_"}, {"/", 71, "20.0000"},
    {"1", 52, "1_"}, {"0", 73, "10_"}, {"-", 11, "10.0000"}};
  for (size_t i = 0; i < sizeof run / sizeof run[0]; i++) {
    char what[64];
    snprintf(what, sizeof what, "step %zu, pad %s", i + 1, run[i].pad);
    board_expect(a, run[i].code, run[i].shown, what);
  }
  /* A click where a hidden key stands and the buttons do not (the 41's ENTER, between two rows of
     buttons' listings) presses nothing; nor does a host key of a hidden key. */
  char before[64];
  snprintf(before, sizeof before, "%s", np_display_text(a));
  const kml_button_t *one = board_key(a, 52), *plus = board_key(a, 31);
  int gap_x = one->offset.x + one->size.width / 2, gap_y = plus->offset.y + plus->size.height + 10;
  CHECK(!np_point_on_key(a, gap_x, gap_y), "no key under a listing");
  np_pointer_id(a, 0, gap_x, gap_y, true);
  board_tick(0.1);
  np_pointer_id(a, 0, gap_x, gap_y, false);
  board_tick(0.6);
  CHECK(!strcmp(np_display_text(a), before), "a click on a listing does nothing (%s)", np_display_text(a));
  const kml_button_t *enter = board_key(a, 41);
  CHECK(enter && !enter->size.width && !enter->size.height, "ENTER is hidden");
  int code = 0;
  CHECK(np_key_lookup(a, '7', &code) && code == 12, "the host's 7 is the pad's 7 (key %d)", code);
  CHECK(!np_key_lookup(a, 13, &code) && !np_key_lookup(a, 65293, &code), "the host's Enter: ENTER is hidden");
  np_key(a, '7', true);
  board_tick(0.1);
  np_key(a, '7', false);
  board_tick(0.6);
  CHECK(strstr(np_display_text(a), "7_"), "a host key types the pad's 7 (%s)", np_display_text(a));
  np_key(a, 13, true);
  board_tick(0.1);
  np_key(a, 13, false);
  board_tick(0.6);
  CHECK(strstr(np_display_text(a), "7_"), "the host's Enter does nothing (%s)", np_display_text(a));
  /* The press look: held, the button's pixels change and nothing outside its box does. */
  size_t n = (size_t)a->width * a->height;
  CHECK(np_render(a), "render");
  uint32_t *rest = malloc(n * 4);
  memcpy(rest, a->pixels, n * 4);
  const kml_button_t *k = board_key(a, 35);
  int x = k->offset.x + k->size.width / 2, y = k->offset.y + k->size.height / 2;
  np_pointer_id(a, 0, x, y, true);
  board_tick(0.05);
  CHECK(np_render(a), "render held");
  size_t inside = 0, outside = 0;
  for (int py = 0; py < a->height; py++)
    for (int px = 0; px < a->width; px++) {
      if (a->pixels[(size_t)py * a->width + px] == rest[(size_t)py * a->width + px]) continue;
      bool in = px >= k->shade_offset.x && px < k->shade_offset.x + k->shade_size.width &&
                py >= k->shade_offset.y && py < k->shade_offset.y + k->shade_size.height;
      bool lcd = px >= a->kml->display_offset.x && px < a->kml->display_offset.x + a->kml->display_size.width &&
                 py >= a->kml->display_offset.y && py < a->kml->display_offset.y + a->kml->display_size.height;
      if (in) inside++;
      else if (!lcd) outside++;
    }
  CHECK(inside > (size_t)(k->size.width * k->size.height) / 4, "a held button looks pressed (%zu pixels)", inside);
  CHECK(!outside, "nothing outside the held button changes (%zu pixels)", outside);
  np_pointer_id(a, 0, x, y, false);
  board_tick(0.6);
  CHECK(np_render(a), "render released");
  size_t differ = 0;
  for (int py = 0; py < a->height; py++)
    for (int px = 0; px < a->width; px++) {
      bool lcd = px >= a->kml->display_offset.x && px < a->kml->display_offset.x + a->kml->display_size.width &&
                 py >= a->kml->display_offset.y && py < a->kml->display_offset.y + a->kml->display_size.height;
      differ += !lcd && a->pixels[(size_t)py * a->width + px] != rest[(size_t)py * a->width + px];
    }
  CHECK(!differ, "released, the plate is as it was (%zu pixels)", differ);
  free(rest);
  /* Default gives the keys back. */
  CHECK(np_overlay_choose(a, -1, error, sizeof error), "Default");
  enter = board_key(a, 41);
  CHECK(enter && enter->size.width > 0 && np_key_lookup(a, 65293, &code) && code == 41, "ENTER is back");
  np_close(a);
  return failures;
}

/* ---- Fit on every layout -------------------------------------------------
 *
 *   np-overlay-test fit [--csv] [--strict] [--boxes] FACE...
 *
 * Every built-in overlay on each 41 face, applied as the app applies it and measured with
 * the app's rasterizer at FIT_SCALE times the design size (the face at its design aspect,
 * where the room around the keys is smallest against the legends: a stretched face grows one
 * axis and scales the legends by the other):
 *   - ring: what the face's frame and panel items paint. Nothing an overlay draws may
 *     extend past it.
 *   - covered: what the face paints after the overlay (key wells and caps, the retainer and
 *     its lowered tab). Overlay ink there is hidden or clipped, so no legend may touch it.
 *   - centered: a legend's ink is centered over the key it is anchored to. Legends that
 *     share a key and a side (two words above one key) are centered together; a legend anchored
 *     outside its key's width, or beside it, is a margin label and is only asked to fit. A legend
 *     the card prints off its key's center on purpose is marked by a comment line "# off-center: WHY"
 *     just before its statement (doc/native/overlay-format.md); only that legend is left out of the
 *     centering, and it is still checked for everything else.
 *   - spacing: legends for separate keys leave a minimum distance between ink boxes.
 *     Separate functions of the same key on one row leave the same horizontal gap.
 * Fails on any exception, one line each on stderr. A legend that one of the overlay's own
 * lines, paths or frames crosses is counted (the summary's `crossed`) and fails the overlay
 * only with --strict. --csv also writes a row per legend and per item outside the ring, and a
 * summary row per overlay (texts, outside, covered, off center, art, art outside, clashes,
 * crossed, crowded), to stdout. --boxes checks none of this: it lists where the drawn box of a
 * legend, of a word turned up the card's side or of the overlay's name covers another one or a key
 * (tests/test_overlay_boxes.py). */
#define FIT_SCALE 4                      /* measurement pixels per design pixel */
#define FIT_INK 128                      /* a pixel at least half covered counts as ink */
#define FIT_MIN(a, b) ((a) < (b) ? (a) : (b))
#define FIT_MAX(a, b) ((a) > (b) ? (a) : (b))
#define FIT_CENTER_TOL 0.06              /* a legend's ink center off its key's center, in key widths: two words of
                                           * unequal width in one line cannot come nearer on every layout when the key
                                           * is 2.3 times wider on one (ENTER: 39 px landscape, 91.6 px portrait) */
#define FIT_TOUCH 4                      /* ink px (a quarter of a design pixel square) two legends may share */
#define FIT_BOX_TOUCH 2                  /* ink px (half a design pixel) two boxes may share across or down */
#define FIT_LEGEND_GAP 6                  /* face design pixels; keep in sync with tools/overlay_fit.py */
#define FIT_BASELINE_TOL 2               /* face design pixels */

typedef struct { unsigned char *coverage; np_face_box box; } fit_ink;   /* box.w * box.h bytes */

typedef struct {
  int kind, key;                         /* NP_FACE_* kind; key: the anchor of a text or rect, else 0 */
  int line;                              /* its statement's line */
  double dx, dy, size, baseline;
  uint32_t color;
  char text[80];
  fit_ink ink;
  long x0, y0, x1, y1;                   /* ink bounds in layout pixels; x1 < x0 for no ink */
  long pixels, outside, covered;         /* ink pixels; outside the ring; under what covers the overlay */
  double offset;                         /* a legend's ink center off its key's center, in key widths */
  bool centered, stacked, filled;         /* a centered legend; one stacked up the gutter beside its key; a filled rectangle */
  bool smallest;                         /* a legend the app made as small as it makes one (FIT_SMALLEST) */
  double want;                           /* lettering's ink center across where its statement puts it, at its full size */
  bool lettering;                        /* a text, or a path of letters (three outlines or more) */
  bool aside;                            /* marked "# off-center:": set off its key's center on purpose */
} fit_item;

/* In landscape, native/overlay.c makes a legend that does not fit the face smaller, down to 4.5
   design px; what does not fit there is a note, not a failure (but with --strict): an overlay is
   drawn for the portrait keyboard. */
#define FIT_SMALLEST 4.5

typedef struct {
  const np_face *face;
  const char *name;
  int w, h, keys, code[NP_FACE_MAX_KEYS];
  const unsigned char *ring, *cover;
  np_face_box well[NP_FACE_MAX_KEYS];
} fit_face_ctx;

static size_t fit_at;                    /* the plain layout's first item after its frame and panel */
static bool fit_strict;                  /* --strict: a legend a drawn line crosses fails the overlay */
static bool fit_boxes;                   /* --boxes: list the boxes that cover each other, check nothing else */
static bool fit_landscape;               /* a landscape layout: the app fits the overlay as best it can */
static bool fit_quiet;                   /* the self-test's expected off-center failures go unreported */
static int fit_astray_line, fit_astray_dx, fit_astray_dy;   /* self-test: this line's item, moved by so many keys */
static int fit_astray_back;              /* and one it moves the other way, */
static double fit_astray_gutter;         /* by this many gutters, instead of whole keys */
static long fit_astray;                  /* lettering that stands with another key than its own */
static long fit_off_center;              /* legends found off center, counted as failures */

static bool fit_keep_ring(size_t i, const np_face_draw *d) {
  (void)i;
  return d->tag == NP_FACE_TAG_FRAME || d->tag == NP_FACE_TAG_PANEL || d->tag == NP_FACE_TAG_WORDMARK;
}

static bool fit_keep_cover(size_t i, const np_face_draw *d) {
  return i >= fit_at && d->tag != NP_FACE_TAG_LEGEND && d->tag != NP_FACE_TAG_WORDMARK;
}

/* Paint only the items keep() accepts, the overlay shown; mask[p] is 1 where the pixel is not
 * the background. */
static bool fit_mask(const np_face *face, const np_face_layout *L, unsigned char *mask,
                     bool (*keep)(size_t, const np_face_draw *)) {
  np_face_draw *draw = malloc(L->draw_count * sizeof *draw);
  uint32_t *pixels = malloc((size_t)L->width * L->height * 4);
  size_t n = 0;
  for (size_t i = 0; i < L->draw_count; i++)
    if (keep(i, &L->draw[i]))
      draw[n++] = L->draw[i];
  np_face_layout sel = *L;
  sel.draw = draw;
  sel.draw_count = n;
  sel.overlay_shown = true;
  sel.overlay_memory = NULL;
  bool ok = draw && pixels && np_face_paint(face, &sel, pixels);
  if (ok) {
    uint32_t background = L->background | 0xff000000u;
    for (size_t p = 0; p < (size_t)L->width * L->height; p++)
      mask[p] = pixels[p] != background;
  }
  free(pixels);
  free(draw);
  return ok;
}

/* The mask through one pixel of its boundary: eroded when erode, else dilated, so that an
 * antialiased edge counts against whichever side it is on. */
static void fit_shrink(unsigned char *mask, int w, int h, bool erode) {
  unsigned char *copy = malloc((size_t)w * h);
  if (!copy)
    return;
  memcpy(copy, mask, (size_t)w * h);
  memset(mask, 0, (size_t)w * h);
  for (int y = 1; y < h - 1; y++)
    for (int x = 1; x < w - 1; x++) {
      int n = 0;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
          n += copy[(y + dy) * w + x + dx];
      mask[y * w + x] = erode ? n == 9 : n > 0;
    }
  free(copy);
}

/* Where an item can paint, in layout pixels (x0, y0, x1, y1): a text's advance and a margin of
 * 1.25 em above and below its cap center, a line's ends and width, a path's points and control
 * points, a rectangle and its stroke. False for an item that paints nothing. */
static bool fit_bounds(const np_face *face, const np_face_draw *d, double b[4]) {
  if (d->kind == NP_FACE_TEXT) {
    size_t bytes;
    const unsigned char *data = np_face_font_data(face, d->bold, &bytes);
    np_raster_font font = {data, bytes};
    double width = np_raster_text_width(&font, d->text, d->size);
    if (width < 0)
      return false;
    b[0] = d->x - width * (d->align == NP_FACE_ALIGN_CENTER ? 0.5 : d->align == NP_FACE_ALIGN_RIGHT);
    b[2] = b[0] + width;
    b[1] = d->y - 1.25 * d->size;
    b[3] = d->y + 1.25 * d->size;
  } else if (d->kind == NP_FACE_LINE) {
    b[0] = fmin(d->x, d->x + d->w) - d->width / 2;
    b[2] = fmax(d->x, d->x + d->w) + d->width / 2;
    b[1] = fmin(d->y, d->y + d->h) - d->width / 2;
    b[3] = fmax(d->y, d->y + d->h) + d->width / 2;
  } else if (d->kind == NP_FACE_PATH) {
    b[0] = b[1] = 1e9;
    b[2] = b[3] = -1e9;
    for (int i = 0; i < d->path_count; i++) {
      const np_face_path_vertex *v = &d->path[i];
      double xs[3] = {v->x, v->cx, v->cx1}, ys[3] = {v->y, v->cy, v->cy1};
      int points = v->type == NP_FACE_PATH_CUBIC ? 3 : v->type == NP_FACE_PATH_QUAD ? 2 : 1;
      for (int k = 0; k < points; k++) {
        b[0] = fmin(b[0], d->px + xs[k] * d->psx);
        b[2] = fmax(b[2], d->px + xs[k] * d->psx);
        b[1] = fmin(b[1], d->py + ys[k] * d->psy);
        b[3] = fmax(b[3], d->py + ys[k] * d->psy);
      }
    }
  } else {
    double stroke = d->stroke ? d->width / 2 : 0;
    b[0] = fmin(d->x, d->x + d->w) - stroke;
    b[2] = fmax(d->x, d->x + d->w) + stroke;
    b[1] = fmin(d->y, d->y + d->h) - stroke;
    b[3] = fmax(d->y, d->y + d->h) + stroke;
  }
  return b[2] >= b[0] && b[3] >= b[1];
}

/* The item's ink (coverage 0..255 of white on black) as np_face paints it, in a canvas of its
 * own with a margin: box is where that canvas lies in the layout. The item is shifted by whole
 * pixels, which keeps its sub-pixel phase. False when the ink reaches the canvas (fit_bounds
 * is then too tight) or on allocation failure. */
static bool fit_paint(const np_face *face, const np_face_draw *d, fit_ink *out) {
  double b[4], margin = 3 + d->size / 8;
  out->coverage = NULL;
  out->box = (np_face_box){0, 0, 0, 0};
  if (!fit_bounds(face, d, b))
    return true;
  np_face_box box = {(int)floor(b[0] - margin), (int)floor(b[1] - margin)};
  box.w = (int)ceil(b[2] + margin) - box.x;
  box.h = (int)ceil(b[3] + margin) - box.y;
  if (box.w < 1 || box.h < 1 || (double)box.w * box.h > 64e6)
    return false;
  uint32_t *pixels = malloc((size_t)box.w * box.h * 4);
  if (!pixels)
    return false;
  np_face_draw shifted = *d;
  shifted.x -= box.x;
  shifted.y -= box.y;
  shifted.px -= box.x;
  shifted.py -= box.y;
  bool ok = np_face_paint_item(face, &shifted, pixels, box.w, box.h);
  unsigned char *coverage = ok ? malloc((size_t)box.w * box.h) : NULL;
  if (!coverage) {
    free(pixels);
    return false;
  }
  for (size_t p = 0; p < (size_t)box.w * box.h; p++)
    coverage[p] = (unsigned char)(pixels[p] >> 16);   /* white on black: red is the coverage */
  free(pixels);
  for (int x = 0; x < box.w && ok; x++)               /* the margin must stay empty */
    ok = !coverage[x] && !coverage[(box.h - 1) * box.w + x];
  for (int y = 0; y < box.h && ok; y++)
    ok = !coverage[y * box.w] && !coverage[y * box.w + box.w - 1];
  if (!ok) {
    free(coverage);
    return false;
  }
  *out = (fit_ink){coverage, box};
  return true;
}

static const np_face_box *fit_key_box(const np_face_layout *L, int code) {
  for (int i = 0; i < L->key_count; i++)
    if (L->key_code[i] == code)
      return &L->key[i];
  return NULL;
}

/* A point of an overlay statement, as native/overlay.c places it. */
static bool fit_place(const np_face_layout *L, int code, double dx, double dy, double *x, double *y) {
  const np_face_box *b = fit_key_box(L, code);
  if (!b)
    return false;
  double h = b->h > 1.5 * b->w ? 0.85 * b->w : b->h;
  *x = b->x + dx * b->w;
  *y = dy > 1 && h < b->h ? b->y + b->h + (dy - 1) * h : b->y + dy * h;   /* below a tall key: from its bottom */
  return true;
}

/* The next statement of an overlay's text that draws something: its anchor and, for a legend,
 * its size and string (doc/native/overlay-format.md: the string is last and holds no quote). */
/* Where the statements read so far stand: their layer, the keys they relabel, and
 * the keys whose tops the face tags (an overlay can drop them). */
typedef struct {
  enum { FIT_PLATE, FIT_KEYS, FIT_FALLBACK, FIT_REPLACED } layer;
  bool relabel[100], tagged[100];
  bool aside;                            /* the line before was "# off-center: WHY" (it marks the next statement) */
  int line;                              /* the number of the line read last */
} fit_layers;

/* The next statement that draws on the plate. The key layer's (after "layer keys") is drawn on
 * the keys, over everything: it is not fitted to the plate. The fallback layer's is on the plate,
 * but only for a relabelled key whose top the face keeps (as the core draws it): measured there,
 * and passed over where the face takes the new top. The replaced layer's is the mirror: measured
 * where the face takes the new top, and passed over where it keeps its own. */
static bool fit_statement(const char **text, fit_item *it, fit_layers *ls) {
  for (;;) {
    const char *line = *text;
    if (!*line)
      return false;
    ls->line++;
    const char *eol = strchr(line, '\n');
    size_t n = eol ? (size_t)(eol - line) : strlen(line);
    *text = eol ? eol + 1 : line + n;
    char buf[1024];
    char *tok[7];
    int nt = 0;
    memcpy(buf, line, n < sizeof buf - 1 ? n : sizeof buf - 1);
    buf[n < sizeof buf - 1 ? n : sizeof buf - 1] = 0;
    for (char *p = buf; nt < 7;) {                 /* the words up to the alignment, or a shape's keyword */
      while (*p == ' ' || *p == '\t' || *p == '\r')
        p++;
      if (!*p)
        break;
      tok[nt++] = p;
      while (*p && *p != ' ' && *p != '\t' && *p != '\r')
        p++;
      if (*p)
        *p++ = 0;
    }
    if (nt >= 2 && !strcmp(tok[0], "#") && !strcmp(tok[1], "off-center:")) {
      ls->aside = true;                            /* the next statement's legend stands off its key's center on purpose */
      continue;
    }
    if (nt && tok[0][0] == '#')                    /* another comment: the mark waits for the statement */
      continue;
    bool aside = ls->aside;
    ls->aside = false;
    if (nt == 2 && !strcmp(tok[0], "layer")) {
      ls->layer = !strcmp(tok[1], "keys") ? FIT_KEYS : !strcmp(tok[1], "fallback") ? FIT_FALLBACK
                : !strcmp(tok[1], "replaced") ? FIT_REPLACED : FIT_PLATE;
      continue;
    }
    if (nt == 2 && !strcmp(tok[0], "relabel")) {
      int k = atoi(tok[1]);
      if (k > 0 && k < 100)
        ls->relabel[k] = true;
      continue;
    }
    if (ls->layer == FIT_KEYS)
      continue;
    if ((ls->layer == FIT_FALLBACK || ls->layer == FIT_REPLACED) && nt >= 2) {
      int k = atoi(tok[!strcmp(tok[0], "path") && nt >= 4 ? 3 : 1]);   /* path COLOR M KEY ... */
      if (k <= 0 || k >= 100 || !ls->relabel[k] || ls->tagged[k] != (ls->layer == FIT_REPLACED))
        continue;
    }
    memset(it, 0, sizeof *it);
    if (nt == 7 && !strcmp(tok[0], "text")) {
      const char *first = memchr(line, '"', n), *last = NULL;
      for (const char *p = line + n; !last && p > line;)
        if (*--p == '"')
          last = p;
      if (!first || first == last)
        continue;
      it->kind = NP_FACE_TEXT;
      it->key = atoi(tok[1]);
      it->dx = atof(tok[2]);
      it->dy = atof(tok[3]);
      it->size = atof(tok[4]);
      it->centered = !strcmp(tok[6], "center");
      it->aside = aside;
      snprintf(it->text, sizeof it->text, "%.*s", (int)(last - first - 1), first + 1);
      return true;
    }
    if (nt >= 4 && !strcmp(tok[0], "rect")) {
      it->kind = NP_FACE_RECT;
      it->key = atoi(tok[1]);
      it->dx = atof(tok[2]);
      it->dy = atof(tok[3]);
      for (size_t k = 0; k + 4 <= n; k++)        /* "fill" as a word: a patch, not a frame */
        it->filled |= (k == 0 || line[k - 1] == ' ') && !memcmp(line + k, "fill", 4) && (k + 4 == n || line[k + 4] == ' ');
      return true;
    }
    if (nt && !strcmp(tok[0], "line"))
      it->kind = NP_FACE_LINE;
    else if (nt >= 6 && !strcmp(tok[0], "path") && !strcmp(tok[2], "M")) {
      it->kind = NP_FACE_PATH;                    /* where its first contour starts */
      it->key = atoi(tok[3]);
      it->dx = atof(tok[4]);
      it->dy = atof(tok[5]);
    } else if (nt && !strcmp(tok[0], "path"))
      it->kind = NP_FACE_PATH;
    else
      continue;
    return true;
  }
}

static bool fit_letters(const np_face_draw *d) {
  int outlines = 0;
  for (int k = 0; d->kind == NP_FACE_PATH && k < d->path_count; k++)
    outlines += d->path[k].type == NP_FACE_PATH_MOVE;
  return d->kind == NP_FACE_TEXT || outlines >= 3;
}

/* Does the statement describe the item the overlay drew (the same legend at the same place)? Where
   the app may move lettering on the face, fit_places checks that it still stands with its key. */
static bool fit_describes(const np_face_layout *L, const fit_item *it, const np_face_draw *d) {
  double x, y;
  if (d->kind != it->kind || d->source_line != it->line)
    return false;
  /* A legend the app made smaller to fit the face (native/overlay.c) is smaller, and one that
     shrank away from a key moved by less than its size (and across, to keep its key's
     legends centered); a label beside its key may have moved to the middle of its gutter, and the parts of a
     legend set from their ends a little apart. On a landscape face two functions can also stand on two
     lines, and a legend beside its key. */
  if (it->kind == NP_FACE_TEXT)
    return !strcmp(d->text, it->text) && d->size <= it->size * L->overlay_scale + 1e-9 &&
           (fit_landscape || fit_astray_line ||
            (fit_place(L, it->key, it->dx, it->dy, &x, &y) &&
             fabs(d->x - x) <= (d->size < it->size * L->overlay_scale - 1e-9 || fabs(it->dx - 0.5) > 0.4
                                    ? fit_key_box(L, it->key)->w / 2 : d->align == NP_FACE_ALIGN_CENTER ? 1e-9 : 4 * L->s) &&
             fabs(d->y - y) <= it->size * L->overlay_scale + 1e-9));
  if (it->kind == NP_FACE_RECT) {
    const np_face_box *b = fit_key_box(L, it->key);
    if (!fit_place(L, it->key, it->dx, it->dy, &x, &y))
      return false;
    if (fit_landscape && it->filled && it->dx > 1 && b->h > 1.5 * b->w)   /* a patch beside the narrow ENTER: in the wide one's measure */
      x = b->x + b->w + (it->dx - 1) * b->w * (91.6 / 37.6);
    return fabs(d->x - x) < 1e-9 && fabs(d->y - y) < 1e-9;
  }
  if (it->kind == NP_FACE_PATH && it->key) {    /* not one of the face's own paths: it starts where the statement does */
    bool word = fit_letters(d) && fabs(it->dx - 0.5) > 0.5;     /* or beside it: moved to the middle of the gutter */
    return d->path_count && d->path[0].type == NP_FACE_PATH_MOVE && fit_place(L, it->key, it->dx, it->dy, &x, &y) &&
           fabs(d->px + d->path[0].x * d->psx - x) < (word ? fit_key_box(L, it->key)->w / 2.0 : 1e-6) &&
           fabs(d->py + d->path[0].y * d->psy - y) < 1e-6;
  }
  return true;
}

/* Rasterize only outlined boxes, then intersect their ink with the physical
   key rectangles. Interior keys and empty rounded corners are allowed. */
static void frame_clearance(const np_face *face, const np_face_layout *L, const np_face_draw *d,
                            const char *overlay, const char *layout) {
  fit_ink ink;
  CHECK(fit_paint(face, d, &ink), "%s on %s: cannot measure frame", overlay, layout);
  if (!ink.coverage) return;
  for (int k = 0; k < L->key_count; k++) {
    const np_face_box *key = &L->key[k], *box = &ink.box;
    int shared = 0;
    for (int y = FIT_MAX(key->y, box->y); y < FIT_MIN(key->y + key->h, box->y + box->h); y++)
      for (int x = FIT_MAX(key->x, box->x); x < FIT_MIN(key->x + key->w, box->x + box->w); x++)
        shared += ink.coverage[(y - box->y) * box->w + x - box->x] >= FIT_INK;
    CHECK(!shared, "%s on %s: frame %.1f %.1f %.1f %.1f crosses key %d (%d pixels)",
          overlay, layout, d->x, d->y, d->w, d->h, L->key_code[k], shared);
  }
  free(ink.coverage);
}

/* The cards have horizontal and vertical rules joined by rounded corners.
   Allow for the face rounding key positions to whole pixels. */
static void check_rules(const np_face_layout *L, const char *id, const char *name) {
  bool tvm = !strcmp(id, "41/application-pacs/advantage-tvm");
  int edges = 0, curves = 0;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (!d->source_line) continue;
    if (d->kind == NP_FACE_LINE) {
      CHECK(fabs(d->w) < 1 || fabs(d->h) < 1, "%s on %s: slanted line %d (%.2f by %.2f)",
            id, name, d->source_line, d->w, d->h);
      edges++;
    }
    if (d->kind != NP_FACE_PATH) continue;
    if (tvm && fit_letters(d)) continue;   /* The V and M of the turned word. */
    const np_face_box *key = fit_key_box(L, 53);
    const np_face_path_vertex *p = d->path;
    bool integral = key && !strcmp(id, "41/3rd-party/sandmath");
    for (int k = 0; integral && k < d->path_count; k++)
      integral = p[k].x > key->x + key->w && p[k].x < key->x + 1.5 * key->w &&
                 p[k].y > key->y && p[k].y < key->y + key->h;
    if (integral) continue;              /* The sign beside the 8 key. */
    for (int k = 0, first = 0; k < d->path_count; k++) {
      if (p[k].type == NP_FACE_PATH_MOVE) first = k;
      int j = k + 1;
      if (j == d->path_count || p[j].type == NP_FACE_PATH_MOVE) j = first;
      else if (p[j].type != NP_FACE_PATH_LINE) {
        curves++;
        continue;
      }
      double dx = p[j].x - p[k].x, dy = p[j].y - p[k].y;
      CHECK(fabs(dx) < 1 || fabs(dy) < 1, "%s on %s: slanted path at line %d, edge %d (%.2f by %.2f)",
            id, name, d->source_line, k, dx, dy);
      edges++;
    }
  }
  CHECK(tvm ? !edges : edges && curves, "%s on %s: %d straight edges and %d curves", id, name, edges, curves);
}

static void frame_tests(int nfaces, char **faces) {
  for (int f = 0; f < nfaces; f++) {
    char error[256];
    np_face *face = np_face_load(faces[f], error, sizeof error);
    CHECK(face, "%s: %s", faces[f], error);
    if (!face) continue;
    for (int compact = 0; compact <= np_face_has_compact(face); compact++) {
      np_face_set_compact(face, compact);
      char name[256];
      snprintf(name, sizeof name, "%s%s", strrchr(faces[f], '/') ? strrchr(faces[f], '/') + 1 : faces[f],
               compact ? " (Compact)" : "");
      int frames = 0, cards = 0;
      for (size_t b = 0; b < ov_file_count; b++) {
        const ov_file *entry = &ov_files[b];
        bool rules = !strcmp(entry->id, "41/3rd-party/sandmath") || !strcmp(entry->id, "41/3rd-party/sandmath-iv") ||
                     !strcmp(entry->id, "41/application-pacs/advantage-tvm");
        if (!rules && !strstr(entry->text, " stroke ")) continue;
        np_overlay *o = np_overlay_parse(entry->text, strlen(entry->text), error, sizeof error);
        CHECK(o, "%s: %s", entry->id, error);
        if (!o) continue;
        if (!np_overlay_has_board(o)) {
          np_face_layout L = {0};
          bool ok = np_face_resolve(face, np_face_design_width(face), np_face_design_height(face), &L) &&
                    np_overlay_apply(o, face, &L);
          CHECK(ok, "%s on %s: cannot resolve frame geometry", entry->id, name);
          if (ok && rules) {
            check_rules(&L, entry->id, name);
            cards++;
          }
          const char *text = entry->text;
          fit_layers layers = {0};
          fit_item item;
          size_t next = 0;
          while (ok && fit_statement(&text, &item, &layers)) {
            if (item.kind != NP_FACE_RECT || item.filled) continue;
            item.line = layers.line;
            for (; next < L.draw_count; next++)
              if (L.draw[next].stroke && fit_describes(&L, &item, &L.draw[next])) break;
            CHECK(next < L.draw_count, "%s on %s: no outline at key %d", entry->id, name, item.key);
            if (next == L.draw_count) break;
            frame_clearance(face, &L, &L.draw[next++], entry->id, name);
            frames++;
          }
          np_face_layout_free(&L);
        }
        np_overlay_free(o);
      }
      CHECK(cards == 3, "%s: checked rules on %d of 3 cards", name, cards);
      printf("%s: %d outlined boxes in %zu overlays, rules on %d cards\n", name, frames, ov_file_count, cards);
    }
    np_face_free(face);
  }
}

/* The item's ink against the masks. */
static void fit_scan(fit_item *it, const unsigned char *ring, const unsigned char *cover, int w, int h) {
  np_face_box b = it->ink.box;
  it->x0 = b.x + b.w;
  it->y0 = b.y + b.h;
  it->x1 = b.x - 1;
  it->y1 = b.y - 1;
  for (int y = 0; y < b.h; y++)
    for (int x = 0; x < b.w; x++) {
      if (it->ink.coverage[y * b.w + x] < FIT_INK)
        continue;
      int X = b.x + x, Y = b.y + y;
      it->pixels++;
      if (X < it->x0) it->x0 = X;
      if (X > it->x1) it->x1 = X;
      if (Y < it->y0) it->y0 = Y;
      if (Y > it->y1) it->y1 = Y;
      if (X < 0 || Y < 0 || X >= w || Y >= h || !ring[Y * w + X])
        it->outside++;
      if (X >= 0 && Y >= 0 && X < w && Y < h && cover[Y * w + X])
        it->covered++;
    }
}

/* A legend of a key, above or below it (centered, not a label stacked up the gutter beside
 * the key): centered over the key. */
static bool fit_is_legend(const fit_item *it) {
  return it->kind == NP_FACE_TEXT && it->centered && !it->stacked && (it->dy < 0 || it->dy > 1);
}

static bool fit_same_group(const fit_item *a, const fit_item *b) {
  return fit_is_legend(b) && !b->aside && b->key == a->key && (b->dy < 0) == (a->dy < 0);
}

/* The rendered ink boxes are half-open. On one key, same-color fragments can be
 * parts of one legend, such as a letter and its subscript. */
static bool fit_crowded(const fit_item *a, const fit_item *b, double scale, double *distance) {
  if (!fit_is_legend(a) || !fit_is_legend(b) || !a->pixels || !b->pixels)
    return false;
  long dx = FIT_MAX(a->x0, b->x0) - FIT_MIN(a->x1, b->x1) - 1;
  long dy = FIT_MAX(a->y0, b->y0) - FIT_MIN(a->y1, b->y1) - 1;
  bool same_baseline = fabs(a->baseline - b->baseline) <= FIT_BASELINE_TOL * scale;
  if (a->key == b->key) {
    /* A stand-alone slash is a divider within the key's legend. */
    if (a->color == b->color || !same_baseline ||
        !strcmp(a->text, "\xee\x84\x87") || !strcmp(b->text, "\xee\x84\x87"))
      return false;
  }
  if (same_baseline)
    dy = 0;
  *distance = hypot(FIT_MAX(0, dx), FIT_MAX(0, dy)) / scale;
  return *distance < FIT_LEGEND_GAP;
}

static const char *fit_kind(int kind) {
  return kind == NP_FACE_TEXT ? "text" : kind == NP_FACE_RECT ? "rect" : kind == NP_FACE_LINE ? "line" : "path";
}

static void fit_box_line(const fit_face_ctx *F, const ov_file *b, const fit_item *it, const char *other,
                         long x0, long y0, long x1, long y1) {
  long w = FIT_MIN(it->x1, x1) - FIT_MAX(it->x0, x0) + 1, h = FIT_MIN(it->y1, y1) - FIT_MAX(it->y0, y0) + 1;
  if (it->pixels && w > FIT_BOX_TOUCH && h > FIT_BOX_TOUCH)
    printf("box\t%s\t%s\t%s %d %.3f %.3f\t%s\t%.2f x %.2f\n", F->name, b->id,
           it->kind == NP_FACE_TEXT ? it->text : "turned word", it->key, it->dx, it->dy, other,
           w / (double)FIT_SCALE, h / (double)FIT_SCALE);
}

/* The overlay's name as the ring draws it (one text item on the 41s), measured; false for none. */
static bool fit_name(const fit_face_ctx *F, const ov_file *b, const np_face_layout *L, fit_item *name) {
  const char *line = !strncmp(b->text, "ring ", 5) ? b->text : strstr(b->text, "\nring ");
  memset(name, 0, sizeof *name);
  if (!line)
    return false;
  const char *from = strchr(line, '"'), *to = from ? strchr(from + 1, '"') : NULL;
  if (!to || (size_t)(to - from) > sizeof name->text)
    return false;
  memcpy(name->text, from + 1, (size_t)(to - from - 1));
  name->kind = NP_FACE_TEXT;
  for (size_t i = 0; i < L->draw_count; i++)
    if (L->draw[i].kind == NP_FACE_TEXT && L->draw[i].align == NP_FACE_ALIGN_LEFT &&
        !strcmp(L->draw[i].text, name->text) && fit_paint(F->face, &L->draw[i], &name->ink)) {
      fit_scan(name, F->ring, F->cover, F->w, F->h);
      return true;
    }
  CHECK(false, "%s on %s: the name \"%s\" is drawn", b->id, F->name, name->text);
  return false;
}

/* --boxes: a line for each legend, turned word or name whose box covers a key or another one. The
   parts of one key's legend (a letter and its raised 1/x) are one legend. */
static void fit_box_report(const fit_face_ctx *F, const ov_file *b, const np_face_layout *L,
                           const fit_item *items, size_t m) {
  char other[160];
  fit_item name;
  bool named = fit_name(F, b, L, &name);
  for (size_t i = 0; i < m + named; i++) {
    const fit_item *it = i < m ? &items[i] : &name;
    if (i < m && !it->lettering)
      continue;
    for (int k = 0; k < F->keys; k++) {
      const np_face_box *w = &F->well[k];
      snprintf(other, sizeof other, "KEY %d", F->code[k]);
      fit_box_line(F, b, it, other, w->x, w->y, w->x + w->w - 1, w->y + w->h - 1);
    }
    for (size_t j = i + 1; j < m + named; j++) {
      const fit_item *c = j < m ? &items[j] : &name;
      if ((j < m && !c->lettering) || !c->pixels || (j < m && fit_is_legend(it) && fit_same_group(it, c)))
        continue;
      if (j == m)
        snprintf(other, sizeof other, "NAME %s", name.text);
      else
        snprintf(other, sizeof other, "%s %d %.3f %.3f", c->kind == NP_FACE_TEXT ? c->text : "turned word",
                 c->key, c->dx, c->dy);
      fit_box_line(F, b, it, other, c->x0, c->y0, c->x1, c->y1);
    }
  }
  if (named)
    free(name.ink.coverage);
}

/* How far a point is from a key's sides, across (0: over or under it). */
static double fit_beside(const np_face_box *k, double x) {
  return fmax(0, fmax(k->x - x, x - (k->x + k->w)));
}

static bool fit_level(const np_face_box *a, const np_face_box *b) {
  return a->y < b->y + b->h && b->y < a->y + a->h;
}

static void fit_place_line(const fit_face_ctx *F, const ov_file *b, const fit_item *it, const char *what) {
  fit_astray++;
  if (fit_boxes)
    printf("place\t%s\t%s\t%s %d %.3f %.3f\t%s\n", F->name, b->id, it->kind == NP_FACE_TEXT ? it->text : "turned word",
           it->key, it->dx, it->dy, what);
}

/* The app moves and shrinks lettering on every face but the bundled portrait one. Wherever it puts it, it
   must stand with its own key, by the middle of its ink:
   - no other key of that row is nearer across, but for 1 design px past the middle of a gutter; on a
     portrait face, for which the statements are made, as far past it as the statement itself puts it
     (cards print some labels nearer to the next key). All labels of a key in one gutter count as one there;
   - it is on the side of the key its statement names, with no key between, and a label's own middle is not
     on another key of that row, whatever the other labels of its gutter do; a legend below its key may
     stand right of it instead, at its height (landscape);
   - two texts of one key and side keep their order from left to right, or the left one stands above
     (letters set one below the other beside a key have none).
   --boxes lists what does not; tests/fixtures/overlay-places.txt has the exceptions and why. */
static void fit_places(const fit_face_ctx *F, const ov_file *b, const np_face_layout *L, const fit_item *items, size_t m) {
  char what[160];
  double s = L->s;
  for (size_t i = 0; i < m; i++) {
    const fit_item *it = &items[i];
    const np_face_box *own = fit_key_box(L, it->key);
    if (!it->lettering || !it->pixels || !own)
      continue;
    double x = (it->x0 + it->x1 + 1) / 2.0, y = (it->y0 + it->y1 + 1) / 2.0;
    int side = it->dy < 0 ? -1 : it->dy > 1 ? 1 : 0, nearer = 0, between = 0;
    if (it->kind != NP_FACE_TEXT)                    /* a word's statement names its first point, not its middle */
      side = 0;
    bool aside = side > 0 && fit_landscape && y <= own->y + own->h && x > own->x + own->w;
    double at, x0 = it->x0, x1 = it->x1;           /* labels of one gutter are one: a letter and its subscript */
    for (size_t j = 0; j < m && fit_landscape && it->kind == NP_FACE_TEXT && fabs(it->dx - 0.5) > 0.5; j++) {
      const fit_item *c = &items[j];
      if (c->kind != NP_FACE_TEXT || !c->pixels || c->key != it->key || (c->dx > 0.5) != (it->dx > 0.5) ||
          fabs(c->dx - 0.5) <= 0.4 || fit_is_legend(c) != fit_is_legend(it) || c->centered != it->centered)
        continue;
      x0 = fmin(x0, c->x0);
      x1 = fmax(x1, c->x1);
    }
    at = (x0 + x1 + 1) / 2;
    double past = fit_beside(own, at), most;                       /* twice the distance past the middle */
    for (int k = 0; k < L->key_count; k++) {
      const np_face_box *o = &L->key[k];
      if (o == own)
        continue;
      if (fit_level(o, own)) {
        most = fit_landscape ? 2 * s : fmax(2 * s, fit_beside(own, it->want) - fit_beside(o, it->want) + s / 2);
        if (past - fit_beside(o, at) > most)
          nearer = L->key_code[k];
      }
      if (fit_beside(o, x) == 0 && (side < 0   ? o->y + o->h / 2.0 > y && o->y < own->y
                                    : side > 0 ? !aside && o->y + o->h / 2.0 < y && o->y > own->y
                                               : it->kind == NP_FACE_TEXT && fit_level(o, own)))
        between = L->key_code[k];
    }
    if (nearer) {
      snprintf(what, sizeof what, "nearer to key %d", nearer);
      fit_place_line(F, b, it, what);
    }
    if (between) {
      snprintf(what, sizeof what, "past key %d", between);
      fit_place_line(F, b, it, what);
    }
    if (side < 0 ? y >= own->y : side > 0 ? !aside && y <= own->y + own->h
                                          : it->kind == NP_FACE_TEXT && (y < own->y || y > own->y + own->h))
      fit_place_line(F, b, it, side < 0 ? "not above its key" : side > 0 ? "not below its key" : "not at its key's height");
    if (!side && fabs(it->dx - 0.5) > 0.5 && (x < own->x + own->w / 2.0) != (it->dx < 0.5))
      fit_place_line(F, b, it, "on the other side of its key");
    for (size_t j = 0; j < m; j++) {
      const fit_item *c = &items[j];
      if (it->kind != NP_FACE_TEXT || c->kind != NP_FACE_TEXT || c->key != it->key || !c->pixels ||
          (side ? side < 0 ? c->dy >= 0 : c->dy <= 1 : c->dy < 0 || c->dy > 1) ||
          (!side && (it->y1 < c->y0 || c->y1 < it->y0)) || it->want + s >= c->want || x <= (c->x0 + c->x1 + 1) / 2.0 + 0.5 * s || it->y1 <= c->y0 + s)
        continue;
      snprintf(what, sizeof what, "right of %s", c->text);
      fit_place_line(F, b, it, what);
    }
  }
}

static int fit_overlay(const fit_face_ctx *F, const ov_file *b, bool csv) {
  char error[256];
  np_overlay *o = np_overlay_parse(b->text, strlen(b->text), error, sizeof error);
  CHECK(o, "%s: %s", b->id, error);
  if (!o)
    return failures;
  if (np_overlay_has_board(o)) {                   /* nothing over the keys to fit: builtins checks a board */
    np_overlay_free(o);
    return failures;
  }
  np_face_layout L;
  fit_layers ls = {FIT_PLATE, {false}, {false}};
  bool ok = np_face_resolve(F->face, F->w, F->h, &L) && L.draw;
  for (size_t i = 0; ok && i < L.draw_count; i++)  /* the key tops an overlay can drop, before it does */
    if (L.draw[i].tag == NP_FACE_TAG_KEY_LEGEND && L.draw[i].key > 0 && L.draw[i].key < 100)
      ls.tagged[L.draw[i].key] = true;
  ok = ok && np_overlay_fonts_cover(o, F->face, error, sizeof error) && np_overlay_apply(o, F->face, &L);
  CHECK(ok, "%s on %s: %s", b->id, F->name, error);
  size_t n = ok ? L.draw_count : 0;               /* room for an item per draw item */
  fit_item *items = calloc(n ? n : 1, sizeof *items);
  bool *done = calloc(n ? n : 1, 1);
  for (size_t i = 0; i < n && fit_astray_line; i++)
    if (fit_astray_gutter && (L.draw[i].source_line == fit_astray_line || L.draw[i].source_line == fit_astray_back)) {
      const np_face_box *k5 = fit_key_box(&L, 63);
      double by = fit_astray_gutter * (fit_key_box(&L, 64)->x - k5->x - k5->w);
      L.draw[i].x += L.draw[i].source_line == fit_astray_line ? by : -by;
    } else if (L.draw[i].source_line == fit_astray_line) {   /* the self-test's fault, as if the core had made it */
      const np_face_box *k5 = fit_key_box(&L, 63);
      L.draw[i].x += fit_astray_dx * (fit_key_box(&L, 64)->x - k5->x);
      L.draw[i].y += fit_astray_dy * (fit_key_box(&L, 73)->y - k5->y);
    }
  const char *text = b->text;
  size_t m = 0, next = 0;                         /* each statement's item is looked for from where the last one was:
                                                    * the overlay does not leave the face's own items where they were */
  bool measured = ok && items && done;
  while (measured) {
    fit_item it;
    if (!fit_statement(&text, &it, &ls))               /* the next statement that draws something: none left, all is measured */
      break;
    it.line = ls.line;
    bool found = false;
    for (; next < L.draw_count; next++)           /* the item it draws */
      if ((found = fit_describes(&L, &it, &L.draw[next])))
        break;
    if (!found) {
      CHECK(false, "%s on %s: \"%s\" (%d, %.3f, %.3f) draws no item", b->id, F->name,
            it.kind == NP_FACE_TEXT ? it.text : fit_kind(it.kind), it.key, it.dx, it.dy);
      measured = false;
      break;
    }
    if (!fit_paint(F->face, &L.draw[next], &it.ink)) {
      CHECK(false, "%s on %s: \"%s\" (%d, %.3f, %.3f) cannot be measured", b->id, F->name, it.text, it.key, it.dx,
            it.dy);
      measured = false;
      break;
    }
    it.color = L.draw[next].fill;
    it.smallest = it.kind == NP_FACE_TEXT && L.draw[next].size < it.size * L.overlay_scale - 1e-9 &&
                  L.draw[next].size <= FIT_SMALLEST * L.overlay_scale + 1e-6;
    it.baseline = L.draw[next].y + 0.729 / 2 * L.draw[next].size;
    it.lettering = fit_letters(&L.draw[next]);
    fit_scan(&it, F->ring, F->cover, F->w, F->h);
    double at_x, at_y;
    if (it.kind == NP_FACE_TEXT && fit_place(&L, it.key, it.dx, it.dy, &at_x, &at_y))
      it.want = at_x + ((it.x0 + it.x1 + 1) / 2.0 - L.draw[next].x) * it.size * L.overlay_scale / L.draw[next].size;
    else if (it.kind == NP_FACE_PATH && it.lettering && fit_place(&L, it.key, it.dx, it.dy, &at_x, &at_y))
      it.want = at_x + (it.x0 + it.x1 + 1) / 2.0 - (L.draw[next].px + L.draw[next].path[0].x * L.draw[next].psx);
    items[m++] = it;
    next++;
  }
  CHECK(measured, "%s on %s: every item is measured", b->id, F->name);
  for (size_t i = 0; measured && i < m; i++) {       /* a label stacked up the gutter beside a key is no legend */
    fit_item *it = &items[i];
    it->stacked = false;
    if (it->kind != NP_FACE_TEXT || fabs(it->dx - 0.5) <= 0.4)
      continue;
    for (size_t j = 0; j < m && !it->stacked; j++)
      it->stacked = j != i && items[j].kind == NP_FACE_TEXT && items[j].key == it->key &&
                    fabs(items[j].dx - it->dx) <= 0.06 && items[j].dy >= 0 && items[j].dy <= 1;
  }
  if (measured)
    fit_places(F, b, &L, items, m);
  if (measured && fit_boxes) {
    fit_box_report(F, b, &L, items, m);
    measured = false;                              /* and none of the checks below */
  }
  long outside = 0, covered = 0, off = 0, art = 0, art_outside = 0, clashes = 0, crossed = 0, crowded = 0;
  for (size_t i = 0; measured && i < m; i++) {
    fit_item *it = &items[i];
    if (it->kind != NP_FACE_TEXT)
      art++;
    if (fit_is_legend(it) && !it->aside && !done[i]) {   /* the legends of one key and side, centered together */
      long x0 = it->x0, y0 = it->y0, x1 = it->x1, y1 = it->y1;
      for (size_t j = i; j < m; j++)
        if (fit_same_group(it, &items[j])) {
          done[j] = true;
          x0 = FIT_MIN(x0, items[j].x0);
          y0 = FIT_MIN(y0, items[j].y0);
          x1 = FIT_MAX(x1, items[j].x1);
          y1 = FIT_MAX(y1, items[j].y1);
        }
      const np_face_box *k = fit_key_box(&L, it->key);
      double offset = k && x1 >= x0 ? ((x0 + x1 + 1) / 2.0 - (k->x + k->w / 2.0)) / k->w : 0;
      for (size_t j = i; j < m; j++)
        if (fit_same_group(it, &items[j]))
          items[j].offset = offset;
      if (fabs(offset) > FIT_CENTER_TOL) {
        bool note = (it->smallest || fit_landscape) && !fit_strict;
        off += !note;
        failures += !note;
        fit_off_center += !note;
        if (!fit_quiet)
          fprintf(stderr, "%s %s: %s: \"%s\" over key %d is %.3f key widths off center\n", note ? "NOTE" : "FAIL",
                F->name, b->id, it->text, it->key, offset);
      }
    }
    if (it->outside) {
      bool note = (it->smallest || fit_landscape) && !fit_strict;
      failures += !note;
      if (it->kind == NP_FACE_TEXT)
        outside += !note;
      else
        art_outside++;
      fprintf(stderr, "%s %s: %s: %s%s extends past the ring: %ld ink px\n", note ? "NOTE" : "FAIL", F->name, b->id,
              fit_kind(it->kind), it->kind == NP_FACE_TEXT ? it->text : "", it->outside);
    }
    if (it->kind == NP_FACE_TEXT && it->covered) {
      char keys[80] = "";
      for (int k = 0; k < F->keys; k++)            /* the wells under the ink */
        if (F->well[k].x - 1 <= it->x1 && it->x0 <= F->well[k].x + F->well[k].w + 1 &&
            F->well[k].y - 1 <= it->y1 && it->y0 <= F->well[k].y + F->well[k].h + 1) {
          char one[8];
          snprintf(one, sizeof one, "%s%d", *keys ? " " : "", F->code[k]);
          if (strlen(keys) + strlen(one) < sizeof keys)
            strcat(keys, one);
        }
      bool note = (it->smallest || fit_landscape) && !fit_strict;
      failures += !note;
      covered += !note;
      if (!fit_quiet)
        fprintf(stderr, "%s %s: %s: \"%s\" sits over %s: %ld ink px\n", note ? "NOTE" : "FAIL", F->name, b->id,
              it->text, *keys ? keys : "the retainer", it->covered);
    }
    if (csv && (it->kind == NP_FACE_TEXT || it->outside)) {
      printf("item,%s,%s,%s,%d,%.3f,%.3f,%.2f,", F->name, b->id, fit_kind(it->kind), it->key, it->dx, it->dy,
             it->size);
      if (it->kind == NP_FACE_TEXT)
        printf("\"%s\"", it->text);
      else
        printf("-");
      printf(",%.2f,%.2f,%.2f,%.2f,%ld,%ld,%ld,", it->x1 < it->x0 ? 0 : it->x0 / (double)FIT_SCALE,
             it->x1 < it->x0 ? 0 : it->y0 / (double)FIT_SCALE, (it->x1 + 1) / (double)FIT_SCALE,
             (it->y1 + 1) / (double)FIT_SCALE, it->pixels, it->outside, it->covered);
      if (fit_is_legend(it))
        printf("%.4f\n", it->offset);
      else
        printf("\n");
    }
  }
  for (size_t i = 0; measured && i < m; i++)
    for (size_t j = i + 1; j < m; j++) {
      const fit_item *a = &items[i], *c = &items[j];
      const fit_item *t = a->kind == NP_FACE_TEXT ? a : c, *g = t == a ? c : a;   /* the legend, the other */
      double gap;
      bool note = (a->smallest || c->smallest || fit_landscape) && !fit_strict;
      if (fit_crowded(a, c, L.s, &gap)) {
        failures += !note;
        crowded += !note;
        fprintf(stderr, "%s %s: %s: \"%s\" over key %d and \"%s\" over key %d have a %.2f design-pixel legend gap (minimum %d)\n",
                note ? "NOTE" : "FAIL", F->name, b->id, a->text, a->key, c->text, c->key, gap, FIT_LEGEND_GAP);
      }
      if (t->kind != NP_FACE_TEXT || a->x1 < c->x0 || c->x1 < a->x0 || a->y1 < c->y0 || c->y1 < a->y0)
        continue;
      if (g->kind == NP_FACE_TEXT ? fit_same_group(a, c) : (g->kind == NP_FACE_RECT && g->filled))
        continue;                                   /* the legends of one group; a patch under a legend */
      long shared = 0;
      for (long y = FIT_MAX(a->y0, c->y0); y <= FIT_MIN(a->y1, c->y1); y++)
        for (long x = FIT_MAX(a->x0, c->x0); x <= FIT_MIN(a->x1, c->x1); x++)
          shared += a->ink.coverage[(y - a->ink.box.y) * a->ink.box.w + x - a->ink.box.x] >= FIT_INK &&
                    c->ink.coverage[(y - c->ink.box.y) * c->ink.box.w + x - c->ink.box.x] >= FIT_INK;
      if (shared <= FIT_TOUCH)
        continue;
      if (g->kind == NP_FACE_TEXT) {
        failures += !note;
        clashes += !note;
        fprintf(stderr, "%s %s: %s: \"%s\" over key %d runs into \"%s\" over key %d: %ld px\n",
                note ? "NOTE" : "FAIL", F->name, b->id, a->text, a->key, c->text, c->key, shared);
      } else {                                     /* a legend on a drawn line: counted; a failure only with --strict */
        crossed++;
        failures += fit_strict;
        fprintf(stderr, "%s %s: %s: \"%s\" over key %d is crossed by a %s over key %d: %ld px\n",
                fit_strict ? "FAIL" : "NOTE", F->name, b->id, t->text, t->key, fit_kind(g->kind), g->key, shared);
      }
    }
  if (csv && measured)
    printf("summary,%s,%s,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld\n", F->name, b->id, (long)m - art, outside, covered, off,
           art, art_outside, clashes, crossed, crowded);
  free(done);
  for (size_t i = 0; i < m; i++)
    free(items[i].ink.coverage);
  free(items);
  if (L.draw)
    np_face_layout_free(&L);
  np_overlay_free(o);
  return failures;
}

/* The "# off-center:" mark exempts only the legend it marks from centering: on a
 * portrait face, two legends set right of their key's center fail unmarked, still fail with only
 * one of them marked (the other is off center alone), and pass with both marked. */
static void fit_aside_test(const fit_face_ctx *F) {
  static const char head[] = "overlay 1\nname \"off-center self-test\"\nfamily 41\n"
                             "color white #c0cdd9\ncolor blue #a2c7e3 face blue\n";
  static const char n[] = "text 51 0.642 -0.464 10 blue center bold \"n\"\n";
  static const char low[] = "text 51 0.632 -0.187 9.4 white center bold \"_\"\n";
  static const char mark[] = "# off-center: as on the card\n";
  char text[3][512];
  snprintf(text[0], sizeof text[0], "%s%s%s", head, n, low);
  snprintf(text[1], sizeof text[1], "%s%s%s%s", head, n, mark, low);
  snprintf(text[2], sizeof text[2], "%s%s%s%s%s", head, mark, n, mark, low);
  long off[3];
  int failed[3];
  fit_quiet = true;
  for (int i = 0; i < 3; i++) {
    ov_file b = {"off-center-self-test", "test", "test", "41", text[i]};
    int before = failures;
    long off_before = fit_off_center;
    fit_overlay(F, &b, false);
    failed[i] = failures - before;
    off[i] = fit_off_center - off_before;
    failures = before;                             /* judged below */
  }
  fit_quiet = false;
  CHECK(off[0] == 1 && failed[0] == 1, "%s: unmarked legends off their key's center fail (%ld off center, %d failures)",
        F->name, off[0], failed[0]);
  CHECK(off[1] == 1 && failed[1] == 1, "%s: an unmarked legend beside a marked one still fails (%ld off center, %d failures)",
        F->name, off[1], failed[1]);
  CHECK(off[2] == 0 && failed[2] == 0, "%s: legends marked \"# off-center:\" pass (%ld off center, %d failures)",
        F->name, off[2], failed[2]);
}

/* fit_places finds a legend and a label that stand with another key: on every face, each
 * text of a small overlay passes where the app puts it, and is reported once moved by one key. */
static void fit_astray_test(const fit_face_ctx *F) {
  static char text[] = "overlay 1\nname \"place self-test\"\nfamily 41\ncolor blue #a2c7e3 face blue\n"
                       "color gold #d9a441 face gold\n"
                       "text 63 0.5 -0.25 8 blue center bold \"AB\"\n"       /* line 6: above its key */
                       "text 63 1.2 0.5 8 blue center bold \"C\"\n"          /* beside it */
                       "text 74 0.5 -0.25 8 blue center bold \"D\"\n";
  static const int by[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  ov_file b = {"place-self-test", "test", "test", "41", text};
  int before = failures;
  long was = fit_astray, right;
  bool listing = fit_boxes;
  fit_boxes = false;                             /* its reports are counted, not listed */
  fit_overlay(F, &b, false);
  right = fit_astray - was;
  CHECK(right == 0 && failures == before, "%s: the place self-test's overlay passes (%ld astray)", F->name, right);
  for (fit_astray_line = 6; fit_astray_line <= 8; fit_astray_line++)
    for (int k = 0; k < 4; k++) {
      if (fit_astray_line == 8 && by[k][0] > 0)
        continue;                                 /* 74 is the last key of its row */
      fit_astray_dx = by[k][0];
      fit_astray_dy = by[k][1];
      before = failures;
      was = fit_astray;
      fit_quiet = true;
      fit_overlay(F, &b, false);
      fit_quiet = false;
      failures = before;                         /* what else that breaks is not the question */
      CHECK(fit_astray > was, "%s: line %d moved by (%d, %d) keys is reported", F->name, fit_astray_line,
            by[k][0], by[k][1]);
    }
  /* Two labels of one key in a gutter: one moved alone by a third of the gutter, and by six tenths with the
     other moved back as far, so that the two together still stand in the middle. */
  static char two[] = "overlay 1\nname \"place self-test\"\nfamily 41\ncolor blue #a2c7e3 face blue\n"
                      "text 63 1.2 0.3 8 blue center bold \"C\"\n"        /* line 5 */
                      "text 63 1.2 0.7 8 blue center bold \"n\"\n";
  b.text = two;
  fit_astray_line = 0;
  before = failures;
  was = fit_astray;
  fit_overlay(F, &b, false);
  right = fit_astray - was;
  CHECK(right == 0 && failures == before, "%s: two labels in a gutter pass (%ld astray)", F->name, right);
  for (int k = 0; k < 4; k++) {
    fit_astray_line = 5 + k % 2;
    fit_astray_back = k < 2 ? 0 : 6 - k % 2;
    fit_astray_gutter = k < 2 ? 1 / 3.0 : 0.6;
    before = failures;
    was = fit_astray;
    fit_quiet = true;
    fit_overlay(F, &b, false);
    fit_quiet = false;
    failures = before;
    CHECK(fit_astray > was, "%s: line %d of two labels moved by %.2f gutters is reported", F->name, fit_astray_line,
          fit_astray_gutter);
  }
  fit_astray_gutter = 0;
  fit_astray_back = 0;
  for (fit_astray_line = 5; fit_astray_line <= 6; fit_astray_line++) {      /* and by a whole key */
    fit_astray_dx = 1;
    fit_astray_dy = 0;
    before = failures;
    was = fit_astray;
    fit_quiet = true;
    fit_overlay(F, &b, false);
    fit_quiet = false;
    failures = before;
    CHECK(fit_astray > was, "%s: line %d of two labels moved by a key is reported", F->name, fit_astray_line);
  }
  fit_astray_line = 0;
  fit_boxes = listing;
}

static int fit_tests(int nfaces, char **faces) {
  /* --size WxH sets the viewport before supersampling.
   * --strict fails a legend that a drawn line or frame crosses, and what does not fit a landscape
   * layout (the app makes it as small as it may and notes the rest). */
  bool csv = false;
  int width = 0, height = 0;
  while (nfaces > 0 && (*faces)[0] == '-') {
    if (!strcmp(*faces, "--csv"))
      csv = true;
    else if (!strcmp(*faces, "--strict"))
      fit_strict = true;
    else if (!strcmp(*faces, "--boxes"))
      fit_boxes = true;
    else if (!strcmp(*faces, "--size") && nfaces > 1) {
      char extra;
      nfaces--, faces++;
      if (sscanf(*faces, "%dx%d%c", &width, &height, &extra) != 2 ||
          width < NP_FACE_MIN_SIZE || height < NP_FACE_MIN_SIZE ||
          width > NP_FACE_MAX_SIZE / FIT_SCALE || height > NP_FACE_MAX_SIZE / FIT_SCALE) {
        CHECK(false, "invalid overlay fit size: %s", *faces);
        return failures;
      }
    } else {
      CHECK(false, "unknown overlay fit option: %s", *faces);
      return failures;
    }
    nfaces--, faces++;
  }
  if (csv)
    printf("item,face,overlay,kind,key,dx,dy,size,text,x0,y0,x1,y1,ink,outside,covered,offset\n");
  for (int f = 0; f < nfaces; f++) {
    char error[256], name[256];
    np_face *face = np_face_load(faces[f], error, sizeof error);
    CHECK(face, "load %s: %s", faces[f], error);
    if (!face)
      continue;
    fit_face_ctx F;
    memset(&F, 0, sizeof F);
    F.face = face;
    const char *slash = strrchr(faces[f], '/');
    snprintf(name, sizeof name, "%s", slash ? slash + 1 : faces[f]);
    char *dot = strrchr(name, '.');
    if (dot)
      *dot = 0;
    F.name = name;
    F.w = (width ? width : np_face_design_width(face)) * FIT_SCALE;
    F.h = (height ? height : np_face_design_height(face)) * FIT_SCALE;
    np_face_layout plain;
    size_t count = (size_t)F.w * F.h;
    unsigned char *ring = malloc(count), *cover = malloc(count);
    bool ok = ring && cover && np_face_resolve(face, F.w, F.h, &plain) && plain.draw;
    if (ok) {
      fit_at = 0;
      for (size_t i = 0; i < plain.draw_count; i++) {
        int tag = plain.draw[i].tag;
        if (tag == NP_FACE_TAG_FRAME || tag == NP_FACE_TAG_PANEL)
          fit_at = i + 1;
      }
      /* Each key's well: the rectangles always drawn over the faceplate that hold the key's center. */
      F.keys = plain.key_count;
      for (int k = 0; k < F.keys; k++) {
        const np_face_box *key = &plain.key[k];
        F.well[k] = *key;
        F.code[k] = plain.key_code[k];
        int cx = key->x + key->w / 2, cy = key->y + key->h / 2;
        for (size_t i = fit_at; i < plain.draw_count; i++) {
          const np_face_draw *d = &plain.draw[i];
          if (d->kind != NP_FACE_RECT || d->when_key || d->when || d->x > cx || cx > d->x + d->w ||
              d->y > cy || cy > d->y + d->h)
            continue;
          int x = FIT_MIN(F.well[k].x, (int)d->x), y = FIT_MIN(F.well[k].y, (int)d->y);
          F.well[k].w = FIT_MAX(F.well[k].x + F.well[k].w, (int)(d->x + d->w + 0.5)) - x;
          F.well[k].h = FIT_MAX(F.well[k].y + F.well[k].h, (int)(d->y + d->h + 0.5)) - y;
          F.well[k].x = x;
          F.well[k].y = y;
        }
      }
      ok = fit_mask(face, &plain, ring, fit_keep_ring) && fit_mask(face, &plain, cover, fit_keep_cover);
      if (ok) {
        fit_shrink(ring, F.w, F.h, true);
        fit_shrink(cover, F.w, F.h, false);
      }
      np_face_layout_free(&plain);
    }
    CHECK(ok, "paint %s at %d x %d", faces[f], F.w, F.h);
    if (ok) {
      F.ring = ring;
      F.cover = cover;
      fit_landscape = F.w > F.h;
      static bool tested;
      if (!fit_landscape && !tested && !fit_boxes) {               /* once, on the first portrait face */
        tested = true;
        fit_aside_test(&F);
      }
      if (fit_boxes)
        fit_astray_test(&F);
      for (size_t b = 0; b < ov_file_count; b++)
        fit_overlay(&F, &ov_files[b], csv);
    }
    free(ring);
    free(cover);
    np_face_free(face);
  }
  return failures;
}

/* ---- The Voyagers' overlays --------------------------------------------
 *
 *   np-overlay-test voyager KML FACE...
 *
 * Each of the library's Voyager overlays on each Voyager face: it applies; it drops the face's
 * legends over the keys it unlabels, and puts its own A to E where the face's stood; it drops
 * the printing on the keys it relabels and draws its key layer last, inside the keys; without
 * a key layer, a text of its stands on a key only in place of that key's front legend
 * ("relabel KEY front"), at its height and inside the key; "unlabel wordmark" drops the face's
 * wordmark and its "text wordmark" stands where the wordmark was. Then on the app (KML, an adaptive 15C): the family's overlays are listed, an HP-41
 * overlay is refused, and a chosen overlay changes a relabelled key's top and leaves the other
 * keys' tops as they were. */
static bool voyager_relabels(const char *text, int key) {
  char line[32];
  snprintf(line, sizeof line, "\nrelabel %d\n", key);
  return strstr(text, line) != NULL;
}

static bool voyager_fronts(const char *text, int key) {
  char line[40];
  snprintf(line, sizeof line, "\nrelabel %d front\n", key);
  return strstr(text, line) != NULL;
}

/* The ink box (x0, y0, x1, y1) of the face's items with this tag (texts measured, paths by their
   points); false for none. */
static bool tag_box(const np_face *face, const np_face_layout *L, int tag, double box[4]) {
  bool found = false;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    double b[4];
    if (d->tag != tag)
      continue;
    if (d->kind == NP_FACE_TEXT) {
      const np_face_draw *items[1] = {d};
      if (!np_face_text_inks(face, items, 1, b) || b[2] <= b[0])
        continue;
    } else if (d->kind == NP_FACE_PATH && d->path_count > 0) {
      b[0] = b[2] = d->px + d->path[0].x * d->psx;
      b[1] = b[3] = d->py + d->path[0].y * d->psy;
      for (int k = 1; k < d->path_count; k++) {
        double x = d->px + d->path[k].x * d->psx, y = d->py + d->path[k].y * d->psy;
        b[0] = fmin(b[0], x); b[2] = fmax(b[2], x); b[1] = fmin(b[1], y); b[3] = fmax(b[3], y);
      }
    } else
      continue;
    if (!found)
      memcpy(box, b, sizeof b);
    box[0] = fmin(box[0], b[0]); box[1] = fmin(box[1], b[1]); box[2] = fmax(box[2], b[2]); box[3] = fmax(box[3], b[3]);
    found = true;
  }
  return found;
}

/* The left edge of the ring's line right of x near the wordmark (the ring's outline, its vertices
   in that band; -1 for none). */
static double opening_edge(const np_face_draw *draw, size_t count, double x, const double *mark) {
  double h = mark[3] - mark[1], edge = -1;
  for (size_t i = 0; i < count; i++) {
    const np_face_draw *d = &draw[i];
    if (d->tag != NP_FACE_TAG_FRAME || d->kind != NP_FACE_PATH)
      continue;
    for (int v = 0; v < d->path_count; v++) {
      double vx = d->px + d->path[v].x * d->psx, vy = d->py + d->path[v].y * d->psy;
      if (d->path[v].type != NP_FACE_PATH_MOVE && vx > x - 0.5 && vy > mark[1] - h && vy < mark[3] + h && (edge < 0 || vx < edge))
        edge = vx;
    }
    break;
  }
  return edge;
}

/* The keys it unlabels (at most 32) in key[]; of them, those of A to E (11 to 15) in *letters. */
static size_t voyager_unlabels(const char *text, int *key, size_t *letters) {
  size_t n = 0;
  *letters = 0;
  for (const char *at = text; (at = strstr(at, "\nunlabel ")) && n < 32; at++) {
    if (!isdigit((unsigned char)at[9]))
      continue;                 /* "unlabel wordmark" */
    key[n] = atoi(at + 9);
    *letters += key[n] >= 11 && key[n] <= 15;
    n++;
  }
  return n;
}

/* The box of the key a face's legend text stands over (the nearest below it whose width takes in
   its x), as native/overlay.c reads it; NULL for none. */
static const np_face_box *legend_box(const np_face_layout *L, const np_face_draw *d, int *code) {
  const np_face_box *found = NULL;
  for (int i = 0; i < L->key_count; i++) {
    const np_face_box *b = &L->key[i];
    if (d->x >= b->x && d->x <= b->x + b->w && b->y > d->y && (!found || b->y < found->y)) {
      found = b;
      *code = L->key_code[i];
    }
  }
  return found;
}

static int voyager_tests(const char *kml, int nfaces, char **faces) {
  CHECK(ov_file_count >= 2, "the Aviation Pac and Finance Pac overlays");
  for (size_t i = 0; i < ov_file_count; i++) {
    const ov_file *b = &ov_files[i];
    char error[256];
    np_overlay *o = np_overlay_parse(b->text, strlen(b->text), error, sizeof error);
    CHECK(o && !strcmp(np_overlay_file_family(o), "voyager"), "%s: %s", b->id, o ? "a Voyager overlay" : error);
    if (!o) continue;
    for (int f = 0; f < nfaces; f++) {
      np_face *face = np_face_load(faces[f], error, sizeof error);
      CHECK(face != NULL, "%s: %s", faces[f], error);
      if (!face) continue;
      CHECK(np_overlay_fonts_cover(o, face, error, sizeof error), "%s on %s: %s", b->id, faces[f], error);
      np_face_layout L;
      if (np_face_resolve(face, np_face_design_width(face), np_face_design_height(face), &L)) {
        size_t legends = count_tag(&L, NP_FACE_TAG_LEGEND), keys = count_tag(&L, NP_FACE_TAG_KEY_LEGEND), dropped = 0;
        size_t fronts = count_tag(&L, NP_FACE_TAG_KEY_FRONT), fronts_dropped = 0;
        for (size_t k = 0; k < L.draw_count; k++)
          fronts_dropped += L.draw[k].tag == NP_FACE_TAG_KEY_FRONT && voyager_fronts(b->text, L.draw[k].key);
        CHECK(fronts > 0 && count_tag(&L, NP_FACE_TAG_WORDMARK) > 0, "%s tags its key fronts and its wordmark", faces[f]);
        double mark[4] = {0, 0, 0, 0}, front_y[256][2];   /* the wordmark's ink; each key's front legend's height, */
        CHECK(tag_box(face, &L, NP_FACE_TAG_WORDMARK, mark), "%s: the wordmark has ink", faces[f]);   /* up and pressed */
        for (int k = 0; k < 256; k++)
          front_y[k][0] = front_y[k][1] = -1;
        for (size_t k = 0; k < L.draw_count; k++) {
          const np_face_draw *d = &L.draw[k];
          int state = d->when_key && d->key_state ? 1 : 0;
          if (d->tag == NP_FACE_TAG_KEY_FRONT && d->key > 0 && d->key < 256 && front_y[d->key][state] < 0)
            front_y[d->key][state] = d->y;
        }
        for (size_t k = 0; k < L.draw_count; k++)
          dropped += L.draw[k].tag == NP_FACE_TAG_KEY_LEGEND && voyager_relabels(b->text, L.draw[k].key);
        CHECK(legends > 0 && keys > 0, "%s tags its legends and key legends", faces[f]);
        int unlabelled[32];
        size_t letters, unlabels = voyager_unlabels(b->text, unlabelled, &letters), named = 0;
        double was[32];       /* the height of the face's legend over each unlabelled key */
        for (size_t u = 0; u < unlabels; u++) {
          was[u] = -1;
          for (size_t k = 0; k < L.draw_count; k++) {
            int code = 0;
            if (L.draw[k].tag == NP_FACE_TAG_LEGEND && L.draw[k].kind == NP_FACE_TEXT &&
                legend_box(&L, &L.draw[k], &code) && code == unlabelled[u])
              was[u] = L.draw[k].y;
          }
        }
        size_t before_count = L.draw_count;
        np_face_draw *before_draw = malloc(before_count * sizeof *before_draw);
        CHECK(before_draw != NULL, "memory");
        if (!before_draw) { np_face_layout_free(&L); np_face_free(face); continue; }
        memcpy(before_draw, L.draw, before_count * sizeof *before_draw);
        CHECK(np_overlay_apply(o, face, &L), "%s on %s applies", b->id, faces[f]);
        CHECK(letters == 5 && count_tag(&L, NP_FACE_TAG_LEGEND) == legends - unlabels,
              "%s on %s: the face's legends stay but for A to E and those it unlabels", b->id, faces[f]);
        for (size_t u = 0; u < unlabels; u++) {
          bool there = false;
          for (size_t k = 0; k < L.draw_count; k++) {
            int code = 0;
            const np_face_draw *d = &L.draw[k];
            there |= d->kind == NP_FACE_TEXT && d->tag == NP_FACE_TAG_NONE && d->y == was[u] &&
                     legend_box(&L, d, &code) && code == unlabelled[u];
          }
          named += there;
        }
        CHECK(named == unlabels, "%s on %s: the programs' names stand where the face's legends did (%zu of %zu)",
              b->id, faces[f], named, unlabels);
        CHECK(count_tag(&L, NP_FACE_TAG_KEY_LEGEND) == keys - dropped, "%s: the relabelled keys' printing is gone", b->id);
        CHECK(count_tag(&L, NP_FACE_TAG_KEY_FRONT) == fronts - fronts_dropped, "%s: the key fronts it relabels are gone", b->id);
        bool unmark = strstr(b->text, "\nunlabel wordmark\n") != NULL || strstr(b->text, "\nring ") != NULL;
        long seg = -1;            /* the ring's stretch after the wordmark, and its gap from it */
        for (size_t k = 0; k < before_count; k++)
          if (before_draw[k].tag == NP_FACE_TAG_FRAME && before_draw[k].kind == NP_FACE_RECT && before_draw[k].x >= mark[2] - 1 &&
              before_draw[k].w > before_draw[k].h && before_draw[k].y < mark[3] && before_draw[k].y + before_draw[k].h > mark[1] &&
              (seg < 0 || before_draw[k].x < before_draw[seg].x))
            seg = (long)k;
        CHECK((count_tag(&L, NP_FACE_TAG_WORDMARK) == 0) == unmark, "%s on %s: the wordmark goes only with unlabel wordmark",
              b->id, faces[f]);
        /* Without a key layer (the Finance Pac's), a text of the overlay stands on a key only in place
           of that key's front legend: at its height, its ink inside the key. */
        size_t on_fronts = 0, named_mark = 0;
        for (size_t k = 0; !strstr(b->text, "\nlayer keys") && k < L.draw_count; k++) {
          const np_face_draw *d = &L.draw[k];
          char quoted[80];      /* one of the overlay's own texts (a face prints its blue legends untagged) */
          if (d->kind != NP_FACE_TEXT || d->tag != NP_FACE_TAG_NONE ||
              snprintf(quoted, sizeof quoted, "\"%s\"\n", d->text) >= (int)sizeof quoted || !strstr(b->text, quoted))
            continue;
          double ink[4];
          const np_face_draw *items[1] = {d};
          CHECK(np_face_text_inks(face, items, 1, ink), "%s on %s: \"%s\" measures", b->id, faces[f], d->text);
          char named[100];
          snprintf(named, sizeof named, "\ntext wordmark 0 0.5 ");
          if (unmark && strstr(b->text, named) && strstr(strstr(b->text, named), quoted) == strchr(strstr(b->text, named), '"')) {
            /* the overlay's name, in the wordmark's place: from its left, across its middle */
            named_mark++;
            CHECK(fabs(ink[0] - mark[0]) < 2 && ink[1] < (mark[1] + mark[3]) / 2 && ink[3] > (mark[1] + mark[3]) / 2,
                  "%s on %s: \"%s\" stands where the wordmark was", b->id, faces[f], d->text);
            continue;
          }
          for (int u = 0; u < L.key_count; u++) {
            const np_face_box *box = &L.key[u];
            int code = L.key_code[u];
            if (!(d->x > box->x && d->x < box->x + box->w && d->y > box->y && d->y < box->y + box->h))
              continue;
            int state = d->when_key && d->key_state ? 1 : 0;
            bool front = voyager_fronts(b->text, code) && code < 256 && front_y[code][state] >= 0;
            CHECK(front, "%s on %s: \"%s\" stands on key %d, whose front it does not relabel", b->id, faces[f], d->text, code);
            if (!front)
              continue;
            on_fronts++;
            /* a line of a two-line front ("front-N", "front+N") stands N ems of its text off that height */
            const char *line = strstr(b->text, quoted);
            while (line > b->text && line[-1] != '\n') line--;
            const char *at = strstr(line, " front");
            double off = 0, size = 0;
            CHECK(at && (at[6] == ' ' ? sscanf(at + 6, "%lf", &size) == 1 : sscanf(at + 6, "%lf %lf", &off, &size) == 2),
                  "%s: \"%s\" reads", b->id, d->text);
            CHECK(fabs(d->y - (front_y[code][state] + off * size * L.overlay_scale)) < 1e-6,
                  "%s on %s: \"%s\" stands at key %d's front legend's height", b->id, faces[f], d->text, code);
            CHECK(ink[0] >= box->x && ink[2] <= box->x + box->w, "%s on %s: \"%s\" fits across key %d (%.1f to %.1f in %d to %d)",
                  b->id, faces[f], d->text, code, ink[0], ink[2], box->x, box->x + box->w);
          }
        }
        size_t front_keys = 0, front_texts = 0;
        for (const char *at = b->text; (at = strstr(at, "\nrelabel ")); at++)
          front_keys += strstr(at + 1, "\n") - at > 0 && !strncmp(strchr(at + 9, ' ') ? strchr(at + 9, ' ') : "", " front\n", 7);
        for (const char *at = b->text; (at = strstr(at, "\ntext ")); at++) {
          const char *end = strchr(at + 1, '\n'), *front = strstr(at, " front");
          front_texts += front && (!end || front < end);
        }
        CHECK(front_texts >= front_keys && (on_fronts == 2 * front_texts || on_fronts == front_texts),
              "%s on %s: a name on each relabelled front (%zu texts for %zu keys)", b->id, faces[f], on_fronts, front_keys);
        const char *ring = strstr(b->text, "\nring wordmark \"");
        if (ring) {
          /* The pac's name in the wordmark's lettering (its letters as texts, or as one outline
             with the wordmark's paint), from where it started, the line after it (a rectangle of the ring,
             or the edge of the ring's opening) as far from it as from the wordmark */
          const np_face_draw *style = NULL;
          for (size_t k = 0; k < before_count && !style; k++)
            if (before_draw[k].tag == NP_FACE_TAG_WORDMARK && (before_draw[k].kind == NP_FACE_TEXT || before_draw[k].kind == NP_FACE_PATH))
              style = &before_draw[k];
          size_t glyphs = 0, want = 0;
          double left = 1e9, right = -1e9, top = 1e9, bottom = -1e9;
          for (const char *c = ring + 16; *c && *c != '"'; c++)
            want += *c != ' ';
          for (size_t k = 0; style && k < L.draw_count; k++) {
            const np_face_draw *d = &L.draw[k];
            double ink[4];
            const np_face_draw *items[1] = {d};
            if (d->kind != style->kind || d->tag != NP_FACE_TAG_NONE || d->fill != style->fill)
              continue;
            if (d->kind == NP_FACE_TEXT) {
              if (d->y != style->y || d->bold != style->bold || !np_face_text_inks(face, items, 1, ink))
                continue;
              glyphs++;
            } else {
              if (d->path == style->path)
                continue;
              ink[0] = ink[1] = 1e9; ink[2] = ink[3] = -1e9;
              for (int v = 0; v < d->path_count; v++) {
                double x = d->px + d->path[v].x * d->psx, y = d->py + d->path[v].y * d->psy;
                ink[0] = fmin(ink[0], x); ink[1] = fmin(ink[1], y); ink[2] = fmax(ink[2], x); ink[3] = fmax(ink[3], y);
              }
              glyphs = want;               /* one outline */
            }
            left = fmin(left, ink[0]); top = fmin(top, ink[1]);
            right = fmax(right, ink[2]); bottom = fmax(bottom, ink[3]);
          }
          CHECK(style && glyphs == want && fabs(left - mark[0]) < 0.5 && top < (mark[1] + mark[3]) / 2 && bottom > (mark[1] + mark[3]) / 2,
                "%s on %s: its name in the wordmark's lettering and place (%zu of %zu)", b->id, faces[f], glyphs, want);
          double was = -1, now = -1;
          if (seg >= 0) {
            was = before_draw[seg].x;
            for (size_t k = 0; k < L.draw_count; k++)
              if (L.draw[k].tag == NP_FACE_TAG_FRAME && L.draw[k].kind == NP_FACE_RECT && L.draw[k].y == before_draw[seg].y &&
                  fabs(L.draw[k].x + L.draw[k].w - (before_draw[seg].x + before_draw[seg].w)) < 1e-6)
                now = L.draw[k].x;
          } else {
            was = opening_edge(before_draw, before_count, mark[2], mark);
            now = opening_edge(L.draw, L.draw_count, right, mark);
          }
          CHECK(was > 0 && now > 0 && fabs(now - right - (was - mark[2])) < 0.5,
                "%s on %s: the line runs up to its name as to the wordmark (%.1f after %.1f; %.1f after %.1f)",
                b->id, faces[f], now, right, was, mark[2]);
        } else
          CHECK(named_mark == (unmark ? 1 : 0), "%s on %s: its name in the wordmark's place", b->id, faces[f]);
        free(before_draw);
        if (!dropped) {             /* no key layer */
          np_face_layout_free(&L);
          np_face_free(face);
          continue;
        }
        /* The key layer comes last: each of its legends is inside a key. */
        size_t last = L.draw_count;
        while (last > 0 && L.draw[last - 1].kind == NP_FACE_TEXT && L.draw[last - 1].tag == NP_FACE_TAG_NONE) {
          const np_face_draw *d = &L.draw[--last];
          bool inside = false;
          for (int k = 0; k < L.key_count; k++) {
            const np_face_box *box = &L.key[k];
            inside |= d->x > box->x && d->x < box->x + box->w && d->y > box->y && d->y < box->y + box->h;
          }
          CHECK(inside, "%s on %s: \"%s\" is on a key", b->id, faces[f], d->text);
        }
        CHECK(last < L.draw_count, "%s on %s: the key layer is drawn last", b->id, faces[f]);
        np_face_layout_free(&L);
      } else CHECK(0, "resolve %s", faces[f]);
      np_face_free(face);
    }
    np_overlay_free(o);
  }
  np_app *a = np_open(kml);
  CHECK(a != NULL, "open %s", kml);
  if (!a) return failures;
  char error[256];
  CHECK(np_set_render_size(a, 1289, 797), "size");
  CHECK(np_overlay_available(a) && !strcmp(np_overlay_family(a), "voyager"), "a 15C offers the Voyagers' overlays");
  size_t listed = 0;
  int first = -1;
  for (size_t i = 0; i < np_overlay_count(); i++)
    if (np_overlay_entry_fits(a, i)) {
      listed++;
      CHECK(!strcmp(np_overlay_entry_at(i)->family, "voyager"), "a 15C lists Voyager overlays only");
      if (first < 0) first = (int)i;
    }
  CHECK(listed == ov_file_count && first >= 0, "a 15C lists the family's overlays (%zu)", listed);
  const char *mine = "overlay 1\nname \"Mine\"\nfamily 41\ntext 11 0.5 -0.3 8 #ffffff center \"HELLO\"\n";
  CHECK(!np_overlay_choose_text(a, mine, strlen(mine), error, sizeof error) && strstr(error, "HP-41"),
        "an HP-41 overlay is refused on a 15C: %s", error);
  size_t n = (size_t)a->width * a->height;
  uint32_t *plain = copy_pixels(a);
  CHECK(first >= 0 && np_overlay_choose(a, first, error, sizeof error), "choose %s: %s",
        first >= 0 ? np_overlay_entry_at((size_t)first)->id : "?", error);
  const char *text = first >= 0 ? ov_files[0].text : "";
  int relabelled = 0, kept = 0;
  for (int b = 0; b < KML_MAX_BUTTON && a->face; b++) {
    const kml_button_t *k = a->kml->button[b];
    if (!k || k->user_keycode < 10 || k->user_keycode == 36) continue;
    /* The key top's middle, above the slanted front with the g legend. */
    int x = k->offset.x + k->size.width / 2, y = k->offset.y + k->size.height * 3 / 10, diff = 0;
    for (int dy = -3; dy <= 3; dy++)
      for (int dx = -6; dx <= 6; dx++)
        diff += a->base[(size_t)(y + dy) * a->width + x + dx] != plain[(size_t)(y + dy) * a->width + x + dx];
    if (voyager_relabels(text, k->user_keycode)) {
      relabelled++;
      CHECK(diff > 0, "key %d is relabelled", k->user_keycode);
    } else {
      kept++;
      CHECK(diff == 0, "key %d's top is as it was (%d pixels changed)", k->user_keycode, diff);
    }
  }
  CHECK(kept > 0, "relabelled %d keys, kept %d", relabelled, kept);
  size_t changed = 0;
  for (size_t i = 0; i < n; i++) changed += a->base[i] != plain[i];
  CHECK(changed > n / 100, "the overlay changes the faceplate (%zu of %zu pixels)", changed, n);
  CHECK(np_overlay_choose(a, -1, error, sizeof error) && !memcmp(a->base, plain, n * 4), "Default restores the face");
  free(plain);
  np_close(a);
  return failures;
}

int main(int argc, char **argv) {
  if (argc >= 2 && (!strcmp(argv[1], "builtins") || !strcmp(argv[1], "app") || !strcmp(argv[1], "fit") ||
                    !strcmp(argv[1], "frames") ||
                    !strcmp(argv[1], "board")))
    load_library("41");
  if (argc >= 2 && !strcmp(argv[1], "voyager"))
    load_library("voyager");
  if (argc == 2 && !strcmp(argv[1], "parse")) parse_tests();
  else if (argc == 4 && !strcmp(argv[1], "library")) library_tests(argv[2], argv[3]);
  else if (argc == 3 && !strcmp(argv[1], "scale")) scale_tests(argv[2]);
  else if (argc >= 3 && !strcmp(argv[1], "builtins")) builtin_tests(argc - 2, argv + 2);
  else if (argc == 5 && !strcmp(argv[1], "app")) app_tests(argv[2], argv[3], argv[4]);
  else if (argc == 4 && !strcmp(argv[1], "board")) board_tests(argv[2], argv[3]);
  else if (argc >= 3 && !strcmp(argv[1], "fit")) fit_tests(argc - 2, argv + 2);
  else if (argc >= 3 && !strcmp(argv[1], "frames")) frame_tests(argc - 2, argv + 2);
  else if (argc >= 4 && !strcmp(argv[1], "voyager")) voyager_tests(argv[2], argc - 3, argv + 3);
  else return 2;
  if (!failures) printf("PASS\n");
  return failures ? 1 : 0;
}
