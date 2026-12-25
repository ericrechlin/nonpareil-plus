/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-75C's plug-in ROM modules: hp75_ports.h. */
#include "hp75_ports.h"
#include "proc_capricorn.h"
#include <stdio.h>
#include <string.h>

const np_hp75_module np_hp75_modules[] = {
    {"MATH.BIN", "Math ROM"},
    {"IOROM.BIN", "I/O ROM"},
    {"VISICALC.BIN", "VisiCalc"},
    {"FORMAT75.BIN", "Text Formatter"},
    {"SURVEY.BIN", "Surveying"},
    {"PLOTTER.BIN", "Plotter"},
    {HP75_DIAGNOSTIC_ROM, "Diagnostic ROM"},
};
const unsigned np_hp75_module_count = sizeof np_hp75_modules / sizeof np_hp75_modules[0];

static const char *base_name(const char *path)
{
  const char *base = path;
  for (const char *c = path; *c; c++)
    if (*c == '/' || *c == '\\')
      base = c + 1;
  return base;
}

void np_hp75_port_label(np_app *a, int port, char *out, size_t size)
{
  const char *file = a && a->sim ? capricorn_port(a->sim, port) : "";
  if (port == NP_HP75_POD_PORT && np_hp75_pod(a)) {
    snprintf(out, size, "Expansion Pod");
    return;
  }
  if (!file[0]) {
    snprintf(out, size, "Empty");
    return;
  }
  for (unsigned i = 0; i < np_hp75_module_count; i++)
    if (!strcmp(file, np_hp75_modules[i].file)) {
      snprintf(out, size, "%s", np_hp75_modules[i].name);
      return;
    }
  snprintf(out, size, "%s", base_name(file));
}

bool np_hp75_module_available(np_app *a, unsigned i)
{
  if (!a || !a->sim || i >= np_hp75_module_count)
    return false;
  char path[4400];
  snprintf(path, sizeof path, "%s/%s", capricorn_rom_dir(a->sim), np_hp75_modules[i].file);
  FILE *f = fopen(path, "rb");
  if (f)
    fclose(f);
  return f != NULL;
}

/* 100,000 cycles a simulated second (ncd/75c). */
#define CYCLES_PER_SECOND 100000u

/* Runs the HP-75 until it waits for a key with none queued, or for at most
   tenths/10 seconds. A power-on takes about a second: the ROM checks memory. */
static bool settle(np_app *a, unsigned tenths)
{
  hp75_t *m = capricorn_machine(a->sim);
  for (unsigned t = 0; t < tenths; t++) {
    if (m->light_sleep && !hp75_key_pending(m))
      return true;
    sim_advance(a->sim, CYCLES_PER_SECOND / 10);
  }
  return m->light_sleep && !hp75_key_pending(m);
}

static bool power_off(np_app *a, char *why, size_t size)
{
  if (capricorn_machine(a->sim)->fdiag) {
    snprintf(why, size, "Remove the Diagnostic ROM before changing other modules.");
    return false;
  }
  if (capricorn_is_off(a->sim))
    return true;
  np_release(a);
  settle(a, 30);
  capricorn_type(a->sim, 0xa0); /* OFF: SHIFT ATTN */
  for (unsigned t = 0; t < 30 && !capricorn_is_off(a->sim); t++)
    sim_advance(a->sim, CYCLES_PER_SECOND / 10);
  if (!capricorn_is_off(a->sim)) {
    snprintf(why, size, "The HP-75 did not turn off. Stop what it is doing (ATTN) and try again.");
    return false;
  }
  return true;
}

bool np_hp75_ram_module(np_app *a)
{
  return np_is_hp75(a) && capricorn_ram_module(a->sim);
}

bool np_hp75_ram_change(np_app *a, bool in, char *why, size_t size)
{
  if (!np_is_hp75(a)) {
    snprintf(why, size, "This calculator has no HP-75 memory slot.");
    return false;
  }
  if (!power_off(a, why, size))
    return false;
  bool ok = capricorn_ram_module_set(a->sim, in, why, size);
  if (ok) np_set_changed(a, true);
  capricorn_power_on(a->sim);
  settle(a, 50);
  a->dirty = true;
  return ok;
}

int np_hp75_pod(np_app *a)
{
  return np_is_hp75(a) ? capricorn_pod(a->sim) : 0;
}

bool np_hp75_pod_available(np_app *a)
{
  if (!np_is_hp75(a))
    return false;
  char path[4400];
  snprintf(path, sizeof path, "%s/%s", capricorn_rom_dir(a->sim), CAPRICORN_POD_ROM);
  FILE *f = fopen(path, "rb");
  if (f)
    fclose(f);
  return f != NULL;
}

bool np_hp75_pod_change(np_app *a, int kb, char *why, size_t size)
{
  if (!np_is_hp75(a)) {
    snprintf(why, size, "This calculator takes no HP-75 Expansion Pod.");
    return false;
  }
  if (!power_off(a, why, size))
    return false;
  bool ok = capricorn_pod_set(a->sim, kb, why, size);
  if (ok) np_set_changed(a, true);
  capricorn_power_on(a->sim);
  settle(a, 50);
  a->dirty = true;
  return ok;
}

bool np_hp75_port_change(np_app *a, int port, const char *file, char *why, size_t size)
{
  if (!np_is_hp75(a)) {
    snprintf(why, size, "This calculator has no HP-75 ports.");
    return false;
  }
  if (!hp75_is_diagnostic_rom(capricorn_port(a->sim, port)) && !power_off(a, why, size))
    return false;
  bool ok = capricorn_port_set(a->sim, port, file, why, size);
  if (ok) np_set_changed(a, true);
  capricorn_power_on(a->sim);
  settle(a, 50);
  a->dirty = true;
  return ok;
}
