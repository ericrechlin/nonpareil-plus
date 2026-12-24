/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Win32 Choose Calculator discovery over a prepared calculator tree: every
 * model once, plus each adaptive face staged beside a model
 * (<id>-adaptive/<id>.kml) as its own entry, first of its model, the default
 * (0.16), its stock skin after it. The entry's name is the
 * model's own name (144: the staged KML title is the model's descriptive
 * name from its stock skin, e.g. "01 Calculator Watch"; models.json carries it
 * for every model, the 95C included). No "Adaptive" in any name.
 * There are no portrait-first twins (0.16
 * a model's one adaptive skin turns by window shape. */
#include "win32_calculators.h"
#include <stdio.h>
#include <unistd.h>

/* A model attribute in the catalog used by Web and Android. */
static int catalog_value(const char *root, const char *id, const char *field,
                         char *out, size_t size) {
  char path[4096];
  snprintf(path, sizeof path, "%s/models.json", root);
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  static char text[1 << 20];
  size_t n = fread(text, 1, sizeof text - 1, f);
  fclose(f);
  text[n] = 0;
  char key[128];
  snprintf(key, sizeof key, "\"id\": \"%s\"", id);
  char *entry = strstr(text, key);
  if (!entry) return 0;
  snprintf(key, sizeof key, "\"%s\": \"", field);
  char *title = strstr(entry, key);
  char *next = strstr(entry + 1, "\"id\": \"");
  if (!title || (next && next < title)) return 0;
  title += strlen(key);
  char *end = strchr(title, '"');
  if (!end || (size_t)(end - title) >= size) return 0;
  memcpy(out, title, (size_t)(end - title));
  out[end - title] = 0;
  return 1;
}
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %d: ", __LINE__); \
  fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); return 1; } } while (0)
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  static np_known_calculators known;
  np_known_scan(argv[1], &known);
  CHECK(known.count > 30 && !known.overflow, "%u entries", known.count);
  int adaptive = 0;
  for (unsigned i = 0; i < known.count; i++) {
    const np_known_calculator *k = &known.item[i];
    /* Folder names below the root only: the checkout's own path may contain
     * "-portrait/" or "-adaptive/". */
    const char *below = k->path + strlen(argv[1]);
    CHECK(!strstr(below, "-portrait/") && !strstr(below, "-landscape/"),
          "orientation variants are not entries: %s", k->path);
    CHECK(!strstr(below, "-portrait-adaptive/"), "portrait twins are retired: %s", k->path);
    char dir[128], title[160], family[64], label[320], expected[320];
    snprintf(dir, sizeof dir, "/%s-adaptive/", k->id);
    if (!strstr(below, dir))
      continue;
    adaptive++;
    CHECK(catalog_value(argv[1], k->id, "title", title, sizeof title), "%s: no title in models.json", k->id);
    CHECK(!strcmp(k->title, title), "title \"%s\", want \"%s\"", k->title, title);
    CHECK(strcmp(k->title, k->id) != 0, "%s: the title is the bare model id", k->id);
    CHECK(!strstr(k->title, "(experimental)"), "no experimental wording: %s", k->title);
    CHECK(i == 0 || strcmp(known.item[i - 1].id, k->id), "%s: adaptive entry not the first of its model", k->id);
    CHECK(np_known_find(&known, k->id) == k, "%s: the model's default face is not its adaptive face", k->id);
    CHECK(catalog_value(argv[1], k->id, "platform", family, sizeof family),
          "%s: no platform in models.json", k->id);
    family[0] = (char)toupper((unsigned char)family[0]);
    snprintf(expected, sizeof expected, "HP-%s (%s)", title, family);
    np_known_menu_label(k, label, sizeof label);
    CHECK(!strcmp(label, expected), "%s: Choose Calculator label \"%s\", want \"%s\"",
          k->id, label, expected);
    printf("  %s -> \"%s\"\n", k->id, label);
  }
  CHECK(adaptive >= 1, "no adaptive entries");
  /* A folder name keeps its exact meaning: "15c" is the stock skin, where
     there is one. */
  const np_known_calculator *f = np_known_folder(&known, "15c");
  CHECK(f && strstr(f->path, "/15c/15c.kml"), "np_known_folder(15c) %s", f ? f->path : "none");
  printf("PASS Choose Calculator: %u entries, %d adaptive faces each first of its model (the default), "
         "no portrait twins\n", known.count, adaptive);
  /* A model's other skins come versions newest first
     (the HP-35's View > Variant menu: Version 4, its default face, then 3, 2,
     1), then any other skin by name. */
  {
    const char *want[] = {"35-adaptive", "35", "35-v3", "35-v2", "35-v1", "35-later"};
    const char *want_label[] = {"Version 4", "", "Version 3", "Version 2", "Version 1", ""};
    unsigned n = 0;
    for (unsigned i = 0; i < known.count; i++) {
      if (strcmp(known.item[i].id, "35")) continue;
      const char *end = strrchr(known.item[i].path, '/'), *start = end;
      while (start > known.item[i].path && start[-1] != '/') start--;
      CHECK(n < sizeof want / sizeof want[0] && (size_t)(end - start) == strlen(want[n]) &&
            !strncmp(start, want[n], (size_t)(end - start)),
            "HP-35 entry %u is folder %.*s, want %s", n, (int)(end - start), start, n < 6 ? want[n] : "-");
      CHECK(!strcmp(known.item[i].label, want_label[n]), "HP-35 %s is labelled \"%s\", want \"%s\"",
            want[n], known.item[i].label, want_label[n]);
      n++;
    }
    CHECK(n == sizeof want / sizeof want[0], "%u HP-35 entries, want %zu", n, sizeof want / sizeof want[0]);
    np_known_calculator v10 = {.id = "35", .path = "x/35-v10/35.kml"}, v9 = {.id = "35", .path = "x/35-v9/35.kml"},
                    later = {.id = "35", .path = "x/35-later/35.kml"};
    CHECK(np_known_compare(&v10, &v9) < 0 && np_known_compare(&v9, &v10) > 0, "v10 does not come before v9");
    CHECK(np_known_compare(&v9, &later) < 0 && np_known_compare(&later, &v9) > 0, "a version does not come before another skin");
    printf("PASS HP-35 order: adaptive face (Version 4), stock skin, v3 (Version 3), v2, v1 (Version 1), "
           "then the later skin; v10 before v9\n");
  }

  const char *voyagers[] = {"10c", "11c", "12c", "15c", "16c"};
  for (size_t i = 0; i < sizeof voyagers / sizeof *voyagers; i++) {
    const char *model = voyagers[i];
    char folder[64];
    snprintf(folder, sizeof folder, "%s-dmstyle", model);
    const np_known_calculator *dm = np_known_folder(&known, folder);
    CHECK(dm && !strcmp(dm->id, model) && !strcmp(dm->label, "DM Style") &&
          np_known_kind_of(dm) == NP_KNOWN_SKIN, "%s missing from View > Variant", model);
    const np_known_calculator *standard = np_known_find(&known, model);
    CHECK(standard && np_known_kind_of(standard) == NP_KNOWN_ADAPTIVE, "%s default appearance", model);
  }
  puts("PASS DM Style is a Win32 appearance of each Voyager");

  /* A tree without the stock skins (only the adaptive folders, linked
     into a temporary root) lists every model that has an adaptive face, its
     adaptive face the model's entry and default, and nothing stock. */
  char tmp[] = "/tmp/np-known-adaptive-XXXXXX";
  CHECK(mkdtemp(tmp), "mkdtemp");
  int linked = 0;
  for (unsigned i = 0; i < known.count; i++) {
    np_known_kind kind = np_known_kind_of(&known.item[i]);
    if (kind != NP_KNOWN_ADAPTIVE) continue;
    char folder[4096], link[4096], target[4096];
    snprintf(folder, sizeof folder, "%s", known.item[i].path);
    *strrchr(folder, '/') = 0;
    snprintf(link, sizeof link, "%s/%s", tmp, strrchr(folder, '/') + 1);
    CHECK(realpath(folder, target) && !symlink(target, link), "symlink %s", link);   /* (a relative root too) */
    linked++;
  }
  static np_known_calculators bare;
  np_known_scan(tmp, &bare);
  int models = 0;
  for (unsigned i = 0; i < known.count; i++)
    if (np_known_kind_of(&known.item[i]) == NP_KNOWN_ADAPTIVE) {
      models++;
      const np_known_calculator *k = np_known_find(&bare, known.item[i].id);
      CHECK(k && np_known_kind_of(k) == NP_KNOWN_ADAPTIVE && !strcmp(k->title, known.item[i].title),
            "no stock: %s not listed by its adaptive face", known.item[i].id);
      CHECK(!np_known_folder(&bare, known.item[i].id), "no stock: %s has a stock folder", known.item[i].id);
    }
  for (unsigned i = 0; i < bare.count; i++)
    CHECK(np_known_kind_of(&bare.item[i]) == NP_KNOWN_ADAPTIVE, "no stock: %s is not adaptive", bare.item[i].path);
  CHECK((int)bare.count == linked, "no stock: %u entries for %d adaptive folders", bare.count, linked);
  /* Rotate: with only the 15C's one adaptive skin there is no other skin to
     rotate to; its face turns by window shape. */
  char pair[4096];
  const np_known_calculator *c15 = np_known_find(&bare, "15c");
  np_skin_info info; char error[256];
  CHECK(c15 && np_skin_preflight(c15->path, &info, error, sizeof error), "15c preflight");
  CHECK(!np_known_pair(tmp, "15c", info.orientation, pair, sizeof pair),
        "no stock: the 15C rotates to another skin (%s)", pair);
  for (unsigned i = 0; i < known.count; i++) {
    np_known_kind kind = np_known_kind_of(&known.item[i]);
    if (kind != NP_KNOWN_ADAPTIVE) continue;
    char folder[4096], link[4096];
    snprintf(folder, sizeof folder, "%s", known.item[i].path);
    *strrchr(folder, '/') = 0;
    snprintf(link, sizeof link, "%s/%s", tmp, strrchr(folder, '/') + 1);
    unlink(link);
  }
  rmdir(tmp);
  /* A pac's variants keep their manifest's order (the HP-01's four finishes), whatever their
     names: a pac listing zeta, alpha, mid lists them so. */
  char pacs[] = "/tmp/np-known-pacs-XXXXXX";
  CHECK(mkdtemp(pacs), "mkdtemp");
  char command[12288];
  snprintf(command, sizeof command,
           "set -e; d='%s/order/01-order'; mkdir -p \"$d\"; cp '%s'/01-adaptive/* \"$d\"/; rm -f \"$d\"/*.ncd; "
           "for v in zeta alpha mid; do cp \"$d\"/01.kml \"$d\"/01-$v.kml; done; "
           "printf '<faceplate-pac version=\"1\" id=\"order\" title=\"Order\"><face model=\"01\"><variant id=\"zeta\"/>"
           "<variant id=\"alpha\"/><variant id=\"mid\"/></face></faceplate-pac>' > '%s/order/manifest.xml'",
           pacs, argv[1], pacs);
  CHECK(system(command) == 0, "pac fixture");
  np_known_pacs(pacs, &known);
  const char *want[] = {"zeta", "alpha", "mid"};
  int seen = 0;
  for (unsigned i = 0; i < known.count; i++)
    if (!strcmp(known.item[i].pac, "order") && known.item[i].pac_variant[0]) {
      CHECK(seen < 3 && !strcmp(known.item[i].pac_variant, want[seen]), "pac variant %d is %s, expected %s", seen,
            known.item[i].pac_variant, seen < 3 ? want[seen] : "none");
      seen++;
    }
  CHECK(seen == 3, "%d pac variants listed", seen);
  printf("PASS a pac's variants keep their manifest's order\n");
  /* 0.94: the default faces' variants keep their own order (variants.txt beside the faces), not the
     folders' names: the HP-01's Gold, bronze keys; Silver, black keys; Silver, bronze keys. */
  {
    const char *finishes[] = {"01-gold", "01-silverblack", "01-silver"};
    int found = 0;
    for (unsigned i = 0; i < known.count; i++) {
      const np_known_calculator *k = &known.item[i];
      if (strcmp(k->id, "01") || k->pac[0] || np_known_kind_of(k) != NP_KNOWN_SKIN) continue;
      char folder[4096];
      snprintf(folder, sizeof folder, "%s", k->path);
      *strrchr(folder, '/') = 0;
      const char *name = strrchr(folder, '/') ? strrchr(folder, '/') + 1 : folder;
      CHECK(found < 3 && !strcmp(name, finishes[found]), "HP-01 variant %d is %s, expected %s", found, name,
            found < 3 ? finishes[found] : "none");
      found++;
    }
    CHECK(found == 3, "%d HP-01 variants listed", found);
    printf("PASS the default faces' variants keep their order (the HP-01's finishes)\n");
  }
  /* Two copies of one pac, as Explorer's Extract All leaves them ("x" and "x (2)"): the copy whose manifest
     is newest is listed, with its manifest's order, whichever is scanned first; the other copy's faces go. */
  for (int newest_first = 0; newest_first < 2; newest_first++) {
    np_known_calculators copies = known;
    for (unsigned i = 0, keep = 0, n = copies.count; i < n; i++, copies.count = keep)
      if (strcmp(copies.item[i].pac, "order")) copies.item[keep++] = copies.item[i];
    snprintf(command, sizeof command,
             "set -e; for c in old new; do mkdir -p '%s'/$c; cp -r '%s'/order '%s'/$c/; done; "
             "printf '<faceplate-pac version=\"1\" id=\"order\" title=\"Order\"><face model=\"01\"><variant id=\"alpha\"/>"
             "<variant id=\"mid\"/><variant id=\"zeta\"/></face></faceplate-pac>' > '%s/old/order/manifest.xml'; "
             "find '%s/old' -exec touch -d '2026-12-08 10:43' {} +; find '%s/new' -exec touch -d '2026-12-08 13:45' {} +",
             pacs, pacs, pacs, pacs, pacs, pacs);
    CHECK(system(command) == 0, "two pac copies");
    char first[4096], second[4096];
    snprintf(first, sizeof first, "%s/%s", pacs, newest_first ? "new" : "old");
    snprintf(second, sizeof second, "%s/%s", pacs, newest_first ? "old" : "new");
    np_known_pacs(first, &copies);
    np_known_pacs(second, &copies);
    seen = 0;
    int bases = 0;
    for (unsigned i = 0; i < copies.count; i++) {
      const np_known_calculator *k = &copies.item[i];
      if (strcmp(k->pac, "order")) continue;
      CHECK(strstr(k->path, "/new/order/"), "%s: listed from the older copy of the pac", k->path);
      if (!k->pac_variant[0]) { bases++; continue; }
      CHECK(seen < 3 && !strcmp(k->pac_variant, want[seen]), "%s first: variant %d is %s, expected %s",
            newest_first ? "newest" : "oldest", seen, k->pac_variant, seen < 3 ? want[seen] : "none");
      seen++;
    }
    CHECK(seen == 3 && bases == 1, "%d variants and %d faces of the pac listed", seen, bases);
  }
  /* Two releases whose manifests are as old (it did not change between them): the copy with the newer face
     file is listed, wherever it is found. */
  for (int newest_first = 0; newest_first < 2; newest_first++) {
    np_known_calculators copies = known;
    for (unsigned i = 0, keep = 0, n = copies.count; i < n; i++, copies.count = keep)
      if (strcmp(copies.item[i].pac, "order")) copies.item[keep++] = copies.item[i];
    snprintf(command, sizeof command,
             "set -e; cp '%s/new/order/manifest.xml' '%s/old/order/manifest.xml'; "
             "find '%s/old' '%s/new' -exec touch -d '2026-12-08 13:40' {} +; "
             "touch -d '2026-12-08 17:40' '%s/new/order/01-order/01-mid.kml'",
             pacs, pacs, pacs, pacs, pacs);
    CHECK(system(command) == 0, "two releases of a pac");
    char first[4096], second[4096];
    snprintf(first, sizeof first, "%s/%s", pacs, newest_first ? "new" : "old");
    snprintf(second, sizeof second, "%s/%s", pacs, newest_first ? "old" : "new");
    np_known_pacs(first, &copies);
    np_known_pacs(second, &copies);
    int listed = 0;
    for (unsigned i = 0; i < copies.count; i++)
      if (!strcmp(copies.item[i].pac, "order")) {
        CHECK(strstr(copies.item[i].path, "/new/order/"), "%s: listed from the older release", copies.item[i].path);
        listed++;
      }
    CHECK(listed == 4, "%d faces of the pac listed", listed);
  }
  printf("PASS of two copies of a pac, the one changed last is listed, in its manifest's order\n");
  snprintf(command, sizeof command, "rm -rf -- '%s'", pacs);
  CHECK(system(command) == 0, "remove the pac fixture");
  printf("PASS no stock skins: %u entries (%d models by their adaptive faces, each the default), nothing stock; "
         "the 15C has no other skin to rotate to\n", bare.count, models);
  return 0;
}
