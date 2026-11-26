/* SPDX-License-Identifier: GPL-3.0-only
 * DM41 text interchange, following V41 R9O's documented export layout:
 * header, four packed 56-bit RAM registers per row, and named CPU values.
 */
#include "app.h"
#include "hp41_dump.h"
#include "platform.h"
#include "atomic_file.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
static const unsigned xmem_base[] = {0x040, 0x201, 0x301};
static const unsigned xmem_size[] = {0x080, 0x0ef, 0x0ef};

static bool hp41(sim_t *sim) {
  return sim && calcdef_get_platform(sim_get_calcdef(sim)) == PLATFORM_COCONUT &&
         sim_get_max_ram_addr(sim) >= 1024 && sim_get_next_chip(sim, NULL) &&
         sim_get_chip_info(sim, sim_get_next_chip(sim, NULL))->type == CHIP_NUT_CPU;
}
/* A module can occupy an upper block before a state restores the loose
   extended memory below it. Track complete blocks independently. */
static int xmem_blocks(sim_t *sim) {
  if (!hp41(sim))
    return -1;
  int blocks = 0;
  for (unsigned block = 0; block < 3; block++) {
    unsigned present = 0;
    for (unsigned i = 0; i < xmem_size[block]; i++) {
      uint64_t unused;
      present += sim_read_ram(sim, xmem_base[block] + i, &unused);
    }
    if (present && present != xmem_size[block])
      return -1;
    if (present)
      blocks |= 1 << block;
  }
  return blocks;
}
int np_hp41_xmem_count(sim_t *sim) {
  int blocks = xmem_blocks(sim);
  for (int count = 0; count <= 3; count++)
    if (blocks == (1 << count) - 1)
      return count;
  return -1;
}
bool np_hp41_restore_xmem(sim_t *sim, unsigned count) {
  int blocks = xmem_blocks(sim);
  if (blocks < 0 || count > 3 || blocks >> count)
    return false;
  for (unsigned block = 0; block < count; block++)
    if (!(blocks & (1 << block)) &&
        !sim_create_ram(sim, xmem_base[block], xmem_size[block]))
      return false;
  return true;
}

bool np_hp41_ensure_xmem(sim_t *sim, unsigned count) {
  int installed = np_hp41_xmem_count(sim);
  if (installed < 0 || count > 3)
    return false;
  if (count <= (unsigned)installed)
    return true;
  return np_hp41_restore_xmem(sim, count);
}

static const char *names[] = {"a", "b", "c", "m", "n", "g", "s"};
static int cpu_register(np_app *a, const char *name) {
  chip_t *c = sim_get_next_chip(a->sim, NULL);
  for (int r = 0; r < sim_get_reg_count(a->sim, c); r++)
    if (!strcmp(name, sim_get_register_info(a->sim, c, r)->name))
      return r;
  return -1;
}
static bool number(const char *s, unsigned digits, unsigned radix,
                   uint64_t *out) {
  if (strlen(s) != digits)
    return false;
  uint64_t value = 0;
  for (; *s; s++) {
    unsigned c = (unsigned char)*s;
    unsigned n = c >= '0' && c <= '9'   ? c - '0'
                 : c >= 'a' && c <= 'f' ? c - 'a' + 10
                 : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                        : 99;
    if (n >= radix)
      return false;
    value = value * radix + n;
  }
  *out = value;
  return true;
}
bool np_hp41_export_dump(np_app *a, const char *path) {
  if (!a || !path || !hp41(a->sim))
    return false;
  atomic_file file;
  if (!np_atomic_begin(&file, path))
    return false;
  FILE *f = file.stream;
  fputs("DM41\n", f);
  for (unsigned address = 0; address < 1024; address += 4) {
    uint64_t values[4] = {0};
    bool used = false;
    for (unsigned i = 0; i < 4; i++) {
      sim_read_ram(a->sim, address + i, &values[i]);
      used |= values[i] != 0;
    }
    if (used)
      fprintf(f, "%03x  %014llx  %014llx  %014llx  %014llx\n", address,
              (unsigned long long)values[0], (unsigned long long)values[1],
              (unsigned long long)values[2], (unsigned long long)values[3]);
  }
  for (unsigned n = 0; n < 7; n++) {
    uint64_t value = 0;
    int reg = cpu_register(a, names[n]);
    if (reg < 0 || !sim_read_register(a->sim, sim_get_next_chip(a->sim, NULL),
                                      reg, 0, &value)) {
      return np_atomic_finish(&file, path, false);
    }
    fprintf(f, "%c: ", toupper(names[n][0]));
    if (n == 6) {
      for (int bit = 13; bit >= 0; bit--)
        fputc('0' + ((value >> bit) & 1), f);
      fputc('\n', f);
    } else
      fprintf(f, n == 5 ? "%02llx\n" : "%014llx\n", (unsigned long long)value);
  }
  return np_atomic_finish(&file, path, true);
}
bool np_hp41_import_dump(np_app *a, const char *path) {
  if (!a || !path || !hp41(a->sim))
    return false;
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  if (fseek(f, 0, SEEK_END)) {
    fclose(f);
    return false;
  }
  long size = ftell(f);
  rewind(f);
  if (size <= 0 || size > 131072) {
    fclose(f);
    return false;
  }
  char *text = malloc((size_t)size + 1);
  if (!text) {
    fclose(f);
    return false;
  }
  bool ok = fread(text, 1, size, f) == (size_t)size && !ferror(f);
  if (fclose(f))
    ok = false;
  /* Reject embedded NUL rather than silently accepting a valid prefix. */
  ok = ok && !memchr(text, 0, (size_t)size);
  text[size] = 0;
  uint64_t ram[1024] = {0}, cpu[7] = {0};
  bool seen[1024] = {0}, cpu_seen[7] = {0};
  char *token = strtok(text, " \r\n\t");
  if (!ok || !token || strcmp(token, "DM41")) {
    free(text);
    return false;
  }
  while (ok && (token = strtok(NULL, " \r\n\t"))) {
    if (strlen(token) == 2 && token[1] == ':') {
      int n = -1;
      for (unsigned i = 0; i < 7; i++)
        if (tolower((unsigned char)token[0]) == names[i][0])
          n = (int)i;
      token = strtok(NULL, " \r\n\t");
      if (n < 0 || !token || cpu_seen[n] ||
          !number(token, n == 5 ? 2 : 14, n == 6 ? 2 : 16, &cpu[n])) {
        ok = false;
        break;
      }
      cpu_seen[n] = true;
    } else {
      uint64_t address;
      size_t len = strlen(token);
      if (!len || len > 3 || !number(token, (unsigned)len, 16, &address) ||
          address > 1020) {
        ok = false;
        break;
      }
      for (unsigned i = 0; i < 4; i++) {
        token = strtok(NULL, " \r\n\t");
        if (!token || seen[address + i] ||
            !number(token, 14, 16, &ram[address + i])) {
          ok = false;
          break;
        }
        seen[address + i] = true;
      }
    }
  }
  free(text);
  int installed = np_hp41_xmem_count(a->sim);
  if (installed < 0)
    return false;
  unsigned needed = (unsigned)installed;
  for (unsigned block = 0; block < 3; block++)
    for (unsigned i = 0; i < xmem_size[block]; i++)
      if (seen[xmem_base[block] + i] && needed < block + 1)
        needed = block + 1;
  chip_t *chip = sim_get_next_chip(a->sim, NULL);
  int regs[7], pc_reg = cpu_register(a, "pc"), awake_reg = cpu_register(a, "awake");
  ok = ok && pc_reg >= 0 && awake_reg >= 0;
  for (unsigned n = 0; n < 7; n++) {
    regs[n] = cpu_register(a, names[n]);
    const reg_info_t *info = regs[n] >= 0 ? sim_get_register_info(a->sim, chip, regs[n]) : NULL;
    ok = ok && cpu_seen[n] && info && info->array_element_count == 1 &&
         (info->element_bits >= 64 || !(cpu[n] >> info->element_bits)) &&
         np_register_value_valid(a->sim, chip, names[n], cpu[n]);
  }
  for (unsigned i = 0; i < 1024; i++) {
    uint64_t unused;
    if (!ram[i] || sim_read_ram(a->sim, i, &unused))
      continue;
    bool covered = false;
    for (unsigned block = 0; block < needed; block++)
      covered |= i >= xmem_base[block] && i < xmem_base[block] + xmem_size[block];
    ok = ok && covered;
  }
  if (!ok)
    return false;
  /* All input/configuration validation precedes mutation. For this verified
     Nut architecture RAM creation and writes below cannot allocate or fail. */
  if (!np_hp41_ensure_xmem(a->sim, needed))
    return false;
  /* DM41 has no PC or peripheral snapshot: use its power-on entry point. */
  np_release(a);
  bool running = sim_running(a->sim);
  sim_stop(a->sim);
  sim_reset(a->sim);
  for (unsigned i = 0; i < 1024; i++) {
    uint64_t unused;
    if (sim_read_ram(a->sim, i, &unused))
      sim_write_ram(a->sim, i, &ram[i]);
  }
  for (unsigned n = 0; n < 7; n++)
    sim_write_register(a->sim, chip, regs[n], 0, &cpu[n]);
  uint64_t pc = 0, awake = 0;
  sim_write_register(a->sim, chip, pc_reg, 0, &pc);
  sim_write_register(a->sim, chip, awake_reg, 0, &awake);
  if (running)
    sim_start(a->sim);
  a->dirty = true;
  return true;
}
