/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "arch.h"
#include "platform.h"
#include "proc_int.h"
#include "elapsed_time_us.h"
#include <stdlib.h>
#include <string.h>

sim_debug_record *sim_record_current(sim_t *sim) { return sim->record; }

sim_debug_record *sim_record_open(sim_t *sim) {
  if (!sim->record) {
    sim_breakpoints_enabled(sim);
    sim->record = calloc(1, sizeof *sim->record);
  }
  return sim->record;
}

void sim_program_time_start(sim_t *sim) {
  sim_debug_record *r = sim->record;
  if (r && !r->program_timing) {
    r->program_us = get_elapsed_time_us();
    r->program_cycles = sim->cycle_count;
    r->program_timing = true;
  }
}

void sim_program_time_read(sim_t *sim, uint64_t *us, uint64_t *cycles) {
  sim_debug_record *r = sim->record;
  *us = r->program_timing ? get_elapsed_time_us() - r->program_us : r->program_us;
  *cycles = r->program_timing ? sim->cycle_count - r->program_cycles : r->program_cycles;
}

void sim_program_time_stop(sim_t *sim) {
  sim_debug_record *r = sim->record;
  if (r && r->program_timing) {
    sim_program_time_read(sim, &r->program_us, &r->program_cycles);
    r->program_timing = false;
  }
}

void sim_record_close(sim_t *sim) {
  if (!sim->record) return;
  free(sim->record->profile);
  free(sim->record);
  sim->record = NULL;
}

bool sim_profile_start(sim_t *sim) {
  sim_debug_record *r = sim_record_open(sim);
  if (!r) return false;
  if (!r->profile) r->profile = calloc(SIM_PROFILE_SLOTS, sizeof *r->profile);
  if (!r->profile) return false;
  memset(r->profile, 0, SIM_PROFILE_SLOTS * sizeof *r->profile);
  memset(r->modules, 0, sizeof r->modules);
  r->sleep_ticks = 0;
  r->profile_count = 0;
  r->profiling = true;
  r->profile_stop = NULL;
  r->profile_pending = false;
  return true;
}

static void append(sim_debug_record *r, sim_history_entry entry) {
  r->history[r->next] = entry;
  r->next = (r->next + 1) % SIM_HISTORY_SIZE;
  if (r->count < SIM_HISTORY_SIZE) r->count++;
}

static void transfer(sim_debug_record *r, sim_history_entry entry) {
  r->transfers[r->transfer_next] = entry;
  r->transfer_next = (r->transfer_next + 1) % SIM_HISTORY_SIZE;
  if (r->transfer_count < SIM_HISTORY_SIZE) r->transfer_count++;
}

static void stop(sim_t *sim, const char *reason) {
  sim_debug_record *r = sim->record;
  r->stepping_return = false;
  r->stop_reason = reason;
  sim_cancel_run_to(sim);
  sim->debug_stops++;
  sim_program_time_stop(sim);
  sim->run_flag = false;
}

void sim_debug_stop(sim_t *sim, const char *reason) {
  if (sim_record_open(sim))
    stop(sim, reason);
  else
    sim->run_flag = false;
}

void sim_debug_event(sim_t *sim, unsigned event) {
  sim_debug_record *r = sim->record;
  if (r && (r->event_mask & event) && sim->breakpoints_enabled && sim->run_flag) {
    r->event_hits |= event;
    r->stop_reason = "Device breakpoint";
    if (!sim->in_debug_cycle && sim->proc->debug_boundary(sim)) stop(sim, r->stop_reason);
    else r->event_pending = true;
  }
}

void sim_debug_until_return(sim_t *sim, bank_t bank, addr_t continuation) {
  sim_debug_record *r = sim_record_open(sim);
  if (!r) return;
  sim_debug_resume(sim);
  r->stepping_return = true;
  r->nested_calls = 0;
  r->frame_by_depth = sim->proc->debug_stack_depth && sim->proc->debug_stack_depth(sim, &r->frame_depth);
  r->continuation = continuation;
  r->continuation_bank = bank;
}

/* Batch writes during a restore or ROM load produce a single boundary. */
void sim_record_mark(sim_t *sim, const char *reason) {
  sim_debug_record *r = sim->record;
  if (!r) return;
  if (r->stepping_return) stop(sim, reason);
  r->program_command = SIM_PROGRAM_RUN;
  r->program_executing = r->program_stopped = r->skip_first_step = false;
  r->current_step = (sim_program_position){0};
  r->fetch_cycle = 0;
  r->program_timing = false;
  r->program_cycles = r->program_us = 0;
  r->single_dispatch = r->resume_sst = false;
  r->recording = false;
  if (r->profiling) {
    r->profiling = false;
    r->profile_stop = reason;
  }
  unsigned last = (r->next + SIM_HISTORY_SIZE - 1) % SIM_HISTORY_SIZE;
  if (!r->count || r->history[last].marker != reason) {
    sim_history_entry e = {.cycle = sim->cycle_count, .marker = reason};
    append(r, e);
    transfer(r, e);
  }
}

void sim_record_rom_changed(sim_t *sim, const char *reason) {
  if (!sim->record) return;
  sim->record->rom_version++;
  sim_record_mark(sim, reason);
}

void sim_record_fetch(sim_t *sim, bool first, bank_t bank, addr_t pc, rom_word_t word) {
  sim_debug_record *r = sim->record;
  if (first) {
    r->pending = (sim_history_entry){.cycle = sim->cycle_count, .bank = bank, .address = pc, .rom_version = r->rom_version};
    r->recording = true;
    r->profile_pending = r->profiling;
    r->pending_port = 0;
    if (r->profiling && sim->platform == PLATFORM_COCONUT) {
      plugin_module_t *owner = NULL;
      if (sim_get_page_info(sim, bank, pc >> 12, &owner, NULL, NULL) && owner) {
        int port = plugin_module_get_port(owner);
        if (port >= 1 && port <= 4) {
          r->pending_port = port;
          if (!r->modules[port][0])
            snprintf(r->modules[port], sizeof r->modules[port], "%s", plugin_module_get_name(owner));
        }
      }
    }
  }
  if (!r->recording) return;
  if (r->pending.cycles < 2) r->pending.words[r->pending.cycles] = word;
  r->pending.cycles++;
}

void sim_record_retire(sim_t *sim, addr_t destination) {
  sim_debug_record *r = sim->record;
  if (!r->recording) return;
  r->recording = false;
  sim_history_entry e = r->pending;
  if (e.flow) {
    e.destination = destination;
    e.destination_bank = sim_effective_rom_bank(sim, destination);
    transfer(r, e);
    uint32_t depth;
    if (r->stepping_return && r->frame_by_depth) {
      /* the return that leaves the frame, however the callee got there
         (inline DEF words, interrupts in between) */
      if (e.flow == SIM_FLOW_RETURN && sim->proc->debug_stack_depth(sim, &depth) &&
          depth < r->frame_depth)
        stop(sim, destination == r->continuation && e.destination_bank == r->continuation_bank ?
                  "Returned to continuation" : "Returned to a different address or bank");
    } else if (r->stepping_return) {
      if (e.flow == SIM_FLOW_STACK_EDIT) stop(sim, "Return stack edited by firmware");
      else if (e.flow == SIM_FLOW_CALL) {
        /* The frame being followed occupies one hardware slot already. */
        unsigned slots = sim->arch == ARCH_NUT ? 4 : sim->arch == ARCH_CLASSIC ? 1 : 2;
        if (++r->nested_calls >= slots) stop(sim, "Hardware return slot overwritten");
      }
      else if (r->nested_calls) r->nested_calls--;
      else stop(sim, destination == r->continuation && e.destination_bank == r->continuation_bank ?
                     "Returned to continuation" : "Returned to a different address or bank");
    }
  }
  append(r, e);
  if (!r->profiling || !r->profile_pending) return;
  uint32_t key = ((uint32_t)r->pending_port << 24) | ((uint32_t)e.bank << 16) | e.address;
  unsigned slot = (key * UINT32_C(2654435761)) >> 16;
  for (unsigned probe = 0; probe < SIM_PROFILE_SLOTS; probe++) {
    sim_profile_entry *p = &r->profile[slot];
    if (!p->instructions || (p->address == e.address && p->bank == e.bank && p->port == r->pending_port)) {
      /* Leave room for fast probing even in a long session spanning many banks. */
      if (!p->instructions) {
        if (r->profile_count >= SIM_PROFILE_SLOTS * 3 / 4) break;
        r->profile_count++;
      }
      p->address = e.address;
      p->bank = e.bank;
      p->port = r->pending_port;
      p->instructions++;
      p->cycles += e.cycles;
      return;
    }
    slot = (slot + 1) % SIM_PROFILE_SLOTS;
  }
  r->profiling = false;
  r->profile_stop = "Address table full";
}
