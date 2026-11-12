# HP-41 memory editing

The Windows **HP-41 Memory Editor** and Android **HP-41 memory tools** expose
raw RAM values, user flags, ALPHA text, and an extended-memory file report.
Frontends pause the calculator before editing. Raw writes accept one 56-bit
register value, with out-of-range addresses and oversized values rejected.

User flags 0–55 occupy status RAM register 14, from bit 55 down to bit 0.
They are separate from the Nut CPU's 14-bit status register. ALPHA holds 24
characters in P, O, N, M order, ending at byte 0 of M; the unrelated upper
four bytes of P survive edits. Text longer than 24 characters is rejected.
Editing these storage registers does not change the ROM's current keyboard
entry mode or program execution state.

The X-Memory report decodes names, types, lengths, and program checksums by
following the block links at RAM addresses 040, 201, and 301 (hexadecimal).
Headers and program bytes can cross block boundaries. Empty name registers
and the seven-byte FF partition marker end the catalog. The walker rejects
ambiguous links, revisited blocks, missing payload RAM, and lengths extending
past the available chain; it never follows a corrupt chain indefinitely.

The report is read-only. Checksum repair is a separate explicit operation:
it validates the entire catalog, locates the requested program by its name
header address, and writes only its checksum byte. A malformed later file
prevents an earlier file's checksum from being changed. Data and ASCII files
do not have a program checksum to repair. Catalogs larger than the visible
buffer are reported as truncated; the core API also supports a sizing pass
and exact-capacity output. The formatted report includes all catalog entries
that fit the supplied text buffer.

The layouts and additive program checksum follow V41 R9O's
`Dialogs.cpp` (`CRamViewDlg::CreateXmFileList` and RAM Viewer) and its user-flag
mapping in `HP41Kernel.cpp`. These routines are adapted into the shared core
under GPL-2.0-or-later; the V41 application is not bundled.

`np-memory-edit-test` compares all four ALPHA registers with a 24-character
string entered through the actual HP-41CX ROM, checks 56-bit writes without
host `long` truncation, and verifies that user flags leave CPU status alone.
X-Memory fixtures cover normal and corrupt checksums, programs and headers
crossing module boundaries, 20-file catalogs and late-file repair, exact and
insufficient output capacities, malformed links and oversized files. Complete
RAM snapshots verify that reports and rejected repairs do not modify memory,
and successful repair changes only the checksum byte.

`np_mem_blocks(app, hide_zero_registers, out, size)` provides the read-only
RAM Viewer block report. It returns the full required character count excluding
NUL, supports `out == NULL` for sizing, and writes a terminated prefix when
space is insufficient. Frontends call it on the simulator thread while paused;
it neither advances execution nor changes RAM or the running state.

The report snapshots the 1024-register address space and displays installed
registers with their hexadecimal address and 56-bit value. Fixed regions are
Status (000–00F), IR-Memory (020–02F), X-Functions (040–0BF), X-Memory 1
(201–2EF), and X-Memory 2 (301–3EF). IR RAM's enable state uses bit 6 of
register 02E, following `HP41Infrared.cpp::InfraredRamEnabled`; disabled
RAM remains inspectable. Status registers retain V41's T/Z/Y/X/L/M/N/O/P/Q/R/
a/b/c/d/e labels. Zero hiding retains all status rows and all region headings.

Main-memory regions follow V41's `CRamViewDlg::ShowMemCfgTree` and
`HP41Kernel.cpp::GetRamBufferEnd`. Register 00D's low 12 bits give END;
bits 12–23 give the Data curtain. Within installed contiguous main RAM,
addresses at or above Data are numbered data registers, END through Data−1
is PRGM, and the lower region contains buffers followed by free registers.
A buffer headed by byte F0 is a single key-assignment register; other buffers
use byte 5 for length and byte 6's low nibble for the V41 descriptive name.
These labels identify the header convention, not a detected installed module.
The checked X-Memory catalog walker adds file and checksum annotations.

Invalid or uninitialized curtains produce Unknown main-memory regions.
Zero-length, overflowing, or missing-RAM buffers produce an Unknown
buffer/free region while valid Data and PRGM curtains remain usable. The
report does not guess layout from register contents or repair corrupt data.
Non-HP-41 models receive an explanatory notice.

Block-report tests include actual ROM initialization and RAW program import,
curtain boundaries, key-assignment and TIME buffer fixtures, corrupt lengths
and curtains, fixed extended-memory ranges, hidden-zero status retention,
non-HP-41 behavior, and exact/short/one-byte/zero-byte output buffers with
canaries. A complete RAM comparison checks that reporting is read-only.
