/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "memory_edit.h"
#include <stdio.h>
#include <string.h>

static bool legacy_state(np_app *a) {
  const char *old_path = "classic-legacy-ram.nst";
  const char *saved_path = "classic-roundtrip-ram.nst";
  FILE *file = fopen(old_path, "w");
  if (!file) return false;
  bool written = fputs(
      "<state version=\"1.0\" ncd=\"55.ncd\">\n"
      "  <chip name=\"CTC/ARC\"/>\n"
      "  <memory as=\"ram\">\n"
      "    <loc addr=\"15\" data=\"70000000000000\"/>\n"
      "    <loc addr=\"a\" data=\"123456789abcde\"/>\n"
      "    <loc addr=\"63\" data=\"decafbad\"/>\n"
      "  </memory>\n"
      "</state>\n", file) >= 0;
  if (fclose(file) || !written) return false;
  bool loaded = np_state_restore(a, old_path);
  remove(old_path);
  uint64_t value;
  if (!loaded || !sim_read_ram(a->sim, 0x15, &value) ||
      value != UINT64_C(0x70000000000000) ||
      sim_read_ram(a->sim, 0x0a, &value) || sim_read_ram(a->sim, 0x63, &value) ||
      !np_state_save(a, saved_path))
    return false;
  file = fopen(saved_path, "r");
  if (!file) return false;
  char line[256];
  bool first_hole = false, last_hole = false;
  while (fgets(line, sizeof line, file)) {
    first_hole |= strstr(line, "<loc addr=\"a\" data=\"123456789abcde\"/>") != NULL;
    last_hole |= strstr(line, "<loc addr=\"63\" data=\"decafbad\"/>") != NULL;
  }
  fclose(file);
  remove(saved_path);
  printf("HP-55 legacy snapshot loaded and saved: both uninstalled values retained=%d\n",
         first_hole && last_hole);
  return first_hole && last_hole;
}

int main(int argc, char **argv) {
  if (argc != 2 && argc != 3) return 2;
  np_app *a = np_open(argv[1]);
  if (!a) return 2;
  if (argc == 3) {
    bool ok = !strcmp(argv[2], "legacy") && legacy_state(a);
    np_close(a);
    return !ok;
  }
  /* 55.ncd has three ten-word RAM chips, at 0x00, 0x10 and 0x20. */
  char memory[8192];
  np_memory_debug(a, memory, sizeof memory);
  unsigned count = 0, marked = 0;
  bool matches_map = sim_get_max_ram_addr(a->sim) == 100;
  for (unsigned address = 0; address < sim_get_max_ram_addr(a->sim); address++) {
    uint64_t value;
    bool readable = sim_read_ram(a->sim, address, &value);
    bool installed = address < 0x2a && (address & 0xf) < 10;
    matches_map &= readable == installed;
    count += readable;
    if (!installed) {
      char row[48];
      snprintf(row, sizeof row, "\n%03X  not installed\r\n", address);
      marked += strstr(memory, row) != NULL;
    }
  }
  bool exists = true;
  uint64_t value = 1;
  bool read_only = !sim_write_ram(a->sim, 0x0a, &value) &&
                   np_mem_register_exists(a, 0x0a, &exists) == NP_MEM_OK && !exists &&
                   np_mem_write_register(a, 0x0a, value) == NP_MEM_BAD_INDEX;
  printf("HP-55: 30 installed RAM words, %u readable. "
         "Memory view marks %u holes uninstalled, editing blocked=%d\n",
         count, marked, read_only);
  np_close(a);
  return matches_map && count == 30 && marked == 70 && read_only ? 0 : 1;
}
