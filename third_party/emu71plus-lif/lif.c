/*
 *   lif.c
 *
 *   This file is part of Emu71
 *
 *   LIF, the Logical Interchange Format: the volumes on the images of the
 *   HP-IL drives inside Emu71+ (issue 48)
 *
 *   A LIF volume is a medium of 256-byte sectors. Sector 0 is the volume
 *   header: magic 8000h, 6-byte label, directory start sector, LIF ID 1000h,
 *   directory length in sectors, version 1, geometry (tracks, surfaces,
 *   sectors/track), and 6-byte BCD creation date. The directory is a run of
 *   sectors holding 8 entries of 32 bytes each: 10-byte space-padded name,
 *   2-byte file type, 4-byte start sector, 4-byte length in sectors, 6-byte
 *   BCD date, 2-byte volume flag, and 4 implementation bytes. Type FFFFh
 *   marks the end of the directory; type 0000h marks a purged entry.
 *
 *   Images may be full-size (physical sectors == tracks*surfaces*blocks) or
 *   compact/sparse (physical sectors < tracks*surfaces*blocks, as written by
 *   Emu71/DOS INITIALIZE and lifutils lifinit without -z). LifCheck() verifies
 *   that both the directory and every active file lie inside the physical
 *   buffer as well as inside the declared medium geometry.
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#include "lif.h"
#include <string.h>

// Volume header offsets (sector 0)
#define H_MAGIC			0
#define H_LABEL			2
#define H_DIRSTART		8
#define H_CONST_1000	12
#define H_DIRLENGTH		16
#define H_VERSION		20
#define H_TRACKS		24
#define H_SURFACES		28
#define H_BLOCKS		32
#define H_DATE			36

// Directory entry offsets (32 bytes)
#define E_NAME			0
#define E_TYPE			10
#define E_START			12
#define E_BLOCKS		16
#define E_DATE			20
#define E_IMPL			26

//################
//#
//#    Numbers and names
//#
//################

uint32_t LifGet(const uint8_t *p,unsigned n)
{
	uint32_t v = 0;

	while (n--) v = (v << 8) | *p++;
	return v;
}

void LifPut(uint8_t *p,unsigned n,uint32_t v)
{
	p += n;
	while (n--) *--p = (uint8_t) v, v >>= 8;
	return;
}

static void CopyPrintable(const uint8_t *p,unsigned n,char *text)
{
	unsigned i;

	for (i = 0; i < n; ++i)
	{
		uint8_t c = p[i];

		text[i] = (char) ((c >= 32 && c <= 126) ? c : '?');
	}
	text[n] = 0;
	return;
}

static void PadLifName(const char *src,uint8_t *dst,unsigned n)
{
	unsigned i = 0;

	if (src != NULL)
	{
		for (; i < n && src[i] != 0; ++i) dst[i] = (uint8_t) src[i];
	}
	for (; i < n; ++i) dst[i] = ' ';
	return;
}

static int ValidActiveName(const uint8_t *name)
{
	unsigned i;

	// An active LIF filename must start with a printable non-space ASCII char
	// and contain only printable ASCII bytes (trailing spaces allowed)
	if (name[0] < 0x21 || name[0] > 0x7E) return 0;
	for (i = 1; i < 10; ++i)
	{
		if (name[i] < 0x20 || name[i] > 0x7E) return 0;
	}
	return 1;
}

void LifTypeName(uint16_t type,char name[8])
{
	static const struct { uint16_t from, to; const char *name; } types[] =
	{
		{ 0x0001,0x0001,"TEXT"    },
		{ 0x00FF,0x00FF,"D-LEX71" },
		{ 0xE0D0,0xE0D0,"SDATA"   },
		{ 0xE0D1,0xE0D1,"TEXT"    },
		{ 0xE0F0,0xE0F1,"DAT71"   },
		{ 0xE204,0xE207,"BIN71"   },
		{ 0xE208,0xE20B,"LEX71"   },
		{ 0xE20C,0xE20D,"KEY71"   },
		{ 0xE214,0xE217,"BAS71"   },
		{ 0xE218,0xE21B,"FTH71"   },
		{ 0xE21C,0xE21C,"ROM71"   },
		{ 0xE222,0xE222,"GRA71"   },
		{ 0xE224,0xE224,"ADR71"   },
		{ 0xE22E,0xE22E,"SYM71"   },
		{ 0xE080,0xE080,"PGM41"   }
	};
	unsigned i;

	if (type == 0xFFFF) { strcpy(name,"END"); return; }
	if (type == 0) { strcpy(name,"PURGED"); return; }
	for (i = 0; i < sizeof(types) / sizeof(types[0]); ++i)
	{
		if (type >= types[i].from && type <= types[i].to)
		{
			strcpy(name,types[i].name);
			return;
		}
	}
	name[0] = '?';
	for (i = 0; i < 4; ++i)
	{
		unsigned digit = (type >> (12 - 4 * i)) & 15;

		name[1 + i] = (char) (digit < 10 ? '0' + digit : 'A' + digit - 10);
	}
	name[5] = 0;
	return;
}

const char *LifErrorText(int result,int fault)
{
	switch (result)
	{
	case LIF_OK:			return "valid LIF volume";
	case LIF_BLANK:			return "blank medium (uninitialized)";
	case LIF_NOT_LIF:		return "not a LIF volume (missing 8000h header signature)";
	case LIF_BAD_SIZE:		return "invalid image size (empty or larger than 16 MB)";
	case LIF_BAD_HEADER:	return "invalid LIF volume header (directory or geometry out of range)";
	case LIF_FULL_DIR:		return "LIF directory is full";
	case LIF_FULL_SPACE:	return "LIF volume has insufficient contiguous free space";
	case LIF_EXISTS:		return "a file with that name already exists";
	case LIF_NOT_FOUND:		return "file not found";
	case LIF_BAD_DIRECTORY:
		switch (fault)
		{
		case LIF_FAULT_NO_END:		return "corrupt LIF directory (zeroed entries with no end marker)";
		case LIF_FAULT_BEYOND:		return "corrupt LIF directory (file extends past end of image or medium)";
		case LIF_FAULT_IN_DIRECTORY:return "corrupt LIF directory (file overlaps volume header or directory)";
		case LIF_FAULT_OVERLAP:		return "corrupt LIF directory (two files share the same sectors)";
		case LIF_FAULT_ZERO_LEN:	return "corrupt LIF directory (active file has zero length)";
		case LIF_FAULT_BAD_NAME:	return "corrupt LIF directory (invalid filename bytes)";
		default:					return "corrupt LIF directory";
		}
	default:
		return "unknown LIF error";
	}
}

//################
//#
//#    Look at a volume
//#
//################

static uint32_t PhysicalDirEntries(const LIFINFO *info)
{
	uint32_t end = info->dirStart + info->dirLength;

	if (end > info->sectors) end = info->sectors;
	return (end - info->dirStart) * LIF_ENTRIES;
}

static int CheckWithBitmap(const uint8_t *volume,uint32_t sectors,LIFINFO *info,uint8_t held[LIF_MAX_SECTORS / 8])
{
	uint64_t geom64;
	uint32_t index, maxEntries, dirEnd, capacity, s;
	int sawEnd = 0;
	int sawZeroName = 0;

	memset(info,0,sizeof(*info));
	info->sectors = sectors;

	if (volume == NULL || sectors == 0 || sectors > LIF_MAX_SECTORS)
	{
		info->result = LIF_BAD_SIZE;
		return info->result;
	}

	// No LIF magic: check if blank (all 0xFF or all 0x00) or unrecognized data
	if (volume[0] != 0x80 || volume[1] != 0x00)
	{
		uint64_t size = (uint64_t) sectors * LIF_SECTOR;
		uint64_t i;
		uint8_t first = volume[0];

		if (first == 0xFF || first == 0x00)
		{
			info->result = LIF_BLANK;
			for (i = 1; i < size; ++i)
			{
				if (volume[i] != first)
				{
					info->result = LIF_NOT_LIF;
					break;
				}
			}
		}
		else
		{
			info->result = LIF_NOT_LIF;
		}
		if (info->result == LIF_BLANK)
		{
			info->mediumSectors = sectors;
			LifGeometry(sectors,&info->tracks,&info->surfaces,&info->blocks);
		}
		return info->result;
	}

	CopyPrintable(volume + H_LABEL,6,info->label);
	info->dirStart  = LifGet(volume + H_DIRSTART,4);
	info->dirLength = LifGet(volume + H_DIRLENGTH,4);
	info->tracks    = LifGet(volume + H_TRACKS,4);
	info->surfaces  = LifGet(volume + H_SURFACES,4);
	info->blocks    = LifGet(volume + H_BLOCKS,4);

	// Check geometry fields; allow 0/0/0 (legacy HP-41 header) by falling back to physical size
	if (info->tracks == 0 && info->surfaces == 0 && info->blocks == 0)
	{
		info->mediumSectors = sectors;
		LifGeometry(sectors,&info->tracks,&info->surfaces,&info->blocks);
	}
	else
	{
		if (info->tracks == 0 || info->surfaces == 0 || info->blocks == 0)
		{
			info->result = LIF_BAD_HEADER;
			return info->result;
		}
		if ((uint64_t) info->tracks * info->surfaces > LIF_MAX_SECTORS)
		{
			info->result = LIF_BAD_HEADER;
			return info->result;
		}
		geom64 = (uint64_t) info->tracks * info->surfaces * info->blocks;
		if (geom64 == 0 || geom64 > LIF_MAX_SECTORS)
		{
			info->result = LIF_BAD_HEADER;
			return info->result;
		}
		info->mediumSectors = (uint32_t) geom64;
	}

	capacity = (info->mediumSectors > sectors) ? info->mediumSectors : sectors;

	// The directory must start in the image and fit within the medium.
	// An empty tail may be omitted if the stored entries include an end marker.
	// It starts in sector 2 on a volume the HP-71B makes, and in sector 1 on the
	// one-file volumes of the PIL-Box.
	if (info->dirStart < 1 || info->dirStart >= sectors || info->dirLength == 0
		|| (uint64_t) info->dirStart + info->dirLength > info->mediumSectors)
	{
		info->result = LIF_BAD_HEADER;
		return info->result;
	}
	dirEnd = info->dirStart + info->dirLength;
	maxEntries = PhysicalDirEntries(info);

	memset(held,0,LIF_MAX_SECTORS / 8);
	for (s = 0; s < dirEnd; ++s) held[s >> 3] |= (uint8_t) (1u << (s & 7));

	for (index = 0; index < maxEntries; ++index)
	{
		const uint8_t *e = volume + (size_t) (info->dirStart + index / LIF_ENTRIES) * LIF_SECTOR
								  + (index % LIF_ENTRIES) * LIF_ENTRY;
		uint16_t type = (uint16_t) LifGet(e + E_TYPE,2);
		uint32_t start, blocks;

		if (type == 0xFFFF)
		{
			sawEnd = 1;
			break;
		}
		if (type == 0)
		{
			// An entry purged by HP-71B retains its old filename; an all-zero
			// name indicates an uninitialized/wiped directory slot.
			if (e[E_NAME] == 0) sawZeroName = 1;
			++info->purged;
			continue;
		}

		info->errorIndex = index;
		CopyPrintable(e + E_NAME,10,info->errorName);

		if (!ValidActiveName(e + E_NAME))
		{
			info->fault = LIF_FAULT_BAD_NAME;
			break;
		}

		start  = LifGet(e + E_START,4);
		blocks = LifGet(e + E_BLOCKS,4);

		if (blocks == 0)
		{
			info->fault = LIF_FAULT_ZERO_LEN;
			break;
		}
		if (start < dirEnd)
		{
			info->fault = LIF_FAULT_IN_DIRECTORY;
			break;
		}
		if (blocks > sectors || start > sectors - blocks
			|| blocks > info->mediumSectors || start > info->mediumSectors - blocks)
		{
			uint64_t need64 = (uint64_t) start + blocks;

			info->fault = LIF_FAULT_BEYOND;
			info->needed = need64 > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t) need64;
			break;
		}
		for (s = start; s < start + blocks; ++s)
		{
			if (held[s >> 3] & (1u << (s & 7)))
			{
				info->fault = LIF_FAULT_OVERLAP;
				break;
			}
			held[s >> 3] |= (uint8_t) (1u << (s & 7));
		}
		if (info->fault != LIF_FAULT_NONE) break;

		++info->files;
		info->used += blocks;
	}

	// A full directory can omit the sentinel if every slot is stored and used.
	if (info->fault == LIF_FAULT_NONE && !sawEnd && (sawZeroName || dirEnd > sectors))
	{
		info->fault = LIF_FAULT_NO_END;
	}

	if (info->fault != LIF_FAULT_NONE)
	{
		info->result = LIF_BAD_DIRECTORY;
		info->free = 0;
		info->used = 0;
		info->files = 0;
		return info->result;
	}

	info->result = LIF_OK;
	info->free = capacity - dirEnd - info->used;
	info->needed = sectors;
	return info->result;
}

int LifCheck(const uint8_t *volume,uint32_t sectors,LIFINFO *info)
{
	uint8_t held[LIF_MAX_SECTORS / 8];		// 8 KB on stack: thread-safe and reentrant

	return CheckWithBitmap(volume,sectors,info,held);
}

int LifEntry(const uint8_t *volume,const LIFINFO *info,uint32_t index,LIFFILE *file)
{
	const uint8_t *e;

	if (volume == NULL || info == NULL || file == NULL) return 0;
	if (info->result != LIF_OK) return 0;
	if (index >= PhysicalDirEntries(info)) return 0;
	e = volume + (size_t) (info->dirStart + index / LIF_ENTRIES) * LIF_SECTOR
			   + (index % LIF_ENTRIES) * LIF_ENTRY;
	file->entry  = e;
	CopyPrintable(e + E_NAME,10,file->name);
	file->type   = (uint16_t) LifGet(e + E_TYPE,2);
	file->start  = LifGet(e + E_START,4);
	file->blocks = LifGet(e + E_BLOCKS,4);
	memcpy(file->date,e + E_DATE,6);
	memcpy(file->impl,e + E_IMPL,6);
	return 1;
}

int LifFind(const uint8_t *volume,const LIFINFO *info,const char *name,LIFFILE *file,uint32_t *outIndex)
{
	uint8_t padded[10];
	uint32_t index, maxEntries;

	if (volume == NULL || info == NULL || name == NULL || info->result != LIF_OK) return 0;
	PadLifName(name,padded,10);
	maxEntries = PhysicalDirEntries(info);
	for (index = 0; index < maxEntries; ++index)
	{
		const uint8_t *e = volume + (size_t) (info->dirStart + index / LIF_ENTRIES) * LIF_SECTOR
								  + (index % LIF_ENTRIES) * LIF_ENTRY;
		uint16_t type = (uint16_t) LifGet(e + E_TYPE,2);

		if (type == 0xFFFF) break;
		if (type == 0) continue;
		if (memcmp(e + E_NAME,padded,10) == 0)
		{
			if (file != NULL) LifEntry(volume,info,index,file);
			if (outIndex != NULL) *outIndex = index;
			return 1;
		}
	}
	return 0;
}

//################
//#
//#    Allocate, create and modify volumes
//#
//################

void LifGeometry(uint32_t sectors,uint32_t *tracks,uint32_t *surfaces,uint32_t *blocks)
{
	static const struct { uint32_t sectors, tracks, surfaces, blocks; } media[] =
	{
		{ LIF_SECTORS_128K,   2, 1, 256 },
		{ LIF_SECTORS_610K,  77, 2,  16 },
		{ LIF_SECTORS_640K,  80, 2,  16 },
		{ LIF_SECTORS_2M,   125, 1,  64 },
		{ LIF_SECTORS_4M,   125, 2,  64 },
		{ LIF_SECTORS_8M,   125, 4,  64 },
		{ LIF_SECTORS_16M,  125, 8,  64 }
	};
	unsigned i;
	uint32_t b = 64, rest, s = 1;

	for (i = 0; i < sizeof(media) / sizeof(media[0]); ++i)
	{
		if (media[i].sectors == sectors)
		{
			*tracks = media[i].tracks;
			*surfaces = media[i].surfaces;
			*blocks = media[i].blocks;
			return;
		}
	}

	if (sectors == 0)
	{
		*tracks = *surfaces = *blocks = 0;
		return;
	}

	while (b > 1 && (sectors % b) != 0) b >>= 1;
	rest = sectors / b;
	if ((rest % 8) == 0) s = 8;
	else if ((rest % 4) == 0) s = 4;
	else if ((rest % 2) == 0) s = 2;
	*tracks = rest / s;
	*surfaces = s;
	*blocks = b;
	return;
}

uint32_t LifStandardSectors(uint32_t needed)
{
	static const uint32_t media[] =
	{
		LIF_SECTORS_128K, LIF_SECTORS_610K, LIF_SECTORS_640K,
		LIF_SECTORS_2M, LIF_SECTORS_4M, LIF_SECTORS_8M, LIF_SECTORS_16M
	};
	unsigned i;

	for (i = 0; i < sizeof(media) / sizeof(media[0]); ++i)
		if (media[i] >= needed) return media[i];
	return needed > LIF_MAX_SECTORS ? LIF_MAX_SECTORS : needed;
}

uint32_t LifDefaultDirSectors(uint32_t mediumSectors)
{
	// Matches HP-71B / Emu71/DOS conventions:
	// 128 KB cassette -> 16 sectors (128 entries)
	// 610/640 KB disc -> 80 sectors (640 entries)
	// 2..16 MB large discs -> capped at 250 sectors (2000 entries, as J-F Garnier recommends)
	uint32_t dir;

	if (mediumSectors <= LIF_SECTORS_128K) return 16;
	if (mediumSectors <= LIF_SECTORS_640K) return 80;
	dir = mediumSectors / 32;
	if (dir > 250) dir = 250;
	if (dir < 16) dir = 16;
	return dir;
}

int LifCreate(uint8_t *volume,uint32_t physSectors,uint32_t mediumSectors,uint32_t dirSectors,const char *label,const uint8_t date[6])
{
	uint32_t tracks, surfaces, blocks;

	if (volume == NULL) return LIF_BAD_SIZE;
	if (mediumSectors < 4 || mediumSectors > LIF_MAX_SECTORS) return LIF_BAD_SIZE;
	if (dirSectors == 0 || (uint64_t) 2 + dirSectors >= mediumSectors) return LIF_BAD_HEADER;
	if (physSectors < 2 + dirSectors || physSectors > mediumSectors) return LIF_BAD_SIZE;

	// Fill everything with 0xFF (blank medium / FFFFh end-of-directory markers)
	memset(volume,0xFF,(size_t) physSectors * LIF_SECTOR);

	// Sector 0: LIF volume header
	memset(volume,0,LIF_SECTOR);
	LifPut(volume + H_MAGIC,2,0x8000);
	PadLifName(label,volume + H_LABEL,6);
	LifPut(volume + H_DIRSTART,4,2);
	LifPut(volume + H_CONST_1000,2,0x1000);
	LifPut(volume + H_DIRLENGTH,4,dirSectors);
	LifPut(volume + H_VERSION,2,1);
	LifGeometry(mediumSectors,&tracks,&surfaces,&blocks);
	LifPut(volume + H_TRACKS,4,tracks);
	LifPut(volume + H_SURFACES,4,surfaces);
	LifPut(volume + H_BLOCKS,4,blocks);
	if (date != NULL) memcpy(volume + H_DATE,date,6);

	// Sector 1: reserved, zeroed
	memset(volume + LIF_SECTOR,0,LIF_SECTOR);
	return LIF_OK;
}

int LifAllocate(const uint8_t *volume,uint32_t physSectors,uint32_t blocks,uint32_t *outStart,uint32_t *outDirIndex)
{
	uint8_t held[LIF_MAX_SECTORS / 8];
	LIFINFO info;
	uint32_t index, maxEntries, dirSlot, dirEnd, s, runStart, runLen;
	int rc;

	if (blocks == 0 || blocks > LIF_MAX_SECTORS) return LIF_BAD_SIZE;
	rc = CheckWithBitmap(volume,physSectors,&info,held);
	if (rc != LIF_OK) return rc;

	// Find first free directory slot (prefer earliest purged slot, else the FFFFh end slot)
	maxEntries = PhysicalDirEntries(&info);
	dirSlot = maxEntries;
	for (index = 0; index < maxEntries; ++index)
	{
		const uint8_t *e = volume + (size_t) (info.dirStart + index / LIF_ENTRIES) * LIF_SECTOR
								  + (index % LIF_ENTRIES) * LIF_ENTRY;
		uint16_t type = (uint16_t) LifGet(e + E_TYPE,2);

		if (type == 0 || type == 0xFFFF)
		{
			dirSlot = index;
			break;
		}
	}
	if (dirSlot == maxEntries) return LIF_FULL_DIR;

	// First-fit contiguous run of blocks free sectors in [dirEnd .. mediumSectors)
	dirEnd = info.dirStart + info.dirLength;
	runStart = dirEnd;
	runLen = 0;
	for (s = dirEnd; s < info.mediumSectors; ++s)
	{
		if (held[s >> 3] & (1u << (s & 7)))
		{
			runStart = s + 1;
			runLen = 0;
		}
		else
		{
			if (++runLen == blocks)
			{
				if (outStart != NULL) *outStart = runStart;
				if (outDirIndex != NULL) *outDirIndex = dirSlot;
				return LIF_OK;
			}
		}
	}
	return LIF_FULL_SPACE;
}

int LifAddFile(uint8_t *volume,uint32_t bufSectors,uint32_t *physSectors,const char *name,uint16_t type,const uint8_t impl[6],const uint8_t date[6],const uint8_t *data,uint32_t dataLen)
{
	LIFINFO info;
	uint8_t padded[10];
	uint32_t blocks, start, dirIndex, maxEntries;
	uint8_t *e;
	int rc;

	if (volume == NULL || physSectors == NULL || name == NULL) return LIF_BAD_SIZE;
	if (type == 0 || type == 0xFFFF) return LIF_BAD_DIRECTORY;
	PadLifName(name,padded,10);
	if (!ValidActiveName(padded)) return LIF_BAD_DIRECTORY;

	rc = LifCheck(volume,*physSectors,&info);
	if (rc != LIF_OK) return rc;
	if (LifFind(volume,&info,name,NULL,NULL)) return LIF_EXISTS;

	blocks = (dataLen == 0) ? 1u : (dataLen + LIF_SECTOR - 1u) / LIF_SECTOR;
	rc = LifAllocate(volume,*physSectors,blocks,&start,&dirIndex);
	if (rc != LIF_OK) return rc;
	if (start + blocks > bufSectors) return LIF_FULL_SPACE;

	// If extending physical size, blank any gap sectors with 0xFF
	if (start + blocks > *physSectors)
	{
		memset(volume + (size_t) (*physSectors) * LIF_SECTOR,0xFF,
			   (size_t) (start + blocks - *physSectors) * LIF_SECTOR);
		*physSectors = start + blocks;
	}

	// Write file payload (zero-pad trailing bytes of final sector)
	memset(volume + (size_t) start * LIF_SECTOR,0,(size_t) blocks * LIF_SECTOR);
	if (data != NULL && dataLen > 0)
		memcpy(volume + (size_t) start * LIF_SECTOR,data,dataLen);

	// Write directory entry; if we consumed the FFFFh end marker and it is not
	// the last directory slot, write FFFFh into the next slot.
	maxEntries = info.dirLength * LIF_ENTRIES;
	e = volume + (size_t) (info.dirStart + dirIndex / LIF_ENTRIES) * LIF_SECTOR
			   + (dirIndex % LIF_ENTRIES) * LIF_ENTRY;
	if (LifGet(e + E_TYPE,2) == 0xFFFF && dirIndex + 1 < maxEntries)
	{
		uint8_t *next = volume + (size_t) (info.dirStart + (dirIndex + 1) / LIF_ENTRIES) * LIF_SECTOR
							   + ((dirIndex + 1) % LIF_ENTRIES) * LIF_ENTRY;
		memset(next,0xFF,LIF_ENTRY);
	}
	memset(e,0,LIF_ENTRY);
	memcpy(e + E_NAME,padded,10);
	LifPut(e + E_TYPE,2,type);
	LifPut(e + E_START,4,start);
	LifPut(e + E_BLOCKS,4,blocks);
	if (date != NULL) memcpy(e + E_DATE,date,6);
	if (impl != NULL)
	{
		memcpy(e + E_IMPL,impl,6);
	}
	else
	{
		e[E_IMPL] = 0x80;
		e[E_IMPL + 1] = 0x01;
	}
	return LIF_OK;
}

int LifPurgeFile(uint8_t *volume,uint32_t physSectors,const char *name)
{
	LIFINFO info;
	uint32_t index;
	uint8_t *e;
	int rc;

	if (volume == NULL || name == NULL) return LIF_BAD_SIZE;
	rc = LifCheck(volume,physSectors,&info);
	if (rc != LIF_OK) return rc;
	if (!LifFind(volume,&info,name,NULL,&index)) return LIF_NOT_FOUND;

	e = volume + (size_t) (info.dirStart + index / LIF_ENTRIES) * LIF_SECTOR
			   + (index % LIF_ENTRIES) * LIF_ENTRY;
	LifPut(e + E_TYPE,2,0);
	return LIF_OK;
}

void LifFixHeader(uint8_t *sector,uint32_t mediumSectors)
{
	uint32_t tracks, surfaces, blocks;

	if (sector == NULL || sector[0] != 0x80 || sector[1] != 0x00) return;

	// Missing medium geometry (all three equal, e.g., 0/0/0 from HP-41 firmware)
	tracks = LifGet(sector + H_TRACKS,4);
	surfaces = LifGet(sector + H_SURFACES,4);
	blocks = LifGet(sector + H_BLOCKS,4);
	if (tracks == surfaces && surfaces == blocks && mediumSectors > 0)
	{
		LifGeometry(mediumSectors,&tracks,&surfaces,&blocks);
		LifPut(sector + H_TRACKS,4,tracks);
		LifPut(sector + H_SURFACES,4,surfaces);
		LifPut(sector + H_BLOCKS,4,blocks);
	}

	// Ensure LIF version 1
	if (sector[H_VERSION] != 0x00 || sector[H_VERSION + 1] != 0x01)
	{
		sector[H_VERSION] = 0x00;
		sector[H_VERSION + 1] = 0x01;
	}

	// Fix non-ASCII garbage label written by HP-41 NEWM
	if (sector[H_LABEL] != 0x20 && (sector[H_LABEL] < 'A' || sector[H_LABEL] > 'Z'))
	{
		memset(sector + H_LABEL,' ',6);
		if (sector[0x12] & 0x40) sector[0x12] &= (uint8_t) ~0x40;
	}
	return;
}
