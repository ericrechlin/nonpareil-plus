/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_MEMORY_EDIT_H
#define NP_MEMORY_EDIT_H

#include "app.h"

/*
 * Structured HP-41 memory editing, modeled on V41's RAM Viewer
 * (Dialogs.cpp, CRamViewDlg) and extended-memory file scan
 * (CreateXmFileList).  All operations are synchronous and validate
 * before writing: reports never mutate state, failed edits change
 * nothing, and multi-register writes are staged so an invalid input
 * leaves memory untouched.
 *
 * Register model (V41 RAM_REG): one register = 7 bytes = 56 bits.
 * Byte i of the register is bits [8i+7:8i] of the 56-bit value, i.e.
 * V41 Reg[0] is the least significant byte.  The HP-41 register is
 * byte-oriented; nonpareil stores it as 14 nibbles with the same
 * ordering, so the mapping is exact.
 *
 * Feature availability is per model (HP-41 Coconut only for flags,
 * alpha and X-Memory); unsupported combinations return
 * NP_MEM_UNSUPPORTED with an actionable message, never a silent
 * fallback.
 */
typedef enum {
  NP_MEM_OK = 0,
  NP_MEM_UNSUPPORTED, /* feature not applicable to this model */
  NP_MEM_BAD_INDEX,   /* register out of range or not installed */
  NP_MEM_BAD_VALUE,   /* value not representable / text too long */
  NP_MEM_BAD_STATE,   /* structure corrupt (e.g. broken XM chain) */
  NP_MEM_NO_ROOM      /* output buffer too small */
} np_mem_status;

const char *np_mem_status_text (np_mem_status status);

/* --- raw register view/edit ---------------------------------------- */

np_mem_status np_mem_register_exists (np_app *a, unsigned index, bool *exists);
np_mem_status np_mem_max_register (np_app *a, unsigned *count);

/* Reads the 56-bit register value. */
np_mem_status np_mem_read_register (np_app *a, unsigned index, uint64_t *value);
/* Writes the full 56-bit register; any bit above 56 is rejected and
 * nothing is written. */
np_mem_status np_mem_write_register (np_app *a, unsigned index, uint64_t value);

/* --- HP-41 flags ---------------------------------------------------- */

/* The 56 user flags live in status RAM register 14 - V41's RAM Viewer
 * flags row (Dialogs.cpp RegIndex==14) and V41's GetFlag both read
 * this register.  Flag 0 is bit 55 (the viewer counts Reg[6].bit7
 * first), flag 55 bit 0.  This is status RAM, not the separate 14-bit
 * Nut CPU "s" register, which these functions never touch. */
np_mem_status np_mem_flag_read (np_app *a, unsigned flag, bool *set);
np_mem_status np_mem_flag_write (np_app *a, unsigned flag, bool set);

/* --- ALPHA register -------------------------------------------------- */

/* The ALPHA data occupies status registers M N O P (RAM registers
 * 5..8).  V41's layout: registers M, N and O contribute seven bytes
 * each (bytes 6..0), register P contributes bytes 2..0. Text is ordered
 * P, O, N, M and right-justified to M byte 0 - 24 character positions
 * in total (P bytes 6..3 hold unrelated data and are
 * preserved by edits).  Zero bytes render as nothing on read; text
 * longer than the layout is rejected without writing. */
#define NP_MEM_ALPHA_CAPACITY 24

np_mem_status np_mem_alpha_read (np_app *a, char out[NP_MEM_ALPHA_CAPACITY + 1]);
np_mem_status np_mem_alpha_write (np_app *a, const char *text);

/* --- X-Memory file chain --------------------------------------------- */

/* File types as decoded from the info register (V41 CreateXmFileList):
 * 0 = "@." other/unknown, 1 = program, 2 = data, 3 = ASCII. */
typedef struct {
  unsigned register_address; /* address of the 7-byte name header */
  char name[8];              /* right-trimmed, NUL-terminated */
  int type;
  unsigned length;           /* registers of payload */
  bool is_program;
  unsigned data_bytes;       /* program bytes incl. checksum byte */
  unsigned char computed_checksum;
  unsigned char stored_checksum;
  bool checksum_ok;
  unsigned checksum_register;   /* register holding the checksum byte */
  int checksum_byte;            /* byte index 0..6 within it */
  unsigned blocks;              /* HP-41 RAM blocks its registers are in
                                   (bit b: sim_hp41_ram_block_base[b]) */
} np_mem_xm_file;

/* Walks the X-Memory chain exactly like V41's CreateXmFileList: link
 * registers at 0x040 (X-Functions base), 0x201 and 0x301 (XM modules),
 * descending name/info/data headers, 7*0xFF partition end marker.
 * Pure reporting: nothing is written.  Returns NP_MEM_UNSUPPORTED when
 * the model has no X-Memory, NP_MEM_BAD_STATE when the chain walks
 * outside existing registers or follows a cyclic/ambiguous link. Names,
 * headers, payload and checksum bytes all follow the same linked cursor.
 * *count receives the full number of complete files (NP_MEM_NO_ROOM when
 * more than max_files exist; the first max_files are still filled in).
 * Passing files==NULL and max_files==0 performs a successful sizing pass.
 * On malformed chains the partial count is diagnostic only. */
np_mem_status np_mem_xm_report (np_app *a, np_mem_xm_file *files,
                                unsigned max_files, unsigned *count);

/* Explicit repair: recomputes the program checksum exactly as the
 * report does and rewrites only the single stored checksum byte of the
 * file whose name header is at register_address.  Returns
 * NP_MEM_BAD_INDEX when no such file header exists and
 * NP_MEM_BAD_STATE when the chain is unwalkable. */
np_mem_status np_mem_xm_repair_checksum (np_app *a, unsigned register_address);

/* Formatted read-only report (flags set, ALPHA, X-Memory chain with
 * per-file name/type/length/checksum state).  Pure: never mutates.
 * Fixed buffer of 64 KiB is sufficient; returns NP_MEM_NO_ROOM when
 * even that is exhausted (output still NUL-terminated), and
 * NP_MEM_UNSUPPORTED on non-HP-41 models. */
np_mem_status np_mem_report (np_app *a, char *out, size_t len);

/* Read-only HP-41 RAM regions, validated curtain/buffer boundaries and raw
 * register values. The return is required text bytes excluding NUL; out==NULL
 * sizes the report, any nonzero output size receives a terminated prefix.
 * Hide-zero retains all status registers, following V41. Invalid layout is
 * labeled Unknown; non-HP-41 models receive a notice. No simulator mutation. */
size_t np_mem_blocks(np_app *a, bool hide_zero_registers, char *out, size_t size);

/* The HP-41 RAM layout behind np_mem_blocks (V41's ShowMemCfgTree and
 * GetRamBufferEnd), shared with the Nut RAM Editor. */
typedef enum {
  NP_MEM_BLOCK_UNKNOWN, NP_MEM_BLOCK_STATUS, NP_MEM_BLOCK_IR, NP_MEM_BLOCK_XFUNCTIONS,
  NP_MEM_BLOCK_BUFFER, NP_MEM_BLOCK_FREE, NP_MEM_BLOCK_PRGM, NP_MEM_BLOCK_DATA,
  NP_MEM_BLOCK_XMEM1, NP_MEM_BLOCK_XMEM2, NP_MEM_BLOCK_COUNT
} np_mem_block_kind;
extern const char *const np_mem_block_names[NP_MEM_BLOCK_COUNT];
typedef struct {
  uint64_t ram[1024];
  bool present[1024];
  unsigned char kind[1024];          /* np_mem_block_kind */
  unsigned buffer_length[512];       /* at a buffer's header register */
  unsigned main_end, data, end, buffer_end;
  bool curtains, buffers;
} np_mem_layout;
/* False (and nothing read) on a model other than the HP-41. */
bool np_mem_layout_read(np_app *a, np_mem_layout *layout);
const char *np_mem_buffer_name(unsigned id);

#endif /* NP_MEMORY_EDIT_H */
