/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef NP_TRACE_H
#define NP_TRACE_H
#include "app.h"
enum { NP_TRACE_CPU=1, NP_TRACE_CLOCK=2, NP_TRACE_IR=4,
       NP_TRACE_OCTAL=8, NP_TRACE_HPIL=16, NP_TRACE_OPCODE=32, NP_TRACE_LABELS=64 };
/* HP-41 instruction lines use V41 R9O TraceOut format (native/v41_format.h):
   "ADDR  OPCODE<TAB>[LABEL]<TAB>MNEMONIC<TAB>OPERANDS[<TAB>;QUAD remark]",
   the numeric opcode only with NP_TRACE_OPCODE, and ";bank N" for banks 2-4.
   Other architectures keep "cycle bank#ADDR WORD disassembly". */
/* Bounded instruction trace. New/append is explicit; failures never stop the
   calculator. Stop flushes and closes; dispose also releases status storage. */
bool np_trace_start(np_app *app, const char *path, bool append,
                    unsigned options, size_t limit_bytes);
/* Inclusive instruction address filter. Bank is zero-based or SIM_BP_ANY_BANK.
 * Bus-frame records are independent of instruction addresses. */
bool np_trace_start_filtered(np_app *a, const char *path, bool append, unsigned options,
                             size_t limit, int bank, addr_t first, addr_t last);
void np_trace_stop(np_app *app);
void np_trace_dispose(np_app *app);
const char *np_trace_status(np_app *app);
void np_trace_frame(sim_t *sim, bool incoming, unsigned frame);
/* Executes at most count complete instructions, stops at breakpoints, and
   leaves the simulator paused. count must be between 1 and 100000. */
unsigned np_debug_steps(np_app *app, unsigned count);
#endif
