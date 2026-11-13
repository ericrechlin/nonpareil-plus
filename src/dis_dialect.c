/*
dis_dialect.c - selectable historical mnemonic standards for Nonpareil
disassemblers

Copyright 2026 Nonpareil native port contributors
SPDX-License-Identifier: GPL-2.0-or-later

Nonpareil is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

Nonpareil is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program (in the file "COPYING"); if not, write to the
Free Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
MA 02111, USA.
*/
#include <string.h>

#include "dis_dialect.h"

typedef struct
{
  const char *name;
  const char *description;
} dialect_info_t;

static const dialect_info_t dialect_info [NP_DIALECT_MAX] =
{
  [NP_DIALECT_NONPAREIL] = { "nonpareil", "Nonpareil (default)" },
  [NP_DIALECT_HP]        = { "hp",        "HP factory (VASM) mnemonics" },
  [NP_DIALECT_JACOBS]    = { "jacobs",    "HP-41 MCODE (Jacobs/De Arras)" },
  [NP_DIALECT_ZENCODE]   = { "zencode",   "ZENCODE / ZENROM (Zengrange)" },
};


static np_dialect_t current_dialect = NP_DIALECT_NONPAREIL;


int np_dialect_count (void)
{
  return NP_DIALECT_MAX;
}


const char *np_dialect_name (np_dialect_t dialect)
{
  if ((dialect < 0) || (dialect >= NP_DIALECT_MAX))
    return "nonpareil";
  return dialect_info [dialect].name;
}


const char *np_dialect_description (np_dialect_t dialect)
{
  if ((dialect < 0) || (dialect >= NP_DIALECT_MAX))
    return dialect_info [NP_DIALECT_NONPAREIL].description;
  return dialect_info [dialect].description;
}


bool np_dialect_parse (const char *name, np_dialect_t *dialect)
{
  int i;

  if (name == NULL || name [0] == '\0')
    return false;

  for (i = 0; i < NP_DIALECT_MAX; i++)
    if (strcasecmp (name, dialect_info [i].name) == 0)
      {
	if (dialect != NULL)
	  (*dialect) = (np_dialect_t) i;
	return true;
      }
  return false;
}


bool np_dialect_supported (arch_t arch, np_dialect_t dialect)
{
  if ((dialect < 0) || (dialect >= NP_DIALECT_MAX))
    return false;

  switch (arch)
    {
    case ARCH_CLASSIC:
    case ARCH_WOODSTOCK:
    case ARCH_CRICKET:
      // HP's Classic and Woodstock ROM listings share one convention.
      return (dialect == NP_DIALECT_NONPAREIL) || (dialect == NP_DIALECT_HP);

    case ARCH_NUT:
      return true;

    default:
      // No authenticated historical table (yet); Nonpareil always works.
      return (dialect == NP_DIALECT_NONPAREIL);
    }
}


void np_dialect_set (np_dialect_t dialect)
{
  if ((dialect >= 0) && (dialect < NP_DIALECT_MAX))
    current_dialect = dialect;
}


np_dialect_t np_dialect_get (void)
{
  return current_dialect;
}
