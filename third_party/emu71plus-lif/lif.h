/*
 *   lif.h
 *
 *   This file is part of Emu71
 *
 *   LIF, the Logical Interchange Format: the volumes on the images of the
 *   HP-IL drives inside Emu71+ (issue 48)
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#if !defined _LIF_H
#define _LIF_H

// The layer knows the format and nothing else. It works on a volume that is
// in memory, as IMGFILE.C keeps an image file, and it has no dependency on
// Windows, so it compiles into the tests on the host as it is.

#include <stdint.h>

#define LIF_SECTOR		256u					// a LIF sector (a record) in bytes
#define LIF_ENTRY		32u						// a directory entry in bytes
#define LIF_ENTRIES		(LIF_SECTOR/LIF_ENTRY)	// directory entries in a sector
#define LIF_MAX_SECTORS	65536u					// the largest volume a drive takes: 16 MB (a record address has two bytes)
#define LIF_MAX_FILE_SECTORS 2048u				// largest single HP-71B file: 512 KB (2048 sectors)

// Standard LIF medium sizes, in 256-byte sectors
#define LIF_SECTORS_128K	512u				// HP 82161A cassette (2 x 1 x 256)
#define LIF_SECTORS_610K	2464u				// HP 9114B disc (77 x 2 x 16)
#define LIF_SECTORS_640K	2560u				// Emu71/DOS HDRIVE2 (80 x 2 x 16)
#define LIF_SECTORS_2M		8000u				// 2 MB (125 x 1 x 64)
#define LIF_SECTORS_4M		16000u				// 4 MB (125 x 2 x 64)
#define LIF_SECTORS_8M		32000u				// 8 MB (125 x 4 x 64)
#define LIF_SECTORS_16M		64000u				// Emu71/DOS HDRIVE1 16 MB (125 x 8 x 64)

// what LifCheck() and LifAllocate() return
enum LIF_RESULT
{
	LIF_OK = 0,				// a LIF volume with a sound directory
	LIF_BLANK,				// no volume yet: the medium is all 0xFF or all 0x00
	LIF_NOT_LIF,			// no volume, and other data on the medium
	LIF_BAD_SIZE,			// empty, or more than LIF_MAX_SECTORS
	LIF_BAD_HEADER,			// the volume header names an invalid directory or geometry
	LIF_BAD_DIRECTORY,		// the directory is corrupt (see LIF_FAULT)
	LIF_FULL_DIR,			// no free directory entry
	LIF_FULL_SPACE,			// no contiguous free extent of the requested size
	LIF_EXISTS,				// a file with that name already exists
	LIF_NOT_FOUND			// no file with that name exists
};

// with LIF_BAD_DIRECTORY: what is wrong
enum LIF_FAULT
{
	LIF_FAULT_NONE = 0,
	LIF_FAULT_NO_END,		// directory has uninitialized zero entries and no FFFFh end marker
	LIF_FAULT_BEYOND,		// a file runs past the end of the image or medium geometry
	LIF_FAULT_IN_DIRECTORY,	// a file overlaps the volume header or the directory
	LIF_FAULT_OVERLAP,		// two active files share one or more sectors
	LIF_FAULT_ZERO_LEN,		// an active file claims zero blocks
	LIF_FAULT_BAD_NAME		// an active file has a non-printable or blank filename
};

typedef struct
{
	int      result;			// enum LIF_RESULT
	int      fault;				// with LIF_BAD_DIRECTORY: enum LIF_FAULT
	uint32_t sectors;			// physical sectors present in the buffer
	uint32_t mediumSectors;		// logical medium capacity from the header (or sectors if unset)
	uint32_t tracks;			// medium geometry
	uint32_t surfaces;
	uint32_t blocks;
	char     label[7];			// the volume label (6 bytes) as text, ended by a 0; empty without a volume
	uint32_t dirStart;			// where the directory begins, in sectors
	uint32_t dirLength;			// its length in sectors
	uint32_t files;				// active directory entries
	uint32_t purged;			// purged directory entries before the end marker
	uint32_t used;				// sectors held by active files
	uint32_t free;				// sectors beyond the directory that no active file holds (within mediumSectors)
	uint32_t needed;			// LIF_FAULT_BEYOND: minimum physical sectors required for the offending file
	uint32_t errorIndex;		// directory entry index (from 0) where validation stopped
	char     errorName[11];		// the name in that entry, as text
} LIFINFO;

typedef struct
{
	const uint8_t *entry;		// the 32 bytes of the entry in the volume
	char     name[11];			// its name, as text
	uint16_t type;				// 0xFFFF marks the end of the directory, 0 a purged file
	uint32_t start;				// the first sector of the file
	uint32_t blocks;			// its length in sectors
	uint8_t  date[6];			// creation date/time in BCD (YY MM DD HH MM SS)
	uint8_t  impl[6];			// volume number (2 bytes) + implementation bytes (4 bytes)
} LIFFILE;

// A big-endian unsigned integer of n bytes (1..4) in a LIF structure
extern uint32_t LifGet(const uint8_t *p,unsigned n);
extern void LifPut(uint8_t *p,unsigned n,uint32_t v);

//################
//#
//#    Look at a volume
//#
//################

// Validate the LIF header and directory in memory (sectors physical sectors)
extern int LifCheck(const uint8_t *volume,uint32_t sectors,LIFINFO *info);

// Human-readable description of a LIF_RESULT / LIF_FAULT pair
extern const char *LifErrorText(int result,int fault);

// Read stored directory entry index (0-based): returns 1 if present, 0 otherwise
extern int LifEntry(const uint8_t *volume,const LIFINFO *info,uint32_t index,LIFFILE *file);

// Find an active file by name (up to 10 chars, trailing spaces ignored):
// returns 1 if found and fills file/outIndex (either may be NULL), 0 otherwise
extern int LifFind(const uint8_t *volume,const LIFINFO *info,const char *name,LIFFILE *file,uint32_t *outIndex);

// The type of a file as LIF names it, in name: "BAS71", "LEX71", "?E300" ...
extern void LifTypeName(uint16_t type,char name[8]);

//################
//#
//#    Allocate, create and modify volumes
//#
//################

// Compute LIF geometry (tracks, surfaces, blocks/track) for sectors sectors
extern void LifGeometry(uint32_t sectors,uint32_t *tracks,uint32_t *surfaces,uint32_t *blocks);

// Smallest standard medium size >= needed (capped at LIF_MAX_SECTORS)
extern uint32_t LifStandardSectors(uint32_t needed);

// Default directory size in sectors for a medium of mediumSectors sectors
// (matches Emu71/DOS recommendations: 250 sectors = 2000 entries for 16 MB)
extern uint32_t LifDefaultDirSectors(uint32_t mediumSectors);

// Initialize a LIF volume in volume[0 .. physSectors*256-1].
// physSectors must be >= 2 + dirSectors and <= mediumSectors.
// label is up to 6 ASCII chars (space-padded if shorter; NULL = spaces).
// date is 6 BCD bytes YY MM DD HH MM SS (NULL = zeros).
extern int LifCreate(uint8_t *volume,uint32_t physSectors,uint32_t mediumSectors,uint32_t dirSectors,const char *label,const uint8_t date[6]);

// Find a free directory slot and first-fit contiguous extent of blocks sectors
// within the volume's mediumSectors. Returns LIF_OK or an error code.
extern int LifAllocate(const uint8_t *volume,uint32_t physSectors,uint32_t blocks,uint32_t *outStart,uint32_t *outDirIndex);

// Add a file into volume (buffer holds up to bufSectors sectors; *physSectors
// is updated if the file extends past the current physical end).
// impl may be NULL (defaults to 80 01 00 00 00 00); date may be NULL.
extern int LifAddFile(uint8_t *volume,uint32_t bufSectors,uint32_t *physSectors,const char *name,uint16_t type,const uint8_t impl[6],const uint8_t date[6],const uint8_t *data,uint32_t dataLen);

// Mark an active file purged (type = 0x0000). Returns LIF_OK or LIF_NOT_FOUND / error.
extern int LifPurgeFile(uint8_t *volume,uint32_t physSectors,const char *name);

// ILPER-compatible fixes to sector 0 when firmware writes a LIF header with
// missing geometry, missing LIF version 1, or non-ASCII HP-41 garbage label
extern void LifFixHeader(uint8_t *sector,uint32_t mediumSectors);

#endif
