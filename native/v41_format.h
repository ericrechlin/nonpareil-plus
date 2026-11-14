/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef NP_V41_FORMAT_H
#define NP_V41_FORMAT_H
/* V41 R9O debugger presentation formats (V41 Dialogs.cpp CMcodeDlg::OnPaint
 * and CBreakPointsDlg::LoadListBox, HP41Trace.cpp trace()/TraceOut()),
 * rendered with the selected audited mnemonic dialect (official HP/VASM,
 * Jacobs/De Arras, ZENROM or Nonpareil), not V41's private tables.
 * HP-41 (Nut) only: functions return false/0 on other architectures. */
#include "app.h"
#include <stdbool.h>
#include <stddef.h>

/* "BK: " + bank (1..4) of pages 0..15, a space between pages 7 and 8. */
bool np_v41_bk(np_app *a, char *out, size_t len);
/* "FI: " + flag inputs 13..0; set bits show their number in hex, clear "-". */
bool np_v41_fi(np_app *a, char *out, size_t len);
/* "ST: " + status bits 13..8, a space, then 7..0 (e.g. "ST: --BA-- 7-------"). */
bool np_v41_st(np_app *a, char *out, size_t len);
/* Pure bitfield helper: bits hi..lo of value. */
void np_v41_bits(unsigned value, int hi, int lo, char *out);

/* One instruction as V41's szTraceOut, with tabs:
 * "OPCODE\t[LABEL]\tMNEMONIC[\tOPERANDS][\t;QUAD remark]". bank is 0-based.
 * Operand addresses are 4-digit hex, or 6-digit octal when octal. */
bool np_v41_instruction(np_app *a, int bank, addr_t pc, bool octal,
                        char *out, size_t len);
/* Breakpoint list line: "[b#]ADDR: " + instruction with tabs as spaces;
 * bank is 0-based (0 = no prefix, as V41) and ADDR is %04X or %07o. */
bool np_v41_breakpoint_line(np_app *a, int bank, addr_t pc, bool octal,
                            char *out, size_t len);
/* Trace file line (no newline): "%04X  " or "%06o  " + instruction, with
 * V41's column rule when the numeric opcode is hidden. */
bool np_v41_trace_line(np_app *a, int bank, addr_t pc, bool octal,
                       bool opcode, char *out, size_t len);
/* Pure TraceOut rule on an existing szTraceOut, for host tests. */
void np_v41_trace_compose(const char *trace_out, unsigned address_length,
                          bool octal, bool opcode, char *out, size_t len);
#endif
